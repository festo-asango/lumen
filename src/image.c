/* image.c - PPM and PNG encoders written from the specs (RFC 1950, RFC 1951, PNG 1.2). */
#include "image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t crc32_update(uint32_t crc, const unsigned char *buf, size_t len) {
    static uint32_t table[256];
    static int ready = 0;
    if (!ready) {
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = 1;
    }
    crc = ~crc;
    for (size_t i = 0; i < len; i++) crc = table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint32_t adler32(const unsigned char *buf, size_t len) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + buf[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

int write_ppm(const char *path, int w, int h, const unsigned char *rgb) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    size_t n = (size_t)w * h * 3;
    int ok = fwrite(rgb, 1, n, f) == n;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

static void put_u32be(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static int write_chunk(FILE *f, const char type[4], const unsigned char *data, uint32_t len) {
    unsigned char hdr[8];
    put_u32be(hdr, len);
    memcpy(hdr + 4, type, 4);
    uint32_t crc = crc32_update(0, (const unsigned char *)type, 4);
    crc = crc32_update(crc, data, len);
    unsigned char tail[4];
    put_u32be(tail, crc);
    return fwrite(hdr, 1, 8, f) == 8 && (len == 0 || fwrite(data, 1, len, f) == len) &&
           fwrite(tail, 1, 4, f) == 4;
}

int write_png(const char *path, int w, int h, const unsigned char *rgb) {
    /* raw scanlines, each prefixed with filter type 0 (None) */
    size_t stride = (size_t)w * 3 + 1;
    size_t raw_len = stride * h;
    unsigned char *raw = malloc(raw_len);
    if (!raw) return -1;
    for (int y = 0; y < h; y++) {
        raw[y * stride] = 0;
        memcpy(raw + y * stride + 1, rgb + (size_t)y * w * 3, (size_t)w * 3);
    }

    /* zlib stream: 2-byte header, stored deflate blocks of <= 65535 bytes, adler32 */
    size_t nblocks = raw_len / 65535 + 1;
    size_t z_len = 2 + raw_len + nblocks * 5 + 4;
    unsigned char *z = malloc(z_len);
    if (!z) { free(raw); return -1; }
    size_t pos = 0;
    z[pos++] = 0x78;
    z[pos++] = 0x01;
    size_t off = 0;
    do {
        size_t len = raw_len - off > 65535 ? 65535 : raw_len - off;
        int final = off + len == raw_len;
        z[pos++] = (unsigned char)final; /* BFINAL bit, BTYPE=00 (stored) */
        z[pos++] = (unsigned char)(len & 0xFF);
        z[pos++] = (unsigned char)(len >> 8);
        z[pos++] = (unsigned char)(~len & 0xFF);
        z[pos++] = (unsigned char)((~len >> 8) & 0xFF);
        memcpy(z + pos, raw + off, len);
        pos += len;
        off += len;
    } while (off < raw_len);
    put_u32be(z + pos, adler32(raw, raw_len));
    pos += 4;
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) { free(z); return -1; }
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    unsigned char ihdr[13];
    put_u32be(ihdr, (uint32_t)w);
    put_u32be(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 2;  /* colour type: truecolour RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    int ok = fwrite(sig, 1, 8, f) == 8 && write_chunk(f, "IHDR", ihdr, 13) &&
             write_chunk(f, "IDAT", z, (uint32_t)pos) && write_chunk(f, "IEND", NULL, 0);
    free(z);
    return (fclose(f) == 0 && ok) ? 0 : -1;
}
