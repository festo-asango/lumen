/* vec.h - small 3D vector library, header-only and inlined. */
#ifndef LUMEN_VEC_H
#define LUMEN_VEC_H

#include <math.h>

typedef struct { double x, y, z; } vec3;

static inline vec3 v3(double x, double y, double z) { vec3 r = {x, y, z}; return r; }
static inline vec3 vadd(vec3 a, vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline vec3 vsub(vec3 a, vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline vec3 vmul(vec3 a, vec3 b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline vec3 vscale(vec3 a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline vec3 vneg(vec3 a) { return v3(-a.x, -a.y, -a.z); }
static inline double vdot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline vec3 vcross(vec3 a, vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline double vlen2(vec3 a) { return vdot(a, a); }
static inline double vlen(vec3 a) { return sqrt(vdot(a, a)); }
static inline vec3 vnorm(vec3 a) { return vscale(a, 1.0 / vlen(a)); }
static inline double vmax3(vec3 a) { return fmax(a.x, fmax(a.y, a.z)); }
static inline double vaxis(vec3 a, int axis) { return axis == 0 ? a.x : axis == 1 ? a.y : a.z; }
static inline vec3 vmin_each(vec3 a, vec3 b) { return v3(fmin(a.x, b.x), fmin(a.y, b.y), fmin(a.z, b.z)); }
static inline vec3 vmax_each(vec3 a, vec3 b) { return v3(fmax(a.x, b.x), fmax(a.y, b.y), fmax(a.z, b.z)); }

/* Mirror reflection of v about normal n. */
static inline vec3 vreflect(vec3 v, vec3 n) { return vsub(v, vscale(n, 2.0 * vdot(v, n))); }

/* Snell refraction of unit vector uv through normal n with eta = n1/n2. */
static inline vec3 vrefract(vec3 uv, vec3 n, double eta) {
    double cos_t = fmin(vdot(vneg(uv), n), 1.0);
    vec3 perp = vscale(vadd(uv, vscale(n, cos_t)), eta);
    vec3 para = vscale(n, -sqrt(fabs(1.0 - vlen2(perp))));
    return vadd(perp, para);
}

typedef struct { vec3 origin, dir; } ray;

static inline vec3 ray_at(ray r, double t) { return vadd(r.origin, vscale(r.dir, t)); }

#endif
