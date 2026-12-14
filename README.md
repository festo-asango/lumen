# ✨ lumen

**A multithreaded, physically based path tracer in about 1,000 lines of dependency-free C11.**

![CI](https://github.com/sharp-boy799/lumen/actions/workflows/ci.yml/badge.svg)
![Language](https://img.shields.io/badge/language-C11-blue)
![Dependencies](https://img.shields.io/badge/dependencies-libc%20%2B%20pthreads-brightgreen)
![Sanitizers](https://img.shields.io/badge/ASan%20%7C%20UBSan%20%7C%20TSan-clean-success)
![License](https://img.shields.io/badge/license-MIT-green)

<p align="center">
  <img src="docs/cornell.png" width="440" alt="Cornell box rendered by lumen: gold mirror sphere on a box, glass sphere casting a caustic">
</p>

Both images on this page were rendered by this code. The Cornell box above shows soft
shadows, colour bleeding from the red and green walls, a gold mirror reflecting the room,
and a **caustic**, the bright spot of light the glass sphere focuses onto the floor.

<p align="center">
  <img src="docs/spheres.png" width="720" alt="Hundreds of diffuse, metal and glass spheres with depth of field">
</p>

## Features

| | |
|---|---|
| **Path tracing** | Unbiased Monte Carlo light transport with Russian-roulette path termination |
| **Next-event estimation** | Every diffuse bounce samples the area lights directly with a shadow ray, converging far faster than waiting for paths to hit a small light |
| **Materials** | Lambertian diffuse (cosine-weighted sampling), metal with roughness, dielectric glass (Snell + Fresnel–Schlick), area lights |
| **Geometry** | Spheres and parallelograms, with boxes built from quads |
| **BVH** | Bounding volume hierarchy with iterative stack traversal; tests check it against brute force on 20,000 rays |
| **Camera** | Adjustable field of view, thin-lens depth of field |
| **Parallelism** | pthreads workers pull 16×16 tiles from an atomic counter. Output is **bit-identical for any thread count** |
| **Image pipeline** | ACES filmic tone mapping, sRGB gamma, firefly clamping |
| **PNG encoder** | Written from the specs (RFC 1950/1951, PNG 1.2) with its own CRC-32 and Adler-32, so it needs no zlib or libpng |
| **RNG** | PCG32 with one stream per tile |

## Quick start

```bash
make                     # builds ./lumen  (gcc or clang, Linux or macOS)
./lumen -s cornell -w 600 -n 1024 -o cornell.png
./lumen -s spheres -w 960 -n 256  -o spheres.png
make test                # run the test suite
```

```
$ ./lumen -s cornell -w 600 -n 1024 -t 2
rendering 'cornell' 600x600, 1024 spp, 2 threads, 14 primitives, 15 BVH nodes
done in 188.82s  (10.65 M rays/s)
wrote render.png
```

| Option | Meaning | Default |
|---|---|---|
| `-s` | scene: `cornell`, `spheres` | `cornell` |
| `-w`, `-h` | image size | 640 × 640 (Cornell) or 16:9 |
| `-n` | samples per pixel | 64 |
| `-d` | max bounces | 12 |
| `-t` | threads | 4 |
| `-e` | exposure | 1.0 |
| `--clamp` | firefly clamp (0 = off) | 4 |
| `-o` | `.png` or `.ppm` output | `render.png` |

## How it works

```mermaid
flowchart LR
    C[Camera ray<br/>thin lens] --> I{BVH<br/>intersect}
    I -- miss --> SKY[background]
    I -- light --> E[add emission]
    I -- diffuse --> NEE[shadow ray to a<br/>random light point]
    NEE --> B[cosine-sample<br/>next bounce]
    I -- metal / glass --> S[reflect / refract<br/>Fresnel]
    B & S --> RR{Russian<br/>roulette} --> I
```

For each pixel, lumen averages many random light paths. At a diffuse surface it does two
things. It picks a random point on a light and fires a shadow ray to it, which gives
*direct light*. Then it picks a random bounce direction, weighted by the cosine term, to
gather *indirect light*. Emission reached by a diffuse bounce is ignored, because the
shadow ray already counted it; adding both would double-count. Mirror and glass bounces
still see lights directly, which is what produces the caustic.

| File | Lines | Purpose |
|---|---|---|
| `src/vec.h` | ~40 | inline vector maths, reflection, refraction |
| `src/rng.h` | ~60 | PCG32, cosine and disk sampling, orthonormal basis (Duff et al.) |
| `src/scene.c` | ~330 | primitives, ray intersection, BVH build and traversal, scenes |
| `src/render.c` | ~240 | camera, path tracer, NEE, tile scheduler, tone mapping |
| `src/image.c` | ~110 | PPM and PNG writers, CRC-32, Adler-32 |

## Testing

`make test` runs 8 suites (140,000+ assertions):

- vector maths and refraction identities
- RNG determinism and uniformity; **cosine sampling has E[cos θ] = 2/3**
- sphere and quad intersection, front and back faces
- **BVH matches brute force** on 20,000 random rays through a 487-object scene
- **energy conservation**: a 50%-albedo plane under a uniform sky must reflect exactly 0.5
- **the same image from 1 or 4 threads**, byte for byte
- CRC-32 and Adler-32 against their published check values, plus a valid PNG signature

CI builds with `-Wall -Wextra -Wpedantic -Werror` on GCC and Clang (Linux and macOS), and runs
the suite under **AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer**.

## Roadmap

- [ ] Triangle meshes (OBJ loading) and an SAH-built BVH
- [ ] Multiple importance sampling
- [ ] Textures and a microfacet (GGX) metal
- [ ] Progressive rendering preview

## License

MIT
