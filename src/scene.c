/* scene.c - geometry, bounding volume hierarchy and built-in scenes. */
#include "scene.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

#include "rng.h"

#define EPS 1e-9

/* ------------------------------------------------------------ materials */
material mat_diffuse(vec3 albedo) { material m = {MAT_DIFFUSE, albedo, {0, 0, 0}, 0, 1}; return m; }
material mat_metal(vec3 albedo, double fuzz) { material m = {MAT_METAL, albedo, {0, 0, 0}, fuzz, 1}; return m; }
material mat_glass(double ior) { material m = {MAT_GLASS, {1, 1, 1}, {0, 0, 0}, 0, ior}; return m; }
material mat_light(vec3 emission) { material m = {MAT_LIGHT, {0, 0, 0}, emission, 0, 1}; return m; }

/* -------------------------------------------------------------- container */
void scene_init(scene *s) {
    memset(s, 0, sizeof *s);
    s->cam.vup = v3(0, 1, 0);
    s->cam.vfov = 40;
    s->cam.focus_dist = 1;
}

void scene_free(scene *s) {
    free(s->mats);
    free(s->prims);
    free(s->prim_index);
    free(s->nodes);
    free(s->lights);
    memset(s, 0, sizeof *s);
}

static void *grow(void *p, size_t *cap, size_t need, size_t elem) {
    if (need <= *cap) return p;
    size_t ncap = *cap ? *cap * 2 : 16;
    while (ncap < need) ncap *= 2;
    void *np = realloc(p, ncap * elem);
    if (!np) abort();
    *cap = ncap;
    return np;
}

int scene_add_material(scene *s, material m) {
    s->mats = grow(s->mats, &s->cap_mats, s->n_mats + 1, sizeof *s->mats);
    s->mats[s->n_mats] = m;
    return (int)s->n_mats++;
}

static int push_prim(scene *s, primitive p) {
    s->prims = grow(s->prims, &s->cap_prims, s->n_prims + 1, sizeof *s->prims);
    s->prims[s->n_prims] = p;
    return (int)s->n_prims++;
}

int scene_add_sphere(scene *s, vec3 center, double radius, int mat) {
    primitive p;
    memset(&p, 0, sizeof p);
    p.kind = PRIM_SPHERE;
    p.center = center;
    p.radius = radius;
    p.mat = mat;
    return push_prim(s, p);
}

int scene_add_quad(scene *s, vec3 q, vec3 u, vec3 v, int mat) {
    primitive p;
    memset(&p, 0, sizeof p);
    p.kind = PRIM_QUAD;
    p.q = q;
    p.u = u;
    p.v = v;
    p.mat = mat;
    vec3 n = vcross(u, v);
    p.area = vlen(n);
    p.normal = vnorm(n);
    p.d = vdot(p.normal, q);
    p.w = vscale(n, 1.0 / vdot(n, n));
    return push_prim(s, p);
}

void scene_add_box(scene *s, vec3 a, vec3 b, int mat) {
    vec3 lo = vmin_each(a, b), hi = vmax_each(a, b);
    vec3 dx = v3(hi.x - lo.x, 0, 0), dy = v3(0, hi.y - lo.y, 0), dz = v3(0, 0, hi.z - lo.z);
    scene_add_quad(s, v3(lo.x, lo.y, hi.z), dx, dy, mat);          /* front */
    scene_add_quad(s, v3(hi.x, lo.y, hi.z), vneg(dz), dy, mat);    /* right */
    scene_add_quad(s, v3(hi.x, lo.y, lo.z), vneg(dx), dy, mat);    /* back */
    scene_add_quad(s, v3(lo.x, lo.y, lo.z), dz, dy, mat);          /* left */
    scene_add_quad(s, v3(lo.x, hi.y, hi.z), dx, vneg(dz), mat);    /* top */
    scene_add_quad(s, v3(lo.x, lo.y, lo.z), dx, dz, mat);          /* bottom */
}

/* ---------------------------------------------------------- intersection */
static void set_face(hit *h, ray r, vec3 outward) {
    h->front_face = vdot(r.dir, outward) < 0;
    h->normal = h->front_face ? outward : vneg(outward);
}

int prim_intersect(const primitive *p, ray r, double tmin, double tmax, hit *h) {
    if (p->kind == PRIM_SPHERE) {
        vec3 oc = vsub(p->center, r.origin);
        double a = vlen2(r.dir), hb = vdot(r.dir, oc);
        double c = vlen2(oc) - p->radius * p->radius;
        double disc = hb * hb - a * c;
        if (disc < 0) return 0;
        double sq = sqrt(disc);
        double t = (hb - sq) / a;
        if (t <= tmin || t >= tmax) {
            t = (hb + sq) / a;
            if (t <= tmin || t >= tmax) return 0;
        }
        h->t = t;
        h->p = ray_at(r, t);
        set_face(h, r, vscale(vsub(h->p, p->center), 1.0 / p->radius));
        h->mat = p->mat;
        return 1;
    }
    /* quad */
    double denom = vdot(p->normal, r.dir);
    if (fabs(denom) < EPS) return 0;
    double t = (p->d - vdot(p->normal, r.origin)) / denom;
    if (t <= tmin || t >= tmax) return 0;
    vec3 hp = vsub(ray_at(r, t), p->q);
    double alpha = vdot(p->w, vcross(hp, p->v));
    double beta = vdot(p->w, vcross(p->u, hp));
    if (alpha < 0 || alpha > 1 || beta < 0 || beta > 1) return 0;
    h->t = t;
    h->p = ray_at(r, t);
    set_face(h, r, p->normal);
    h->mat = p->mat;
    return 1;
}

aabb prim_bounds(const primitive *p) {
    aabb b;
    if (p->kind == PRIM_SPHERE) {
        vec3 rv = v3(p->radius, p->radius, p->radius);
        b.lo = vsub(p->center, rv);
        b.hi = vadd(p->center, rv);
    } else {
        vec3 c1 = p->q, c2 = vadd(p->q, p->u), c3 = vadd(p->q, p->v), c4 = vadd(c2, p->v);
        b.lo = vmin_each(vmin_each(c1, c2), vmin_each(c3, c4));
        b.hi = vmax_each(vmax_each(c1, c2), vmax_each(c3, c4));
        /* pad flat boxes so the slab test never divides a zero-width slab */
        vec3 pad = v3(1e-4, 1e-4, 1e-4);
        b.lo = vsub(b.lo, pad);
        b.hi = vadd(b.hi, pad);
    }
    return b;
}

int aabb_hit(const aabb *b, ray r, vec3 inv, double tmin, double tmax) {
    for (int a = 0; a < 3; a++) {
        double o = vaxis(r.origin, a), id = vaxis(inv, a);
        double t0 = (vaxis(b->lo, a) - o) * id, t1 = (vaxis(b->hi, a) - o) * id;
        if (id < 0) { double tmp = t0; t0 = t1; t1 = tmp; }
        if (t0 > tmin) tmin = t0;
        if (t1 < tmax) tmax = t1;
        if (tmax <= tmin) return 0;
    }
    return 1;
}

/* -------------------------------------------------------------------- BVH */
static aabb box_union(aabb a, aabb b) {
    aabb r = {vmin_each(a.lo, b.lo), vmax_each(a.hi, b.hi)};
    return r;
}

static const scene *g_sort_scene;
static int g_sort_axis;

static int cmp_centroid(const void *pa, const void *pb) {
    aabb a = prim_bounds(&g_sort_scene->prims[*(const int *)pa]);
    aabb b = prim_bounds(&g_sort_scene->prims[*(const int *)pb]);
    double ca = vaxis(a.lo, g_sort_axis) + vaxis(a.hi, g_sort_axis);
    double cb = vaxis(b.lo, g_sort_axis) + vaxis(b.hi, g_sort_axis);
    return (ca > cb) - (ca < cb);
}

static int build_node(scene *s, int start, int count) {
    int idx = (int)s->n_nodes++;
    bvh_node *n = &s->nodes[idx];
    aabb box = prim_bounds(&s->prims[s->prim_index[start]]);
    for (int i = 1; i < count; i++) box = box_union(box, prim_bounds(&s->prims[s->prim_index[start + i]]));
    n->box = box;
    if (count <= 2) {
        n->left = n->right = -1;
        n->start = start;
        n->count = count;
        return idx;
    }
    vec3 ext = vsub(box.hi, box.lo);
    g_sort_axis = (ext.x > ext.y && ext.x > ext.z) ? 0 : (ext.y > ext.z ? 1 : 2);
    g_sort_scene = s;
    qsort(s->prim_index + start, (size_t)count, sizeof(int), cmp_centroid);
    int half = count / 2;
    int left = build_node(s, start, half);
    int right = build_node(s, start + half, count - half);
    /* s->nodes may not move: it was allocated with its final size */
    s->nodes[idx].left = left;
    s->nodes[idx].right = right;
    s->nodes[idx].start = s->nodes[idx].count = 0;
    return idx;
}

void scene_build(scene *s) {
    free(s->prim_index);
    free(s->nodes);
    free(s->lights);
    s->prim_index = malloc(sizeof(int) * (s->n_prims ? s->n_prims : 1));
    s->nodes = malloc(sizeof(bvh_node) * (2 * s->n_prims + 1));
    s->lights = malloc(sizeof(int) * (s->n_prims ? s->n_prims : 1));
    if (!s->prim_index || !s->nodes || !s->lights) abort();
    s->n_nodes = 0;
    s->n_lights = 0;
    for (size_t i = 0; i < s->n_prims; i++) {
        s->prim_index[i] = (int)i;
        const primitive *p = &s->prims[i];
        if (p->kind == PRIM_QUAD && s->mats[p->mat].kind == MAT_LIGHT) s->lights[s->n_lights++] = (int)i;
    }
    if (s->n_prims) build_node(s, 0, (int)s->n_prims);
}

int scene_intersect(const scene *s, ray r, double tmin, double tmax, hit *out) {
    if (!s->n_nodes) return 0;
    vec3 inv = v3(1.0 / r.dir.x, 1.0 / r.dir.y, 1.0 / r.dir.z);
    int stack[64], sp = 0, found = 0;
    stack[sp++] = 0;
    while (sp) {
        const bvh_node *n = &s->nodes[stack[--sp]];
        if (!aabb_hit(&n->box, r, inv, tmin, tmax)) continue;
        if (n->left < 0) {
            for (int i = 0; i < n->count; i++) {
                int pi = s->prim_index[n->start + i];
                hit h;
                if (prim_intersect(&s->prims[pi], r, tmin, tmax, &h)) {
                    tmax = h.t;
                    h.prim = pi;
                    *out = h;
                    found = 1;
                }
            }
        } else {
            stack[sp++] = n->left;
            stack[sp++] = n->right;
        }
    }
    return found;
}

int scene_intersect_brute(const scene *s, ray r, double tmin, double tmax, hit *out) {
    int found = 0;
    for (size_t i = 0; i < s->n_prims; i++) {
        hit h;
        if (prim_intersect(&s->prims[i], r, tmin, tmax, &h)) {
            tmax = h.t;
            h.prim = (int)i;
            *out = h;
            found = 1;
        }
    }
    return found;
}

/* --------------------------------------------------------- built-in scenes */
static void build_cornell(scene *s) {
    int red = scene_add_material(s, mat_diffuse(v3(.65, .05, .05)));
    int white = scene_add_material(s, mat_diffuse(v3(.73, .73, .73)));
    int green = scene_add_material(s, mat_diffuse(v3(.12, .45, .15)));
    int light = scene_add_material(s, mat_light(v3(15, 15, 15)));
    int glass = scene_add_material(s, mat_glass(1.5));
    int gold = scene_add_material(s, mat_metal(v3(.95, .75, .35), 0.05));

    scene_add_quad(s, v3(555, 0, 0), v3(0, 555, 0), v3(0, 0, 555), green);
    scene_add_quad(s, v3(0, 0, 0), v3(0, 555, 0), v3(0, 0, 555), red);
    scene_add_quad(s, v3(343, 554, 332), v3(-130, 0, 0), v3(0, 0, -105), light);
    scene_add_quad(s, v3(0, 0, 0), v3(555, 0, 0), v3(0, 0, 555), white);
    scene_add_quad(s, v3(555, 555, 555), v3(-555, 0, 0), v3(0, 0, -555), white);
    scene_add_quad(s, v3(0, 0, 555), v3(555, 0, 0), v3(0, 555, 0), white);

    scene_add_box(s, v3(320, 0, 300), v3(460, 300, 440), white);
    scene_add_sphere(s, v3(390, 390, 370), 90, gold);
    scene_add_sphere(s, v3(170, 100, 180), 100, glass);

    s->cam.lookfrom = v3(278, 278, -800);
    s->cam.lookat = v3(278, 278, 0);
    s->cam.vfov = 40;
    s->cam.aperture = 0;
    s->cam.focus_dist = 800;
}

static void build_spheres(scene *s) {
    rng_t rng;
    rng_seed(&rng, 2026, 7);
    int ground = scene_add_material(s, mat_diffuse(v3(.5, .5, .5)));
    scene_add_sphere(s, v3(0, -1000, 0), 1000, ground);
    for (int a = -11; a < 11; a++) {
        for (int b = -11; b < 11; b++) {
            vec3 c = v3(a + 0.9 * rng_f(&rng), 0.2, b + 0.9 * rng_f(&rng));
            if (vlen(vsub(c, v3(4, 0.2, 0))) < 0.9) continue;
            double pick = rng_f(&rng);
            material m;
            if (pick < 0.75) {
                vec3 col = v3(rng_f(&rng) * rng_f(&rng), rng_f(&rng) * rng_f(&rng), rng_f(&rng) * rng_f(&rng));
                m = mat_diffuse(col);
            } else if (pick < 0.92) {
                m = mat_metal(v3(.5 + .5 * rng_f(&rng), .5 + .5 * rng_f(&rng), .5 + .5 * rng_f(&rng)), .3 * rng_f(&rng));
            } else {
                m = mat_glass(1.5);
            }
            scene_add_sphere(s, c, 0.2, scene_add_material(s, m));
        }
    }
    scene_add_sphere(s, v3(0, 1, 0), 1.0, scene_add_material(s, mat_glass(1.5)));
    scene_add_sphere(s, v3(-4, 1, 0), 1.0, scene_add_material(s, mat_diffuse(v3(.4, .2, .1))));
    scene_add_sphere(s, v3(4, 1, 0), 1.0, scene_add_material(s, mat_metal(v3(.7, .6, .5), 0.0)));

    s->sky_top = v3(0.5, 0.7, 1.0);
    s->sky_bottom = v3(1.0, 1.0, 1.0);
    s->cam.lookfrom = v3(13, 2, 3);
    s->cam.lookat = v3(0, 0, 0);
    s->cam.vfov = 20;
    s->cam.aperture = 0.1;
    s->cam.focus_dist = 10;
}

int scene_load_builtin(scene *s, const char *name) {
    scene_init(s);
    if (strcmp(name, "cornell") == 0) build_cornell(s);
    else if (strcmp(name, "spheres") == 0) build_spheres(s);
    else return -1;
    scene_build(s);
    return 0;
}
