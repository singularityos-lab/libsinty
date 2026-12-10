#include <cairo.h>
#include <glib.h>
#include <stdint.h>

static cairo_status_t
sinty_markup_append (void *closure, const unsigned char *data,
                     unsigned int length)
{
    g_byte_array_append (closure, data, length);
    return CAIRO_STATUS_SUCCESS;
}

uint64_t
sinty_markup_png (uint8_t *data, int32_t width, int32_t height, int32_t stride)
{
    cairo_surface_t *surface = cairo_image_surface_create_for_data (
        data, CAIRO_FORMAT_ARGB32, width, height, stride);
    GByteArray *png = g_byte_array_new ();
    cairo_status_t status = cairo_surface_write_to_png_stream (
        surface, sinty_markup_append, png);
    cairo_surface_destroy (surface);
    if (status != CAIRO_STATUS_SUCCESS) {
        g_byte_array_unref (png);
        return 0;
    }
    return (uint64_t) (uintptr_t) png;
}

const uint8_t *
sinty_markup_png_data (uint64_t handle)
{
    return ((GByteArray *) (uintptr_t) handle)->data;
}

uint64_t
sinty_markup_png_size (uint64_t handle)
{
    return ((GByteArray *) (uintptr_t) handle)->len;
}

void
sinty_markup_png_free (uint64_t handle)
{
    g_byte_array_unref ((GByteArray *) (uintptr_t) handle);
}
