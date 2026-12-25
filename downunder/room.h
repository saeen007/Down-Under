/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: the library. A room is a list of boxes (tenths of a unit); their faces become quads with a place in the light
 * map. tools/make_assets.c includes this too, so the light it works out fits the quads the game makes.
 * One unit is about ten centimetres: x 0..52 (the fire's wall at 52), y up 0..28, z 0..40 (the window's wall at 0). */
#pragma once
#include "r3d.h"
#include "fastmath.h"

enum { T_FLOOR, T_PAPER, T_PANEL, T_BOOKS, T_RUG, T_PLASTER, T_STONE, T_WOOD, T_LEATHER, T_CLOTH, T_WINDOW, T_FIRE, T_PAINT, T_TOY, T_COVER, NTEX };
enum { S_GLOBE, S_SHADE, S_ABDOMEN, S_FUR, S_LEG, S_WING, S_GOLD, S_FLAME, S_WOOL, NSKIN };   /* the ellipsoids' pictures */

#define RX 520
#define RY 280
#define RZ 400
#define WAIN 80                          /* the panelling's height */

#define BF_FIT 1u                        /* the picture once over the face looking into the room (its thin axis) */
#define BF_FITV 2u                       /* the picture's height is the side's height (books) */
#define BF_BRIGHT 4u
#define BF_HOLES 8u
#define BF_GHOST 16u                     /* seen, not touched: the fire */
#define BF_BIG 32u                       /* the texture at half its usual size of texel */
typedef struct { int16_t a[3], b[3]; uint8_t side, top, flags; } box_t;
#define B(x0, y0, z0, x1, y1, z1, side, top, fl) {{x0, y0, z0}, {x1, y1, z1}, side, top, fl}
#define W2(x0, y0, z0, x1, y1, z1) B(x0, y0, z0, x1, y1, z1, T_WOOD, T_WOOD, 0)
#define BK(x0, y0, x1, y1) B(x0, y0, 367, x1, y1, 394, T_BOOKS, T_PAPER_EDGE, BF_FITV)
#define T_PAPER_EDGE T_PLASTER
/* a bookcase at x: its carcass, and five shelves of books with gaps to creep into */
#define CASE(x) W2(x, 0, 360, x + 6, 230, 400), W2(x + 154, 0, 360, x + 160, 230, 400), W2(x - 3, 230, 356, x + 163, 236, 400), \
    W2(x + 6, 0, 362, x + 154, 10, 400), W2(x + 6, 10, 394, x + 154, 230, 400), W2(x + 6, 52, 362, x + 154, 56, 394), \
    W2(x + 6, 96, 362, x + 154, 100, 394), W2(x + 6, 140, 362, x + 154, 144, 394), W2(x + 6, 184, 362, x + 154, 188, 394)

static const box_t BOXES[] = {
    /* the fireplace */
    B(480, 0, 120, 520, 280, 160, T_STONE, T_STONE, 0), B(480, 0, 240, 520, 280, 280, T_STONE, T_STONE, 0),
    B(480, 90, 160, 520, 280, 240, T_STONE, T_STONE, 0), B(514, 0, 160, 520, 90, 240, T_STONE, T_STONE, 0),
    B(440, 0, 106, 520, 6, 294, T_STONE, T_STONE, 0), W2(466, 96, 110, 520, 104, 290),
    W2(488, 9, 172, 495, 16, 228), W2(498, 9, 176, 505, 16, 232), W2(492, 16, 180, 499, 22, 222),
    B(484, 6, 170, 486, 14, 230, T_WOOD, T_WOOD, 0),
    B(501, 14, 168, 502, 66, 232, T_FIRE, T_FIRE, BF_FIT | BF_BRIGHT | BF_HOLES | BF_GHOST),
    B(493, 14, 172, 494, 52, 228, T_FIRE, T_FIRE, BF_FIT | BF_BRIGHT | BF_HOLES | BF_GHOST),
    W2(474, 122, 156, 480, 194, 244), B(472, 127, 162, 474, 189, 238, T_PAINT, T_WOOD, BF_FIT),
    W2(470, 104, 122, 486, 128, 138), B(469, 110, 125, 470, 124, 135, T_PLASTER, T_PLASTER, 0),     /* the mantel clock */
    B(476, 104, 262, 482, 118, 268, T_PLASTER, T_PLASTER, 0), B(474, 104, 260, 484, 105, 270, T_WOOD, T_WOOD, 0),
    /* the bookcases */
    CASE(40), CASE(300),
    BK(46, 10, 110, 44), BK(118, 10, 194, 40), BK(46, 56, 150, 88), BK(168, 56, 194, 84), BK(60, 100, 194, 132),
    BK(46, 144, 98, 176), BK(112, 144, 160, 172), BK(46, 188, 130, 218), BK(150, 188, 194, 214),
    BK(306, 10, 400, 42), BK(420, 10, 454, 38), BK(306, 56, 352, 86), BK(372, 56, 454, 90), BK(306, 100, 420, 130),
    BK(326, 144, 454, 174), BK(306, 188, 360, 216), BK(380, 188, 454, 218),
    /* the tall clock between them */
    W2(226, 0, 366, 274, 24, 400), W2(232, 24, 372, 268, 140, 400), W2(224, 140, 364, 276, 200, 400), W2(230, 200, 370, 270, 208, 400),
    /* the window: its frame, bars, sill, curtains and rod */
    B(180, 90, 0, 300, 240, 2, T_WINDOW, T_WINDOW, BF_FIT | BF_BRIGHT),
    W2(174, 84, 0, 180, 246, 8), W2(300, 84, 0, 306, 246, 8), W2(180, 240, 0, 300, 246, 8), W2(168, 80, 0, 312, 86, 22),
    W2(237, 86, 0, 243, 240, 6), W2(180, 162, 0, 300, 167, 6),
    B(138, 12, 6, 150, 256, 16, T_CLOTH, T_CLOTH, 0), B(150, 14, 4, 160, 256, 12, T_CLOTH, T_CLOTH, 0), B(160, 12, 6, 173, 256, 17, T_CLOTH, T_CLOTH, 0),
    B(307, 12, 6, 320, 256, 17, T_CLOTH, T_CLOTH, 0), B(320, 14, 4, 330, 256, 12, T_CLOTH, T_CLOTH, 0), B(330, 12, 6, 342, 256, 16, T_CLOTH, T_CLOTH, 0),
    W2(128, 256, 8, 352, 260, 12),
    /* the desk, and what is on it */
    W2(56, 70, 36, 172, 75, 104), W2(62, 0, 42, 92, 70, 98), W2(136, 0, 42, 166, 70, 98), W2(92, 54, 90, 136, 70, 94),
    W2(75, 75, 61, 89, 77, 75), W2(81, 77, 67, 83, 98, 69), W2(144, 75, 56, 156, 78, 68), W2(149, 78, 61, 151, 82, 63),
    B(106, 75, 48, 130, 79, 65, T_LEATHER, T_LEATHER, 0), B(108, 79, 50, 129, 83, 64, T_CLOTH, T_CLOTH, 0), B(105, 83, 47, 126, 87, 62, T_LEATHER, T_LEATHER, 0),
    B(98, 75, 74, 120, 76, 92, T_PLASTER, T_PLASTER, 0),
    /* the armchair by the fire */
    B(344, 20, 270, 404, 42, 330, T_LEATHER, T_LEATHER, 0), B(332, 20, 266, 346, 96, 334, T_LEATHER, T_LEATHER, 0),
    B(346, 20, 260, 402, 60, 272, T_LEATHER, T_LEATHER, 0), B(346, 20, 328, 402, 60, 340, T_LEATHER, T_LEATHER, 0),
    W2(335, 0, 266, 341, 20, 272), W2(335, 0, 328, 341, 20, 334), W2(396, 0, 266, 402, 20, 272), W2(396, 0, 328, 402, 20, 334),
    /* the little table and its candle */
    W2(362, 44, 188, 402, 47, 228), W2(379, 4, 205, 385, 44, 211), W2(370, 0, 196, 394, 4, 220),
    B(379, 47, 205, 385, 58, 211, T_PLASTER, T_PLASTER, 0),
    /* the rug */
    B(196, 0, 120, 424, 2, 300, T_RUG, T_RUG, BF_BIG),
    /* the door, shut for now */
    B(0, 2, 170, 3, 190, 250, T_PANEL, T_PANEL, 0), W2(0, 0, 162, 6, 198, 170), W2(0, 0, 250, 6, 198, 258), W2(0, 190, 170, 6, 198, 250),
    /* pictures */
    W2(384, 116, 0, 460, 184, 5), B(390, 122, 5, 454, 178, 6, T_PAINT, T_WOOD, BF_FIT),
    W2(0, 116, 288, 5, 176, 356), B(5, 122, 294, 6, 170, 350, T_PAINT, T_WOOD, BF_FIT),
    /* the rail over the panelling, the skirting, the beams */
    W2(0, 80, 0, 4, 84, 162), W2(0, 80, 258, 4, 84, 400), W2(516, 80, 0, 520, 84, 120), W2(516, 80, 280, 520, 84, 400),
    W2(4, 80, 0, 138, 84, 4), W2(342, 80, 0, 516, 84, 4),
    W2(113, 266, 0, 127, 280, 400), W2(253, 266, 0, 267, 280, 400), W2(393, 266, 0, 407, 280, 400),
};
#define NBOX ((int)(sizeof BOXES / sizeof BOXES[0]))
#define NSURF (NBOX * 6 + 10)            /* surfaces: a box's six faces, then the room's ten */
#define MAXQ 470
#define MAXLUX 16384

#define GLOBE v3_(15.0f, 9.0f, 6.2f)
#define GLOBE_R 1.05f
#define SHADE v3_(8.2f, 10.5f, 6.8f)
#define SHADE_R 1.25f

static face_t quads[MAXQ];
static int nquads, nlux;
static int16_t surf_quad[NSURF];         /* -1: hidden */
static float bx[NBOX][6];
#define NLOOSE 4
static float lbox[NLOOSE][6];            /* the loose things' boxes (web.h), solid too: surf -2 - i */
static int nlbox, ray_skip = -1;         /* how many; one not to meet; -2: none of them */

/* the way each axis' faces lie: across, up */
static const uint8_t FACE_U[3] = {2, 0, 0}, FACE_V[3] = {1, 2, 1};

static void add_quad(int surf, int an, int neg, const float *lo, const float *hi, int tex, uint32_t fl, float res)
{
    int au = FACE_U[an], av = FACE_V[an], w, h;
    float a = hi[au] - lo[au], b = hi[av] - lo[av], dens = fl & BF_BIG ? 8.0f : 16.0f;
    face_t *q = &quads[nquads];
    if (nquads >= MAXQ)
        return;
    surf_quad[surf] = (int16_t)nquads++;
    q->o[0] = lo[0]; q->o[1] = lo[1]; q->o[2] = lo[2];
    q->o[an] = neg ? lo[an] : hi[an];
    q->a = a; q->b = b;
    q->au = (uint8_t)au; q->av = (uint8_t)av; q->an = (uint8_t)an; q->neg = (uint8_t)neg;
    q->tex = (uint8_t)tex;
    q->flags = (uint8_t)((fl & BF_BRIGHT ? QF_BRIGHT : 0u) | (fl & BF_HOLES ? QF_HOLES : 0u) | (tex == T_WINDOW ? QF_COOL : 0u));
    q->u0 = lo[au] * dens; q->su = a * dens;
    q->v0 = -lo[av] * dens; q->sv = -b * dens;
    if (fl & BF_FIT) {
        q->u0 = 0.2f; q->su = 63.0f; q->v0 = 63.2f; q->sv = -63.0f;
    } else if (fl & BF_FITV) {
        q->v0 = 63.2f; q->sv = -63.0f; q->su = a * 14.0f; q->u0 = lo[au] * 23.0f + lo[1] * 41.0f;
    } else if (tex == T_WOOD && a < b) {                 /* the grain runs along the longer side */
        q->u0 = lo[au] * dens + 7.0f;
    }
    if (fl & BF_BRIGHT) {
        q->lm = 0; q->lw = q->lh = 2;
        return;
    }
    w = (int)(a * res + 0.5f) + 1;
    h = (int)(b * res + 0.5f) + 1;
    q->lw = (uint8_t)(w < 2 ? 2 : w > 120 ? 120 : w);
    q->lh = (uint8_t)(h < 2 ? 2 : h > 120 ? 120 : h);
    q->lm = (uint16_t)nlux;
    nlux += q->lw * q->lh;
}

static void room_make(void)
{
    static const float ROOM[3] = {RX * 0.1f, RY * 0.1f, RZ * 0.1f};
    int i, j, k, f;
    nquads = 0;
    nlux = 4;                            /* (the bright quads' four) */
    for (i = 0; i < NSURF; i++)
        surf_quad[i] = -1;
    for (i = 0; i < NBOX; i++)
        for (k = 0; k < 3; k++) {
            bx[i][k] = BOXES[i].a[k] * 0.1f;
            bx[i][k + 3] = BOXES[i].b[k] * 0.1f;
        }
    /* the room itself: floor, ceiling, then each wall's panelling and its paper above */
    {
        float lo[3] = {0, 0, 0}, hi[3] = {ROOM[0], 0, ROOM[2]};
        add_quad(NBOX * 6, 1, 0, lo, hi, T_FLOOR, 0, 1.3f);
        lo[1] = hi[1] = ROOM[1];
        add_quad(NBOX * 6 + 1, 1, 1, lo, hi, T_PLASTER, 0, 0.6f);
        for (i = 0; i < 4; i++)
            for (k = 0; k < 2; k++) {
                int an = i < 2 ? 0 : 2;
                float l2[3] = {0, 0, 0}, h2[3] = {ROOM[0], 0, ROOM[2]};
                l2[1] = k ? WAIN * 0.1f : 0.0f;
                h2[1] = k ? ROOM[1] : WAIN * 0.1f;
                l2[an] = h2[an] = i & 1 ? ROOM[an] : 0.0f;
                add_quad(NBOX * 6 + 2 + i * 2 + k, an, i & 1, l2, h2, k ? T_PAPER : T_PANEL, 0, 0.7f);
            }
    }
    for (i = 0; i < NBOX; i++)
        for (f = 0; f < 6; f++) {        /* face f: axis f / 2, odd: the far side (facing +) */
            int an = f >> 1, pos = f & 1, au = FACE_U[an], av = FACE_V[an], hid;
            float at = bx[i][pos ? an + 3 : an];
            uint32_t fl = BOXES[i].flags;
            hid = pos ? at >= ROOM[an] - 0.01f : at <= 0.01f;
            for (j = 0; j < NBOX && !hid; j++)           /* covered by another box */
                hid = j != i && !(BOXES[j].flags & BF_GHOST) && bx[j][an] <= at + (pos ? 0.001f : -0.001f) && bx[j][an + 3] >= at + (pos ? 0.001f : -0.001f)
                      && bx[j][au] <= bx[i][au] + 0.001f && bx[j][au + 3] >= bx[i][au + 3] - 0.001f && bx[j][av] <= bx[i][av] + 0.001f && bx[j][av + 3] >= bx[i][av + 3] - 0.001f;
            if ((fl & BF_FIT) && bx[i][an + 3] - bx[i][an] > 0.25f)
                hid = 1;                                 /* a picture has its face alone */
            if ((fl & BF_FIT) && (an == 0 ? pos == (at > 26.0f) : !pos))
                hid = 1;
            if (hid)
                continue;
            add_quad(i * 6 + f, an, !pos, bx[i], bx[i] + 3, an == 1 ? BOXES[i].top : BOXES[i].side,
                     an == 1 && (fl & BF_FITV) ? 0u : fl, bx[i][au + 3] - bx[i][au] > 3.0f || bx[i][av + 3] - bx[i][av] > 3.0f ? 0.66f : 0.55f);
        }
}

/* ------------------------------------------------------- what a ray meets --- */
typedef struct { float t; v3 n, p; int surf; } hit_t;

static int ball(v3 o, v3 d, v3 c, float r, hit_t *h)
{
    v3 m = vsub(o, c);
    float b = vdot(m, d), q = b * b - (vdot(m, m) - r * r), t;
    if (q <= 0.0f)
        return 0;
    t = -b - fm_sqrtf(q);
    if (t < 0.0f || t >= h->t)
        return 0;
    h->t = t;
    h->n = vmul(vsub(vmad(o, d, t), c), 1.0f / r);
    h->surf = -1;
    return 1;
}

/* the first thing from o along d (length 1) within tmax: 1, and where. solid: the glass counts */
static int ray(v3 o, v3 d, float tmax, hit_t *h)
{
    static const float ROOM[3] = {RX * 0.1f, RY * 0.1f, RZ * 0.1f};
    float po[3], id[3];
    int i, k, got = 0, s = 0;
    po[0] = o.x; po[1] = o.y; po[2] = o.z;
    id[0] = d.x; id[1] = d.y; id[2] = d.z;
    for (k = 0; k < 3; k++)
        id[k] = 1.0f / (fm_fabsf(id[k]) < 1e-6f ? 1e-6f : id[k]);
    h->t = tmax;
    h->surf = -1;
    h->n = v3_(0, 1, 0);
    for (k = 0; k < 3; k++) {            /* the room, from inside */
        float t = ((id[k] > 0.0f ? ROOM[k] : 0.0f) - po[k]) * id[k];
        if (t >= -1e-3f && t < h->t) {
            h->t = t < 0.0f ? 0.0f : t;
            got = 1;
            s = k * 2 + (id[k] > 0.0f);
            h->surf = NBOX * 6 + (k == 1 ? (s & 1) : 2);
        }
    }
    if (got) {
        float y = o.y + d.y * h->t;
        if ((s >> 1) != 1)
            h->surf = NBOX * 6 + 2 + ((s >> 1) == 0 ? (s & 1) : 2 + (s & 1)) * 2 + (y > WAIN * 0.1f);
        s ^= 1;                          /* it faces the room */
    }
    for (i = 0; i < NBOX + nlbox; i++) {
        const float *b = i < NBOX ? bx[i] : lbox[i - NBOX];
        float lo = -1e9f, hi = h->t;
        int ka = 0;
        if (i < NBOX ? (BOXES[i].flags & BF_GHOST) != 0 : ray_skip == -2 || ray_skip == i - NBOX)
            continue;
        for (k = 0; k < 3; k++) {
            float a0 = (b[k] - po[k]) * id[k], a1 = (b[k + 3] - po[k]) * id[k];
            if (a0 > a1) { float x = a0; a0 = a1; a1 = x; }
            if (a0 > lo) { lo = a0; ka = k; }
            if (a1 < hi) hi = a1;
            if (lo > hi)
                break;
        }
        if (k < 3 || lo < 0.0f || lo >= h->t)
            continue;
        h->t = lo;
        s = ka * 2 + (id[ka] < 0.0f);
        h->surf = i < NBOX ? i * 6 + s : -2 - (i - NBOX);
        got = 1;
    }
    if (got) {
        float g = s & 1 ? 1.0f : -1.0f;
        h->n = v3_((s >> 1) == 0 ? g : 0.0f, (s >> 1) == 1 ? g : 0.0f, (s >> 1) == 2 ? g : 0.0f);
    }
    got |= ball(o, d, GLOBE, GLOBE_R, h);
    got |= ball(o, d, SHADE, SHADE_R, h);
    h->p = vmad(o, d, h->t);
    return got;
}
