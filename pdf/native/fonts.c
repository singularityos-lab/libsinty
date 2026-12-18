#include <ctype.h>
#include <fontconfig/fontconfig.h>
#include <harfbuzz/hb-ot.h>
#include <harfbuzz/hb-subset.h>
#include <harfbuzz/hb.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    hb_blob_t *blob;
    hb_face_t *face;
    hb_font_t *font;
} pdf_font;

typedef struct {
    uint8_t *data;
    uint64_t size;
} pdf_blob;

void sinty_pdf_font_free(uint64_t handle);

static uint64_t wrap_blob(hb_blob_t *blob, int32_t index) {
    if (hb_blob_get_length(blob) == 0) {
        hb_blob_destroy(blob);
        return 0;
    }
    pdf_font *f = calloc(1, sizeof(pdf_font));
    if (f == NULL) {
        hb_blob_destroy(blob);
        return 0;
    }
    f->blob = blob;
    f->face = hb_face_create(blob, (unsigned int)index);
    f->font = hb_font_create(f->face);
    hb_ot_font_set_funcs(f->font);
    if (hb_face_get_glyph_count(f->face) == 0) {
        sinty_pdf_font_free((uint64_t)(uintptr_t)f);
        return 0;
    }
    return (uint64_t)(uintptr_t)f;
}

static pdf_font *font_of(uint64_t handle) {
    return (pdf_font *)(uintptr_t)handle;
}

uint64_t sinty_pdf_font_open(const uint8_t *path, int32_t index) {
    return wrap_blob(hb_blob_create_from_file((const char *)path), index);
}

uint64_t sinty_pdf_font_open_data(
    const uint8_t *data,
    uint64_t length,
    int32_t index
) {
    if (length == 0 || length > UINT32_MAX) {
        return 0;
    }
    uint8_t *copy = malloc(length);
    if (copy == NULL) {
        return 0;
    }
    memcpy(copy, data, length);
    hb_blob_t *blob = hb_blob_create(
        (const char *)copy,
        (unsigned int)length,
        HB_MEMORY_MODE_WRITABLE,
        copy,
        free
    );
    return wrap_blob(blob, index);
}

void sinty_pdf_font_free(uint64_t handle) {
    pdf_font *f = font_of(handle);
    if (f == NULL) {
        return;
    }
    hb_font_destroy(f->font);
    hb_face_destroy(f->face);
    hb_blob_destroy(f->blob);
    free(f);
}

uint32_t sinty_pdf_font_glyph(uint64_t handle, uint32_t code) {
    hb_codepoint_t glyph = 0;
    if (!hb_font_get_nominal_glyph(font_of(handle)->font, code, &glyph)) {
        return 0;
    }
    return glyph;
}

int32_t sinty_pdf_font_advance(uint64_t handle, uint32_t glyph) {
    return hb_font_get_glyph_h_advance(font_of(handle)->font, glyph);
}

int32_t sinty_pdf_font_upem(uint64_t handle) {
    return (int32_t)hb_face_get_upem(font_of(handle)->face);
}

int32_t sinty_pdf_font_glyph_count(uint64_t handle) {
    return (int32_t)hb_face_get_glyph_count(font_of(handle)->face);
}

static int32_t head_value(pdf_font *f, unsigned int offset, int32_t fallback) {
    hb_blob_t *head = hb_face_reference_table(f->face, HB_TAG('h', 'e', 'a', 'd'));
    unsigned int length = 0;
    const uint8_t *d = (const uint8_t *)hb_blob_get_data(head, &length);
    int32_t value = fallback;
    if (d != NULL && length >= 44) {
        value = (int16_t)((d[offset] << 8) | d[offset + 1]);
    }
    hb_blob_destroy(head);
    return value;
}

int32_t sinty_pdf_font_metric(uint64_t handle, int32_t which) {
    pdf_font *f = font_of(handle);
    int32_t upem = (int32_t)hb_face_get_upem(f->face);
    hb_position_t v = 0;
    int32_t ascent = (int32_t)(upem * 0.8);
    if (hb_ot_metrics_get_position(
            f->font, HB_OT_METRICS_TAG_HORIZONTAL_ASCENDER, &v)) {
        ascent = v;
    }
    int32_t descent = -(int32_t)(upem * 0.2);
    if (hb_ot_metrics_get_position(
            f->font, HB_OT_METRICS_TAG_HORIZONTAL_DESCENDER, &v)) {
        descent = v;
    }
    switch (which) {
    case 0:
        return ascent;
    case 1:
        return descent;
    case 2:
        if (hb_ot_metrics_get_position(
                f->font, HB_OT_METRICS_TAG_CAP_HEIGHT, &v)) {
            return v;
        }
        return ascent;
    case 3:
        return head_value(f, 36, 0);
    case 4:
        return head_value(f, 38, descent);
    case 5:
        return head_value(f, 40, upem);
    case 6:
        return head_value(f, 42, ascent);
    default:
        return 0;
    }
}

int32_t sinty_pdf_font_is_cff(uint64_t handle) {
    hb_blob_t *cff = hb_face_reference_table(
        font_of(handle)->face, HB_TAG('C', 'F', 'F', ' ')
    );
    int32_t result = hb_blob_get_length(cff) > 0;
    hb_blob_destroy(cff);
    return result;
}

static int name_safe(char c) {
    return c > 32 && c < 127 && strchr("/()[]<>{}%#", c) == NULL;
}

uint64_t sinty_pdf_font_name(uint64_t handle, uint8_t *out, uint64_t room) {
    char name[256];
    unsigned int size = sizeof(name);
    unsigned int found = hb_ot_name_get_utf8(
        font_of(handle)->face,
        HB_OT_NAME_ID_POSTSCRIPT_NAME,
        HB_LANGUAGE_INVALID,
        &size,
        name
    );
    uint64_t written = 0;
    for (unsigned int i = 0; found > 0 && i < size && name[i]; i++) {
        if (name_safe(name[i]) && written + 1 < room) {
            out[written++] = (uint8_t)name[i];
        }
    }
    if (written == 0 && room > 4) {
        memcpy(out, "Font", 4);
        written = 4;
    }
    if (room > 0) {
        out[written] = 0;
    }
    return written;
}

uint64_t sinty_pdf_font_family(uint64_t handle, uint8_t *out, uint64_t room) {
    if (room == 0) {
        return 0;
    }
    hb_ot_name_id_t ids[2] = {HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY,
                              HB_OT_NAME_ID_FONT_FAMILY};
    for (int i = 0; i < 2; i++) {
        unsigned int size = (unsigned int)room;
        unsigned int found = hb_ot_name_get_utf8(
            font_of(handle)->face, ids[i], HB_LANGUAGE_INVALID, &size,
            (char *)out);
        if (found > 0 && size > 0) {
            return size;
        }
    }
    out[0] = 0;
    return 0;
}

static uint64_t wrap_bytes(const char *data, unsigned int length) {
    if (length == 0) {
        return 0;
    }
    pdf_blob *b = calloc(1, sizeof(pdf_blob));
    if (b == NULL) {
        return 0;
    }
    b->data = malloc(length);
    if (b->data == NULL) {
        free(b);
        return 0;
    }
    memcpy(b->data, data, length);
    b->size = length;
    return (uint64_t)(uintptr_t)b;
}

uint64_t sinty_pdf_font_data(uint64_t handle) {
    unsigned int length = 0;
    const char *d = hb_blob_get_data(font_of(handle)->blob, &length);
    return wrap_bytes(d, length);
}

uint64_t sinty_pdf_font_subset(
    uint64_t handle,
    const uint8_t *glyphs,
    int32_t count
) {
    hb_subset_input_t *input = hb_subset_input_create_or_fail();
    if (input == NULL) {
        return 0;
    }
    hb_set_t *set = hb_subset_input_glyph_set(input);
    hb_set_add(set, 0);
    for (int32_t i = 0; i < count; i++) {
        const uint8_t *g = glyphs + (size_t)i * 4;
        hb_set_add(
            set,
            (uint32_t)g[0] | ((uint32_t)g[1] << 8) | ((uint32_t)g[2] << 16)
                | ((uint32_t)g[3] << 24)
        );
    }
    hb_subset_input_set_flags(
        input, HB_SUBSET_FLAGS_RETAIN_GIDS | HB_SUBSET_FLAGS_NO_HINTING
    );
    hb_set_t *drop = hb_subset_input_set(input, HB_SUBSET_SETS_DROP_TABLE_TAG);
    hb_set_add(drop, HB_TAG('G', 'S', 'U', 'B'));
    hb_set_add(drop, HB_TAG('G', 'P', 'O', 'S'));
    hb_set_add(drop, HB_TAG('G', 'D', 'E', 'F'));
    hb_face_t *subset = hb_subset_or_fail(font_of(handle)->face, input);
    hb_subset_input_destroy(input);
    if (subset == NULL) {
        return 0;
    }
    hb_blob_t *blob = hb_face_reference_blob(subset);
    unsigned int length = 0;
    const char *d = hb_blob_get_data(blob, &length);
    uint64_t result = wrap_bytes(d, length);
    hb_blob_destroy(blob);
    hb_face_destroy(subset);
    return result;
}

const uint8_t *sinty_pdf_blob_data(uint64_t handle) {
    return ((pdf_blob *)(uintptr_t)handle)->data;
}

uint64_t sinty_pdf_blob_size(uint64_t handle) {
    return ((pdf_blob *)(uintptr_t)handle)->size;
}

void sinty_pdf_blob_free(uint64_t handle) {
    pdf_blob *b = (pdf_blob *)(uintptr_t)handle;
    if (b == NULL) {
        return;
    }
    free(b->data);
    free(b);
}

static uint64_t copy_text(const char *value, uint8_t *out, uint64_t room) {
    uint64_t length = strlen(value);
    if (room == 0) {
        return 0;
    }
    if (length >= room) {
        length = room - 1;
    }
    memcpy(out, value, length);
    out[length] = 0;
    return length;
}

uint64_t sinty_pdf_font_match(
    const uint8_t *pattern,
    uint8_t *out,
    uint64_t room,
    int32_t *index
) {
    *index = 0;
    if (!FcInit()) {
        return 0;
    }
    FcPattern *wanted = FcNameParse(pattern);
    if (wanted == NULL) {
        return 0;
    }
    FcConfigSubstitute(NULL, wanted, FcMatchPattern);
    FcDefaultSubstitute(wanted);
    FcResult result;
    FcPattern *match = FcFontMatch(NULL, wanted, &result);
    FcPatternDestroy(wanted);
    if (match == NULL) {
        return 0;
    }
    FcChar8 *file = NULL;
    uint64_t written = 0;
    if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch) {
        written = copy_text((const char *)file, out, room);
    }
    int found = 0;
    if (FcPatternGetInteger(match, FC_INDEX, 0, &found) == FcResultMatch) {
        *index = found;
    }
    FcPatternDestroy(match);
    return written;
}

static void squash(const char *value, char *out, size_t room) {
    size_t written = 0;
    for (const char *p = value; *p && written + 1 < room; p++) {
        if (isalnum((unsigned char)*p)) {
            out[written++] = (char)tolower((unsigned char)*p);
        }
    }
    out[written] = 0;
}

uint64_t sinty_pdf_font_find_family(
    const uint8_t *compact,
    uint8_t *out,
    uint64_t room
) {
    if (!FcInit()) {
        return 0;
    }
    char want[256];
    squash((const char *)compact, want, sizeof(want));
    FcPattern *pattern = FcPatternCreate();
    FcObjectSet *objects = FcObjectSetBuild(FC_FAMILY, NULL);
    FcFontSet *set = FcFontList(NULL, pattern, objects);
    size_t best = 0;
    uint64_t written = 0;
    for (int i = 0; set != NULL && i < set->nfont; i++) {
        FcChar8 *family = NULL;
        for (int k = 0;
             FcPatternGetString(set->fonts[i], FC_FAMILY, k, &family)
                 == FcResultMatch;
             k++) {
            char name[256];
            squash((const char *)family, name, sizeof(name));
            size_t length = strlen(name);
            if (length > best && strncmp(want, name, length) == 0) {
                best = length;
                written = copy_text((const char *)family, out, room);
            }
        }
    }
    if (set != NULL) {
        FcFontSetDestroy(set);
    }
    FcObjectSetDestroy(objects);
    FcPatternDestroy(pattern);
    return written;
}

uint8_t *sinty_pdf_scratch(uint64_t size) {
    return calloc(size == 0 ? 1 : size, 1);
}

void sinty_pdf_scratch_free(uint8_t *data) {
    free(data);
}
