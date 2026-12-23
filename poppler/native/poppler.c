#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
#include <foundation/runtime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double x1, y1, x2, y2; } rectangle;
typedef struct { double x, y; } point;
typedef struct { point p[4]; } quadrilateral;
typedef struct { uint16_t red, green, blue; } color;
typedef struct list { void *data; struct list *next, *prev; } list;
typedef struct { char *data; unsigned length; } array;
typedef struct { uint32_t domain; int code; char *message; } failure;
typedef struct { int type, page; double left, bottom, right, top, zoom; char *name; unsigned change_left : 1, change_top : 1, change_zoom : 1; } destination;
typedef struct { int type; char *title; void *value; } action;
typedef struct { rectangle area; action *action; } link_mapping;
typedef struct { rectangle area; int image; } image_mapping;
typedef struct { rectangle area; void *object; } object_mapping;
typedef struct { char *font; double size; int underlined; color ink; int start, end; } attributes;
typedef struct { char *name; double size; int stretch, weight, style; } font_description;
typedef struct { double xx, yx, xy, yy, x0, y0; } matrix;
typedef struct { int x, y, width, height; } cell;

typedef struct { double numbers[12]; char *texts[3]; void *object; } row;
typedef struct { row *rows; int count, room; } rows;

#define NATIVE(X) \
    X(void *, g_object_ref, (void *)) \
    X(void, g_object_unref, (void *)) \
    X(void, g_free, (void *)) \
    X(void *, g_malloc, (size_t)) \
    X(void *, g_bytes_new, (const void *, size_t)) \
    X(void, g_bytes_unref, (void *)) \
    X(void, g_error_free, (failure *)) \
    X(array *, g_array_new, (int, int, unsigned)) \
    X(array *, g_array_append_vals, (array *, const void *, unsigned)) \
    X(void, g_array_unref, (array *)) \
    X(void, g_list_free, (list *)) \
    X(int, g_type_check_instance_is_a, (void *, size_t)) \
    X(void *, cairo_image_surface_create_for_data, (unsigned char *, int, int, int, int)) \
    X(void, cairo_surface_destroy, (void *)) \
    X(void, cairo_surface_flush, (void *)) \
    X(int, cairo_surface_get_type, (void *)) \
    X(int, cairo_image_surface_get_width, (void *)) \
    X(int, cairo_image_surface_get_height, (void *)) \
    X(int, cairo_surface_write_to_png_stream, (void *, int (*)(void *, const unsigned char *, unsigned), void *)) \
    X(void *, cairo_svg_surface_create_for_stream, (int (*)(void *, const unsigned char *, unsigned), void *, double, double)) \
    X(void *, cairo_create, (void *)) \
    X(void, cairo_destroy, (void *)) \
    X(void, cairo_transform, (void *, const matrix *)) \
    X(int, cairo_region_num_rectangles, (void *)) \
    X(void, cairo_region_get_rectangle, (void *, int, cell *)) \
    X(void, cairo_region_destroy, (void *)) \
    X(uint32_t, poppler_error_quark, (void)) \
    X(const char *, poppler_get_version, (void)) \
    X(void *, poppler_document_new_from_file, (const char *, const char *, failure **)) \
    X(void *, poppler_document_new_from_bytes, (void *, const char *, failure **)) \
    X(int, poppler_document_save, (void *, const char *, failure **)) \
    X(int, poppler_document_save_a_copy, (void *, const char *, failure **)) \
    X(int, poppler_document_get_n_pages, (void *)) \
    X(void *, poppler_document_get_page, (void *, int)) \
    X(void *, poppler_document_get_page_by_label, (void *, const char *)) \
    X(char *, poppler_document_get_title, (void *)) \
    X(char *, poppler_document_get_author, (void *)) \
    X(char *, poppler_document_get_subject, (void *)) \
    X(char *, poppler_document_get_keywords, (void *)) \
    X(char *, poppler_document_get_creator, (void *)) \
    X(char *, poppler_document_get_producer, (void *)) \
    X(char *, poppler_document_get_metadata, (void *)) \
    X(char *, poppler_document_get_pdf_version_string, (void *)) \
    X(int, poppler_document_is_linearized, (void *)) \
    X(void *, poppler_structure_element_iter_new, (void *)) \
    X(void, poppler_structure_element_iter_free, (void *)) \
    X(destination *, poppler_document_find_dest, (void *, const char *)) \
    X(void, poppler_dest_free, (destination *)) \
    X(void, poppler_action_free, (action *)) \
    X(void *, poppler_index_iter_new, (void *)) \
    X(void *, poppler_index_iter_get_child, (void *)) \
    X(action *, poppler_index_iter_get_action, (void *)) \
    X(int, poppler_index_iter_is_open, (void *)) \
    X(int, poppler_index_iter_next, (void *)) \
    X(void, poppler_index_iter_free, (void *)) \
    X(void *, poppler_layers_iter_new, (void *)) \
    X(void *, poppler_layers_iter_get_child, (void *)) \
    X(void *, poppler_layers_iter_get_layer, (void *)) \
    X(char *, poppler_layers_iter_get_title, (void *)) \
    X(int, poppler_layers_iter_next, (void *)) \
    X(void, poppler_layers_iter_free, (void *)) \
    X(const char *, poppler_layer_get_title, (void *)) \
    X(int, poppler_layer_is_visible, (void *)) \
    X(void, poppler_layer_show, (void *)) \
    X(void, poppler_layer_hide, (void *)) \
    X(void, poppler_page_get_size, (void *, double *, double *)) \
    X(int, poppler_page_get_index, (void *)) \
    X(char *, poppler_page_get_label, (void *)) \
    X(void, poppler_page_render, (void *, void *)) \
    X(void, poppler_page_render_for_printing, (void *, void *)) \
    X(char *, poppler_page_get_text, (void *)) \
    X(char *, poppler_page_get_selected_text, (void *, int, rectangle *)) \
    X(void *, poppler_page_get_selected_region, (void *, double, int, rectangle *)) \
    X(int, poppler_page_get_text_layout, (void *, rectangle **, unsigned *)) \
    X(list *, poppler_page_get_text_attributes, (void *)) \
    X(void, poppler_page_free_text_attributes, (list *)) \
    X(list *, poppler_page_find_text_with_options, (void *, const char *, int)) \
    X(void, poppler_rectangle_free, (rectangle *)) \
    X(list *, poppler_page_get_link_mapping, (void *)) \
    X(void, poppler_page_free_link_mapping, (list *)) \
    X(list *, poppler_page_get_image_mapping, (void *)) \
    X(void, poppler_page_free_image_mapping, (list *)) \
    X(void *, poppler_page_get_image, (void *, int)) \
    X(list *, poppler_page_get_form_field_mapping, (void *)) \
    X(void, poppler_page_free_form_field_mapping, (list *)) \
    X(list *, poppler_page_get_annot_mapping, (void *)) \
    X(void, poppler_page_free_annot_mapping, (list *)) \
    X(void, poppler_page_add_annot, (void *, void *)) \
    X(void, poppler_page_remove_annot, (void *, void *)) \
    X(int, poppler_form_field_get_field_type, (void *)) \
    X(int, poppler_form_field_get_id, (void *)) \
    X(int, poppler_form_field_is_read_only, (void *)) \
    X(char *, poppler_form_field_get_name, (void *)) \
    X(char *, poppler_form_field_text_get_text, (void *)) \
    X(int, poppler_form_field_button_get_state, (void *)) \
    X(int, poppler_annot_get_annot_type, (void *)) \
    X(char *, poppler_annot_get_contents, (void *)) \
    X(void, poppler_annot_set_contents, (void *, const char *)) \
    X(char *, poppler_annot_get_name, (void *)) \
    X(char *, poppler_annot_get_modified, (void *)) \
    X(int, poppler_annot_get_flags, (void *)) \
    X(void, poppler_annot_set_flags, (void *, int)) \
    X(color *, poppler_annot_get_color, (void *)) \
    X(void, poppler_annot_set_color, (void *, color *)) \
    X(void, poppler_annot_get_rectangle, (void *, rectangle *)) \
    X(void, poppler_annot_set_rectangle, (void *, rectangle *)) \
    X(int, poppler_annot_get_border_width, (void *, double *)) \
    X(void, poppler_annot_set_border_width, (void *, double)) \
    X(size_t, poppler_annot_markup_get_type, (void)) \
    X(char *, poppler_annot_markup_get_label, (void *)) \
    X(void, poppler_annot_markup_set_label, (void *, const char *)) \
    X(double, poppler_annot_markup_get_opacity, (void *)) \
    X(void, poppler_annot_markup_set_opacity, (void *, double)) \
    X(void *, poppler_annot_text_new, (void *, rectangle *)) \
    X(void, poppler_annot_text_set_icon, (void *, const char *)) \
    X(void *, poppler_annot_text_markup_new_highlight, (void *, rectangle *, array *)) \
    X(void *, poppler_annot_text_markup_new_squiggly, (void *, rectangle *, array *)) \
    X(void *, poppler_annot_text_markup_new_strikeout, (void *, rectangle *, array *)) \
    X(void *, poppler_annot_text_markup_new_underline, (void *, rectangle *, array *)) \
    X(array *, poppler_annot_text_markup_get_quadrilaterals, (void *)) \
    X(void *, poppler_annot_free_text_new, (void *, rectangle *)) \
    X(void, poppler_annot_free_text_set_font_desc, (void *, font_description *)) \
    X(void, poppler_annot_free_text_set_font_color, (void *, color *)) \
    X(font_description *, poppler_font_description_new, (const char *)) \
    X(void, poppler_font_description_free, (font_description *)) \
    X(void *, poppler_annot_square_new, (void *, rectangle *)) \
    X(void *, poppler_annot_stamp_new, (void *, rectangle *)) \
    X(int, poppler_annot_stamp_set_custom_image, (void *, void *, failure **)) \
    X(void *, poppler_annot_ink_new, (void *, rectangle *)) \
    X(void *, poppler_path_new_from_array, (point *, size_t)) \
    X(void, poppler_path_free, (void *)) \
    X(point *, poppler_path_get_points, (void *, size_t *)) \
    X(void, poppler_annot_ink_set_ink_list, (void *, void **, size_t)) \
    X(void **, poppler_annot_ink_get_ink_list, (void *, size_t *)) \
    X(void, poppler_annot_ink_set_draw_below, (void *, int))

#define DECLARE(result, name, parameters) static result(*name) parameters;
NATIVE(DECLARE)
#undef DECLARE

static void *library;
static pthread_once_t loading = PTHREAD_ONCE_INIT;

static void load(void)
{
    library = dlopen("libpoppler-glib.so.8", RTLD_LAZY | RTLD_LOCAL);
    if (!library)
        return;
    void *cairo = dlopen("libcairo.so.2", RTLD_LAZY | RTLD_LOCAL);
#define FIND(result, name, parameters) \
    *(void **)&name = dlsym(library, #name); \
    if (!name && cairo) \
        *(void **)&name = dlsym(cairo, #name);
    NATIVE(FIND)
#undef FIND
    if (!poppler_document_new_from_bytes || !cairo_create)
        library = NULL;
}

static int ready(void)
{
    pthread_once(&loading, load);
    return library != NULL;
}

static char *plain(const fdn_string *value) { return strndup(value->data ? value->data : "", value->length); }

static size_t step_of(const unsigned char *at, size_t left)
{
    unsigned char lead = at[0];
    size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
    if (length == 0 || length > left)
        return 0;
    for (size_t i = 1; i < length; i++)
        if ((at[i] & 0xC0) != 0x80)
            return 0;
    if ((lead == 0xE0 && at[1] < 0xA0) || (lead == 0xED && at[1] > 0x9F) || (lead == 0xF0 && at[1] < 0x90) || (lead == 0xF4 && at[1] > 0x8F))
        return 0;
    return length;
}

static void give_text(fdn_string *result, const char *value)
{
    const unsigned char *source = (const unsigned char *)(value ? value : "");
    size_t length = strlen((const char *)source), at = 0, bad = 0;
    for (size_t i = 0; i < length;) {
        size_t step = step_of(source + i, length - i);
        bad += step == 0;
        i += step ? step : 1;
    }
    char *clean = malloc(length + bad * 2 + 1);
    if (!clean)
        return;
    for (size_t i = 0; i < length;) {
        size_t step = step_of(source + i, length - i);
        if (step == 0) {
            memcpy(clean + at, "\xEF\xBF\xBD", 3);
            at += 3;
            i++;
            continue;
        }
        memcpy(clean + at, source + i, step);
        at += step;
        i += step;
    }
    fdn_string found = fdn_string_static(clean, at);
    *result = foundation_runtime_string_copy(&found);
    free(clean);
}

static int32_t take_text(fdn_string *result, char *value)
{
    if (!value)
        return 0;
    give_text(result, value);
    g_free(value);
    return 1;
}

static void *pointer(uint64_t handle) { return (void *)(uintptr_t)handle; }

static uint64_t number(void *value) { return (uint64_t)(uintptr_t)value; }

static row *grow(rows *all)
{
    if (all->count == all->room) {
        int room = all->room ? all->room * 2 : 16;
        row *more = realloc(all->rows, (size_t)room * sizeof(row));
        if (!more)
            abort();
        all->rows = more;
        all->room = room;
    }
    row *fresh = &all->rows[all->count++];
    memset(fresh, 0, sizeof(row));
    return fresh;
}

static rows *start(void)
{
    rows *all = calloc(1, sizeof(rows));
    if (!all)
        abort();
    return all;
}

static void put_area(row *into, rectangle area)
{
    into->numbers[0] = area.x1;
    into->numbers[1] = area.y1;
    into->numbers[2] = area.x2;
    into->numbers[3] = area.y2;
}

static char *copy(const char *value) { return value ? strdup(value) : NULL; }

static void put_destination(row *into, const destination *target)
{
    if (!target)
        return;
    into->numbers[5] = target->type + 1;
    into->numbers[6] = target->page;
    into->numbers[7] = target->left;
    into->numbers[8] = target->top;
    into->numbers[9] = target->zoom;
    into->numbers[10] = target->change_left | target->change_top << 1 | target->change_zoom << 2;
    into->texts[2] = copy(target->name);
}

static void put_action(row *into, const action *found)
{
    if (!found)
        return;
    into->numbers[4] = found->type + 1;
    into->texts[0] = copy(found->title);
    if (found->type == 2)
        put_destination(into, found->value);
    if (found->type == 5 || found->type == 6)
        into->texts[1] = copy(found->value);
}

int32_t sinty_poppler_ready(void) { return ready(); }

int32_t sinty_poppler_available(const fdn_string *name)
{
    char *symbol = plain(name);
    int found = ready() && symbol && dlsym(library, symbol) != NULL;
    free(symbol);
    return found;
}

void sinty_poppler_version(fdn_string *result) { give_text(result, ready() ? poppler_get_version() : ""); }

void sinty_poppler_retain(uint64_t handle)
{
    if (handle)
        g_object_ref(pointer(handle));
}

void sinty_poppler_release(uint64_t handle)
{
    if (handle)
        g_object_unref(pointer(handle));
}

static int32_t fail(failure *problem, fdn_string *message)
{
    int32_t code = -1;
    if (problem) {
        give_text(message, problem->message);
        if (problem->domain == poppler_error_quark())
            code = problem->code;
        g_error_free(problem);
    }
    return code;
}

int32_t sinty_poppler_open_uri(const fdn_string *uri, const fdn_string *password, int32_t secret, uint64_t *handle, fdn_string *message)
{
    if (!ready())
        return -2;
    char *place = plain(uri), *key = secret ? plain(password) : NULL;
    failure *problem = NULL;
    void *made = poppler_document_new_from_file(place, key, &problem);
    free(place);
    free(key);
    *handle = number(made);
    return made ? 0 : 1 + fail(problem, message) + 1;
}

int32_t sinty_poppler_open_bytes(const uint8_t *data, uint64_t length, const fdn_string *password, int32_t secret, uint64_t *handle, fdn_string *message)
{
    if (!ready())
        return -2;
    char *key = secret ? plain(password) : NULL;
    failure *problem = NULL;
    void *bytes = g_bytes_new(data, length);
    void *made = poppler_document_new_from_bytes(bytes, key, &problem);
    g_bytes_unref(bytes);
    free(key);
    *handle = number(made);
    return made ? 0 : 1 + fail(problem, message) + 1;
}

int32_t sinty_poppler_save(uint64_t document, const fdn_string *uri, int32_t untouched, fdn_string *message)
{
    char *place = plain(uri);
    failure *problem = NULL;
    int saved = untouched ? poppler_document_save_a_copy(pointer(document), place, &problem) : poppler_document_save(pointer(document), place, &problem);
    free(place);
    if (problem)
        fail(problem, message);
    return saved;
}

int32_t sinty_poppler_pages(uint64_t document) { return poppler_document_get_n_pages(pointer(document)); }

uint64_t sinty_poppler_page(uint64_t document, int32_t index)
{
    if (index < 0 || index >= poppler_document_get_n_pages(pointer(document)))
        return 0;
    return number(poppler_document_get_page(pointer(document), index));
}

uint64_t sinty_poppler_page_labelled(uint64_t document, const fdn_string *label)
{
    char *name = plain(label);
    void *found = poppler_document_get_page_by_label(pointer(document), name);
    free(name);
    return number(found);
}

int32_t sinty_poppler_document_text(uint64_t document, int32_t question, fdn_string *result)
{
    char *(*ask[])(void *) = {poppler_document_get_title, poppler_document_get_author, poppler_document_get_subject, poppler_document_get_keywords,
        poppler_document_get_creator, poppler_document_get_producer, poppler_document_get_metadata, poppler_document_get_pdf_version_string};
    return take_text(result, ask[question](pointer(document)));
}

int32_t sinty_poppler_linearized(uint64_t document) { return poppler_document_is_linearized(pointer(document)); }

int32_t sinty_poppler_tagged(uint64_t document) {
    void *at = poppler_structure_element_iter_new(pointer(document));
    if (!at) return 0;
    poppler_structure_element_iter_free(at);
    return 1;
}

uint64_t sinty_poppler_find_dest(uint64_t document, const fdn_string *name)
{
    char *wanted = plain(name);
    destination *found = poppler_document_find_dest(pointer(document), wanted);
    free(wanted);
    rows *all = start();
    if (found) {
        put_destination(grow(all), found);
        poppler_dest_free(found);
    }
    return number(all);
}

static void add_outline(rows *all, void *at, int depth)
{
    do {
        action *found = poppler_index_iter_get_action(at);
        row *into = grow(all);
        into->numbers[0] = depth;
        into->numbers[1] = poppler_index_iter_is_open(at);
        put_action(into, found);
        if (found)
            poppler_action_free(found);
        void *child = poppler_index_iter_get_child(at);
        if (child) {
            add_outline(all, child, depth + 1);
            poppler_index_iter_free(child);
        }
    } while (poppler_index_iter_next(at));
}

uint64_t sinty_poppler_outline(uint64_t document)
{
    rows *all = start();
    void *at = poppler_index_iter_new(pointer(document));
    if (at) {
        add_outline(all, at, 0);
        poppler_index_iter_free(at);
    }
    return number(all);
}

static void add_layers(rows *all, void *at, int depth)
{
    do {
        void *layer = poppler_layers_iter_get_layer(at);
        row *into = grow(all);
        into->numbers[0] = depth;
        if (layer) {
            into->texts[0] = copy(poppler_layer_get_title(layer));
            into->object = layer;
        } else {
            char *title = poppler_layers_iter_get_title(at);
            into->texts[0] = copy(title);
            g_free(title);
        }
        void *child = poppler_layers_iter_get_child(at);
        if (child) {
            add_layers(all, child, depth + 1);
            poppler_layers_iter_free(child);
        }
    } while (poppler_layers_iter_next(at));
}

uint64_t sinty_poppler_layers(uint64_t document)
{
    rows *all = start();
    void *at = poppler_layers_iter_new(pointer(document));
    if (at) {
        add_layers(all, at, 0);
        poppler_layers_iter_free(at);
    }
    return number(all);
}

int32_t sinty_poppler_layer_visible(uint64_t layer) { return poppler_layer_is_visible(pointer(layer)); }

void sinty_poppler_layer_show(uint64_t layer, int32_t shown)
{
    if (shown)
        poppler_layer_show(pointer(layer));
    else
        poppler_layer_hide(pointer(layer));
}

int32_t sinty_poppler_rows(uint64_t found) { return ((rows *)pointer(found))->count; }

double sinty_poppler_row_number(uint64_t found, int32_t index, int32_t column) { return ((rows *)pointer(found))->rows[index].numbers[column]; }

int32_t sinty_poppler_row_whole(uint64_t found, int32_t index, int32_t column) { return (int32_t)((rows *)pointer(found))->rows[index].numbers[column]; }

int32_t sinty_poppler_row_text(uint64_t found, int32_t index, int32_t column, fdn_string *result)
{
    char *value = ((rows *)pointer(found))->rows[index].texts[column];
    if (!value)
        return 0;
    give_text(result, value);
    return 1;
}

uint64_t sinty_poppler_row_object(uint64_t found, int32_t index)
{
    void *object = ((rows *)pointer(found))->rows[index].object;
    return object ? number(g_object_ref(object)) : 0;
}

void sinty_poppler_rows_free(uint64_t found)
{
    rows *all = pointer(found);
    for (int i = 0; i < all->count; i++) {
        for (int j = 0; j < 3; j++)
            free(all->rows[i].texts[j]);
        if (all->rows[i].object)
            g_object_unref(all->rows[i].object);
    }
    free(all->rows);
    free(all);
}

void sinty_poppler_page_size(uint64_t page, double *width, double *height) { poppler_page_get_size(pointer(page), width, height); }

int32_t sinty_poppler_page_index(uint64_t page) { return poppler_page_get_index(pointer(page)); }

int32_t sinty_poppler_page_text(uint64_t page, int32_t question, fdn_string *result)
{
    return take_text(result, question ? poppler_page_get_label(pointer(page)) : poppler_page_get_text(pointer(page)));
}

int32_t sinty_poppler_selected_text(uint64_t page, int32_t style, double x1, double y1, double x2, double y2, fdn_string *result)
{
    rectangle area = {x1, y1, x2, y2};
    return take_text(result, poppler_page_get_selected_text(pointer(page), style, &area));
}

uint64_t sinty_poppler_selected_region(uint64_t page, double scale, int32_t style, double x1, double y1, double x2, double y2)
{
    rows *all = start();
    rectangle area = {x1, y1, x2, y2};
    void *region = poppler_page_get_selected_region(pointer(page), scale, style, &area);
    if (region) {
        int count = cairo_region_num_rectangles(region);
        for (int i = 0; i < count; i++) {
            cell part;
            cairo_region_get_rectangle(region, i, &part);
            put_area(grow(all), (rectangle){part.x, part.y, part.width, part.height});
        }
        cairo_region_destroy(region);
    }
    return number(all);
}

uint64_t sinty_poppler_text_layout(uint64_t page, int32_t *known)
{
    rows *all = start();
    rectangle *found = NULL;
    unsigned count = 0;
    *known = poppler_page_get_text_layout(pointer(page), &found, &count);
    for (unsigned i = 0; *known && i < count; i++)
        put_area(grow(all), found[i]);
    g_free(found);
    return number(all);
}

uint64_t sinty_poppler_text_attributes(uint64_t page)
{
    rows *all = start();
    list *found = poppler_page_get_text_attributes(pointer(page));
    for (list *at = found; at; at = at->next) {
        attributes *style = at->data;
        row *into = grow(all);
        into->numbers[0] = style->start;
        into->numbers[1] = style->end;
        into->numbers[2] = style->size;
        into->numbers[3] = style->underlined;
        into->numbers[4] = style->ink.red;
        into->numbers[5] = style->ink.green;
        into->numbers[6] = style->ink.blue;
        into->texts[0] = copy(style->font);
    }
    poppler_page_free_text_attributes(found);
    return number(all);
}

uint64_t sinty_poppler_find_text(uint64_t page, const fdn_string *query, int32_t flags)
{
    rows *all = start();
    char *wanted = plain(query);
    list *found = poppler_page_find_text_with_options(pointer(page), wanted, flags);
    free(wanted);
    for (list *at = found; at; at = at->next) {
        put_area(grow(all), *(rectangle *)at->data);
        poppler_rectangle_free(at->data);
    }
    g_list_free(found);
    return number(all);
}

uint64_t sinty_poppler_links(uint64_t page)
{
    rows *all = start();
    list *found = poppler_page_get_link_mapping(pointer(page));
    for (list *at = found; at; at = at->next) {
        link_mapping *link = at->data;
        row *into = grow(all);
        put_area(into, link->area);
        put_action(into, link->action);
    }
    poppler_page_free_link_mapping(found);
    return number(all);
}

uint64_t sinty_poppler_images(uint64_t page)
{
    rows *all = start();
    list *found = poppler_page_get_image_mapping(pointer(page));
    for (list *at = found; at; at = at->next) {
        image_mapping *image = at->data;
        row *into = grow(all);
        put_area(into, image->area);
        into->numbers[4] = image->image;
    }
    poppler_page_free_image_mapping(found);
    return number(all);
}

uint64_t sinty_poppler_objects(uint64_t page, int32_t fields)
{
    rows *all = start();
    list *found = fields ? poppler_page_get_form_field_mapping(pointer(page)) : poppler_page_get_annot_mapping(pointer(page));
    for (list *at = found; at; at = at->next) {
        object_mapping *mapping = at->data;
        row *into = grow(all);
        put_area(into, mapping->area);
        into->object = g_object_ref(mapping->object);
    }
    if (fields)
        poppler_page_free_form_field_mapping(found);
    else
        poppler_page_free_annot_mapping(found);
    return number(all);
}

typedef struct { unsigned char *data; size_t length, room; } stream;

static int write_stream(void *into, const unsigned char *data, unsigned length)
{
    stream *out = into;
    if (out->length + length > out->room) {
        size_t room = (out->length + length) * 2;
        unsigned char *more = realloc(out->data, room);
        if (!more)
            return 1;
        out->data = more;
        out->room = room;
    }
    memcpy(out->data + out->length, data, length);
    out->length += length;
    return 0;
}

uint8_t *sinty_poppler_image_png(uint64_t page, int32_t image, int32_t *width, int32_t *height, uint64_t *length)
{
    void *surface = poppler_page_get_image(pointer(page), image);
    stream out = {0};
    if (surface && cairo_surface_get_type(surface) == 0) {
        *width = cairo_image_surface_get_width(surface);
        *height = cairo_image_surface_get_height(surface);
        cairo_surface_write_to_png_stream(surface, write_stream, &out);
    }
    if (surface)
        cairo_surface_destroy(surface);
    *length = out.length;
    return out.data;
}

uint8_t *sinty_poppler_room(uint64_t length) { return malloc(length); }

void sinty_poppler_free(uint8_t *data) { free(data); }

uint8_t *sinty_poppler_render(uint64_t page, int32_t width, int32_t height, uint32_t paper, int32_t printing,
    double xx, double yx, double xy, double yy, double x0, double y0)
{
    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = width > 0 && height > 0 && width < 32768 && height < 32768 ? malloc(count * 4) : NULL;
    if (!pixels)
        return NULL;
    for (size_t i = 0; i < count; i++)
        pixels[i] = paper;
    void *surface = cairo_image_surface_create_for_data((unsigned char *)pixels, 0, width, height, width * 4);
    void *context = cairo_create(surface);
    matrix place = {xx, yx, xy, yy, x0, y0};
    cairo_transform(context, &place);
    if (printing)
        poppler_page_render_for_printing(pointer(page), context);
    else
        poppler_page_render(pointer(page), context);
    cairo_destroy(context);
    cairo_surface_flush(surface);
    cairo_surface_destroy(surface);
    return (uint8_t *)pixels;
}

typedef struct { char *data; size_t length, room; int broken; } written;

static int keep_piece(void *into, const unsigned char *data, unsigned length)
{
    written *w = into;
    if (w->length + length + 1 > w->room) {
        size_t room = (w->length + length + 1) * 2;
        char *grown = realloc(w->data, room);
        if (!grown) {
            w->broken = 1;
            return 11;
        }
        w->data = grown;
        w->room = room;
    }
    memcpy(w->data + w->length, data, length);
    w->length += length;
    w->data[w->length] = 0;
    return 0;
}

void sinty_poppler_page_svg(uint64_t page, fdn_string *result)
{
    double width = 0, height = 0;
    written w = {0};
    poppler_page_get_size(pointer(page), &width, &height);
    void *surface = cairo_svg_surface_create_for_stream(keep_piece, &w, width, height);
    void *context = cairo_create(surface);
    poppler_page_render_for_printing(pointer(page), context);
    cairo_destroy(context);
    cairo_surface_destroy(surface);
    give_text(result, w.data && !w.broken ? w.data : "");
    free(w.data);
}

void sinty_poppler_add_annot(uint64_t page, uint64_t annot) { poppler_page_add_annot(pointer(page), pointer(annot)); }

void sinty_poppler_remove_annot(uint64_t page, uint64_t annot) { poppler_page_remove_annot(pointer(page), pointer(annot)); }

int32_t sinty_poppler_field_number(uint64_t field, int32_t question)
{
    int (*ask[])(void *) = {poppler_form_field_get_field_type, poppler_form_field_get_id, poppler_form_field_is_read_only, poppler_form_field_button_get_state};
    return ask[question](pointer(field));
}

int32_t sinty_poppler_field_text(uint64_t field, int32_t question, fdn_string *result)
{
    return take_text(result, question ? poppler_form_field_text_get_text(pointer(field)) : poppler_form_field_get_name(pointer(field)));
}

uint64_t sinty_poppler_annot_new(uint64_t document, int32_t kind, double x1, double y1, double x2, double y2, const double *corners, int32_t quads)
{
    rectangle area = {x1, y1, x2, y2};
    void *(*mark)(void *, rectangle *, array *) = kind == 9 ? poppler_annot_text_markup_new_highlight : kind == 10 ? poppler_annot_text_markup_new_underline
        : kind == 11 ? poppler_annot_text_markup_new_squiggly : kind == 12 ? poppler_annot_text_markup_new_strikeout : NULL;
    if (mark) {
        array *list = g_array_new(0, 0, sizeof(quadrilateral));
        if (quads > 0)
            g_array_append_vals(list, corners, (unsigned)quads);
        void *made = mark(pointer(document), &area, list);
        g_array_unref(list);
        return number(made);
    }
    void *(*make)(void *, rectangle *) = kind == 1 ? poppler_annot_text_new : kind == 3 ? poppler_annot_free_text_new : kind == 5 ? poppler_annot_square_new
        : kind == 13 ? poppler_annot_stamp_new : kind == 15 ? poppler_annot_ink_new : NULL;
    return make ? number(make(pointer(document), &area)) : 0;
}

int32_t sinty_poppler_annot_number(uint64_t annot, int32_t question)
{
    if (question == 0)
        return poppler_annot_get_annot_type(pointer(annot));
    if (question == 1)
        return poppler_annot_get_flags(pointer(annot));
    return g_type_check_instance_is_a(pointer(annot), poppler_annot_markup_get_type());
}

void sinty_poppler_annot_set_flags(uint64_t annot, int32_t flags) { poppler_annot_set_flags(pointer(annot), flags); }

int32_t sinty_poppler_annot_text(uint64_t annot, int32_t question, fdn_string *result)
{
    char *(*ask[])(void *) = {poppler_annot_get_contents, poppler_annot_get_name, poppler_annot_get_modified, poppler_annot_markup_get_label};
    return take_text(result, ask[question](pointer(annot)));
}

void sinty_poppler_annot_set_text(uint64_t annot, int32_t question, const fdn_string *value)
{
    void (*set[])(void *, const char *) = {poppler_annot_set_contents, poppler_annot_markup_set_label, poppler_annot_text_set_icon};
    char *fresh = plain(value);
    set[question](pointer(annot), fresh);
    free(fresh);
}

int32_t sinty_poppler_annot_color(uint64_t annot, int32_t *red, int32_t *green, int32_t *blue)
{
    color *found = poppler_annot_get_color(pointer(annot));
    if (!found)
        return 0;
    *red = found->red;
    *green = found->green;
    *blue = found->blue;
    g_free(found);
    return 1;
}

void sinty_poppler_annot_set_color(uint64_t annot, int32_t text, int32_t red, int32_t green, int32_t blue)
{
    color fresh = {(uint16_t)red, (uint16_t)green, (uint16_t)blue};
    if (!text)
        poppler_annot_set_color(pointer(annot), &fresh);
    else if (poppler_annot_free_text_set_font_color)
        poppler_annot_free_text_set_font_color(pointer(annot), &fresh);
}

void sinty_poppler_annot_rectangle(uint64_t annot, double *x1, double *y1, double *x2, double *y2)
{
    rectangle area = {0};
    poppler_annot_get_rectangle(pointer(annot), &area);
    *x1 = area.x1;
    *y1 = area.y1;
    *x2 = area.x2;
    *y2 = area.y2;
}

void sinty_poppler_annot_set_rectangle(uint64_t annot, double x1, double y1, double x2, double y2)
{
    rectangle area = {x1, y1, x2, y2};
    poppler_annot_set_rectangle(pointer(annot), &area);
}

int32_t sinty_poppler_annot_border(uint64_t annot, double *width) { return poppler_annot_get_border_width && poppler_annot_get_border_width(pointer(annot), width); }

void sinty_poppler_annot_set_border(uint64_t annot, double width)
{
    if (poppler_annot_set_border_width)
        poppler_annot_set_border_width(pointer(annot), width);
}

double sinty_poppler_annot_opacity(uint64_t annot) { return poppler_annot_markup_get_opacity(pointer(annot)); }

void sinty_poppler_annot_set_opacity(uint64_t annot, double opacity) { poppler_annot_markup_set_opacity(pointer(annot), opacity); }

uint64_t sinty_poppler_annot_quads(uint64_t annot)
{
    rows *all = start();
    array *found = poppler_annot_text_markup_get_quadrilaterals(pointer(annot));
    for (unsigned i = 0; found && i < found->length; i++)
        memcpy(grow(all)->numbers, found->data + i * sizeof(quadrilateral), sizeof(quadrilateral));
    if (found)
        g_array_unref(found);
    return number(all);
}

void sinty_poppler_annot_set_font(uint64_t annot, const fdn_string *family, double size)
{
    if (!poppler_annot_free_text_set_font_desc)
        return;
    char *name = plain(family);
    font_description *font = poppler_font_description_new(name);
    free(name);
    font->size = size;
    poppler_annot_free_text_set_font_desc(pointer(annot), font);
    poppler_font_description_free(font);
}

int32_t sinty_poppler_annot_set_image(uint64_t annot, uint8_t *pixels, int32_t width, int32_t height, int32_t stride, fdn_string *message)
{
    void *surface = cairo_image_surface_create_for_data(pixels, 0, width, height, stride);
    failure *problem = NULL;
    int done = poppler_annot_stamp_set_custom_image(pointer(annot), surface, &problem);
    cairo_surface_destroy(surface);
    if (problem)
        fail(problem, message);
    return done;
}

uint64_t sinty_poppler_annot_ink(uint64_t annot)
{
    rows *all = start();
    size_t count = 0;
    void **paths = poppler_annot_ink_get_ink_list ? poppler_annot_ink_get_ink_list(pointer(annot), &count) : NULL;
    for (size_t i = 0; i < count; i++) {
        size_t length = 0;
        point *points = poppler_path_get_points(paths[i], &length);
        for (size_t j = 0; j < length; j++)
            put_area(grow(all), (rectangle){(double)i, points[j].x, points[j].y, 0});
        poppler_path_free(paths[i]);
    }
    g_free(paths);
    return number(all);
}

void sinty_poppler_annot_set_ink(uint64_t annot, const double *numbers, const int32_t *lengths, int32_t count)
{
    if (!poppler_annot_ink_set_ink_list || count <= 0)
        return;
    void **paths = calloc((size_t)count, sizeof(void *));
    if (!paths)
        return;
    for (int32_t i = 0; i < count; i++) {
        size_t size = (size_t)lengths[i] * sizeof(point);
        point *points = g_malloc(size ? size : 1);
        memcpy(points, numbers, size);
        numbers += (size_t)lengths[i] * 2;
        paths[i] = poppler_path_new_from_array(points, (size_t)lengths[i]);
    }
    poppler_annot_ink_set_ink_list(pointer(annot), paths, (size_t)count);
    for (int32_t i = 0; i < count; i++)
        poppler_path_free(paths[i]);
    free(paths);
}

void sinty_poppler_annot_draw_below(uint64_t annot, int32_t below)
{
    if (poppler_annot_ink_set_draw_below)
        poppler_annot_ink_set_draw_below(pointer(annot), below);
}

void sinty_poppler_put_number(double *buffer, size_t index, double value) { buffer[index] = value; }

void sinty_poppler_put_count(int32_t *buffer, size_t index, int32_t value) { buffer[index] = value; }
