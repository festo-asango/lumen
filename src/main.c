/* main.c - command-line front end. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "image.h"
#include "render.h"
#include "scene.h"

static void usage(void) {
    fprintf(stderr,
            "lumen - a multithreaded path tracer\n\n"
            "usage: lumen [options]\n"
            "  -s, --scene NAME     cornell | spheres          (default cornell)\n"
            "  -w, --width N        image width                (default 640)\n"
            "  -h, --height N       image height               (default 640 for cornell, 360 otherwise)\n"
            "  -n, --spp N          samples per pixel          (default 64)\n"
            "  -d, --depth N        max bounces                (default 12)\n"
            "  -t, --threads N      worker threads             (default 4)\n"
            "  -e, --exposure X     exposure multiplier        (default 1.0)\n"
            "      --seed N         random seed                (default 1)\n"
            "      --clamp X        firefly clamp, 0 = off     (default 4)\n"
            "  -o, --output FILE    .png or .ppm               (default render.png)\n");
}

static int ends_with(const char *s, const char *suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

int main(int argc, char **argv) {
    render_opts o = render_defaults();
    const char *scene_name = "cornell", *out = "render.png";
    int height_set = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
#define OPT(s, l) ((strcmp(a, s) == 0 || strcmp(a, l) == 0) && v && ++i)
        if (OPT("-s", "--scene")) scene_name = v;
        else if (OPT("-w", "--width")) o.width = atoi(v);
        else if (OPT("-h", "--height")) { o.height = atoi(v); height_set = 1; }
        else if (OPT("-n", "--spp")) o.spp = atoi(v);
        else if (OPT("-d", "--depth")) o.max_depth = atoi(v);
        else if (OPT("-t", "--threads")) o.threads = atoi(v);
        else if (OPT("-e", "--exposure")) o.exposure = atof(v);
        else if (OPT("--seed", "--seed")) o.seed = strtoull(v, NULL, 10);
        else if (OPT("--clamp", "--clamp")) o.clamp = atof(v);
        else if (OPT("-o", "--output")) out = v;
        else { usage(); return strcmp(a, "--help") == 0 ? 0 : 2; }
#undef OPT
    }
    if (!height_set) o.height = strcmp(scene_name, "cornell") == 0 ? o.width : o.width * 9 / 16;
    if (o.width < 2 || o.height < 2 || o.spp < 1) { usage(); return 2; }

    scene s;
    if (scene_load_builtin(&s, scene_name) != 0) {
        fprintf(stderr, "unknown scene '%s'\n", scene_name);
        return 2;
    }
    fprintf(stderr, "rendering '%s' %dx%d, %d spp, %d threads, %zu primitives, %zu BVH nodes\n",
            scene_name, o.width, o.height, o.spp, o.threads, s.n_prims, s.n_nodes);

    framebuffer fb;
    render_stats st;
    if (render(&s, &o, &fb, &st) != 0) { fprintf(stderr, "out of memory\n"); return 1; }
    fprintf(stderr, "done in %.2fs  (%.2f M rays/s)\n", st.seconds, st.rays / st.seconds / 1e6);

    unsigned char *px = malloc((size_t)o.width * o.height * 3);
    if (!px) return 1;
    tonemap(&fb, o.exposure, px);
    int rc = ends_with(out, ".ppm") ? write_ppm(out, o.width, o.height, px)
                                    : write_png(out, o.width, o.height, px);
    if (rc != 0) fprintf(stderr, "could not write %s\n", out);
    else fprintf(stderr, "wrote %s\n", out);
    free(px);
    framebuffer_free(&fb);
    scene_free(&s);
    return rc ? 1 : 0;
}
