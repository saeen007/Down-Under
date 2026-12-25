/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: the 3D engine. Flat quads with a texture and a baked light map, ellipsoids shaded a pixel at a time, soft
 * additions (glows, silk, dust) and cast shadows, all into a 240 x 240 picture with a 16-bit depth buffer.
 * The picture is drawn in two bands, so one can go out to the screen while the other is drawn (app.c app_frame).
 *
 * Colour: a texel is one of 64 colours (8 ramps of 8 shades). Light has two parts, W (lamp and fire, warm) and C (the
 * moon, cool); LUT[W 0..15][C 0..7][texel] is the finished pixel, byte-swapped for the panel. Levels are dithered. */
#pragma once
#include <stdint.h>

#define SCR 240
#define FOCAL 150.0f
#define NEARZ 0.2f
#define ZK 13000.0f                      /* depth = ZK / z: 65000 at NEARZ */

typedef struct { float x, y, z; } v3;
static inline v3 v3_(float x, float y, float z) { v3 v; v.x = x; v.y = y; v.z = z; return v; }
static inline v3 vadd(v3 a, v3 b) { return v3_(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline v3 vsub(v3 a, v3 b) { return v3_(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline v3 vmul(v3 a, float k) { return v3_(a.x * k, a.y * k, a.z * k); }
static inline v3 vmad(v3 a, v3 b, float k) { return v3_(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static inline float vdot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3 vcross(v3 a, v3 b) { return v3_(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }

#define QF_BRIGHT 1u                     /* lit by itself */
#define QF_HOLES 2u                      /* texel 255 is not drawn */
#define QF_OFF 8u                        /* not drawn with the room: part of a door that swings */
#define QF_COOL 4u                       /* lit by itself, in moonlight */
typedef struct {                         /* an axis-aligned rectangle: o + s a (axis au) + t b (axis av), s and t 0..1 */
    float o[3], a, b;
    float su, sv, u0, v0;                /* texels: u = u0 + s su */
    uint16_t lm;                         /* its light map: lw x lh luxels at lm */
    uint8_t lw, lh, au, av, an, neg, tex, flags;
} face_t;

typedef struct {                         /* how a thing that moves is lit */
    float w, c;                          /* the levels, 0..240 and 0..224 */
    v3 wd, cd;                           /* towards each light */
    uint8_t bright;
} light_t;

typedef struct {
    uint16_t *fb, *zb;                   /* the whole picture; the depths of the band being drawn */
    int y0, y1;                          /* that band's rows */
    const uint8_t *tex;                  /* a texture: 64 x 64, then 32 x 32, then 16 x 16 */
    const uint16_t *lm;                  /* luxels: W << 8 | C */
    const uint16_t *lut;
    v3 pos, r, u, d;                     /* the camera */
    uint32_t flick;                      /* the warm light's flicker: 256 is steady */
    uint8_t fast;                        /* every other row, doubled */
    uint32_t drawn, pixels;              /* counted, for the numbers on the screen */
} r3_t;
extern r3_t eng;                         /* (never name a variable like a register, r3 or sp: the FM-1's assembler takes it for one) */

#define TEX_BYTES (4096u + 1024u + 256u)
void r3_zclear(void);
void r3_look(const face_t *q, int n);    /* which of them the camera sees, near ones first: once a picture */
void r3_quads(const face_t *q);          /* those, drawn: once a band */
/* a1, a2, a3: the half axes, at right angles. map 0: the picture seen from a2's side (a1 across, a3 up it); 1: round it, a2 the pole */
void r3_ellipsoid(v3 c, v3 a1, v3 a2, v3 a3, const uint8_t *tex64, int map, const light_t *l);
void r3_shadow(const v3 *p, int n);      /* a convex shape on a surface: darkens that surface once */
void r3_line(v3 a, v3 b, uint32_t add);
void r3_dot(v3 p, uint32_t add);
void r3_glow(v3 p, float radius, uint32_t add);
int r3_project(v3 p, float *x, float *y);   /* 1: in front of the camera */
void r3_panel(const face_t *q, v3 o, v3 a, v3 b, int cull);      /* a face of its own placing: corner and two sides. cull: +1, -1 the side a x b shows; 0 both */
#define ADD(r, g, b) ((uint32_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
