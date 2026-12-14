/* rng.h - PCG32 random number generator (O'Neill, 2014) plus sampling helpers.
 * Each render tile gets its own seeded stream, so images are bit-identical
 * regardless of how many threads render them. */
#ifndef LUMEN_RNG_H
#define LUMEN_RNG_H

#include <stdint.h>
#include "vec.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct { uint64_t state, inc; } rng_t;

static inline uint32_t rng_u32(rng_t *r) {
    uint64_t old = r->state;
    r->state = old * 6364136223846793005ULL + r->inc;
    uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((-rot) & 31));
}

static inline void rng_seed(rng_t *r, uint64_t seed, uint64_t stream) {
    r->state = 0;
    r->inc = (stream << 1u) | 1u;
    rng_u32(r);
    r->state += seed;
    rng_u32(r);
}

/* Uniform double in [0, 1). */
static inline double rng_f(rng_t *r) { return (rng_u32(r) >> 8) * (1.0 / 16777216.0); }

/* Cosine-weighted direction on the hemisphere around unit normal n. */
static inline vec3 sample_cosine_hemisphere(rng_t *r, vec3 n) {
    double r1 = rng_f(r), r2 = rng_f(r);
    double phi = 2.0 * M_PI * r1, s = sqrt(r2);
    vec3 local = v3(cos(phi) * s, sin(phi) * s, sqrt(1.0 - r2));
    /* orthonormal basis (Duff et al. 2017) */
    double sign = copysign(1.0, n.z);
    double a = -1.0 / (sign + n.z), b = n.x * n.y * a;
    vec3 t = v3(1.0 + sign * n.x * n.x * a, sign * b, -sign * n.x);
    vec3 bt = v3(b, sign + n.y * n.y * a, -n.y);
    return vadd(vadd(vscale(t, local.x), vscale(bt, local.y)), vscale(n, local.z));
}

static inline vec3 sample_unit_sphere(rng_t *r) {
    for (;;) {
        vec3 p = v3(2 * rng_f(r) - 1, 2 * rng_f(r) - 1, 2 * rng_f(r) - 1);
        if (vlen2(p) < 1.0) return p;
    }
}

static inline vec3 sample_unit_disk(rng_t *r) {
    for (;;) {
        vec3 p = v3(2 * rng_f(r) - 1, 2 * rng_f(r) - 1, 0);
        if (vlen2(p) < 1.0) return p;
    }
}

#endif
