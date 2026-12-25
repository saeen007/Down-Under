/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: makes assets.h on the computer: the textures, the ellipsoids' pictures, and each room's light (lamp, fires
 * and moon with soft shadows, then two bounces; again for what can change it: the lamp, the stove, the refrigerator). cc -O3 -march=native -fopenmp tools/make_assets.c -I. -I../include -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../room.h"

r3_t eng;
static uint32_t rs = 12345;
#pragma omp threadprivate(rs)
static float rnd(void) { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) / 16777216.0f; }
static float hash2(int x, int y, int s) { uint32_t h = ((uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 974634777u); h = (h ^ (h >> 13)) * 1274126177u; return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f; }
static float sm(float t) { return t * t * (3 - 2 * t); }
static float noise(float x, float y, int per, int s)     /* tiles every per */
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = sm(x - xi), fy = sm(y - yi);
#define H(a, b) hash2((((a) % per) + per) % per, (((b) % per) + per) % per, s)
    float a = H(xi, yi), b = H(xi + 1, yi), c = H(xi, yi + 1), d = H(xi + 1, yi + 1);
#undef H
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float u, float v, int f, int s)         /* u, v 0..1 */
{
    float r = 0, a = 0.5f;
    for (int i = 0; i < 4; i++, f *= 2, a *= 0.5f)
        r += a * noise(u * f, v * f, f, s + i);
    return r;
}
enum { MAHOG, OAK, GREEN, RED, CREAM, GOLD, BLUE, STONE };
static uint8_t P(int ramp, float sh)
{
    int k = (int)floorf(sh + 0.5f);
    return (uint8_t)(ramp * 8 + (k < 0 ? 0 : k > 7 ? 7 : k));
}
static uint8_t tex[NTEX][64 * 64], skin[NSKIN][64 * 64];
#define EACH for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
#define UV float u = x / 64.0f, v = y / 64.0f; (void)u; (void)v

static void textures(void)
{
    EACH { UV;                                           /* boards along u, 16 texels wide, their ends staggered */
        int b = y / 16, e = (b * 27 + 9) % 64, dx = (x - e + 64) % 64;
        float g = noise(u * 4 + b * 3.7f, v * 32, 64, 3) * 2.2f + noise(u * 8, v * 64, 64, 4) * 1.2f;
        float s = 2.0f + g + hash2(b, 0, 7) * 1.6f;
        if (y % 16 == 0) s = 0.4f; else if (y % 16 == 1) s += 0.9f;
        if (dx == 0) s = 0.6f;
        tex[T_FLOOR][y * 64 + x] = P(OAK, s);
    }
    EACH { UV;                                           /* old striped paper, a sprig on every other stripe */
        int st = (x / 16) & 1, cx = x % 32 - 8, cy = (y + (x / 32) * 16) % 32 - 16;
        float s = (st ? 2.5f : 3.5f) + (fbm(u, v, 8, 11) - 0.45f) * 1.1f + (y & 1 ? 0.12f : -0.12f);
        uint8_t p;
        if (x % 16 == 0) s = 4.8f;
        if (x % 16 == 15) s -= 0.8f;
        p = P(GREEN, s);
        if (!st) {
            float fx = fabsf((float)cx + 0.5f), fy = (float)cy;
            if (fx < 1 && fy > -4 && fy < 9) p = P(GREEN, 1.4f);
            if (fabsf(fy - 2 - fx * 0.7f) < 1.2f && fx < 5) p = P(GREEN, 1.6f);
            if (fabsf(fy - 6 - fx * 0.7f) < 1.1f && fx < 4) p = P(GREEN, 1.6f);
            if (fx * fx + (fy + 6) * (fy + 6) < 9.5f) p = P(CREAM, 4.4f - (fx * fx + (fy + 6) * (fy + 6)) * 0.14f);
            if (fx * fx + (fy + 6) * (fy + 6) < 1.6f) p = P(GOLD, 4.6f);
        }
        tex[T_PAPER][y * 64 + x] = p;
    }
    EACH { UV;                                           /* a raised panel each 64 texels */
        float s = 2.6f + noise(u * 48, v * 4, 64, 21) * 1.5f + noise(u * 64, v * 8, 64, 22) * 0.6f;
        int d = x < 63 - x ? x : 63 - x, e = y < 63 - y ? y : 63 - y, m = d < e ? d : e;
        if (m == 9) s += (x < 32 && m == d) || (y < 32 && m == e) ? -2 : 2;
        if (m == 10) s += (x < 32 && m == d) || (y < 32 && m == e) ? -1.4f : 1.4f;
        if (m == 15) s += (x < 32 && m == d) || (y < 32 && m == e) ? 1.6f : -1.6f;
        if (m == 0) s = 0.8f;
        tex[T_PANEL][y * 64 + x] = P(MAHOG, s);
    }
    {                                                    /* books: spines of their own width, height, colour and bands */
        static const int COL[8] = {RED, GREEN, MAHOG, BLUE, RED, OAK, BLUE, GREEN};
        int x = 0, b = 0;
        while (x < 64) {
            int w = 4 + (int)(hash2(b, 1, 31) * 5), top = (int)(hash2(b, 2, 31) * 12), c = COL[(int)(hash2(b, 3, 31) * 7.99f)];
            float base = 2.2f + hash2(b, 4, 31) * 2;
            int band = 14 + (int)(hash2(b, 5, 31) * 10), gold = hash2(b, 6, 31) > 0.3f;
            if (x + w > 61) w = 64 - x;
            for (int i = 0; i < w; i++)
                for (int y = 0; y < 64; y++) {
                    float r = (i + 0.5f) / w * 2 - 1, s = base + 1.7f * (1 - r * r) - 0.9f + hash2(x + i, y, 33) * 0.6f;
                    uint8_t p = P(c, s);
                    if (y < top) p = P(MAHOG, 0);
                    else if (y == top) p = P(c, 6);
                    else if (gold && (y == band || y == band + 2 || y == 54 || y == 56)) p = P(GOLD, 3.2f + 1.6f * (1 - r * r));
                    else if (gold && y > band + 5 && y < band + 14 && i > 1 && i < w - 2 && (y & 1)) p = P(GOLD, 4);
                    if (i == w - 1) p = P(MAHOG, 0);
                    tex[T_BOOKS][y * 64 + x + i] = p;
                }
            x += w; b++;
        }
    }
    EACH { UV;                                           /* the rug: medallions, a border between them */
        float cx = fabsf(u - 0.5f) * 2, cy = fabsf(v - 0.5f) * 2, d = cx + cy, k = 2.4f + hash2(x, y, 41) * 1.3f;
        int c = RED;
        if (d < 0.86f && d > 0.76f) { c = CREAM; k -= 0.4f; }
        else if (d <= 0.76f) { c = BLUE; k -= 0.2f; }
        if (d < 0.44f && d > 0.34f) { c = GOLD; k += 0.4f; }
        else if (d <= 0.34f) c = RED;
        if (d < 0.12f) { c = CREAM; }
        if (d > 0.9f && fmodf(cx * 8, 2) < 0.6f && fmodf(cy * 8, 2) < 0.6f) { c = GOLD; }
        if (cx > 0.95f || cy > 0.95f) { c = BLUE; }
        if (y & 1) k -= 0.7f;
        tex[T_RUG][y * 64 + x] = P(c, k);
    }
    EACH { UV; tex[T_PLASTER][y * 64 + x] = P(CREAM, 3.6f + fbm(u, v, 6, 51) * 2.6f + (hash2(x, y, 52) - 0.5f) * 0.7f); }
    EACH { UV;                                           /* sandstone blocks, 32 x 16 */
        int r = y / 16, xx = (x + (r & 1) * 16) % 64, bk = xx / 32, ex = xx % 32, ey = y % 16;
        float s = 2.8f + fbm(u, v, 8, 61) * 2.8f + hash2(bk, r, 62) * 1.3f - 0.8f + (hash2(x, y, 63) - 0.5f) * 0.9f;
        int c = hash2(bk, r, 64) > 0.45f ? STONE : OAK;
        if (ex < 1 || ey < 1) { s = 1.2f; c = STONE; } else if (ex == 1 || ey == 1) s += 1; else if (ex == 31 || ey == 15) s -= 1;
        tex[T_STONE][y * 64 + x] = P(c, s);
    }
    EACH { UV;                                           /* polished wood */
        float w = noise(u * 3, v * 3, 3, 71) * 3, s = 2.2f + 1.5f * sinf((v * 9 + w * 0.8f) * 6.2832f * 1.0f) * 0.55f + noise(u * 6, v * 64, 64, 72) * 1.9f;
        tex[T_WOOD][y * 64 + x] = P(MAHOG, s);
    }
    EACH { UV;                                           /* buttoned leather */
        float a = u * 2 + v * 2, b = u * 2 - v * 2, fa = fabsf(a - floorf(a) - 0.5f) * 2, fb = fabsf(b - floorf(b) - 0.5f) * 2;
        float s = 4.6f - 2.6f * powf(fa > fb ? fa : fb, 4) - 0.9f * (fa * fb) + fbm(u, v, 16, 81) * 1.4f - 0.9f;
        if (fa > 0.86f && fb > 0.86f) s = 5.6f;
        tex[T_LEATHER][y * 64 + x] = P(RED, s - 0.6f);
    }
    EACH { UV;                                           /* velvet in folds */
        float s = 3 + 1.7f * sinf(u * 6.2832f * 3 + 0.6f * sinf(v * 6.2832f)) + (hash2(x, y, 91) - 0.5f) + (y & 1 ? 0.2f : 0);
        tex[T_CLOTH][y * 64 + x] = P(BLUE, s);
    }
    EACH { UV;                                           /* the night outside: the moon, a gum tree, the hills */
        float mx = u - 0.68f, my = v - 0.24f, m = sqrtf(mx * mx * 0.8f + my * my * 1.25f), s = 1.4f + 3.4f * expf(-m * 5.5f) + 0.8f * (1 - v);
        uint8_t p = P(BLUE, s + (hash2(x, y, 101) - 0.5f) * 0.9f);
        if (hash2(x, y, 102) > 0.985f && m > 0.2f) p = P(CREAM, 6);
        if (m < 0.085f) p = P(CREAM, 7 - (fbm(u * 2, v * 2, 8, 103) > 0.5f ? 1.4f : 0));
        if (v > 0.80f + 0.05f * sinf(u * 9) + 0.02f * sinf(u * 31)) p = P(BLUE, 0.4f);
        float tr = 0.19f + 0.05f * sinf(v * 5);
        if (fabsf(u - tr) < 0.022f && v > 0.32f) p = P(STONE, u < tr ? 1 : 3);
        if (fbm(u, v, 9, 104) > 0.42f + 1.9f * powf(sqrtf((u - 0.2f) * (u - 0.2f) + (v - 0.26f) * (v - 0.26f)), 1.25f)) p = P(GREEN, hash2(x, y, 105) * 1.6f);
        tex[T_WINDOW][y * 64 + x] = p;
    }
    EACH { UV;                                           /* a painting: red desert, a big rock, evening */
        float s = 0; uint8_t p;
        if (v < 0.52f) p = P(v < 0.26f ? BLUE : GOLD, v < 0.26f ? 3 + v * 9 + fbm(u, v, 5, 111) * 2 : 2.4f + (v - 0.26f) * 14 + fbm(u, v * 3, 5, 111) * 2 - 1);
        else p = P(RED, 5.4f - (v - 0.52f) * 5 + fbm(u, v * 4, 8, 112) * 2);
        float hill = 0.34f + 1.2f * powf(fabsf(u - 0.52f), 3) * 6 + 0.02f * sinf(u * 40);
        if (v > hill && v < 0.56f && fabsf(u - 0.52f) < 0.34f) p = P(RED, 2.4f + (u < 0.5f ? 1.7f : 0) + sinf(u * 60) * 0.7f);
        if (v > 0.72f && fbm(u, v, 12, 113) > 0.55f) p = P(GREEN, 3);
        (void)s; tex[T_PAINT][y * 64 + x] = p;
    }
    EACH { UV;                                           /* a toy block: a letter in a frame */
        int m = x < 63 - x ? x : 63 - x, e = y < 63 - y ? y : 63 - y, k = m < e ? m : e, in = 0;
        float s = 4.6f + noise(u * 4, v * 40, 64, 181) * 1.8f - 0.6f, ax = fabsf(x - 31.5f), yy = y - 14.0f;
        uint8_t p = P(CREAM, s - 0.4f);
        if (k < 6) p = P(RED, 4.4f + noise(u * 9, v * 9, 9, 182) * 1.5f);
        if (k == 6 || k == 7) p = P(GOLD, 4);
        if (yy >= 0 && yy < 36) { float w = yy * 0.42f; in = (ax < w + 3 && ax > w - 4) || (yy > 20 && yy < 26 && ax < w); }
        if (in) p = P(BLUE, 4.2f);
        tex[T_TOY][y * 64 + x] = p;
    }
    EACH { UV;                                           /* an old book's cover */
        int m = x < 63 - x ? x : 63 - x, e = y < 63 - y ? y : 63 - y, k = m < e ? m : e;
        float dx = x - 31.5f, dy = y - 31.5f, r = sqrtf(dx * dx + dy * dy);
        uint8_t p = P(GREEN, 3.4f + fbm(u, v, 16, 191) * 2.4f - 0.8f);
        if (k == 5 || k == 8) p = P(GOLD, 4.4f);
        if ((r > 9 && r < 11) || (r < 9 && (fabsf(dx) < 1.2f || fabsf(dy) < 1.2f))) p = P(GOLD, 4.8f);
        if (x < 3) p = P(MAHOG, 2);
        tex[T_COVER][y * 64 + x] = p;
    }
    EACH {                                               /* the kitchen's floor: cream and dark tiles */
        int a = (x / 32 + y / 32) & 1, ex = x % 32, ey = y % 32;
        float u = x / 64.0f, v = y / 64.0f, s = (a ? 2.0f : 5.0f) + (fbm(u, v, 6, 211) - 0.45f) * 3.0f + (hash2(x, y, 212) - 0.5f) * 0.5f;
        if (!ex || !ey) s -= 1.6f; else if (ex == 1 || ey == 1) s += 0.7f;
        tex[T_CHECK][y * 64 + x] = P(a ? BLUE : CREAM, s);
    }
    EACH {                                               /* wall tiles, one in four with a blue flower */
        int tx = x / 32, ty = y / 32, ex = x % 32, ey = y % 32;
        float dx = ex - 15.5f, dy = ey - 15.5f, r = sqrtf(dx * dx + dy * dy), th = atan2f(dy, dx), s = 5.6f + (hash2(tx, ty, 221) - 0.5f) * 0.8f - ey * 0.02f;
        uint8_t p = P(CREAM, s + (hash2(x, y, 222) - 0.5f) * 0.5f);
        if (tx == ty && tx == 0) { if (r < 7.5f + 2.5f * cosf(5 * th)) p = P(BLUE, 4 + r * 0.2f); if (r < 2.6f) p = P(GOLD, 5); }
        if (!ex || !ey) p = P(STONE, 2.6f); else if (ex == 1 || ey == 1) p = P(CREAM, 7); else if (ex == 31 || ey == 31) p = P(CREAM, 4.2f);
        tex[T_WTILE][y * 64 + x] = p;
    }
    EACH { UV;                                           /* green painted cupboard doors, a brass knob */
        int d = x < 63 - x ? x : 63 - x, e = y < 63 - y ? y : 63 - y, m = d < e ? d : e;
        float s = 4.4f + (noise(u * 40, v * 5, 64, 231) - 0.5f) * 0.9f, dx = x - 53.5f, dy = y - 24.5f, r = sqrtf(dx * dx + dy * dy);
        uint8_t p;
        if (m == 0) s = 0.8f;
        if (m == 9 || m == 10) s += (x < 32 && m == d) || (y < 32 && m == e) ? -1.7f : 1.5f;
        p = P(GREEN, s);
        if (r < 3.3f) p = P(GOLD, 5.6f - (dx + dy) * 0.5f); else if (r < 4.4f) p = P(GREEN, 1.6f);
        tex[T_CUP][y * 64 + x] = p;
    }
    EACH { UV; float s = 0.7f + fbm(u, v, 10, 241) * 1.6f + (hash2(x, y, 242) - 0.5f) * 0.7f - (y % 32 == 0) * 0.8f + (y % 32 == 1) * 0.9f;
        if (x % 32 == 3 && y % 32 == 5) s += 2; tex[T_IRON][y * 64 + x] = P(BLUE, s); }
    EACH {                                               /* red gingham */
        int a = (x / 8) & 1, b = (y / 8) & 1;
        float w = ((x + y) & 1) * 0.5f;
        tex[T_GING][y * 64 + x] = a && b ? P(RED, 4.6f + w) : a || b ? (((x + y) & 1) ? P(RED, 5.6f) : P(CREAM, 5.2f)) : P(CREAM, 6.2f + w);
    }
    EACH { UV; tex[T_ENAMEL][y * 64 + x] = P(CREAM, 5.9f + (fbm(u, v, 4, 251) - 0.45f) * 1.2f + (hash2(x, y, 252) - 0.5f) * 0.5f); }
    EACH { UV; float s = 4.3f + (fbm(u, v, 6, 255) - 0.45f) * 2.2f + (hash2(x, y, 256) - 0.5f) * 0.5f; tex[T_BUTTER][y * 64 + x] = (x + y) & 1 ? P(GOLD, s - 0.5f) : P(CREAM, s + 0.8f); }
    EACH { UV; float a = fbm(u, v, 4, 257), s = 2.6f + 1.9f * sinf(a * 26) + (hash2(x, y, 258) - 0.5f) * 0.5f; tex[T_WATER][y * 64 + x] = P(s > 4.1f ? CREAM : BLUE, s > 4.1f ? 5 : s + 1); }
    EACH { UV; float vn = fabsf(fbm(u, v, 5, 261) - 0.47f);
        tex[T_BENCH][y * 64 + x] = P(vn < 0.018f ? STONE : CREAM, vn < 0.018f ? 3.2f : 4.6f + fbm(u, v, 8, 262) * 1.8f + (hash2(x, y, 263) - 0.5f) * 0.5f); }
    EACH { UV;                                           /* what shows of the kitchen from its doorway */
        float dy = v - 0.5f, z = 1 / (fabsf(dy) + 0.02f), fx = (u - 0.5f) * z, glow = expf(-((u - 0.5f) * (u - 0.5f) * 9 + (v - 0.3f) * (v - 0.3f) * 22));
        uint8_t p = P(CREAM, 0.2f + glow * 2.6f + (hash2(x, y, 271) - 0.5f) * 0.8f);
        if (dy > 0.09f) { int c = ((int)floorf(fx * 0.9f + 40) + (int)floorf(z * 0.9f)) & 1; p = P(c ? CREAM : BLUE, (c ? 1.9f : 0.2f) + glow * 1.4f + (hash2(x, y, 272) - 0.5f) * 0.8f); }
        if (fabsf(u - 0.5f) < 0.085f && v > 0.3f && v < 0.64f) p = P(CREAM, 2.7f + (u < 0.5f) * 0.7f);
        if (v < 0.13f + 0.02f * (x & 1) && fabsf(u - 0.36f) < 0.09f) p = P(GOLD, 7);
        tex[T_VIEWK][y * 64 + x] = p;
    }
    EACH { UV;                                           /* and of the library from the kitchen: firelight on wood */
        float dx = u - 0.5f, dy = v - 0.55f, glow = expf(-(dx * dx * 26 + dy * dy * 40)), n = noise(u * 30, v * 6, 64, 281);
        uint8_t p = P(v < 0.42f ? GREEN : MAHOG, 0.2f + glow * 2.0f + n * 0.6f);
        if (v > 0.66f) p = P(fabsf(dx) < 0.2f + (v - 0.66f) * 0.6f ? RED : OAK, 0.3f + glow * 1.7f + n * 0.8f);
        if (fabsf(dx) < 0.12f && v > 0.40f && v < 0.66f) p = P(STONE, 1.6f + glow * 1.4f + n);
        if (fabsf(dx) < 0.07f && v > 0.47f && v < 0.65f) p = P(GOLD, 2.6f + 3.4f * (v - 0.47f) / 0.18f + n - 0.5f);
        tex[T_VIEWL][y * 64 + x] = p;
    }
    EACH { UV; float s = 4.6f + 1.3f * sinf(u * 6.2832f * 9 + v * 2) + (hash2(x, y, 291) - 0.5f);
        skin[S_ONION][y * 64 + x] = P(v < 0.1f ? CREAM : v > 0.92f ? MAHOG : OAK, v < 0.1f ? 4 : s); }
    EACH { UV; float dx = u - 0.5f, dy = v - 0.5f, r = sqrtf(dx * dx + dy * dy); skin[S_COPPER][y * 64 + x] = P(r > 0.42f ? OAK : MAHOG, (r > 0.42f ? 5.4f : 6.2f) + 0.7f * sinf(r * 70) + (hash2(x, y, 301) - 0.5f) * 0.6f); }
    EACH { UV; skin[S_MUG][y * 64 + x] = P(v < 0.13f || (v > 0.52f && v < 0.60f) ? BLUE : CREAM, v < 0.13f ? 3.4f : v > 0.52f && v < 0.60f ? 4 : 6.2f + (hash2(x, y, 311) - 0.5f) * 0.6f); }
    EACH { UV; float dx = u - 0.5f, dy = v - 0.5f, r = sqrtf(dx * dx + dy * dy) * 2, th = atan2f(dy, dx); int blue = (r > 0.72f && r < 0.8f) || (r > 0.84f && r < 0.94f && sinf(th * 14) > 0) || r < 0.26f + 0.12f * cosf(th * 6);
        skin[S_PLATE][y * 64 + x] = P(blue ? BLUE : CREAM, blue ? 4.4f : 6.3f); }
    EACH { UV; skin[S_IRONS][y * 64 + x] = P(BLUE, 1.2f + fbm(u, v, 9, 321) * 2.2f); }
    EACH { UV;                                           /* wool wound three ways */
        float s = 3.6f + 1.9f * sinf((v < 0.33f ? v * 9 + u * 2 : v < 0.66f ? v * 7 - u * 4 : v * 8 + u * 5) * 6.2832f) + (hash2(x, y, 201) - 0.5f) * 1.2f;
        skin[S_WOOL][y * 64 + x] = P(RED, s + 0.8f);
    }
    memset(tex[T_FIRE], 255, 4096);                      /* (the game draws it) */

    EACH { UV;                                           /* the globe: v 0 the north */
        float n = fbm(u, v, 4, 124) + 0.12f * cosf(v * 6.28f * 2);
        uint8_t p = P(BLUE, 3.4f + fbm(u, v, 8, 122));
        if (n > 0.5f) p = P(n > 0.6f ? OAK : GREEN, 4.2f + fbm(u, v, 12, 123) * 2);
        if (v < 0.06f || v > 0.93f) p = P(CREAM, 6);
        if (y % 16 == 0 || x % 16 == 0) p = P(GOLD, 3.4f);
        skin[S_GLOBE][y * 64 + x] = p;
    }
    EACH { UV;                                           /* a leaded glass shade, open below */
        float a = u * 12, f = fabsf(a - floorf(a) - 0.5f) * 2, r = v * 5, g = fabsf(r - floorf(r) - 0.5f) * 2;
        int c = v > 0.5f && v < 0.62f ? RED : ((int)a + (int)r) & 1 ? GOLD : GREEN;
        uint8_t p = P(c, 6.2f - 1.5f * f + fbm(u, v, 8, 131));
        if (f > 0.86f || g > 0.9f) p = P(MAHOG, 1);
        if (v < 0.09f) p = P(GOLD, 3);
        skin[S_SHADE][y * 64 + x] = p;
    }
    EACH { UV;                                           /* a huntsman's back: head end at the top (y 0) */
        float cx = (x - 31.5f) / 32, cy = v, s = 3.8f + (noise(u * 30, v * 12, 64, 141) - 0.5f) * 2.4f + (hash2(x, y, 142) - 0.5f) * 1.2f, ch;
        ch = fabsf(fmodf(cy * 5.5f + fabsf(cx) * 1.6f, 1.0f) - 0.5f) * 2;
        if (fabsf(cx) < 0.07f + 0.09f * (1 - cy) && cy < 0.62f) s -= 2.3f;
        if (cy > 0.4f && ch > 0.62f && fabsf(cx) < 0.5f) s -= 1.6f;
        if (fabsf(fabsf(cx) - 0.27f) < 0.035f && fmodf(cy * 6, 1) < 0.4f) s += 2;
        s -= 1.3f * cx * cx * 2;
        skin[S_ABDOMEN][y * 64 + x] = P(STONE, s);
    }
    EACH { UV;
        float cx = (x - 31.5f) / 32, s = 3.5f + (noise(u * 26, v * 14, 64, 151) - 0.5f) * 2.6f + (hash2(x, y, 152) - 0.5f) * 1.3f;
        if (fabsf(cx) < 0.05f && v > 0.35f) s -= 1.8f;
        if (v < 0.22f) s += 1.4f;
        skin[S_FUR][y * 64 + x] = P(STONE, s);
    }
    EACH { UV;                                           /* a leg, along v: bands */
        float s = 3.4f + (hash2(x / 2, y, 161) - 0.5f) * 1.8f + (fabsf(fmodf(v * 3, 1) - 0.5f) > 0.33f ? -1.7f : 0.5f);
        skin[S_LEG][y * 64 + x] = P(STONE, s);
    }
    EACH { UV;                                           /* a bogong moth's wing */
        float cx = (x - 31.5f) / 32, cy = (y - 31.5f) / 32, r = sqrtf(cx * cx + cy * cy), s = 3.6f + fbm(u, v, 8, 171) * 2.4f - 1;
        int c = OAK;
        if (fabsf(r - 0.72f) < 0.07f) s -= 2;
        if (sqrtf((cx - 0.1f) * (cx - 0.1f) + (cy - 0.15f) * (cy - 0.15f)) < 0.2f) { c = CREAM; s += 1.6f; }
        if (sqrtf((cx - 0.1f) * (cx - 0.1f) + (cy - 0.15f) * (cy - 0.15f)) < 0.09f) { c = MAHOG; s = 1; }
        skin[S_WING][y * 64 + x] = P(c, s);
    }
    EACH { UV; skin[S_GOLD][y * 64 + x] = P(GOLD, 4.2f + 1.6f * sinf(u * 40) * 0.5f); }
    EACH { UV; skin[S_FLAME][y * 64 + x] = P(GOLD, 7.4f - v * 0.6f); }
}

/* ------------------------------------------------------------------- light --- */
typedef struct { float w, c; } lum_t;
static lum_t *dir_, *ind, *tot;
static uint8_t *bad;
static const float RAMPA[8] = {0.16f, 0.36f, 0.22f, 0.24f, 0.62f, 0.5f, 0.16f, 0.4f};
static float talb[NTEX];
static const v3 MOON = {-0.2425f, 0.5335f, -0.776f};     /* towards the moon (made length 1 below) */
static v3 nrm(v3 a) { return vmul(a, 1.0f / sqrtf(vdot(a, a))); }
static int seen(v3 a, v3 b)
{
    v3 d = vsub(b, a);
    float l = sqrtf(vdot(d, d));
    hit_t h;
    return !ray(a, vmul(d, 1 / l), l - 0.02f, &h);
}
static float point(v3 p, v3 n, v3 at, float jitter, float power, float soft, int ns)
{
    float sum = 0;
    for (int i = 0; i < ns; i++) {
        v3 q = vadd(at, v3_((rnd() - .5f) * jitter, (rnd() - .5f) * jitter * 0.6f, (rnd() - .5f) * jitter)), d = vsub(q, p);
        float l2 = vdot(d, d), l = sqrtf(l2), c = vdot(n, d) / l;
        if (c > 0 && seen(p, q)) sum += c * power / (l2 + soft);
    }
    return sum / ns;
}
static v3 quad_n(const face_t *q) { float s = q->neg ? -1 : 1; return v3_(q->an == 0 ? s : 0, q->an == 1 ? s : 0, q->an == 2 ? s : 0); }
static int lamp_on = 1, fire_on = 1;
static int lit;                                          /* 1: the refrigerator is open */
static lum_t direct(v3 p, v3 n)
{
    lum_t r = {0, 0};
    hit_t h;
    const room_t *R = &ROOMS[room];
    v3 sh = SHADE, foot = v3_(sh.x, sh.y - SHADE_R - 0.12f, sh.z), d0 = nrm(vsub(p, sh));
    /* the lamp: out of the shade's open foot, and some through its glass */
    if (lamp_on) {
    r.w += point(p, n, foot, 0.8f, R->lamp[0], 2.5f, 24);
    r.w += point(p, n, v3_(sh.x, sh.y + SHADE_R + 0.1f, sh.z), 0.9f, R->lamp[1], 2.5f, 16);
    r.w += point(p, n, vmad(sh, d0, SHADE_R + 0.06f), 0.0f, R->lamp[2], 2.5f, 1);
    }
    for (int i = 0; i < 2 + lit; i++) {
        const emit_t *e = &R->em[i];
        if (room == 1 && i == 0 && !fire_on) continue;
        float l = e->n ? point(p, n, v3_(e->x, e->y, e->z), e->jit, e->power, e->soft, e->n) : 0;
        r.w += l * (1 - e->cool);
        r.c += l * e->cool;
    }
    /* the moon, through the window's panes */
    v3 m = nrm(MOON);
    float c = vdot(n, m), sum = 0;
    if (c > 0)
        for (int i = 0; i < 24; i++) {
            v3 d = nrm(vadd(m, v3_((rnd() - .5f) * .018f, (rnd() - .5f) * .018f, (rnd() - .5f) * .018f)));
            if (ray(p, d, 200, &h) && h.surf >= 0 && h.surf < NBOX * 6 && (BOXES[h.surf / 6].side == T_WINDOW)) sum += 1;
        }
    r.c += c * sum / 24 * 1.5f;
    sum = 0;                                             /* and the sky's own glow in it */
    for (int i = 0; i < 24; i++) {
        v3 q = v3_(R->win[0] + 0.3f + rnd() * (R->win[1] - R->win[0] - 0.6f), R->win[2] + 0.3f + rnd() * (R->win[3] - R->win[2] - 0.6f), 0.7f), d = vsub(q, p);
        float l2 = vdot(d, d), l = sqrtf(l2), cn = vdot(n, d) / l, cw = -d.z / l;
        if (cn > 0 && cw > 0 && seen(p, q)) sum += cn * cw / (l2 + 1);
    }
    r.c += sum / 24 * 17.0f;
    return r;
}
static v3 lux_pos(const face_t *q, int i, int j)
{
    float s = (float)i / (q->lw - 1) * q->a, t = (float)j / (q->lh - 1) * q->b, p[3] = {q->o[0], q->o[1], q->o[2]}, e = 0.06f;
    s = s < e ? e : s > q->a - e ? q->a - e : s;
    t = t < e ? e : t > q->b - e ? q->b - e : t;
    p[q->au] += s; p[q->av] += t; p[q->an] += q->neg ? -0.012f : 0.012f;
    return v3_(p[0], p[1], p[2]);
}
static int inside(v3 p)
{
    for (int i = 0; i < NBOX; i++)
        if (!(BOXES[i].flags & BF_GHOST) && p.x > bx[i][0] && p.x < bx[i][3] && p.y > bx[i][1] && p.y < bx[i][4] && p.z > bx[i][2] && p.z < bx[i][5]) return 1;
    return 0;
}
static lum_t sample(const lum_t *m, int surf, v3 p, float *alb)
{
    lum_t z = {0, 0};
    if (surf < 0 || surf_quad[surf] < 0) { *alb = 0; return z; }
    const face_t *q = &quads[surf_quad[surf]];
    if (q->flags & QF_BRIGHT) { *alb = 0; return z; }
    float c[3] = {p.x, p.y, p.z};
    int i = (int)((c[q->au] - q->o[q->au]) / q->a * (q->lw - 1) + .5f), j = (int)((c[q->av] - q->o[q->av]) / q->b * (q->lh - 1) + .5f);
    i = i < 0 ? 0 : i > q->lw - 1 ? q->lw - 1 : i; j = j < 0 ? 0 : j > q->lh - 1 ? q->lh - 1 : j;
    *alb = talb[slots[q->tex]];
    return m[q->lm + j * q->lw + i];
}
static void fix(lum_t *m)                                /* luxels inside a box take their neighbours' light */
{
    for (int k = 0; k < nquads; k++) {
        face_t *q = &quads[k];
        uint8_t b2[120 * 120];
        if (q->flags & QF_BRIGHT) continue;
        memcpy(b2, bad + q->lm, q->lw * q->lh);
        for (int pass = 0; pass < 4; pass++) {
            uint8_t b3[120 * 120];
            memcpy(b3, b2, sizeof b3);
            for (int j = 0; j < q->lh; j++) for (int i = 0; i < q->lw; i++) if (b2[j * q->lw + i]) {
                float w = 0, c = 0; int n = 0;
                for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
                    int a = i + di, b = j + dj;
                    if (a >= 0 && b >= 0 && a < q->lw && b < q->lh && !b2[b * q->lw + a]) { lum_t s = m[q->lm + b * q->lw + a]; w += s.w; c += s.c; n++; }
                }
                if (n) { m[q->lm + j * q->lw + i].w = w / n; m[q->lm + j * q->lw + i].c = c / n; b3[j * q->lw + i] = 0; }
            }
            memcpy(b2, b3, sizeof b2);
        }
    }
}
static void gather(const lum_t *from, lum_t *to, int ns)
{
#pragma omp parallel for schedule(dynamic)
    for (int k = 0; k < nquads; k++) {
        const face_t *q = &quads[k];
        v3 n = quad_n(q), tx = fabsf(n.y) > .5f ? v3_(1, 0, 0) : v3_(0, 1, 0), ty = vcross(n, tx);
        if (q->flags & QF_BRIGHT) continue;
        rs = 99u + (uint32_t)k * 7919u;
        for (int j = 0; j < q->lh; j++) for (int i = 0; i < q->lw; i++) {
            v3 p = lux_pos(q, i, j);
            lum_t s = {0, 0};
            if (bad[q->lm + j * q->lw + i]) continue;
            for (int r = 0; r < ns; r++) {               /* cosine-weighted, in strata */
                float a = ((r % 16) + rnd()) / 16 * 6.2832f, u = ((r / 16) + rnd()) / (ns / 16), rr = sqrtf(u), z = sqrtf(1 - u), al;
                hit_t h;
                v3 d = vadd(vadd(vmul(tx, rr * cosf(a)), vmul(ty, rr * sinf(a))), vmul(n, z));
                if (!ray(p, d, 200, &h)) continue;
                lum_t l = sample(from, h.surf, h.p, &al);
                s.w += l.w * al; s.c += l.c * al;
            }
            to[q->lm + j * q->lw + i].w = s.w / ns; to[q->lm + j * q->lw + i].c = s.c / ns;
        }
    }
}

static void bake(FILE *f, const char *name)
{
    memset(dir_, 0, MAXLUX * sizeof *dir_); memset(ind, 0, MAXLUX * sizeof *ind); memset(bad, 0, MAXLUX);
#pragma omp parallel for schedule(dynamic)
    for (int k = 0; k < nquads; k++) {
        const face_t *q = &quads[k];
        if (q->flags & QF_BRIGHT) continue;
        rs = 1u + (uint32_t)k * 104729u;
        for (int j = 0; j < q->lh; j++) for (int i = 0; i < q->lw; i++) {
            v3 p = lux_pos(q, i, j);
            if (inside(p)) bad[q->lm + j * q->lw + i] = 1;
            else dir_[q->lm + j * q->lw + i] = direct(p, quad_n(q));
        }
    }
    fix(dir_);
    memcpy(tot, dir_, MAXLUX * sizeof *tot);
    for (int b = 0; b < 2; b++) {
        gather(tot, ind, 192);
        fix(ind);
        for (int i = 0; i < MAXLUX; i++) { tot[i].w = dir_[i].w + ind[i].w; tot[i].c = dir_[i].c + ind[i].c; }
    }
    fprintf(f, "static const uint16_t %s[%d] = {", name, nlux);
    for (int i = 0; i < nlux; i++) {                     /* the square root: even steps to the eye */
        float w = sqrtf(tot[i].w * 1.15f + 0.004f) * 240, c = sqrtf(tot[i].c * 1.25f + 0.016f) * 224;
        fprintf(f, "%s%d,", i % 24 ? "" : "\n", (int)(w > 240 ? 240 : w) << 8 | (int)(c > 224 ? 224 : c));
    }
    fprintf(f, "\n};\n");
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "assets.h", "w");
    int most = 0, lx[NROOM], qn[NROOM];
    textures();
    for (int t = 0; t < NTEX; t++) { float s = 0; for (int i = 0; i < 4096; i++) if (tex[t][i] < 64) s += RAMPA[tex[t][i] >> 3] * powf(((tex[t][i] & 7) + 1) / 5.0f, 1.6f); talb[t] = s / 4096; }
    dir_ = calloc(MAXLUX, sizeof *dir_); ind = calloc(MAXLUX, sizeof *ind); tot = calloc(MAXLUX, sizeof *tot); bad = calloc(MAXLUX, 1);
    fprintf(f, "/* made by tools/make_assets.c: don't edit */\n");
    for (int r = 0; r < NROOM; r++) {
        room_make(r);
        fprintf(stderr, "room %d: %d boxes, %d quads, %d luxels, %d textures\n", r, NBOX, nquads, nlux, nslot);
        if (NBOX > MAXBOX || nlux > MAXLUX || nquads > MAXQ - 14 || nslot >= NSLOT) { fprintf(stderr, "too many\n"); return 1; }
        lx[r] = nlux; qn[r] = nquads;
        if (nlux > most) most = nlux;
        water_put(0);
        bake(f, r ? "LIGHT1" : "LIGHT0");
        if (r == 0) { lamp_on = 0; bake(f, "LIGHT3"); lamp_on = 1; }                 /* the lamp out */
        else {
            fire_on = 0;                                 /* the stove out; and the refrigerator open too */
            bake(f, "LIGHT4");
            lit = 1; leaf_put(BF_LEAF, 2); bake(f, "LIGHT2"); lit = 0; fire_on = 1;
        }
    }
    fprintf(f, "#define ASSET_LUX %d\nstatic const uint16_t ROOM_LUX[%d] = {%d, %d}, ROOM_QUADS[%d] = {%d, %d};\nstatic const uint8_t TEXTURES[%d][4096] = {\n", most, NROOM, lx[0], lx[1], NROOM, qn[0], qn[1], NTEX);
    for (int t = 0; t < NTEX; t++) { fprintf(f, "{"); if (t == T_FIRE) fprintf(f, "0"); else for (int i = 0; i < 4096; i++) fprintf(f, "%d,", tex[t][i]); fprintf(f, "},\n"); }
    fprintf(f, "};\nstatic const uint8_t SKINS[%d][4096] = {\n", NSKIN);
    for (int t = 0; t < NSKIN; t++) { fprintf(f, "{"); for (int i = 0; i < 4096; i++) fprintf(f, "%d,", skin[t][i]); fprintf(f, "},\n"); }
    fprintf(f, "};\n");
    fclose(f);
    return 0;
}
