/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: loose things and the web. Things are upright boxes with weight (the wool a ball) that fall, stack and are
 * dragged; a thread holds a thing to the spider or to a fixed point, slack or taut. Part of app.c, after the game's state. */
enum { L_WOOL, L_BLOCK, L_KEY, L_BOOK };
#define NTHREAD 6                        /* tied at once; the oldest goes first */
typedef struct {
    v3 p, v, e;                          /* the middle, its speed, half its size */
    float mass, still;                   /* over 5: too heavy to move; how long it has lain still */
    v3 bx, bz;                           /* how it is turned (the wool rolls, the key points) */
    uint8_t ground, shut;                /* on something; done with */
    light_t lt;
} loose_t;
static loose_t lo[NLOOSE];
typedef struct { v3 at; int obj; float len; uint8_t on, taut; } thread_t;
static thread_t tied[NTHREAD], held;     /* held.on: a thread from the spider to held.obj */
static int ntied, aim_obj;               /* the newest tied one is the last; what the web would catch, -1 nothing */
static float over;                       /* how far the held thing lags past its thread */
#define KEYHOLE v3_(0.8f, 9.4f, 24.1f)

static void light_on(v3 p, int surf, light_t *l, float k);
static const uint8_t *skin(int i);

static void loose_box(int i)
{
    float *b = lbox[i];
    b[0] = lo[i].p.x - lo[i].e.x; b[1] = lo[i].p.y - lo[i].e.y; b[2] = lo[i].p.z - lo[i].e.z;
    b[3] = lo[i].p.x + lo[i].e.x; b[4] = lo[i].p.y + lo[i].e.y; b[5] = lo[i].p.z + lo[i].e.z;
}

static void loose_place(void)
{
    static const struct { float x, y, z, ex, ey, ez, m; } S[NLOOSE] = {
        {21.5f, 0.9f, 18.5f, 0.65f, 0.65f, 0.65f, 0.6f}, {30.0f, 1.1f, 15.5f, 0.85f, 0.85f, 0.85f, 1.6f},
        {13.6f, 7.8f, 9.4f, 0.42f, 0.2f, 0.42f, 1.0f}, {9.5f, 0.5f, 31.0f, 1.6f, 0.45f, 1.2f, 9.0f}};
    for (int i = 0; i < NLOOSE; i++) {
        lo[i].p = v3_(S[i].x, S[i].y, S[i].z);
        lo[i].e = v3_(S[i].ex, S[i].ey, S[i].ez);
        lo[i].v = v3_(0, 0, 0);
        lo[i].mass = S[i].m;
        lo[i].still = 0.0f;
        lo[i].ground = lo[i].shut = 0;
        lo[i].bx = v3_(1, 0, 0);
        lo[i].bz = v3_(0, 0, 1);
        loose_box(i);
    }
    nlbox = NLOOSE;
    ntied = 0;
    held.on = 0;
    aim_obj = -1;
    over = 0.0f;
}

/* a thing out of whatever box it is in, the shortest way */
static void push_out(loose_t *o, const float *b, float share)
{
    float c[3], e[3], d[3], v[3], best = 1e9f;
    int k, bk = 0;
    c[0] = o->p.x; c[1] = o->p.y; c[2] = o->p.z;
    e[0] = o->e.x; e[1] = o->e.y; e[2] = o->e.z;
    v[0] = o->v.x; v[1] = o->v.y; v[2] = o->v.z;
    for (k = 0; k < 3; k++) {
        float up = b[k + 3] + e[k] - c[k], dn = c[k] - (b[k] - e[k]);
        if (up <= 0.0f || dn <= 0.0f)
            return;
        d[k] = up < dn ? up : -dn;
        if (fm_fabsf(d[k]) < best) { best = fm_fabsf(d[k]); bk = k; }
    }
    c[bk] += d[bk] * share;
    if (v[bk] * d[bk] < 0.0f) {
        if (bk == 1 && d[1] > 0.0f) {
            if (v[1] < -5.0f) snd(SND_NOISE, o->mass > 5.0f ? 260.0f : 700.0f, fm_minf(0.35f, -v[1] * 0.02f), 45.0f, 0.0f);
            v[1] = v[1] < -4.0f ? -v[1] * 0.25f : 0.0f;
        } else
            v[bk] *= -0.2f;
    }
    if (bk == 1 && d[1] > 0.0f) o->ground = 1;
    o->p = v3_(c[0], c[1], c[2]);
    o->v = v3_(v[0], v[1], v[2]);
}

/* a thread pulls the thing at its end back within its length */
static void pull(thread_t *t, v3 from, float dt)
{
    loose_t *o = &lo[t->obj];
    v3 d = vsub(from, o->p);
    float l = len(d), x = l - t->len, vn, want;
    t->taut = x > -0.05f;
    if (x <= 0.0f || o->mass > 5.0f)
        return;
    d = vmul(d, 1.0f / l);
    vn = vdot(o->v, d);
    want = fm_minf(x * 14.0f, 15.0f);
    if (vn < want) o->v = vmad(o->v, d, want - vn);
    (void)dt;
    o->still = 0.0f;
}

static v3 spinner(void) { return vmad(vmad(spid.vp, spid.vf, -0.9f), spid.vn, 0.5f); }   /* where its thread comes from */

static void loose_step(float dt)
{
    int i, j, s;
    v3 hand = vmad(spid.p, spid.n, 0.5f), was[NLOOSE];
    float h = dt * (1.0f / 3.0f);
    for (i = 0; i < NLOOSE; i++) was[i] = lo[i].p;
    if (held.on && spid.mode != M_WALK) held.len = fm_maxf(held.len, len(vsub(hand, lo[held.obj].p)));   /* it pays out in the air */
    for (s = 0; s < 3; s++)
        for (i = 0; i < NLOOSE; i++) {
            loose_t *o = &lo[i];
            float drag;
            int tight = 0;
            for (j = 0; j < ntied; j++) if (tied[j].obj == i) { pull(&tied[j], tied[j].at, h); tight |= tied[j].taut; }
            if (held.on && held.obj == i) { pull(&held, hand, h); tight |= held.taut; }
            if (o->still > 0.6f)
                continue;                                /* asleep: nothing to work out */
            o->v.y -= 21.0f * h;
            drag = o->ground ? 1.0f - (tight ? 3.0f : 7.0f) * h : 1.0f - 0.45f * h;
            o->v.x *= drag;
            o->v.z *= drag;
            o->p = vmad(o->p, o->v, h);
            o->ground = 0;
            for (j = 0; j < NBOX; j++)
                if (!(BOXES[j].flags & BF_GHOST)) push_out(o, bx[j], 1.0f);
            for (j = 0; j < NLOOSE; j++)
                if (j != i) {
                    push_out(o, lbox[j], 1.0f);
                    if (lo[j].still > 0.6f && len(vsub(lo[j].p, o->p)) < 2.6f && vdot(o->v, o->v) > 4.0f) lo[j].still = 0.0f;
                }
            {                                            /* the room */
                static const float R3[3] = {RX * 0.1f, RY * 0.1f, RZ * 0.1f};
                float b[6];
                for (j = 0; j < 6; j++) {
                    int k = j >> 1, m;
                    for (m = 0; m < 3; m++) { b[m] = -9.0f; b[m + 3] = 99.0f; }
                    if (j & 1) b[k] = R3[k]; else b[k + 3] = 0.0f;
                    push_out(o, b, 1.0f);
                }
            }
            loose_box(i);
        }
    for (i = 0; i < NLOOSE; i++) {
        loose_t *o = &lo[i];
        v3 m = vsub(o->p, was[i]);
        float q = vdot(m, m);
        int tight = held.on && held.obj == i && held.taut;
        for (j = 0; j < ntied; j++) tight |= tied[j].obj == i && tied[j].taut;
        if (o->ground && q < 1e-5f && !tight) o->still += dt; else if (q > 4e-5f) o->still = 0.0f;
        if (spid.mode == M_WALK && spid.surf == -2 - i) {       /* the spider rides on it */
            spid.p = vadd(spid.p, m);
            keep_in();
            spid.vp = vadd(spid.vp, m);
            for (j = 0; j < NLEG; j++) { spid.ft[j].at = vadd(spid.ft[j].at, m); spid.ft[j].from = vadd(spid.ft[j].from, m); spid.ft[j].to = vadd(spid.ft[j].to, m); }
        }
        if (i == L_WOOL && o->ground && q > 1e-6f) {           /* it rolls */
            v3 w = vmul(v3_(m.z, 0.0f, -m.x), 1.0f / o->e.x);
            o->bx = unit(vadd(o->bx, vcross(w, o->bx)));
            o->bz = vadd(o->bz, vcross(w, o->bz));
            o->bz = unit(vmad(o->bz, o->bx, -vdot(o->bz, o->bx)));
        }
        if (i == L_KEY) {                                      /* it hangs by its ring, or lies the way it was pulled */
            v3 a = o->bz;
            for (j = 0; j < ntied; j++) if (tied[j].obj == i && tied[j].taut && !o->ground) a = unit(vsub(o->p, tied[j].at));
            if (held.on && held.obj == i && held.taut) a = unit(vsub(o->p, hand));
            if (o->ground) a = vmad(a, v3_(0, 1, 0), -a.y);
            if (vdot(a, a) < 0.01f) a = v3_(0, 0, 1);
            o->bz = unit(lerp(o->bz, a, fm_minf(1.0f, dt * 9.0f)));
        }
    }
    over = held.on ? fm_maxf(0.0f, len(vsub(hand, lo[held.obj].p)) - held.len) : 0.0f;
    if (held.on && lo[held.obj].mass > 5.0f && over > 0.0f) held.len += over;         /* a heavy thing stays; the thread pays out */
}

/* what the web would catch: the thing nearest the middle of the look, in plain sight */
static void aim_things(void)
{
    v3 o = vmad(spid.p, spid.n, 0.5f), look = unit(vmad(eng.d, eng.u, 0.2f));
    float best = 0.90f;
    aim_obj = -1;
    if (held.on || spid.mode != M_WALK)
        return;
    for (int i = 0; i < NLOOSE; i++) {
        v3 d = vsub(lo[i].p, o), c = vsub(lo[i].p, eng.pos);
        float l = len(d), a = vdot(c, look) * fm_rsqrtf(vdot(c, c) + 1e-6f);
        hit_t h;
        if (lo[i].shut || l > 26.0f || l < 0.3f) continue;
        if (l < 3.0f) a += 0.06f;                              /* close by: easier still */
        if (a <= best) continue;
        if (ray(o, vmul(d, 1.0f / l), l, &h) && h.surf != -2 - i && h.t < l - lo[i].e.x) continue;
        best = a;
        aim_obj = i;
    }
}

static void grab(int i)
{
    held.on = 1;
    held.obj = i;
    held.taut = 0;
    held.len = fm_maxf(1.6f, len(vsub(lo[i].p, vmad(spid.p, spid.n, 0.5f))));
    lo[i].still = 0.0f;
    g.did |= DID_GRAB;
    snd(SND_TRI, 620.0f, 0.16f, 90.0f, 3000.0f);
}

static void tie(v3 at)                   /* the spider's end of the thread, fixed there */
{
    if (ntied == NTHREAD) {
        for (int i = 1; i < NTHREAD; i++) tied[i - 1] = tied[i];
        ntied--;
    }
    tied[ntied].at = at;
    tied[ntied].obj = held.obj;
    tied[ntied].len = len(vsub(at, lo[held.obj].p)) + 0.1f;
    tied[ntied].on = 1;
    tied[ntied++].taut = 0;
    lo[held.obj].still = 0.0f;
    held.on = 0;
    g.did |= DID_TIE;
    snd(SND_SINE, 440.0f, 0.2f, 60.0f, 0.0f);
    snd(SND_SINE, 660.0f, 0.16f, 110.0f, 0.0f);
}

static void cut(void)
{
    if (held.on) held.on = 0;
    else if (ntied) {
        lo[tied[--ntied].obj].still = 0.0f;
        g.did |= DID_CUT;
    } else
        return;
    snd(SND_NOISE, 6500.0f, 0.22f, 14.0f, 0.0f);
    snd(SND_TRI, 1300.0f, 0.12f, 40.0f, -9000.0f);
}

static void zip_to(v3 at);
static void reel(int32_t d)              /* the knob: clockwise winds in */
{
    thread_t *t = held.on ? &held : ntied ? &tied[ntied - 1] : 0;
    if (!t)
        return;
    if (lo[t->obj].mass > 5.0f) {
        if (d > 0 && held.on) {                                /* it won't come to the spider, so the spider goes to it */
            v3 at = lo[t->obj].p;
            at.y += lo[t->obj].e.y;
            held.on = 0;
            zip_to(at);
        } else if (d > 0) app_say("TOO HEAVY", "TRY SOMETHING LIGHTER");
        return;
    }
    if (d > 0 && t->taut && t == &held && over > 2.5f) return;  /* caught on something */
    t->len = fm_clampf(t->len - (float)d * 0.4f, t == &held ? 1.6f : 0.8f, 34.0f);
    lo[t->obj].still = 0.0f;
    snd(SND_NOISE, d > 0 ? 3800.0f : 2600.0f, 0.07f, 7.0f, 0.0f);
}

/* ------------------------------------------------------------------ drawing --- */
static void loose_faces(void)            /* the block and the book: faces at the end of the room's own */
{
    static const uint8_t THING[2] = {L_BLOCK, L_BOOK};
    int k, f, n = nquads;
    for (k = 0; k < 2; k++) {
        const loose_t *o = &lo[THING[k]];
        uint16_t lux;
        for (f = 0; f < 6; f++) {
            int an = f >> 1, pos = f & 1, au = FACE_U[an], av = FACE_V[an];
            face_t *q = &quads[n++];
            float w, c, dw, dc;
            v3 nn = v3_(an == 0 ? (pos ? 1.0f : -1.0f) : 0, an == 1 ? (pos ? 1.0f : -1.0f) : 0, an == 2 ? (pos ? 1.0f : -1.0f) : 0);
            const float *b = lbox[THING[k]];
            q->o[0] = b[0]; q->o[1] = b[1]; q->o[2] = b[2];
            q->o[an] = b[pos ? an + 3 : an];
            q->a = b[au + 3] - b[au]; q->b = b[av + 3] - b[av];
            q->au = (uint8_t)au; q->av = (uint8_t)av; q->an = (uint8_t)an; q->neg = (uint8_t)!pos;
            q->flags = 0;
            q->u0 = 0.2f; q->su = 63.0f; q->v0 = 63.2f; q->sv = -63.0f;
            q->tex = THING[k] == L_BLOCK ? T_TOY : an == 1 ? T_COVER : T_PLASTER;
            if (an == 0 && !pos && THING[k] == L_BOOK) q->tex = T_COVER;
            dw = fm_maxf(vdot(nn, o->lt.wd), 0.0f);
            dc = fm_maxf(vdot(nn, o->lt.cd), 0.0f);
            w = fm_minf(o->lt.w * (0.45f + 0.65f * dw), 240.0f);
            c = fm_minf(o->lt.c * (0.5f + 0.6f * dc), 224.0f);
            lux = (uint16_t)((uint32_t)(int)w << 8 | (uint32_t)(int)c);
            q->lm = (uint16_t)(ASSET_LUX + (uint32_t)(k * 6 + f) * 4u);
            q->lw = q->lh = 2;
            lightmap[q->lm] = lightmap[q->lm + 1] = lightmap[q->lm + 2] = lightmap[q->lm + 3] = lux;
        }
    }
    r3_look(quads, n);
}

static void silk(v3 a, v3 b, float slack, uint32_t c)          /* a thread, sagging as far as it is loose */
{
    float l = len(vsub(b, a)), sag = slack <= 0.02f ? 0.0f : fm_minf(fm_sqrtf(slack * l) * 0.55f, 3.0f);
    v3 q = a;
    int i, n = sag > 0.0f ? 8 : 1;
    for (i = 1; i <= n; i++) {
        float t = (float)i / (float)n;
        v3 p = lerp(a, b, t);
        p.y -= sag * 4.0f * t * (1.0f - t);
        if (p.y < 0.05f) p.y = 0.05f;
        r3_line(q, p, c);
        q = p;
    }
}

static v3 knot(int i)                    /* where a thread meets a thing */
{
    return i == L_KEY ? vmad(lo[i].p, lo[i].bz, -0.42f) : vadd(lo[i].p, v3_(0, lo[i].e.y * 0.9f, 0));
}

static void loose_draw(void)
{
    int i, j;
    loose_t *o = &lo[L_WOOL];
    v3 y = vcross(o->bz, o->bx), k, s, f;
    r3_ellipsoid(o->p, vmul(o->bx, 0.67f), vmul(y, 0.67f), vmul(o->bz, 0.67f), skin(S_WOOL), 1, &o->lt);
    o = &lo[L_KEY];
    f = o->bz;                                                 /* the ring, the stem, two teeth */
    s = vcross(f, fm_fabsf(f.y) > 0.8f ? v3_(0, 0, 1) : v3_(0, 1, 0));
    s = unit(s);
    k = vcross(f, s);
    for (i = 0; i < 8; i++) {
        float a = (float)i * 0.7854f, c = fm_cosf(a), n = fm_sinf(a);
        v3 r = vadd(vmul(f, c), vmul(s, n)), t = vadd(vmul(f, -n), vmul(s, c));
        r3_ellipsoid(vadd(vmad(o->p, f, -0.28f), vmul(r, 0.23f)), vmul(r, 0.062f), vmul(k, 0.062f), vmul(t, 0.115f), skin(S_GOLD), 0, &o->lt);
    }
    r3_ellipsoid(vmad(o->p, f, 0.42f), vmul(s, 0.07f), vmul(k, 0.07f), vmul(f, 0.52f), skin(S_GOLD), 0, &o->lt);
    for (i = 0; i < 2; i++)
        r3_ellipsoid(vmad(vmad(o->p, f, 0.62f + 0.2f * (float)i), s, 0.14f), vmul(f, 0.06f), vmul(k, 0.05f), vmul(s, 0.16f), skin(S_GOLD), 0, &o->lt);
    for (i = 0; i < NLOOSE; i++) {                             /* each one's shadow, straight below */
        static const float C8[8] = {1, 0.707f, 0, -0.707f, -1, -0.707f, 0, 0.707f};
        hit_t h;
        v3 p[8];
        o = &lo[i];
        ray_skip = i;
        if (ray(o->p, v3_(0, -1, 0), 30.0f, &h) && h.n.y > 0.9f) {
            float r = 1.12f + 0.02f * h.t;
            h.p.y += 0.004f;
            for (j = 0; j < 8; j++) {
                float c = C8[j] * r, n = C8[(j + 6) & 7] * r;
                if (i == L_BLOCK || i == L_BOOK) { c = fm_clampf(c * 1.42f, -r, r); n = fm_clampf(n * 1.42f, -r, r); }
                p[j] = vadd(h.p, v3_(c * o->e.x, 0, n * o->e.z));
            }
            r3_shadow(p, 8);
        }
        ray_skip = -1;
    }
    for (i = 0; i < ntied; i++)
        silk(tied[i].at, knot(tied[i].obj), tied[i].len - len(vsub(tied[i].at, lo[tied[i].obj].p)), ADD(112, 120, 144));
    if (held.on)
        silk(spinner(), knot(held.obj), held.len - len(vsub(spid.p, lo[held.obj].p)), ADD(144, 152, 176));
}
