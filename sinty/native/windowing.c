#define _POSIX_C_SOURCE 200809L

#include <string.h>
#include <gmodule.h>
#include <sit/sit.h>

#ifdef SIT_WINDOWING_WAYLAND
#include <wayland-client.h>
#include <sit/display/wayland/sitwayland.h>
#include "singularity-snap-unstable-v1-client-protocol.h"
#endif

static gpointer
lookup_symbol(const char *name)
{
	gpointer found = NULL;
	GModule *module = g_module_open(NULL, G_MODULE_BIND_LAZY);
	if (module) {
		g_module_symbol(module, name, &found);
		g_module_close(module);
	}
	return found;
}

gboolean
sinty_window_set_border_widget(SitWindow *window, SitWidget *frame)
{
	typedef gboolean (*NativeBorderWidget)(SitWindow *, SitWidget *);
	static gsize initialized;
	static NativeBorderWidget set_border;
	if (g_once_init_enter(&initialized)) {
		set_border = (NativeBorderWidget)lookup_symbol("sit_window_set_border_widget");
		g_once_init_leave(&initialized, 1);
	}
	return set_border ? set_border(window, frame) : FALSE;
}

gboolean
sinty_window_sync_system_bars(SitWindow *window)
{
	typedef void (*NativeBarsColor)(SitSurface *, const SitRGBA *);
	static gsize initialized;
	static NativeBarsColor native_set;
	if (g_once_init_enter(&initialized)) {
		native_set = (NativeBarsColor)lookup_symbol("sit_android_toplevel_set_bars_color");
		g_once_init_leave(&initialized, 1);
	}
	if (!native_set || !SIT_IS_WINDOW(window))
		return FALSE;
	SitSurface *surface = sit_native_get_surface(SIT_NATIVE(window));
	if (!surface)
		return FALSE;
	SitRGBA color;
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	SitStyleContext *context = sit_widget_get_style_context(SIT_WIDGET(window));
	gboolean found = sit_style_context_lookup_color(context, "window_tint", &color)
		|| sit_style_context_lookup_color(context, "window_bg_color", &color);
	G_GNUC_END_IGNORE_DEPRECATIONS
	if (!found)
		return FALSE;
	native_set(surface, &color);
	return TRUE;
}

gboolean
sinty_window_reserve_start_edge(SitWindow *window, gboolean reserved)
{
	typedef void (*NativeStartEdge)(SitSurface *, gboolean);
	static gsize initialized;
	static NativeStartEdge native_set;
	if (g_once_init_enter(&initialized)) {
		native_set = (NativeStartEdge)lookup_symbol("sit_android_toplevel_set_start_edge_reserved");
		g_once_init_leave(&initialized, 1);
	}
	if (!native_set || !SIT_IS_WINDOW(window))
		return FALSE;
	SitSurface *surface = sit_native_get_surface(SIT_NATIVE(window));
	if (!surface)
		return FALSE;
	native_set(surface, reserved);
	return TRUE;
}

#ifdef SIT_WINDOWING_WAYLAND

static struct zsingularity_snap_manager_v1 *cached_manager;
static struct wl_display *cached_display;
static const char *entered_key = "sinty-snap-button-surface";

static void
registry_global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version)
{
	struct zsingularity_snap_manager_v1 **out = data;
	if (strcmp(interface, zsingularity_snap_manager_v1_interface.name) != 0 || version < 2)
		return;
	*out = wl_registry_bind(registry, name, &zsingularity_snap_manager_v1_interface, 2);
}

static void
registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
	(void)data;
	(void)registry;
	(void)name;
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static struct zsingularity_snap_manager_v1 *
get_manager(struct wl_display *display)
{
	if (display == cached_display)
		return cached_manager;
	struct zsingularity_snap_manager_v1 *found = NULL;
	struct wl_event_queue *queue = wl_display_create_queue(display);
	if (!queue)
		return NULL;
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_proxy_set_queue((struct wl_proxy *)registry, queue);
	wl_registry_add_listener(registry, &registry_listener, &found);
	wl_display_roundtrip_queue(display, queue);
	if (found)
		wl_proxy_set_queue((struct wl_proxy *)found, NULL);
	wl_registry_destroy(registry);
	wl_event_queue_destroy(queue);
	cached_display = display;
	cached_manager = found;
	return cached_manager;
}

static struct zsingularity_snap_manager_v1 *
manager_for_widget(SitWidget *widget, struct wl_surface **surface_out)
{
	SitDisplay *display = sit_widget_get_display(widget);
	if (!SIT_IS_WAYLAND_DISPLAY(display))
		return NULL;
	SitNative *native = sit_widget_get_native(widget);
	if (!native || !SIT_IS_WINDOW(native))
		return NULL;
	SitSurface *surface = sit_native_get_surface(native);
	if (!surface || !SIT_IS_WAYLAND_SURFACE(surface))
		return NULL;
	struct wl_surface *wl_surface = sit_wayland_surface_get_wl_surface(SIT_WAYLAND_SURFACE(surface));
	if (!wl_surface)
		return NULL;
	if (surface_out)
		*surface_out = wl_surface;
	return get_manager(sit_wayland_display_get_wl_display(SIT_WAYLAND_DISPLAY(display)));
}

#endif

gboolean
sinty_snap_button_available(SitWidget *widget)
{
#ifdef SIT_WINDOWING_WAYLAND
	SitDisplay *display = sit_widget_get_display(widget);
	if (!SIT_IS_WAYLAND_DISPLAY(display))
		return FALSE;
	return get_manager(sit_wayland_display_get_wl_display(SIT_WAYLAND_DISPLAY(display))) != NULL;
#else
	(void)widget;
	return FALSE;
#endif
}

void
sinty_snap_button_enter(SitWidget *widget)
{
#ifdef SIT_WINDOWING_WAYLAND
	struct wl_surface *surface = NULL;
	struct zsingularity_snap_manager_v1 *manager = manager_for_widget(widget, &surface);
	if (!manager)
		return;
	SitNative *native = sit_widget_get_native(widget);
	graphene_rect_t bounds;
	if (!sit_widget_compute_bounds(widget, SIT_WIDGET(native), &bounds))
		return;
	double sx = 0;
	double sy = 0;
	sit_native_get_surface_transform(native, &sx, &sy);
	int x = (int)(bounds.origin.x + sx);
	int y = (int)(bounds.origin.y + sy);
	int width = (int)bounds.size.width;
	int height = (int)bounds.size.height;
	if (width < 1 || height < 1)
		return;
	zsingularity_snap_manager_v1_button_enter(manager, surface, x, y, width, height);
	g_object_set_data(G_OBJECT(widget), entered_key, surface);
	wl_display_flush(cached_display);
#else
	(void)widget;
#endif
}

void
sinty_snap_button_leave(SitWidget *widget)
{
#ifdef SIT_WINDOWING_WAYLAND
	struct wl_surface *entered = g_object_steal_data(G_OBJECT(widget), entered_key);
	if (!entered)
		return;
	struct wl_surface *surface = NULL;
	struct zsingularity_snap_manager_v1 *manager = manager_for_widget(widget, &surface);
	if (!manager || surface != entered)
		return;
	zsingularity_snap_manager_v1_button_leave(manager, surface);
	wl_display_flush(cached_display);
#else
	(void)widget;
#endif
}

void
sinty_accessible_set_label (void *widget, const char *label)
{
  if (!SIT_IS_ACCESSIBLE (widget))
    return;
  sit_accessible_update_property (SIT_ACCESSIBLE (widget),
                                  SIT_ACCESSIBLE_PROPERTY_LABEL, label,
                                  -1);
}

typedef void (*SintyMapCallback) (void *widget, void *data);

typedef struct {
  SintyMapCallback callback;
  void *data;
} SintyMapHook;

static gboolean
sinty_map_emitted (GSignalInvocationHint *hint, guint count, const GValue *values, gpointer user)
{
  SintyMapHook *hook = user;
  (void) hint;
  if (count < 1 || !G_VALUE_HOLDS_OBJECT (&values[0])) return TRUE;
  GObject *object = g_value_get_object (&values[0]);
  if (object != NULL) hook->callback (object, hook->data);
  return TRUE;
}

gulong
sinty_widget_map_hook (SintyMapCallback callback, void *data)
{
  gpointer klass = g_type_class_ref (sit_widget_get_type ());
  guint id = g_signal_lookup ("map", sit_widget_get_type ());
  g_type_class_unref (klass);
  if (id == 0) return 0;
  SintyMapHook *hook = g_new0 (SintyMapHook, 1);
  hook->callback = callback;
  hook->data = data;
  return g_signal_add_emission_hook (id, 0, sinty_map_emitted, hook, g_free);
}
