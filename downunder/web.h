/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER: loose things and the web. Things are upright boxes with weight (the wool a ball) that fall, stack and are
 * dragged; a thread holds a thing to the spider or to a fixed point, slack or taut. Part of app.c, after the game's state. */
enum { L_WOOL, L_BLOCK, L_KEY, L_BOOK, L_PAN, L_ONION, L_MUG, L_IRON };          /* four to a room to begin with */
#define NOTHING 255
#define NNATIVE 4                        /* (the other places are for what the spider brings) */
#define NTHREAD 6                        /* tied at once; the oldest goes first */
typedef struct {
    v3 p, v, e;                          /* the middle, its speed, half its size */
    float mass, still;                   /* over 5: too heavy to move; how long it has lain still */
    v3 bx, bz;                           /* how it is turned (the wool rolls, the key points) */
    uint8_t ground, shut, what;          /* on something; out of the game; L_* */
    light_t lt;
} loose_t;
static loose_t lo[NLOOSE];
static int kind(int i) { return i < NLOOSE ? lo[i].what : NOTHING; }
static int find(int what) { for (int i = 0; i < NLOOSE; i++) if (lo[i].what == what) return i; return -1; }
typedef struct { v3 at; int obj; float len; uint8_t on, taut; } thread_t;
static thread_t tied[NTHREAD], held;     /* held.on: a thread from the spider to held.obj */
static int ntied, aim_obj;               /* the newest tied one is the last; what the web would catch, -1 nothing */
static float over;                       /* how far the held thing lags past its thread */
#define KEYHOLE v3_(0.8f, 9.4f, 24.1f)   /* the library door's */
#define HANDLE v3_(8.35f, 9.75f, 21.6f)  /* the refrigerator's: where a thread sits on it */

/* what is fixed but can be pulled: a thread's obj from NLOOSE up. Two to a room */
enum { F_CORD, F_HAND, F_KETTLE, F_CHAIN };
#define NTHING (NLOOSE + 2)
#define NOTE v3_(10.9f, 7.65f, 8.3f)     /* the scrap of paper on the desk */
#define DIAL v3_(25.0f, 17.0f, 36.1f)
static int fix_of(int i) { return room * 2 + i - NLOOSE; }
static v3 fix_at(int f)
{
    float a = g.clock * (6.2831853f / 60.0f);
    switch (f) {
    case F_CORD: return v3_(9.7f, 8.2f, 7.7f);
    case F_HAND: return vadd(DIAL, v3_(1.55f * fm_sinf(a), 1.55f * fm_cosf(a), -0.1f));
    case F_KETTLE: return v3_(20.4f, 13.05f, 36.0f);
    default: return v3_(26.7f, 9.25f, 2.6f);
    }
}
static int fix_live(int f) { return f == F_CORD || (f == F_HAND && !case_st) || (f == F_KETTLE && g.fire) || (f == F_CHAIN && !g.drain); }
static v3 thing_at(int i) { return i < NLOOSE ? lo[i].p : fix_at(fix_of(i)); }
static float thing_r(int i) { return i < NLOOSE ? lo[i].e.x : 0.45f; }
static float thing_mass(int i) { return i < NLOOSE ? lo[i].mass : 0.0f; }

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
    static const struct { float x, y, z, ex, ey, ez, m; } S[NROOM * NNATIVE] = {
        {21.5f, 0.9f, 18.5f, 0.65f, 0.65f, 0.65f, 0.6f}, {30.0f, 1.1f, 15.5f, 0.85f, 0.85f, 0.85f, 1.6f},
        {13.6f, 7.8f, 9.4f, 0.42f, 0.2f, 0.42f, 1.0f}, {9.5f, 0.5f, 31.0f, 1.6f, 0.45f, 1.2f, 9.0f},
        {27.4f, 10.1f, 35.6f, 0.8f, 0.3f, 0.8f, 2.0f}, {25.0f, 8.8f, 18.0f, 0.55f, 0.55f, 0.55f, 1.0f}, {22.8f, 6.6f, 3.6f, 0.42f, 0.5f, 0.42f, 1.2f}, {17.0f, 0.8f, 28.0f, 0.75f, 0.75f, 0.75f, 9.0f}};
    for (int i = 0; i < NLOOSE; i++) {
        int k = room * NNATIVE + i;
        if (i >= NNATIVE) {
            lo[i].what = NOTHING;
            lo[i].shut = 1;
            for (k = 0; k < 6; k++) lbox[i][k] = -60.0f + (float)(k / 3);
            continue;
        }
        lo[i].what = (uint8_t)k;
        lo[i].p = v3_(S[k].x, S[k].y, S[k].z);
        lo[i].e = v3_(S[k].ex, S[k].ey, S[k].ez);
        lo[i].v = v3_(0, 0, 0);
        lo[i].mass = S[k].m;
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
    if (held.on && spid.mode != M_WALK && held.obj < NLOOSE) held.len = fm_maxf(held.len, len(vsub(hand, lo[held.obj].p)));   /* it pays out in the air */
    for (s = 0; s < 3; s++)
        for (i = 0; i < NLOOSE; i++) {
            loose_t *o = &lo[i];
            float drag;
            int tight = 0;
            for (j = 0; j < ntied; j++) if (tied[j].obj == i) { pull(&tied[j], tied[j].at, h); tight |= tied[j].taut; }
            if (held.on && held.obj == i) { pull(&held, hand, h); tight |= held.taut; }
            if (o->still > 0.6f || o->shut)
                continue;                                /* asleep: nothing to work out */
            o->v.y -= 21.0f * h;
            drag = o->ground ? 1.0f - (tight ? 3.0f : 7.0f) * h : 1.0f - 0.45f * h;
            o->v.x *= drag;
            o->v.z *= drag;
            o->p = vmad(o->p, o->v, h);
            o->ground = 0;
            for (j = 0; j < NBOX; j++)
                if (!(BOXES[j].flags & BF_GHOST)) push_out(o, bx[j], 1.0f);
            if (room == 1) {                             /* the kettle is a box to them */
                float b[6];
                v3 c = BALL(0);
                b[0] = c.x - 1.2f; b[1] = c.y - 1.2f; b[2] = c.z - 1.2f; b[3] = c.x + 1.2f; b[4] = c.y + 1.2f; b[5] = c.z + 1.2f;
                push_out(o, b, 1.0f);
            }
            for (j = 0; j < NLOOSE; j++)
                if (j != i && !lo[j].shut) {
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
        if ((kind(i) == L_WOOL || kind(i) == L_ONION) && o->ground && q > 1e-6f) {           /* it rolls */
            v3 w = vmul(v3_(m.z, 0.0f, -m.x), 1.0f / o->e.x);
            o->bx = unit(vadd(o->bx, vcross(w, o->bx)));
            o->bz = vadd(o->bz, vcross(w, o->bz));
            o->bz = unit(vmad(o->bz, o->bx, -vdot(o->bz, o->bx)));
        }
        if (kind(i) == L_KEY || kind(i) == L_PAN) {                                      /* it hangs by its ring, or lies the way it was pulled */
            v3 a = o->bz;
            for (j = 0; j < ntied; j++) if (tied[j].obj == i && tied[j].taut && !o->ground) a = unit(vsub(o->p, tied[j].at));
            if (held.on && held.obj == i && held.taut) a = unit(vsub(o->p, hand));
            if (o->ground) a = vmad(a, v3_(0, 1, 0), -a.y);
            if (vdot(a, a) < 0.01f) a = v3_(0, 0, 1);
            o->bz = unit(lerp(o->bz, a, fm_minf(1.0f, dt * 9.0f)));
        }
    }
    over = held.on ? fm_maxf(0.0f, len(vsub(hand, thing_at(held.obj))) - held.len) : 0.0f;
    if (held.on && thing_mass(held.obj) > 5.0f && over > 0.0f) held.len += over;         /* a heavy thing stays; the thread pays out */
}

/* what the web would catch: the thing nearest the middle of the look, in plain sight */
static void aim_things(void)
{
    v3 o = vmad(spid.p, spid.n, 0.5f), look = unit(vmad(eng.d, eng.u, 0.2f));
    float best = 0.90f;
    aim_obj = -1;
    if (held.on || spid.mode != M_WALK)
        return;
    for (int i = 0; i < NTHING; i++) {
        v3 at = thing_at(i), d = vsub(at, o), c = vsub(at, eng.pos);
        float l = len(d), a = vdot(c, look) * fm_rsqrtf(vdot(c, c) + 1e-6f);
        hit_t h;
        if ((i < NLOOSE ? lo[i].shut != 0 : !fix_live(fix_of(i))) || l > 26.0f || l < 0.3f) continue;
        if (l < 3.0f) a += 0.06f;                              /* close by: easier still */
        if (a <= best) continue;
        if (ray(o, vmul(d, 1.0f / l), l, &h) && (i >= NLOOSE || h.surf != -2 - i) && h.t < l - thing_r(i)) continue;
        best = a;
        aim_obj = i;
    }
}

/* a thing done with: out of the way of everything */
static void put_by(int i)
{
    int j, n = 0;
    lo[i].shut = 1;
    for (j = 0; j < 6; j++) lbox[i][j] = -60.0f + (float)(j / 3);
    if (held.on && held.obj == i) held.on = 0;
    for (j = 0; j < ntied; j++) if (tied[j].obj != i) tied[n++] = tied[j];
    ntied = n;
}

/* what hangs from the refrigerator's lever, clear of the floor */
static float load_on_handle(void)
{
    float w = 0.0f;
    for (int i = 0; i < NLOOSE; i++)
        for (int j = 0; j < ntied; j++)
            if (tied[j].obj == i && len(vsub(tied[j].at, HANDLE)) < 0.5f && lo[i].p.y - lo[i].e.y > 0.25f) { w += lo[i].mass; break; }
    return w;
}

static void grab(int i)
{
    held.on = 1;
    held.obj = i;
    held.taut = 0;
    held.len = fm_maxf(i < NLOOSE ? 1.6f : 0.3f, len(vsub(thing_at(i), vmad(spid.p, spid.n, 0.5f))));
    if (i < NLOOSE) { lo[i].still = 0.0f; g.did |= DID_GRAB; }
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
    if (t->obj >= NLOOSE) {                                    /* something fixed: the hand turns, the rest are pulled */
        if (fix_of(t->obj) == F_HAND) {
            float was = g.clock;
            g.clock += (float)d * 10.0f;
            if (g.clock >= 720.0f) g.clock -= 720.0f;
            if (g.clock < 0.0f) g.clock += 720.0f;
            snd(SND_TRI, 1500.0f, 0.1f, 8.0f, 0.0f);
            if ((int)(was / 60.0f) != (int)(g.clock / 60.0f)) snd(SND_SINE, 330.0f, 0.25f, 500.0f, 0.0f);
        } else if (over < 2.0f) {
            t->len = fm_clampf(t->len - (float)d * 0.4f, 0.3f, 34.0f);
            snd(SND_NOISE, d > 0 ? 3800.0f : 2600.0f, 0.07f, 7.0f, 0.0f);
        }
        return;
    }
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
/* the room's faces, and at their end those of its loose boxes and of what shows through the doorway */
static void loose_faces(void)
{
    int k, f, n = nquads, lm = (ASSET_LUX + 1) & ~1;
    for (k = 0; k < NLOOSE; k++) {
        const loose_t *o = &lo[k];
        int what = kind(k);
        if (what != L_BLOCK && what != L_BOOK && what != L_IRON)
            continue;
        for (f = 0; f < 6; f++) {
            int an = f >> 1, pos = f & 1, au = FACE_U[an], av = FACE_V[an], t;
            face_t *q = &quads[n++];
            float w, c, s = pos ? 1.0f : -1.0f;
            v3 nn = v3_(an == 0 ? s : 0, an == 1 ? s : 0, an == 2 ? s : 0);
            const float *b = lbox[k];
            uint16_t lux;
            q->o[0] = b[0]; q->o[1] = b[1]; q->o[2] = b[2];
            q->o[an] = b[pos ? an + 3 : an];
            q->a = b[au + 3] - b[au]; q->b = b[av + 3] - b[av];
            q->au = (uint8_t)au; q->av = (uint8_t)av; q->an = (uint8_t)an; q->neg = (uint8_t)!pos;
            q->flags = 0;
            q->u0 = 0.2f; q->su = 63.0f; q->v0 = 63.2f; q->sv = -63.0f;
            t = what == L_BLOCK ? T_TOY : what == L_IRON ? T_IRON : an == 1 || (an == 0 && !pos) ? T_COVER : T_PLASTER;
            q->tex = (uint8_t)slot_of(t);
            w = fm_minf(o->lt.w * (0.45f + 0.65f * fm_maxf(vdot(nn, o->lt.wd), 0.0f)), 240.0f);
            c = fm_minf(o->lt.c * (0.5f + 0.6f * fm_maxf(vdot(nn, o->lt.cd), 0.0f)), 224.0f);
            lux = (uint16_t)((uint32_t)(int)w << 8 | (uint32_t)(int)c);
            q->lm = (uint16_t)lm;
            q->lw = q->lh = 2;
            lightmap[lm] = lightmap[lm + 1] = lightmap[lm + 2] = lightmap[lm + 3] = lux;
            lm += 4;
        }
    }
    if (room == 1 || leaf_a > 0.0f) {                          /* the other room, seen from this one */
        face_t *q = &quads[n++];
        q->o[0] = room == 1 ? 51.7f : 0.29f; q->o[1] = 0.0f; q->o[2] = 17.0f;
        q->a = 8.0f; q->b = 19.0f;
        q->au = 2; q->av = 1; q->an = 0; q->neg = (uint8_t)(room == 1);
        q->flags = QF_BRIGHT;
        q->u0 = 0.2f; q->su = 63.0f; q->v0 = 63.2f; q->sv = -63.0f;
        q->tex = (uint8_t)slot_of(room == 1 ? T_VIEWL : T_VIEWK);
        q->lm = 0;
        q->lw = q->lh = 2;
    }
    if (room == 1 && g.water > 0.02f) {                        /* the sink's water */
        face_t *q = &quads[n++];
        light_t l;
        l.w = l.c = 0.0f;
        light_on(v3_(22.0f, 9.0f, 3.3f), -1, &l, 1.0f);
        q->o[0] = 18.2f; q->o[1] = water_y(); q->o[2] = 0.8f;
        q->a = 7.6f; q->b = 5.0f;
        q->au = 0; q->av = 2; q->an = 1; q->neg = 0;
        q->flags = 0;
        q->u0 = 20.0f + 5.0f * fm_sinf(g.t * 0.6f); q->su = 90.0f; q->v0 = 20.0f + 5.0f * fm_cosf(g.t * 0.5f); q->sv = 60.0f;
        q->tex = (uint8_t)slot_of(T_WATER);
        q->lm = (uint16_t)lm;
        q->lw = q->lh = 2;
        lightmap[lm] = lightmap[lm + 1] = lightmap[lm + 2] = lightmap[lm + 3] = (uint16_t)((uint32_t)(int)(l.w * 0.8f) << 8 | 170u);
    }
    r3_look(quads, n);
}

/* a point (or with turn a direction) of what opens, as far as it is open. h: 0 the door, 2 the clock's case */
static v3 swing(v3 p, int turn, int h)
{
    float a = (h ? case_a : leaf_a) * 1.5708f, c = fm_cosf(a), s = fm_sinf(a), hx = turn ? 0.0f : ROOMS[room].hinge[h], hz = turn ? 0.0f : ROOMS[room].hinge[h + 1], x = p.x - hx, z = p.z - hz;
    return v3_(hx + x * c + z * s, p.y, hz - x * s + z * c);
}

static void leaf_draw(void)
{
    static const v3 AX[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int part = 0;
    for (int i = 0; i < NBOX; i++) {
        int h = BOXES[i].flags & BF_CASE ? 2 : 0;
        if (!(BOXES[i].flags & (BF_LEAF | BF_CASE)))
            continue;
        for (int f = 0; f < 6; f++) {
            const face_t *q;
            v3 o, a, b;
            if (surf_quad[i * 6 + f] < 0) continue;
            q = &quads[surf_quad[i * 6 + f]];
            o = v3_(q->o[0], q->o[1], q->o[2]);
            if (part == 1 && room == 1) o.y -= g.sag;                          /* the lever gives under a load */
            a = swing(vmul(AX[q->au], q->a), 1, h);
            b = swing(vmul(AX[q->av], q->b), 1, h);
            r3_panel(q, swing(o, 0, h), a, b, room == 0 && !h ? 0 : (q->an == 2) != q->neg ? 1 : -1);
        }
        part++;
    }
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
    if (i >= NLOOSE) return thing_at(i);
    if (kind(i) == L_PAN) return vmad(lo[i].p, lo[i].bz, -1.65f);
    return kind(i) == L_KEY ? vmad(lo[i].p, lo[i].bz, -0.42f) : vadd(lo[i].p, v3_(0, lo[i].e.y * 0.9f, 0));
}

static void draw_ball(const loose_t *o, const uint8_t *t)
{
    float r = o->e.x + 0.02f;
    r3_ellipsoid(o->p, vmul(o->bx, r), vmul(vcross(o->bz, o->bx), r), vmul(o->bz, r), t, 1, &o->lt);
}
static void draw_key(const loose_t *o)
{
    v3 f = o->bz, s = unit(vcross(f, fm_fabsf(f.y) > 0.8f ? v3_(0, 0, 1) : v3_(0, 1, 0))), k = vcross(f, s);
    int i;
    for (i = 0; i < 8; i++) {                                  /* the ring, the stem, two teeth */
        float a = (float)i * 0.7854f, c = fm_cosf(a), n = fm_sinf(a);
        v3 r = vadd(vmul(f, c), vmul(s, n)), t = vadd(vmul(f, -n), vmul(s, c));
        r3_ellipsoid(vadd(vmad(o->p, f, -0.28f), vmul(r, 0.23f)), vmul(r, 0.062f), vmul(k, 0.062f), vmul(t, 0.115f), skin(S_GOLD), 0, &o->lt);
    }
    r3_ellipsoid(vmad(o->p, f, 0.42f), vmul(s, 0.07f), vmul(k, 0.07f), vmul(f, 0.52f), skin(S_GOLD), 0, &o->lt);
    for (i = 0; i < 2; i++)
        r3_ellipsoid(vmad(vmad(o->p, f, 0.62f + 0.2f * (float)i), s, 0.14f), vmul(f, 0.06f), vmul(k, 0.05f), vmul(s, 0.16f), skin(S_GOLD), 0, &o->lt);
}
static void draw_pan(const loose_t *o)   /* a copper pan, its handle back along the thread */
{
    v3 f = o->bz, s = unit(vcross(f, fm_fabsf(f.y) > 0.8f ? v3_(1, 0, 0) : v3_(0, 1, 0))), k = vcross(f, s);
    r3_ellipsoid(o->p, vmul(s, 0.82f), vmul(k, 0.27f), vmul(f, 0.82f), skin(S_COPPER), 0, &o->lt);
    r3_ellipsoid(vmad(o->p, k, 0.12f), vmul(s, 0.66f), vmul(k, 0.2f), vmul(f, 0.66f), skin(S_IRONS), 0, &o->lt);
    r3_ellipsoid(vmad(o->p, f, -1.2f), vmul(s, 0.1f), vmul(k, 0.07f), vmul(f, 0.52f), skin(S_IRONS), 0, &o->lt);
}
static void draw_mug(const loose_t *o)
{
    static const float HX[4] = {0.44f, 0.58f, 0.58f, 0.44f}, HY[4] = {0.24f, 0.11f, -0.07f, -0.2f};
    r3_ellipsoid(o->p, v3_(0.42f, 0, 0), v3_(0, 0.52f, 0), v3_(0, 0, 0.42f), skin(S_MUG), 1, &o->lt);
    r3_ellipsoid(vadd(o->p, v3_(0, 0.4f, 0)), v3_(0.3f, 0, 0), v3_(0, 0.09f, 0), v3_(0, 0, 0.3f), skin(S_IRONS), 0, &o->lt);
    for (int i = 0; i < 4; i++) r3_ellipsoid(vadd(o->p, v3_(HX[i], HY[i], 0)), v3_(0.09f, 0, 0), v3_(0, 0.11f, 0), v3_(0, 0, 0.06f), skin(S_MUG), 0, &o->lt);
}

static void loose_draw(void)
{
    int i, j;
    loose_t *o;
    for (i = 0; i < NLOOSE; i++) {
        o = &lo[i];
        if (o->shut) continue;
        switch (kind(i)) {
        case L_WOOL: draw_ball(o, skin(S_WOOL)); break;
        case L_ONION: draw_ball(o, skin(S_ONION)); break;
        case L_KEY: draw_key(o); break;
        case L_PAN: draw_pan(o); break;
        case L_MUG: draw_mug(o); break;
        default: break;                                        /* (boxes are drawn with the room) */
        }
    }
    for (i = 0; i < NLOOSE; i++) {                             /* each one's shadow, straight below */
        static const float C8[8] = {1, 0.707f, 0, -0.707f, -1, -0.707f, 0, 0.707f};
        hit_t h;
        v3 p[8];
        o = &lo[i];
        if (o->shut) continue;
        ray_skip = i;
        if (ray(o->p, v3_(0, -1, 0), 30.0f, &h) && h.n.y > 0.9f) {
            float r = 1.12f + 0.02f * h.t;
            h.p.y += 0.004f;
            for (j = 0; j < 8; j++) {
                float c = C8[j] * r, n = C8[(j + 6) & 7] * r;
                if (kind(i) == L_BLOCK || kind(i) == L_BOOK || kind(i) == L_IRON) { c = fm_clampf(c * 1.42f, -r, r); n = fm_clampf(n * 1.42f, -r, r); }
                p[j] = vadd(h.p, v3_(c * o->e.x, 0, n * o->e.z));
            }
            r3_shadow(p, 8);
        }
        ray_skip = -1;
    }
    for (i = 0; i < ntied; i++)
        silk(tied[i].at, knot(tied[i].obj), tied[i].len - len(vsub(tied[i].at, lo[tied[i].obj].p)), ADD(112, 120, 144));
    if (held.on)
        silk(spinner(), knot(held.obj), held.len - len(vsub(spid.p, thing_at(held.obj))), ADD(144, 152, 176));
}
