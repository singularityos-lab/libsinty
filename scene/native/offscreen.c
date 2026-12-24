#include "scene_gl.h"

#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <foundation/runtime.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* One context of the process without a window; each view keeps its own programs, meshes and target. */
static EGLDisplay display = EGL_NO_DISPLAY;
static EGLContext context = EGL_NO_CONTEXT;
static EGLSurface surface = EGL_NO_SURFACE;
static int gles;
static const char *problem;
static int opened;

typedef struct {
    SgRender *render;
    GLuint target;
    GLuint picture;
    int width;
    int height;
} view;

typedef struct {
    EGLDisplay display;
    EGLContext context;
    EGLSurface draw;
    EGLSurface read;
    EGLenum api;
} place;

static EGLContext make_context(EGLenum api, EGLint bit, const EGLint *attributes)
{
    const EGLint wanted[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, bit, EGL_RED_SIZE, 8,
                              EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig config = NULL;
    EGLint count = 0;
    if (!eglBindAPI(api))
        return EGL_NO_CONTEXT;
    if (!eglChooseConfig(display, wanted, &config, 1, &count) || count < 1)
        config = NULL;
    EGLContext made = eglCreateContext(display, config, EGL_NO_CONTEXT, attributes);
    if (made != EGL_NO_CONTEXT && !epoxy_has_egl_extension(display, "EGL_KHR_surfaceless_context") && config) {
        const EGLint size[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
        surface = eglCreatePbufferSurface(display, config, size);
    }
    return made;
}

static void open_context(void)
{
    if (opened)
        return;
    opened = 1;
    if (epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_MESA_platform_surfaceless") &&
        epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_platform_base"))
        display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) {
            display = EGL_NO_DISPLAY;
            problem = "no EGL display";
            return;
        }
    }
    const EGLint desktop[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                               EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
    const EGLint embedded[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE };
    context = make_context(EGL_OPENGL_API, EGL_OPENGL_BIT, desktop);
    if (context == EGL_NO_CONTEXT) {
        context = make_context(EGL_OPENGL_ES_API, EGL_OPENGL_ES3_BIT, embedded);
        gles = 1;
    }
    if (context == EGL_NO_CONTEXT)
        problem = "no OpenGL context";
}

static int enter(place *before)
{
    before->api = eglQueryAPI();
    before->display = eglGetCurrentDisplay();
    before->context = eglGetCurrentContext();
    before->draw = eglGetCurrentSurface(EGL_DRAW);
    before->read = eglGetCurrentSurface(EGL_READ);
    eglBindAPI(gles ? EGL_OPENGL_ES_API : EGL_OPENGL_API);
    return eglMakeCurrent(display, surface, surface, context);
}

static void leave(const place *before)
{
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglBindAPI(before->api);
    if (before->context != EGL_NO_CONTEXT)
        eglMakeCurrent(before->display, before->draw, before->read, before->context);
}

static view *of(uint64_t handle)
{
    return (view *)(uintptr_t)handle;
}

static void give(fdn_string *result, const char *value)
{
    fdn_string source = fdn_string_static(value, strlen(value));
    *result = foundation_runtime_string_copy(&source);
}

/* Gives 0 with the reason when nothing can be rendered. */
uint64_t sinty_scene_view_new(fdn_string *error)
{
    place before;
    open_context();
    if (problem) {
        give(error, problem);
        return 0;
    }
    if (!enter(&before)) {
        give(error, "the OpenGL context cannot be used");
        leave(&before);
        return 0;
    }
    view *v = calloc(1, sizeof *v);
    if (!v)
        abort();
    v->render = sg_render_new(gles);
    const char *failure = sg_render_error(v->render);
    if (failure) {
        give(error, failure);
        sg_render_free(v->render);
        free(v);
        v = NULL;
    }
    leave(&before);
    return (uint64_t)(uintptr_t)v;
}

void sinty_scene_view_free(uint64_t handle)
{
    place before;
    view *v = of(handle);
    if (!v)
        return;
    if (enter(&before)) {
        sg_render_free(v->render);
        if (v->target)
            glDeleteFramebuffers(1, &v->target);
        if (v->picture)
            glDeleteTextures(1, &v->picture);
    }
    leave(&before);
    free(v);
}

int32_t sinty_scene_mesh_new(uint64_t handle)
{
    place before;
    int32_t id = -1;
    if (enter(&before))
        id = sg_render_mesh_new(of(handle)->render);
    leave(&before);
    return id;
}

void sinty_scene_mesh_free(uint64_t handle, int32_t id)
{
    place before;
    if (enter(&before))
        sg_render_mesh_free(of(handle)->render, id);
    leave(&before);
}

void sinty_scene_mesh_geometry(uint64_t handle, int32_t id, const float *positions, const float *normals,
                               const float *uvs, const float *scalars, int32_t vertices, const uint32_t *triangles,
                               int32_t triangle_count, const uint32_t *lines, int32_t line_count)
{
    place before;
    if (enter(&before))
        sg_render_mesh_geometry(of(handle)->render, id, positions, normals, uvs, scalars, vertices, triangles,
                                triangle_count, line_count ? lines : NULL, line_count);
    leave(&before);
}

void sinty_scene_mesh_update(uint64_t handle, int32_t id, const float *positions, const float *normals,
                             const float *scalars, int32_t vertices)
{
    place before;
    if (enter(&before))
        sg_render_mesh_update(of(handle)->render, id, positions, normals, scalars, vertices);
    leave(&before);
}

static void singles(float *to, const double *from, int count)
{
    for (int i = 0; i < count; i++)
        to[i] = (float)from[i];
}

/* The numbers follow the order of SgMaterial. */
void sinty_scene_mesh_material(uint64_t handle, int32_t id, const double *n, int32_t texture, int32_t mode,
                               int32_t double_sided, int32_t cast_shadow, int32_t visible)
{
    SgMaterial m;
    singles(m.color, n, 4);
    singles(m.back, n + 4, 4);
    m.roughness = (float)n[8];
    m.metallic = (float)n[9];
    m.sheen = (float)n[10];
    m.weave = (float)n[11];
    m.weave_scale = (float)n[12];
    m.clearcoat = (float)n[13];
    m.tex_scale = (float)n[14];
    m.texture = texture;
    m.mode = mode;
    m.double_sided = double_sided;
    m.cast_shadow = cast_shadow;
    sg_render_mesh_material(of(handle)->render, id, &m);
    sg_render_mesh_visible(of(handle)->render, id, visible);
}

/* Takes premultiplied BGRA rows without padding. */
int32_t sinty_scene_texture(uint64_t handle, const uint8_t *pixels, int32_t width, int32_t height)
{
    place before;
    int32_t id = 0;
    size_t count = (size_t)width * (size_t)height;
    uint8_t *plain = malloc(count ? count * 4 : 1);
    if (!plain)
        abort();
    for (size_t i = 0; i < count; i++) {
        unsigned a = pixels[i * 4 + 3];
        for (int k = 0; k < 3; k++) {
            unsigned c = pixels[i * 4 + 2 - (size_t)k];
            c = a ? (c * 255 + a / 2) / a : 0;
            plain[i * 4 + (size_t)k] = (uint8_t)(c > 255 ? 255 : c);
        }
        plain[i * 4 + 3] = (uint8_t)a;
    }
    if (enter(&before))
        id = sg_render_texture(of(handle)->render, plain, width, height);
    leave(&before);
    free(plain);
    return id;
}

/* The numbers follow the order of SgFrame up to ramp_max. */
void sinty_scene_begin(uint64_t handle, const double *n, int32_t shadow, int32_t grid, int32_t wire,
                       int32_t transparent, int32_t samples, int32_t width, int32_t height)
{
    place before;
    SgFrame f;
    singles(f.eye, n, 3);
    singles(f.target, n + 3, 3);
    f.fov = (float)n[6];
    singles(f.top, n + 7, 3);
    singles(f.bottom, n + 10, 3);
    singles(f.center, n + 13, 3);
    f.radius = (float)n[16];
    f.floor_y = (float)n[17];
    f.ramp_min = (float)n[18];
    f.ramp_max = (float)n[19];
    f.shadow = shadow;
    f.grid = grid;
    f.wire = wire;
    f.transparent = transparent;
    f.samples = samples;
    if (enter(&before))
        sg_render_begin(of(handle)->render, &f, width, height);
    leave(&before);
}

void sinty_scene_overlay(uint64_t handle, const float *data, int32_t count, int32_t prim, double size, int32_t depth)
{
    place before;
    if (enter(&before))
        sg_render_overlay(of(handle)->render, data, count, prim, (float)size, depth);
    leave(&before);
}

static void turn(uint8_t *rows, int32_t width, int32_t height)
{
    size_t stride = (size_t)width * 4;
    uint8_t *line = malloc(stride);
    if (!line)
        abort();
    for (int32_t y = 0; y < height / 2; y++) {
        uint8_t *a = rows + (size_t)y * stride, *b = rows + (size_t)(height - 1 - y) * stride;
        memcpy(line, a, stride);
        memcpy(a, b, stride);
        memcpy(b, line, stride);
    }
    free(line);
}

/* Writes the frame stretched to a size, the top row first, as opaque RGBA. */
void sinty_scene_finish(uint64_t handle, int32_t width, int32_t height, uint8_t *rows)
{
    place before;
    view *v = of(handle);
    if (enter(&before)) {
        if (!v->target || v->width != width || v->height != height) {
            if (!v->target) {
                glGenFramebuffers(1, &v->target);
                glGenTextures(1, &v->picture);
            }
            glBindTexture(GL_TEXTURE_2D, v->picture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, v->target);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, v->picture, 0);
            v->width = width;
            v->height = height;
        }
        sg_render_end(v->render, (int)v->target, width, height);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, v->target);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rows);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        for (size_t i = 0; i < (size_t)width * (size_t)height; i++)
            rows[i * 4 + 3] = 255;
        turn(rows, width, height);
    }
    leave(&before);
}

/* Writes the frame at its own size, the top row first, as premultiplied BGRA. */
void sinty_scene_read(uint64_t handle, int32_t width, int32_t height, uint8_t *rows)
{
    place before;
    if (enter(&before)) {
        sg_render_read(of(handle)->render, rows);
        for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
            uint8_t *p = rows + i * 4;
            unsigned a = p[3], red = p[0] * a / 255;
            p[0] = (uint8_t)(p[2] * a / 255);
            p[1] = (uint8_t)(p[1] * a / 255);
            p[2] = (uint8_t)red;
        }
        turn(rows, width, height);
    }
    leave(&before);
}
