/* scene.h - primitives, materials, BVH and scene container. */
#ifndef LUMEN_SCENE_H
#define LUMEN_SCENE_H

#include <stddef.h>
#include "vec.h"

typedef enum { MAT_DIFFUSE, MAT_METAL, MAT_GLASS, MAT_LIGHT } mat_kind;

typedef struct {
    mat_kind kind;
    vec3 albedo;    /* diffuse / metal colour */
    vec3 emission;  /* radiance for lights */
    double fuzz;    /* metal roughness, 0 = perfect mirror */
    double ior;     /* glass index of refraction */
} material;

typedef enum { PRIM_SPHERE, PRIM_QUAD } prim_kind;

typedef struct {
    prim_kind kind;
    int mat;
    /* sphere */
    vec3 center;
    double radius;
    /* quad: corner q, edges u and v (a parallelogram) */
    vec3 q, u, v, normal, w;
    double d, area;
} primitive;

typedef struct { vec3 lo, hi; } aabb;

typedef struct {
    aabb box;
    int left, right;  /* child node indices, or -1 for a leaf */
    int start, count; /* range in scene.prim_index for leaves */
} bvh_node;

typedef struct {
    double t;
    vec3 p, normal;
    int front_face;
    int mat;
    int prim;
} hit;

typedef struct {
    vec3 lookfrom, lookat, vup;
    double vfov, aperture, focus_dist;
} camera_desc;

typedef struct {
    material *mats;
    size_t n_mats, cap_mats;
    primitive *prims;
    size_t n_prims, cap_prims;
    int *prim_index;
    bvh_node *nodes;
    size_t n_nodes;
    int *lights; /* indices of emissive quads, for next-event estimation */
    size_t n_lights;
    vec3 sky_top, sky_bottom; /* background gradient; black = closed scene */
    camera_desc cam;
} scene;

void scene_init(scene *s);
void scene_free(scene *s);
int scene_add_material(scene *s, material m);
int scene_add_sphere(scene *s, vec3 center, double radius, int mat);
int scene_add_quad(scene *s, vec3 q, vec3 u, vec3 v, int mat);
/* Axis-aligned box made of six quads. */
void scene_add_box(scene *s, vec3 a, vec3 b, int mat);
/* Build the BVH and light list. Must be called before rendering. */
void scene_build(scene *s);

int prim_intersect(const primitive *p, ray r, double tmin, double tmax, hit *h);
aabb prim_bounds(const primitive *p);
int aabb_hit(const aabb *b, ray r, vec3 inv_dir, double tmin, double tmax);

/* Closest hit through the BVH, and a brute-force version used by tests. */
int scene_intersect(const scene *s, ray r, double tmin, double tmax, hit *h);
int scene_intersect_brute(const scene *s, ray r, double tmin, double tmax, hit *h);

/* Built-in scenes. Return 0 on success, -1 for an unknown name. */
int scene_load_builtin(scene *s, const char *name);

material mat_diffuse(vec3 albedo);
material mat_metal(vec3 albedo, double fuzz);
material mat_glass(double ior);
material mat_light(vec3 emission);

#endif
