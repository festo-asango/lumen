/* image.h - dependency-free PPM and PNG writers. */
#ifndef LUMEN_IMAGE_H
#define LUMEN_IMAGE_H

#include <stddef.h>
#include <stdint.h>

uint32_t crc32_update(uint32_t crc, const unsigned char *buf, size_t len);
uint32_t adler32(const unsigned char *buf, size_t len);

int write_ppm(const char *path, int w, int h, const unsigned char *rgb);
/* PNG with "stored" (uncompressed) deflate blocks: valid everywhere, no zlib needed. */
int write_png(const char *path, int w, int h, const unsigned char *rgb);

#endif
