/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: the 3D engine (r3d.h). Its own unit, compiled at -O2. */
#include "r3d.h"
#include "fastmath.h"

r3_t eng;
#define CX 119.5f
#define CY 119.5f
#define SUB 8                            /* pixels between true perspective points, where depth changes fast; else twice that */
#define ZROW(y) (eng.zb + ((y) - eng.y0) * SCR)

static inline int iceil(float x) { int i = (int)x; return (float)i < x ? i + 1 : i; }
static inline uint16_t sw(uint32_t c) { return (uint16_t)(((c >> 8) & 255u) | ((c & 255u) << 8)); }
static inline v3 view_dir(v3 p) { return v3_(vdot(p, eng.r), vdot(p, eng.u), vdot(p, eng.d)); }
static inline v3 view(v3 p) { return view_dir(vsub(p, eng.pos)); }
static inline float ax(v3 v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }

/* the light levels' dither: d << 24 | 2d << 8, added to W 8.8 << 16 | C 8.8 */
#define DI(d) ((uint32_t)(d) << 24 | (uint32_t)(d) << 9)
static const uint32_t DITH[4][4] = {{DI(0), DI(8), DI(2), DI(10)}, {DI(12), DI(4), DI(14), DI(6)},
                                    {DI(3), DI(11), DI(1), DI(9)}, {DI(15), DI(7), DI(13), DI(5)}};
/* and the texture's: a quarter-texel shuffle that reads as smoothing where texels are large */
static const int32_t DU[2][2] = {{0x4000, 0x8000}, {0xC000, 0x0000}}, DV[2][2] = {{0x0000, 0xC000}, {0x8000, 0x4000}};

void r3_zclear(void)
{
    uint32_t *p = (uint32_t *)(void *)eng.zb, *e = p + SCR * (eng.y1 - eng.y0) / 2;
    while (p < e) {
        p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;
        p[4] = 0; p[5] = 0; p[6] = 0; p[7] = 0;
        p += 8;
    }
}

/* ------------------------------------------------- a convex outline's rows --- */
static int16_t xl[SCR], xr[SCR];
static int ry0, ry1;                     /* the rows it covers: ry0 .. ry1 - 1 */

static int outline(const v3 *in, int n)  /* view space; clipped at NEARZ. 0: nothing to draw */
{
    v3 c[10];
    float sx[10], sy[10], ymin = 1e9f, ymax = -1e9f;
    int m = 0, i, y;
    for (i = 0; i < n; i++) {
        v3 a = in[i], b = in[i + 1 == n ? 0 : i + 1];
        if (a.z >= NEARZ)
            c[m++] = a;
        if ((a.z >= NEARZ) != (b.z >= NEARZ))
            c[m++] = vmad(a, vsub(b, a), (NEARZ - a.z) / (b.z - a.z));
    }
    if (m < 3)
        return 0;
    for (i = 0; i < m; i++) {
        float k = FOCAL / c[i].z;
        sx[i] = fm_clampf(CX + c[i].x * k, -20000.0f, 20000.0f);
        sy[i] = fm_clampf(CY - c[i].y * k, -20000.0f, 20000.0f);
        ymin = fm_minf(ymin, sy[i]);
        ymax = fm_maxf(ymax, sy[i]);
    }
    ry0 = ymin <= (float)eng.y0 ? eng.y0 : iceil(ymin);
    ry1 = ymax >= (float)eng.y1 ? eng.y1 : iceil(ymax);
    if (ry0 >= ry1)
        return 0;
    for (y = ry0; y < ry1; y++) {
        xl[y] = SCR;
        xr[y] = 0;
    }
    for (i = 0; i < m; i++) {
        int j = i + 1 == m ? 0 : i + 1, a = i, b = j, ya, yb;
        float dx, x;
        if (sy[a] > sy[b]) { a = j; b = i; }
        ya = sy[a] <= (float)eng.y0 ? eng.y0 : iceil(sy[a]);
        yb = sy[b] >= (float)eng.y1 ? eng.y1 : iceil(sy[b]);
        if (ya >= yb)
            continue;
        dx = (sx[b] - sx[a]) / (sy[b] - sy[a]);
        x = sx[a] + ((float)ya - sy[a]) * dx;
        for (y = ya; y < yb; y++, x += dx) {
            int xi = x <= 0.0f ? 0 : x >= (float)SCR ? SCR : iceil(x);
            if (xi < xl[y]) xl[y] = (int16_t)xi;
            if (xi > xr[y]) xr[y] = (int16_t)xi;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------- quads --- */
static inline uint32_t spread(uint32_t l) { return (l & 0xFF00u) << 8 | (l & 0xFFu); }

/* the light at s, t: W 8.8 << 16 | C 8.8, between four luxels */
static inline uint32_t light_at(const uint16_t *lm, int lw, int lh, float s, float t)
{
    int fs = (int)(s * (float)((lw - 1) << 4)), ft = (int)(t * (float)((lh - 1) << 4)), i, j;
    uint32_t a, b, p;
    if (fs < 0) fs = 0;
    if (ft < 0) ft = 0;
    if (fs > ((lw - 1) << 4) - 1) fs = ((lw - 1) << 4) - 1;
    if (ft > ((lh - 1) << 4) - 1) ft = ((lh - 1) << 4) - 1;
    i = fs >> 4, fs &= 15;
    j = ft >> 4, ft &= 15;
    lm += j * lw + i;
    a = spread(lm[0]) * (uint32_t)(16 - fs) + spread(lm[1]) * (uint32_t)fs;
    b = spread(lm[lw]) * (uint32_t)(16 - fs) + spread(lm[lw + 1]) * (uint32_t)fs;
    p = a * (uint32_t)(16 - ft) + b * (uint32_t)ft;
    if (eng.flick != 256u)
        p = (((p >> 16) * eng.flick >> 8) << 16) | (p & 0xFFFFu);
    return p;
}

#define SPAN(TEST)                                                                                                     \
    do {                                                                                                               \
        uint32_t zv = zi >> 15;                                                                              \
        if (zv > zb[x]) {                                                                                              \
            int32_t uu = u + du2[x & 1], vv = v + dv2[x & 1];                                                          \
            uint32_t tx = tp[((uint32_t)(vv >> vs) & vm) | ((uint32_t)(uu >> us) & um)];                               \
            if (TEST) {                                                                                                \
                uint32_t tl = l + dl[x & 3];                                                                           \
                zb[x] = (uint16_t)zv;                                                                                  \
                fb[x] = lut[((tl >> 19) & 0x1E00u) | ((tl >> 7) & 0x1C0u) | tx];                                       \
            }                                                                                                          \
        }                                                                                                              \
        zi += dz; u += du; v += dv; l += dlt;                                                                          \
    } while (0)

static void quad(const face_t *q, v3 o, v3 a, v3 b)            /* its corner and sides in view space */
{
    const uint8_t *tex = eng.tex + (uint32_t)q->tex * TEX_BYTES;
    const uint16_t *lut = eng.lut, *lm = eng.lm + q->lm;
    v3 p[4], n1, ns, nt;
    uint32_t dz;
    float det, iz_x, iz_y, iz_0, s_x, s_y, s_0, t_x, t_y, t_0, k = 1.0f / FOCAL;
    int y, step = eng.fast ? 2 : 1, lw = q->lw, lh = q->lh;
    p[0] = o;
    p[1] = vadd(o, a);
    p[2] = vadd(p[1], b);
    p[3] = vadd(o, b);
    if (!outline(p, 4))
        return;
    /* 1/z, s/z and t/z are linear on the screen: their steps from the plane itself */
    n1 = vcross(a, b);
    ns = vcross(b, o);
    nt = vcross(o, a);
    det = vdot(o, n1);
    if (fm_fabsf(det) < 1e-6f)
        return;
    det = 1.0f / det;
    iz_x = n1.x * det * k; iz_y = -n1.y * det * k; iz_0 = n1.z * det - iz_x * CX - iz_y * CY;
    s_x = ns.x * det * k;  s_y = -ns.y * det * k;  s_0 = ns.z * det - s_x * CX - s_y * CY;
    t_x = nt.x * det * k;  t_y = -nt.y * det * k;  t_0 = nt.z * det - t_x * CX - t_y * CY;
    eng.drawn++;
    dz = (uint32_t)(int32_t)(iz_x * (ZK * 32768.0f));
    for (y = step == 2 ? (ry0 + 1) & ~1 : ry0; y < ry1; y += step) {
        int x = xl[y], xe = xr[y];
        uint16_t *fb = eng.fb + y * SCR, *zb = ZROW(y);
        const uint32_t *dl = DITH[y >> (step - 1) & 3];
        const int32_t *du1 = DU[y >> (step - 1) & 1], *dv1 = DV[y >> (step - 1) & 1];
        float iz, sz, tz, z, s, t, fu, fv;
        uint32_t l;
        uint32_t zi;
        if (x >= xe)
            continue;
        iz = fm_minf(iz_0 + iz_x * (float)x + iz_y * (float)y, 5.0f);
        if (iz < 0.0f) iz = 0.0f;
        zi = (uint32_t)(iz * (ZK * 32768.0f));
        while (x < xe && (zi >> 15) <= zb[x]) {          /* hidden at this end: past it, at a glance */
            x++;
            zi += dz;
        }
        if (x == xe)
            continue;
        {
            uint32_t ze = zi + dz * (uint32_t)(xe - 1 - x);
            while ((ze >> 15) <= zb[xe - 1] && xe - 1 > x) {
                xe--;
                ze -= dz;
            }
        }
        eng.pixels += (uint32_t)(xe - x);
        iz = iz_0 + iz_x * (float)x + iz_y * (float)y;
        sz = s_0 + s_x * (float)x + s_y * (float)y;
        tz = t_0 + t_x * (float)x + t_y * (float)y;
        if (iz < 1e-4f) iz = 1e-4f;
        z = 1.0f / iz;
        s = fm_clampf(sz * z, 0.0f, 1.0f);
        t = fm_clampf(tz * z, 0.0f, 1.0f);
        fu = (q->u0 + s * q->su) * 65536.0f;
        fv = (q->v0 + t * q->sv) * 65536.0f;
        l = q->flags & QF_BRIGHT ? (q->flags & QF_COOL ? 0x3000E000u : 0xF0000000u) : light_at(lm, lw, lh, s, t);
        while (x < xe) {
            int full = fm_fabsf(iz_x) * (SUB * 14.0f) < iz ? 2 * SUB : SUB, n = xe - x < full ? xe - x : full, m, e;
            float kn = (float)n, inv = n == 2 * SUB ? 0.5f / SUB : n == SUB ? 1.0f / SUB : 1.0f / kn, iz1 = iz + iz_x * kn, fu1, fv1;
            int32_t u, v, du, dv, du2[2], dv2[2], g;
            uint32_t l1, dlt, us, um, vs, vm;
            const uint8_t *tp = tex;
            sz += s_x * kn;
            tz += t_x * kn;
            iz1 = fm_clampf(iz1, 1e-4f, 5.0f);
            z = 1.0f / iz1;
            s = fm_clampf(sz * z, 0.0f, 1.0f);
            t = fm_clampf(tz * z, 0.0f, 1.0f);
            fu1 = (q->u0 + s * q->su) * 65536.0f;
            fv1 = (q->v0 + t * q->sv) * 65536.0f;
            l1 = q->flags & QF_BRIGHT ? (q->flags & QF_COOL ? 0x3000E000u : 0xF0000000u) : light_at(lm, lw, lh, s, t);
            u = (int32_t)fu;
            v = (int32_t)fv;
            du = (int32_t)((fu1 - fu) * inv);
            dv = (int32_t)((fv1 - fv) * inv);
            dlt = (uint32_t)((int32_t)((l1 >> 16) - (l >> 16)) / n) << 16;
            dlt += (uint32_t)((int32_t)((l1 & 0xFFFFu) - (l & 0xFFFFu)) / n);
            g = (du < 0 ? -du : du) > (dv < 0 ? -dv : dv) ? du : dv;   /* texels a pixel: the smaller picture far off */
            if (g < 0) g = -g;
            m = g > 0x2C000 ? 2 : g > 0x16000 ? 1 : 0;
            if (m)
                tp += m == 1 ? 4096 : 5120;
            us = 16u + (uint32_t)m;
            um = 63u >> m;
            vs = 10u + 2u * (uint32_t)m;
            vm = um << (6 - m);
            du2[0] = du1[0] << m; du2[1] = du1[1] << m;
            dv2[0] = dv1[0] << m; dv2[1] = dv1[1] << m;
            e = x + n;
            if (q->flags & QF_HOLES)
                for (; x < e; x++) SPAN(tx != 255u);
            else
                for (; x < e; x++) SPAN(1);
            iz = iz1;
            fu = fu1;
            fv = fv1;
            l = l1;
        }
    }
}

#define MAXVIS 420
static uint16_t vis[MAXVIS], order[MAXVIS];
static float vz[MAXVIS];
static v3 vo[MAXVIS];
static int nvis;

void r3_look(const face_t *qs, int nq)
{
    int i, j, n = 0, gap;
    for (i = 0; i < nq; i++) {
        const face_t *q = &qs[i];
        float s = ax(eng.pos, q->an) - q->o[q->an], zmin, zmax, w, h;
        v3 o, a, b, c;
        if ((q->flags & QF_OFF) || (q->neg ? s >= 0.0f : s <= 0.0f))
            continue;                                    /* seen from behind */
        o = view(v3_(q->o[0], q->o[1], q->o[2]));
        a = v3_(ax(eng.r, q->au) * q->a, ax(eng.u, q->au) * q->a, ax(eng.d, q->au) * q->a);
        b = v3_(ax(eng.r, q->av) * q->b, ax(eng.u, q->av) * q->b, ax(eng.d, q->av) * q->b);
        zmin = o.z + fm_minf(a.z, 0.0f) + fm_minf(b.z, 0.0f);
        zmax = o.z + fm_maxf(a.z, 0.0f) + fm_maxf(b.z, 0.0f);
        if (zmax < NEARZ)
            continue;
        /* wholly past one side of the picture: |x|, |y| <= 0.8 z */
        c = vadd(vmad(o, a, 0.5f), vmul(b, 0.5f));
        w = 0.5f * (fm_fabsf(a.x - 0.8f * a.z) + fm_fabsf(b.x - 0.8f * b.z));
        if (c.x - 0.8f * c.z > w) continue;
        w = 0.5f * (fm_fabsf(a.x + 0.8f * a.z) + fm_fabsf(b.x + 0.8f * b.z));
        if (-c.x - 0.8f * c.z > w) continue;
        h = 0.5f * (fm_fabsf(a.y - 0.8f * a.z) + fm_fabsf(b.y - 0.8f * b.z));
        if (c.y - 0.8f * c.z > h) continue;
        h = 0.5f * (fm_fabsf(a.y + 0.8f * a.z) + fm_fabsf(b.y + 0.8f * b.z));
        if (-c.y - 0.8f * c.z > h) continue;
        if (n == MAXVIS)
            break;
        vis[n] = (uint16_t)i;
        vo[n] = o;
        vz[n] = q->flags & QF_HOLES ? 1e6f : zmin + 0.25f * (zmax - zmin);
        order[n] = (uint16_t)n;
        n++;
    }
    for (gap = n / 2; gap > 0; gap /= 2)                 /* near ones first: what they hide is not coloured */
        for (i = gap; i < n; i++) {
            uint16_t t = order[i];
            for (j = i; j >= gap && vz[order[j - gap]] > vz[t]; j -= gap)
                order[j] = order[j - gap];
            order[j] = t;
        }
    nvis = n;
    eng.drawn = eng.pixels = 0;
}

void r3_quads(const face_t *qs)
{
    for (int i = 0; i < nvis; i++) {
        const face_t *q = &qs[vis[order[i]]];
        quad(q, vo[order[i]], v3_(ax(eng.r, q->au) * q->a, ax(eng.u, q->au) * q->a, ax(eng.d, q->au) * q->a),
             v3_(ax(eng.r, q->av) * q->b, ax(eng.u, q->av) * q->b, ax(eng.d, q->av) * q->b));
    }
}

void r3_panel(const face_t *q, v3 o, v3 a, v3 b, int cull)
{
    if (cull) {
        float s = vdot(vsub(eng.pos, o), vcross(a, b));
        if (cull > 0 ? s <= 0.0f : s >= 0.0f)
            return;
    }
    quad(q, view(o), view_dir(a), view_dir(b));
}

/* -------------------------------------------------------------- ellipsoids --- */
static inline float turns(float y, float x)              /* atan2 / 2pi, to about 0.002 */
{
    float ay = fm_fabsf(y) + 1e-9f, a = fm_fabsf(x), t;
    if (a > ay) {
        t = ay / a;
        t = t * (0.1591f - 0.0344f * t * t);
    } else {
        t = a / ay;
        t = 0.25f - t * (0.1591f - 0.0344f * t * t);
    }
    if (x < 0.0f) t = 0.5f - t;
    return y < 0.0f ? 1.0f - t : t;
}

void r3_ellipsoid(v3 cw, v3 w1, v3 w2, v3 w3, const uint8_t *tex, int map, const light_t *lt)
{
    v3 c = view(cw), a[3], ld, cd;
    float sxx = 0, sxy = 0, syy = 0, q[6] = {0, 0, 0, 0, 0, 0}, e2[3], k, ik, hy, det, ox, oy, iz0, iq;
    int i, y, y0, y1, step = eng.fast ? 2 : 1;
    if (c.z < 0.35f)
        return;
    k = FOCAL / c.z;
    if (c.x - 4.0f > 0.9f * c.z + 4.0f || -c.x - 4.0f > 0.9f * c.z + 4.0f)
        return;
    ik = c.z * (1.0f / FOCAL);
    ox = CX + c.x * k;
    oy = CY - c.y * k;
    a[0] = view_dir(w1);
    a[1] = view_dir(w2);
    a[2] = view_dir(w3);
    ld = view_dir(lt->wd);
    cd = view_dir(lt->cd);
    for (i = 0; i < 3; i++) {
        float m = vdot(a[i], a[i]), im;
        if (m < 1e-8f)
            return;
        im = 1.0f / m;
        e2[i] = im;
        im *= im;
        sxx += a[i].x * a[i].x; sxy += a[i].x * a[i].y; syy += a[i].y * a[i].y;
        q[0] += a[i].x * a[i].x * im; q[1] += a[i].y * a[i].y * im; q[2] += a[i].z * a[i].z * im;
        q[3] += a[i].x * a[i].y * im; q[4] += a[i].x * a[i].z * im; q[5] += a[i].y * a[i].z * im;
    }
    hy = fm_sqrtf(syy);
    det = sxx - sxy * sxy / syy;
    y0 = iceil(oy - hy * k);
    y1 = iceil(oy + hy * k);
    if (y0 < eng.y0) y0 = eng.y0;
    if (y1 > eng.y1) y1 = eng.y1;
    if (y0 >= y1) return;
    if (step == 2) y0 = (y0 + 1) & ~1;
    iz0 = 1.0f / c.z;
    det = det > 0.0f ? det : 0.0f;
    iq = 1.0f / q[2];
    for (y = y0; y < y1; y += step) {
        float py = (oy - (float)y) * ik, h = 1.0f - py * py / syy, mid, half;
        int x, x0, x1;
        uint16_t *fb = eng.fb + y * SCR, *zb = ZROW(y);
        const uint32_t *dl = DITH[y >> (step - 1) & 3];
        if (h <= 0.0f)
            continue;
        mid = ox + py * sxy / syy * k;
        half = fm_sqrtf(h * det) * k;
        if (half < 0.5f) half = 0.5f;                    /* a thin leg stays whole */
        x0 = iceil(mid - half);
        x1 = iceil(mid + half);
        if (x0 < 0) x0 = 0;
        if (x1 > SCR) x1 = SCR;
        for (x = x0; x < x1; x++) {
            float px = ((float)x - ox) * ik, b = q[4] * px + q[5] * py;
            float cc = q[0] * px * px + 2.0f * q[3] * px * py + q[1] * py * py - 1.0f, disc = b * b - q[2] * cc, z, iz;
            uint32_t zv, tx, tl;
            z = (-b - (disc > 0.0f ? disc * fm_rsqrtf(disc) : 0.0f)) * iq;
            iz = iz0 - z * iz0 * iz0;
            zv = (uint32_t)(fm_minf(iz, 5.0f) * ZK);
            if (zv <= zb[x])
                continue;
            {
                v3 p = v3_(px, py, z), n = v3_(q[0] * px + q[3] * py + q[4] * z, q[3] * px + q[1] * py + q[5] * z, q[4] * px + q[5] * py + q[2] * z);
                float rl = fm_rsqrtf(vdot(n, n) + 1e-12f), s1 = vdot(a[0], p) * e2[0], s2 = vdot(a[1], p) * e2[1], s3 = vdot(a[2], p) * e2[2];
                float lw, lc, rim;
                int tu, tv;
                if (map) {
                    tu = (int)(turns(s1, s3) * 64.0f);
                    tv = 32 - (int)(s2 * 31.9f);
                } else {
                    tu = 32 + (int)(s1 * 31.9f);
                    tv = 32 - (int)(s3 * 31.9f);
                }
                tx = tex[(tv & 63) << 6 | (tu & 63)];
                if (tx == 255u)
                    continue;
                zb[x] = (uint16_t)zv;
                if (lt->bright)
                    tl = 0xE0000000u + dl[x & 3];
                else {
                    lw = vdot(n, ld) * rl;
                    lc = vdot(n, cd) * rl;
                    rim = 1.0f + n.z * rl;               /* 0 facing us .. 1 at the edge */
                    lw = lt->w * (0.42f + 0.62f * fm_maxf(lw, 0.0f) + (lw > 0.9f ? (lw - 0.9f) * 3.0f : 0.0f));
                    lc = lt->c * (0.45f + 0.6f * fm_maxf(lc, 0.0f)) + 40.0f * rim * rim;
                    tl = ((uint32_t)(int)(fm_minf(lw, 240.0f) * 256.0f) << 16 | (uint32_t)(int)(fm_minf(lc, 224.0f) * 256.0f)) + dl[x & 3];
                }
                fb[x] = eng.lut[((tl >> 19) & 0x1E00u) | ((tl >> 7) & 0x1C0u) | tx];
            }
        }
    }
}

/* ----------------------------------------------------- shadows and glows --- */
void r3_shadow(const v3 *w, int n)
{
    v3 p[8], nn;
    float det, zx, zy, z0;
    int i, y, step = eng.fast ? 2 : 1;
    for (i = 0; i < n; i++)
        p[i] = view(w[i]);
    if (!outline(p, n))
        return;
    nn = vcross(vsub(p[1], p[0]), vsub(p[2], p[0]));
    det = vdot(p[0], nn);
    if (fm_fabsf(det) < 1e-7f)
        return;
    det = ZK / det;
    zx = nn.x * det / FOCAL;
    zy = -nn.y * det / FOCAL;
    z0 = nn.z * det - zx * CX - zy * CY;
    for (y = step == 2 ? (ry0 + 1) & ~1 : ry0; y < ry1; y += step) {
        uint16_t *fb = eng.fb + y * SCR, *zb = ZROW(y);
        float z = z0 + zx * (float)xl[y] + zy * (float)y;
        for (int x = xl[y]; x < xr[y]; x++, z += zx) {
            int32_t zi = (int32_t)z, e = zi - zb[x], tol = 5 + (zi >> 6);
            uint32_t c;
            if (e < -tol || e > tol || zi > 64000)
                continue;                                /* another surface */
            c = sw(fb[x]);
            c = ((c >> 1) & 0x7BEFu);                    /* (half, and half of that again added: about 0.6) */
            c += (c >> 3) & 0x18E3u;
            fb[x] = sw(c);
            zb[x] = (uint16_t)(zi + tol + 1 + tol);      /* once only */
        }
    }
}

static inline void add_px(uint16_t *p, uint32_t add)
{
    uint32_t c = sw(*p), r = (c >> 11) + (add >> 11), g = ((c >> 5) & 63u) + ((add >> 5) & 63u), b = (c & 31u) + (add & 31u);
    if (r > 31u) r = 31u;
    if (g > 63u) g = 63u;
    if (b > 31u) b = 31u;
    *p = sw(r << 11 | g << 5 | b);
}

int r3_project(v3 w, float *x, float *y)
{
    v3 p = view(w);
    float k;
    if (p.z < NEARZ) {
        *x = p.x;
        *y = p.y;
        return 0;
    }
    k = FOCAL / p.z;
    *x = CX + p.x * k;
    *y = CY - p.y * k;
    return 1;
}

void r3_line(v3 wa, v3 wb, uint32_t add)
{
    v3 a = view(wa), b = view(wb);
    float x, y, z, dx, dy, dz, x1, y1, k, m;
    int n;
    if (a.z < NEARZ && b.z < NEARZ)
        return;
    if (a.z < NEARZ) a = vmad(a, vsub(b, a), (NEARZ - a.z) / (b.z - a.z));
    if (b.z < NEARZ) b = vmad(b, vsub(a, b), (NEARZ - b.z) / (a.z - b.z));
    k = FOCAL / a.z; x = CX + a.x * k; y = CY - a.y * k; z = ZK / a.z;
    k = FOCAL / b.z; x1 = CX + b.x * k; y1 = CY - b.y * k;
    dx = x1 - x; dy = y1 - y; dz = ZK / b.z - z;
    m = fm_maxf(fm_fabsf(dx), fm_fabsf(dy));
    if (m > 4000.0f)
        return;
    n = (int)m + 1;
    k = 1.0f / (float)n;
    dx *= k; dy *= k; dz *= k;
    for (; n >= 0; n--, x += dx, y += dy, z += dz) {
        int xi = (int)(x + 0.5f), yi = (int)(y + 0.5f);
        if (x < 0.0f || y < 0.0f || xi >= SCR || yi >= SCR)
            continue;
        if (eng.fast) yi &= ~1;
        if (yi >= eng.y0 && yi < eng.y1 && z >= (float)ZROW(yi)[xi])
            add_px(&eng.fb[yi * SCR + xi], add);
    }
}

void r3_dot(v3 w, uint32_t add)
{
    float x, y, z = vdot(vsub(w, eng.pos), eng.d);
    int xi, yi;
    if (z < 0.5f || !r3_project(w, &x, &y) || x < 0.0f || y < 0.0f || x >= SCR - 1.0f || y >= SCR - 1.0f)
        return;
    xi = (int)x;
    yi = eng.fast ? (int)y & ~1 : (int)y;
    if (yi >= eng.y0 && yi < eng.y1 && ZK / z > (float)ZROW(yi)[xi]) {
        add_px(&eng.fb[yi * SCR + xi], add);
        if (z < 9.0f) add_px(&eng.fb[yi * SCR + xi + 1], add);
    }
}

void r3_glow(v3 w, float radius, uint32_t add)           /* a soft disc of light over what lies behind it */
{
    float x, y, z = vdot(vsub(w, eng.pos), eng.d), rp;
    int x0, x1, y0, y1, yi, step = eng.fast ? 2 : 1, r2, cx, cy;
    uint32_t zv, r = add >> 11, g = (add >> 5) & 63u, b = add & 31u, inv;
    if (z < 0.6f || !r3_project(w, &x, &y))
        return;
    rp = fm_minf(radius * FOCAL / z, 84.0f);
    if (rp < 2.0f || x < -rp || y < -rp || x > SCR + rp || y > SCR + rp)
        return;
    cx = (int)x, cy = (int)y;
    r2 = (int)(rp * rp);
    inv = 65536u / (uint32_t)r2;
    x0 = cx - (int)rp, x1 = cx + (int)rp + 1, y0 = cy - (int)rp, y1 = cy + (int)rp + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < eng.y0) y0 = eng.y0;
    if (x1 > SCR) x1 = SCR;
    if (y1 > eng.y1) y1 = eng.y1;
    if (step == 2) y0 = (y0 + 1) & ~1;
    zv = (uint32_t)(ZK / (z + radius * 0.3f));
    for (yi = y0; yi < y1; yi += step) {
        uint16_t *fb = eng.fb + yi * SCR, *zb = ZROW(yi);
        for (int xi = x0; xi < x1; xi++) {
            int d2 = (xi - cx) * (xi - cx) + (yi - cy) * (yi - cy);
            uint32_t f, dd;
            if (d2 >= r2 || zb[xi] > zv + (zv >> 4))
                continue;
            f = 256u - ((uint32_t)d2 * inv >> 8);
            f = f * f >> 8;                              /* 0..256 */
            dd = (DITH[yi >> (step - 1) & 3][xi & 3] >> 24) * 16u;
            add_px(&fb[xi], ((r * f + dd) >> 8) << 11 | ((g * f + dd) >> 8) << 5 | ((b * f + dd) >> 8));
        }
    }
}
