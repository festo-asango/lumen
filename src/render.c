/* render.c - path tracing with next-event estimation, multithreaded by tiles. */
#include "render.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TILE 16
#define T_MIN 1e-4

render_opts render_defaults(void) {
    render_opts o = {640, 360, 64, 12, 4, 1, 1.0, 4.0};
    return o;
}

int framebuffer_alloc(framebuffer *fb, int w, int h) {
    fb->width = w;
    fb->height = h;
    fb->rgb = calloc((size_t)w * h * 3, sizeof(float));
    return fb->rgb ? 0 : -1;
}

void framebuffer_free(framebuffer *fb) {
    free(fb->rgb);
    fb->rgb = NULL;
}

/* ------------------------------------------------------------------ camera */
typedef struct {
    vec3 origin, lower_left, horizontal, vertical, u, v;
    double lens_radius;
} camera;

static camera make_camera(const camera_desc *d, double aspect) {
    camera c;
    double h = tan(d->vfov * M_PI / 360.0);
    double vh = 2.0 * h, vw = aspect * vh;
    vec3 w = vnorm(vsub(d->lookfrom, d->lookat));
    c.u = vnorm(vcross(d->vup, w));
    c.v = vcross(w, c.u);
    c.origin = d->lookfrom;
    c.horizontal = vscale(c.u, vw * d->focus_dist);
    c.vertical = vscale(c.v, vh * d->focus_dist);
    c.lower_left = vsub(vsub(vsub(c.origin, vscale(c.horizontal, .5)), vscale(c.vertical, .5)),
                        vscale(w, d->focus_dist));
    c.lens_radius = d->aperture / 2;
    return c;
}

static ray camera_ray(const camera *c, double s, double t, rng_t *rng) {
    vec3 rd = vscale(sample_unit_disk(rng), c->lens_radius);
    vec3 off = vadd(vscale(c->u, rd.x), vscale(c->v, rd.y));
    vec3 o = vadd(c->origin, off);
    vec3 target = vadd(vadd(c->lower_left, vscale(c->horizontal, s)), vscale(c->vertical, t));
    ray r = {o, vnorm(vsub(target, o))};
    return r;
}

/* ---------------------------------------------------------------- shading */
static double schlick(double cosine, double ior_ratio) {
    double r0 = (1 - ior_ratio) / (1 + ior_ratio);
    r0 *= r0;
    return r0 + (1 - r0) * pow(1 - cosine, 5);
}

/* Direct lighting at a diffuse point: sample one emissive quad uniformly by area. */
static vec3 sample_lights(const scene *s, const hit *h, rng_t *rng, uint64_t *rays) {
    int li = s->lights[(size_t)(rng_f(rng) * s->n_lights) % s->n_lights];
    const primitive *L = &s->prims[li];
    vec3 y = vadd(L->q, vadd(vscale(L->u, rng_f(rng)), vscale(L->v, rng_f(rng))));
    vec3 d = vsub(y, h->p);
    double dist2 = vlen2(d), dist = sqrt(dist2);
    vec3 wi = vscale(d, 1.0 / dist);
    double cos_s = vdot(h->normal, wi);
    double cos_l = -vdot(L->normal, wi); /* lights emit from their front face only */
    if (cos_s <= 0 || cos_l <= 0) return v3(0, 0, 0);
    ray shadow = {h->p, wi};
    hit tmp;
    (*rays)++;
    if (scene_intersect(s, shadow, T_MIN, dist * (1 - 1e-6), &tmp)) return v3(0, 0, 0);
    double g = cos_s * cos_l * L->area / dist2 * (double)s->n_lights / M_PI;
    return vscale(s->mats[L->mat].emission, g);
}

static vec3 background(const scene *s, vec3 dir) {
    double t = 0.5 * (dir.y + 1.0);
    return vadd(vscale(s->sky_bottom, 1 - t), vscale(s->sky_top, t));
}

vec3 trace_path(const scene *s, ray r, rng_t *rng, int max_depth, uint64_t *rays) {
    vec3 L = v3(0, 0, 0), beta = v3(1, 1, 1);
    int count_emission = 1; /* camera rays and specular bounces see emitters directly */
    for (int depth = 0; depth < max_depth; depth++) {
        hit h;
        (*rays)++;
        if (!scene_intersect(s, r, T_MIN, 1e30, &h)) {
            L = vadd(L, vmul(beta, background(s, r.dir)));
            break;
        }
        const material *m = &s->mats[h.mat];
        vec3 dir;
        switch (m->kind) {
        case MAT_LIGHT:
            if ((count_emission || s->n_lights == 0) && h.front_face) L = vadd(L, vmul(beta, m->emission));
            return L;
        case MAT_DIFFUSE:
            if (s->n_lights) L = vadd(L, vmul(vmul(beta, m->albedo), sample_lights(s, &h, rng, rays)));
            dir = sample_cosine_hemisphere(rng, h.normal);
            beta = vmul(beta, m->albedo); /* cosine pdf cancels the Lambert BRDF */
            count_emission = 0;
            break;
        case MAT_METAL:
            dir = vadd(vreflect(r.dir, h.normal), vscale(sample_unit_sphere(rng), m->fuzz));
            if (vdot(dir, h.normal) <= 0) return L;
            dir = vnorm(dir);
            beta = vmul(beta, m->albedo);
            count_emission = 1;
            break;
        case MAT_GLASS: {
            double ratio = h.front_face ? 1.0 / m->ior : m->ior;
            double cos_t = fmin(vdot(vneg(r.dir), h.normal), 1.0);
            double sin_t = sqrt(1.0 - cos_t * cos_t);
            if (ratio * sin_t > 1.0 || schlick(cos_t, ratio) > rng_f(rng)) dir = vreflect(r.dir, h.normal);
            else dir = vrefract(r.dir, h.normal, ratio);
            dir = vnorm(dir);
            count_emission = 1;
            break;
        }
        default:
            return L;
        }
        r.origin = h.p;
        r.dir = dir;
        if (depth >= 3) { /* Russian roulette keeps the estimator unbiased */
            double p = fmin(vmax3(beta), 0.95);
            if (rng_f(rng) > p) break;
            beta = vscale(beta, 1.0 / p);
        }
    }
    return L;
}

/* ----------------------------------------------------------------- threads */
typedef struct {
    const scene *s;
    const render_opts *o;
    framebuffer *fb;
    camera cam;
    int tiles_x, tiles_total;
    atomic_int next_tile;
    atomic_uint_fast64_t rays;
} job;

static void render_tile(job *j, int tile) {
    int tx = tile % j->tiles_x, ty = tile / j->tiles_x;
    int x0 = tx * TILE, y0 = ty * TILE;
    int x1 = x0 + TILE < j->fb->width ? x0 + TILE : j->fb->width;
    int y1 = y0 + TILE < j->fb->height ? y0 + TILE : j->fb->height;
    rng_t rng;
    rng_seed(&rng, j->o->seed, (uint64_t)tile + 1);
    uint64_t rays = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            vec3 sum = v3(0, 0, 0);
            for (int k = 0; k < j->o->spp; k++) {
                double su = (x + rng_f(&rng)) / (j->fb->width - 1);
                double sv = 1.0 - (y + rng_f(&rng)) / (j->fb->height - 1);
                vec3 c = trace_path(j->s, camera_ray(&j->cam, su, sv, &rng), &rng, j->o->max_depth, &rays);
                if (!(c.x == c.x && c.y == c.y && c.z == c.z)) continue; /* drop NaNs */
                double peak = vmax3(c);
                if (j->o->clamp > 0 && peak > j->o->clamp) c = vscale(c, j->o->clamp / peak);
                sum = vadd(sum, c);
            }
            float *px = &j->fb->rgb[((size_t)y * j->fb->width + x) * 3];
            px[0] = (float)(sum.x / j->o->spp);
            px[1] = (float)(sum.y / j->o->spp);
            px[2] = (float)(sum.z / j->o->spp);
        }
    }
    atomic_fetch_add(&j->rays, rays);
}

static void *worker(void *arg) {
    job *j = arg;
    for (;;) {
        int t = atomic_fetch_add(&j->next_tile, 1);
        if (t >= j->tiles_total) break;
        render_tile(j, t);
    }
    return NULL;
}

int render(const scene *s, const render_opts *o, framebuffer *fb, render_stats *stats) {
    if (framebuffer_alloc(fb, o->width, o->height) != 0) return -1;
    job j;
    j.s = s;
    j.o = o;
    j.fb = fb;
    j.cam = make_camera(&s->cam, (double)o->width / o->height);
    j.tiles_x = (o->width + TILE - 1) / TILE;
    j.tiles_total = j.tiles_x * ((o->height + TILE - 1) / TILE);
    atomic_init(&j.next_tile, 0);
    atomic_init(&j.rays, 0);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int n = o->threads < 1 ? 1 : o->threads;
    pthread_t *th = malloc(sizeof(pthread_t) * (size_t)n);
    if (!th) return -1;
    for (int i = 0; i < n; i++) pthread_create(&th[i], NULL, worker, &j);
    for (int i = 0; i < n; i++) pthread_join(th[i], NULL);
    free(th);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (stats) {
        stats->seconds = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
        stats->rays = atomic_load(&j.rays);
    }
    return 0;
}

/* ------------------------------------------------------------- tonemapping */
static double aces(double x) {
    /* Narkowicz 2015 fit of the ACES filmic curve */
    double v = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

void tonemap(const framebuffer *fb, double exposure, unsigned char *out) {
    size_t n = (size_t)fb->width * fb->height * 3;
    for (size_t i = 0; i < n; i++) {
        double v = pow(aces(fb->rgb[i] * exposure), 1.0 / 2.2);
        out[i] = (unsigned char)(v * 255.0 + 0.5);
    }
}
