#include <glib.h>
#include <stdbool.h>

typedef bool (*SintyHostedWaiting)(void *data);
typedef void (*SintyHostedDispatch)(void *data);
typedef void (*SintyHostedDestroy)(void *data);

typedef struct {
	GSource source;
	SintyHostedWaiting waiting;
	void *waiting_data;
	SintyHostedDispatch dispatch;
	void *dispatch_data;
	SintyHostedDestroy waiting_destroy;
	SintyHostedDestroy dispatch_destroy;
} SintyHostedSource;

static gboolean
hosted_waiting(GSource *source)
{
	SintyHostedSource *hosted = (SintyHostedSource *)source;

	return hosted->waiting(hosted->waiting_data);
}

static gboolean
hosted_prepare(GSource *source, gint *timeout)
{
	*timeout = -1;
	return hosted_waiting(source);
}

static gboolean
hosted_dispatch(GSource *source, GSourceFunc callback, gpointer data)
{
	SintyHostedSource *hosted = (SintyHostedSource *)source;

	(void)callback;
	(void)data;
	hosted->dispatch(hosted->dispatch_data);
	return G_SOURCE_CONTINUE;
}

static void
hosted_finalize(GSource *source)
{
	SintyHostedSource *hosted = (SintyHostedSource *)source;

	if (hosted->waiting_destroy)
		hosted->waiting_destroy(hosted->waiting_data);
	if (hosted->dispatch_destroy)
		hosted->dispatch_destroy(hosted->dispatch_data);
}

static GSourceFuncs hosted_funcs = {
	hosted_prepare,
	hosted_waiting,
	hosted_dispatch,
	hosted_finalize,
	NULL,
	NULL,
};

unsigned int
sinty_hosted_attach(SintyHostedWaiting waiting, void *waiting_data,
		SintyHostedDestroy waiting_destroy, SintyHostedDispatch dispatch,
		void *dispatch_data, SintyHostedDestroy dispatch_destroy)
{
	GSource *source = g_source_new(&hosted_funcs,
		sizeof(SintyHostedSource));
	SintyHostedSource *hosted = (SintyHostedSource *)source;
	unsigned int id;

	hosted->waiting = waiting;
	hosted->waiting_data = waiting_data;
	hosted->dispatch = dispatch;
	hosted->dispatch_data = dispatch_data;
	hosted->waiting_destroy = waiting_destroy;
	hosted->dispatch_destroy = dispatch_destroy;
	g_source_set_name(source, "sinty-hosted");
	id = g_source_attach(source, NULL);
	g_source_unref(source);
	return id;
}
