/* test_lumen.c - unit and integration tests (no framework needed). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/image.h"
#include "../src/render.h"
#include "../src/scene.h"

static int failures = 0, checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            failures++;                                                      \
            fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                    \
    } while (0)
#define NEAR(a, b, eps) CHECK(fabs((a) - (b)) < (eps))

static void test_vectors(void) {
    vec3 a = v3(1, 2, 3), b = v3(4, 5, 6);
    NEAR(vdot(a, b), 32, 1e-12);
    vec3 c = vcross(v3(1, 0, 0), v3(0, 1, 0));
    NEAR(c.z, 1, 1e-12);
    NEAR(vlen(vnorm(b)), 1, 1e-12);
    vec3 r = vreflect(v3(1, -1, 0), v3(0, 1, 0));
    NEAR(r.x, 1, 1e-12);
    NEAR(r.y, 1, 1e-12);
    /* refraction with eta = 1 leaves the direction unchanged */
    vec3 d = vnorm(v3(1, -2, 0.5));
    vec3 t = vrefract(d, v3(0, 1, 0), 1.0);
    NEAR(vlen(vsub(t, d)), 0, 1e-9);
}

static void test_rng(void) {
    rng_t a, b;
    rng_seed(&a, 42, 1);
    rng_seed(&b, 42, 1);
    int same = 1;
    double mean = 0;
    for (int i = 0; i < 100000; i++) {
        double x = rng_f(&a);
        same &= x == rng_f(&b);
        CHECK(x >= 0 && x < 1);
        mean += x;
    }
    CHECK(same);
    NEAR(mean / 100000, 0.5, 0.01);
    /* cosine samples stay in the hemisphere and are unit length */
    vec3 n = vnorm(v3(0.3, -0.8, 0.5));
    double mean_cos = 0;
    for (int i = 0; i < 20000; i++) {
        vec3 s = sample_cosine_hemisphere(&a, n);
        CHECK(vdot(s, n) >= -1e-9);
        NEAR(vlen(s), 1, 1e-9);
        mean_cos += vdot(s, n);
    }
    NEAR(mean_cos / 20000, 2.0 / 3.0, 0.01); /* E[cos] under cosine sampling = 2/3 */
}

static void test_sphere_and_quad(void) {
    scene s;
    scene_init(&s);
    int m = scene_add_material(&s, mat_diffuse(v3(1, 1, 1)));
    scene_add_sphere(&s, v3(0, 0, -5), 1, m);
    scene_add_quad(&s, v3(-1, -1, -10), v3(2, 0, 0), v3(0, 2, 0), m);
    scene_build(&s);

    hit h;
    ray r = {v3(0, 0, 0), v3(0, 0, -1)};
    CHECK(scene_intersect(&s, r, 1e-4, 1e9, &h));
    NEAR(h.t, 4, 1e-9);
    CHECK(h.front_face);
    NEAR(h.normal.z, 1, 1e-9);

    /* from inside the sphere the normal faces the ray */
    ray inside = {v3(0, 0, -5), v3(1, 0, 0)};
    CHECK(scene_intersect(&s, inside, 1e-4, 1e9, &h));
    CHECK(!h.front_face);
    NEAR(h.normal.x, -1, 1e-9);

    /* miss the sphere, hit the quad behind it */
    ray off = {v3(0.9, 0.9, 0), v3(0, 0, -1)};
    CHECK(scene_intersect(&s, off, 1e-4, 1e9, &h));
    NEAR(h.t, 10, 1e-9);

    /* outside the quad edges: miss */
    ray miss = {v3(1.5, 0, 0), v3(0, 0, -1)};
    CHECK(!scene_intersect(&s, miss, 1e-4, 1e9, &h));
    scene_free(&s);
}

static void test_bvh_matches_brute_force(void) {
    scene s;
    CHECK(scene_load_builtin(&s, "spheres") == 0);
    CHECK(s.n_prims > 400);
    rng_t rng;
    rng_seed(&rng, 7, 3);
    int mismatches = 0, hits = 0;
    for (int i = 0; i < 20000; i++) {
        vec3 o = v3(rng_f(&rng) * 30 - 15, rng_f(&rng) * 4, rng_f(&rng) * 30 - 15);
        vec3 d = vnorm(v3(rng_f(&rng) - .5, rng_f(&rng) - .6, rng_f(&rng) - .5));
        ray r = {o, d};
        hit a, b;
        int ha = scene_intersect(&s, r, 1e-4, 1e30, &a);
        int hb = scene_intersect_brute(&s, r, 1e-4, 1e30, &b);
        hits += ha;
        if (ha != hb || (ha && (a.prim != b.prim || fabs(a.t - b.t) > 1e-9))) mismatches++;
    }
    CHECK(mismatches == 0);
    CHECK(hits > 1000);
    scene_free(&s);
}

static void test_cornell_box_lights(void) {
    scene s;
    CHECK(scene_load_builtin(&s, "cornell") == 0);
    CHECK(s.n_lights == 1);
    scene_free(&s);
    CHECK(scene_load_builtin(&s, "nope") == -1);
}

static void test_furnace(void) {
    /* Energy conservation: a diffuse plane of albedo 0.5 under a uniform sky of
     * radiance 1 must reflect exactly 0.5 (the Monte Carlo estimate converges to it). */
    scene s;
    scene_init(&s);
    int m = scene_add_material(&s, mat_diffuse(v3(0.5, 0.5, 0.5)));
    scene_add_quad(&s, v3(-1e4, 0, -1e4), v3(0, 0, 2e4), v3(2e4, 0, 0), m);
    scene_build(&s);
    s.sky_top = s.sky_bottom = v3(1, 1, 1);
    rng_t rng;
    rng_seed(&rng, 11, 1);
    uint64_t rays = 0;
    double sum = 0;
    int n = 200000;
    for (int i = 0; i < n; i++) {
        ray r = {v3(0, 1, 0), v3(0, -1, 0)};
        sum += trace_path(&s, r, &rng, 2, &rays).x;
    }
    NEAR(sum / n, 0.5, 0.01);
    scene_free(&s);
}

static void test_deterministic_across_threads(void) {
    scene s;
    scene_load_builtin(&s, "cornell");
    render_opts o = render_defaults();
    o.width = 48;
    o.height = 48;
    o.spp = 4;
    framebuffer f1, f4;
    o.threads = 1;
    CHECK(render(&s, &o, &f1, NULL) == 0);
    o.threads = 4;
    CHECK(render(&s, &o, &f4, NULL) == 0);
    CHECK(memcmp(f1.rgb, f4.rgb, sizeof(float) * 48 * 48 * 3) == 0);
    double mean = 0;
    for (int i = 0; i < 48 * 48 * 3; i++) mean += f1.rgb[i];
    CHECK(mean / (48 * 48 * 3) > 0.05); /* the box is actually lit */
    framebuffer_free(&f1);
    framebuffer_free(&f4);
    scene_free(&s);
}

static void test_checksums_and_png(void) {
    CHECK(crc32_update(0, (const unsigned char *)"123456789", 9) == 0xCBF43926u);
    CHECK(adler32((const unsigned char *)"Wikipedia", 9) == 0x11E60398u);
    unsigned char px[2 * 2 * 3] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255};
    const char *path = "test_out.png";
    CHECK(write_png(path, 2, 2, px) == 0);
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f) {
        unsigned char sig[8];
        CHECK(fread(sig, 1, 8, f) == 8);
        CHECK(sig[0] == 0x89 && sig[1] == 'P' && sig[2] == 'N' && sig[3] == 'G');
        fclose(f);
    }
    remove(path);
}

int main(void) {
    struct { const char *name; void (*fn)(void); } tests[] = {
        {"vectors", test_vectors},
        {"rng and sampling", test_rng},
        {"sphere and quad intersection", test_sphere_and_quad},
        {"BVH == brute force (20k rays)", test_bvh_matches_brute_force},
        {"built-in scenes", test_cornell_box_lights},
        {"energy conservation", test_furnace},
        {"deterministic across threads", test_deterministic_across_threads},
        {"CRC32 / Adler-32 / PNG", test_checksums_and_png},
    };
    size_t n = sizeof tests / sizeof tests[0];
    for (size_t i = 0; i < n; i++) {
        int before = failures;
        tests[i].fn();
        printf("%s %s\n", failures == before ? "ok  " : "FAIL", tests[i].name);
    }
    printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
