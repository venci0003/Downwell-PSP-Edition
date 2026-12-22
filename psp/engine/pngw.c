// pngw.c - minimal PNG writer (stored deflate blocks, no zlib needed). Used by the headless renderer and the PSP screenshot hook.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint32_t crc_tab[256];
static uint32_t crc32_upd(uint32_t crc, const uint8_t *p, size_t n) {
    if (!crc_tab[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_tab[i] = c; }
    crc = ~crc; while (n--) crc = crc_tab[(crc ^ *p++) & 255] ^ (crc >> 8); return ~crc;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
    uint8_t hdr[8]; be32(hdr, len); memcpy(hdr + 4, type, 4); fwrite(hdr, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t c = crc32_upd(0, (const uint8_t *)type, 4); c = crc32_upd(c, data, len);
    uint8_t t[4]; be32(t, c); fwrite(t, 1, 4, f);
}
// rgba: w*h*4 bytes (row stride = stride bytes); opaque != 0 forces alpha 255
int png_write_rgba(const char *path, int w, int h, const uint8_t *rgba, int stride, int opaque) {
    size_t rawn = (size_t)h * (w * 4 + 1);
    uint8_t *raw = (uint8_t *)malloc(rawn);
    if (!raw) return 0;
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (w * 4 + 1); row[0] = 0;
        for (int x = 0; x < w; x++) {
            const uint8_t *p = rgba + (size_t)y * stride + x * 4;
            row[1 + x * 4] = p[0]; row[2 + x * 4] = p[1]; row[3 + x * 4] = p[2]; row[4 + x * 4] = opaque ? 255 : p[3];
        }
    }
    size_t nblk = (rawn + 65534) / 65535, zn = 2 + rawn + nblk * 5 + 4;
    uint8_t *z = (uint8_t *)malloc(zn); size_t o = 0;
    if (!z) { free(raw); return 0; }
    z[o++] = 0x78; z[o++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < rawn; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t pos = 0; pos < rawn;) {
        size_t n = rawn - pos > 65535 ? 65535 : rawn - pos;
        z[o++] = (pos + n == rawn); z[o++] = n & 255; z[o++] = n >> 8; z[o++] = ~n & 255; z[o++] = (~n >> 8) & 255;
        memcpy(z + o, raw + pos, n); o += n; pos += n;
    }
    be32(z + o, (b << 16) | a); o += 4;
    FILE *f = fopen(path, "wb"); if (!f) { free(raw); free(z); return 0; }
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13]; be32(ihdr, w); be32(ihdr + 4, h); ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13); chunk(f, "IDAT", z, (uint32_t)o); chunk(f, "IEND", NULL, 0);
    fclose(f); free(raw); free(z);
    return 1;
}
