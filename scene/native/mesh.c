#include <math.h>
#include <stdint.h>
#include <string.h>

/* Adds the face normals at each vertex and makes them one long. */
void sinty_scene_normals(const float *p, float *n, int32_t vertices, const uint32_t *triangles, int32_t indices)
{
    memset(n, 0, (size_t)vertices * 3 * sizeof(float));
    for (int32_t t = 0; t + 2 < indices; t += 3) {
        if (triangles[t] >= (uint32_t)vertices || triangles[t + 1] >= (uint32_t)vertices ||
            triangles[t + 2] >= (uint32_t)vertices)
            continue;
        size_t a = (size_t)triangles[t] * 3, b = (size_t)triangles[t + 1] * 3, c = (size_t)triangles[t + 2] * 3;
        float e1x = p[b] - p[a], e1y = p[b + 1] - p[a + 1], e1z = p[b + 2] - p[a + 2];
        float e2x = p[c] - p[a], e2y = p[c + 1] - p[a + 1], e2z = p[c + 2] - p[a + 2];
        float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
        n[a] += nx;
        n[a + 1] += ny;
        n[a + 2] += nz;
        n[b] += nx;
        n[b + 1] += ny;
        n[b + 2] += nz;
        n[c] += nx;
        n[c + 1] += ny;
        n[c + 2] += nz;
    }
    for (size_t i = 0; i < (size_t)vertices * 3; i += 3) {
        float l = sqrtf(n[i] * n[i] + n[i + 1] * n[i + 1] + n[i + 2] * n[i + 2]);
        if (l > 1e-20f) {
            n[i] /= l;
            n[i + 1] /= l;
            n[i + 2] /= l;
        } else {
            n[i + 1] = 1;
        }
    }
}

/* Writes the lowest corner, then the highest one. */
void sinty_scene_bounds(const float *p, int32_t vertices, double *box)
{
    for (int k = 0; k < 3; k++) {
        box[k] = INFINITY;
        box[k + 3] = -INFINITY;
    }
    for (int32_t i = 0; i < vertices; i++)
        for (int k = 0; k < 3; k++) {
            double value = p[i * 3 + k];
            if (value < box[k])
                box[k] = value;
            if (value > box[k + 3])
                box[k + 3] = value;
        }
}
