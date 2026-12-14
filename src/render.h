/* render.h - Monte Carlo path tracer. */
#ifndef LUMEN_RENDER_H
#define LUMEN_RENDER_H

#include <stdint.h>
#include "rng.h"
#include "scene.h"

typedef struct {
    int width, height;
    int spp;        /* samples per pixel */
    int max_depth;  /* maximum bounces */
    int threads;    /* worker threads (>= 1) */
    uint64_t seed;
    double exposure;
    double clamp;   /* max per-sample radiance (firefly suppression), 0 = off */
} render_opts;

typedef struct {
    int width, height;
    float *rgb; /* linear radiance, 3 floats per pixel, row 0 = top */
} framebuffer;

typedef struct {
    double seconds;
    uint64_t rays;
} render_stats;

render_opts render_defaults(void);
int framebuffer_alloc(framebuffer *fb, int w, int h);
void framebuffer_free(framebuffer *fb);

/* Render the scene. Output is deterministic for a given seed, whatever the thread count. */
int render(const scene *s, const render_opts *o, framebuffer *fb, render_stats *stats);

/* Radiance along one ray (exposed for tests). *rays counts rays cast. */
vec3 trace_path(const scene *s, ray r, rng_t *rng, int max_depth, uint64_t *rays);

/* Linear radiance -> 8-bit sRGB with ACES filmic tone mapping. */
void tonemap(const framebuffer *fb, double exposure, unsigned char *out_rgb8);

#endif
