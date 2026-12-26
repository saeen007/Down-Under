/* SPDX-License-Identifier: GPL-3.0-or-later
 * DOWN UNDER for the M-VAVE FM-1: a huntsman spider in a big old house: the library, and the kitchen behind its door.
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * r3d.c draws; room.h is the rooms and what a ray meets; assets.h (tools/make_assets.c) its pictures and light. */
#include "fastmath.h"
#include "r3d.h"
#include "room.h"
#include "assets.h"

/* (whole words, on whole-word addresses: the FM-1 stops at a 32-bit read or write off one) */
#define WORDS __attribute__((aligned(4)))
static uint16_t zbuf[SCR * SCR / 2] WORDS PLAT_POOL;
static uint8_t textures[NSLOT * TEX_BYTES] WORDS PLAT_POOL;
static uint16_t lightmap[((ASSET_LUX + 1) & ~1) + 100] WORDS PLAT_POOL;
static uint16_t lut[16 * 8 * 64];
static uint8_t heat[64 * 64];

static uint32_t rnd_s = 0x2545F491u;
static uint32_t rnd(void) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s; }
static float rf(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }   /* 0..1 */
static v3 unit(v3 a) { return vmul(a, fm_rsqrtf(vdot(a, a) + 1e-12f)); }
static float len(v3 a) { return fm_sqrtf(vdot(a, a)); }
static v3 lerp(v3 a, v3 b, float k) { return vmad(a, vsub(b, a), k); }

/* =============================================================== settings === */
#define SET_MAGIC 0x444E5532u            /* "DNU2" */
typedef struct {
    uint32_t magic, best;                /* the best time from the library to the end, in tenths of a second */
    uint8_t fast, numbers, learned, rsv; /* learned: it has done the web's lessons */
} settings_t;
static settings_t set;
static uint8_t set_dirty;

/* ================================================================== sound === */
/* a few small voices the game starts, and the room's own: the fire, crickets outside, the tall clock */
enum { SND_SINE, SND_TRI, SND_NOISE };
typedef struct { uint32_t ph, inc; int32_t slide; float amp, decay, lp; uint8_t kind; } voice_t;
#define NV 8
#define NEV 16
static voice_t vo_[NV];
static struct { uint32_t inc; int32_t slide; float amp, decay; uint8_t kind; } evq[NEV];
static volatile uint32_t ev_w, ev_r;
static volatile float amb_fire, amb_moth, amb_cricket, amb_hum;   /* 0..1, set by the main loop */
static uint32_t nz = 0x1234567u, amb_t;
static float gain_now, fire_lp, pop, moth_ph, cr_ph, wind_lp, hum_ph;

/* hz, how loud 0..1, how long (ms to about a third), hz a second it slides */
static void snd(int kind, float hz, float amp, float ms, float slide)
{
    uint32_t w = ev_w;
    if (w - ev_r >= NEV)
        return;
    evq[w % NEV].kind = (uint8_t)kind;
    evq[w % NEV].inc = (uint32_t)(hz * 97391.5f);
    evq[w % NEV].slide = (int32_t)(slide * 2.2084f);
    evq[w % NEV].amp = amp;
    evq[w % NEV].decay = 1.0f - 1000.0f / (ms * 44100.0f);
    ev_w = w + 1u;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float gain = (float)master_q12 / 4096.0f * 8300000.0f * 0.5f, fire = amb_fire, moth = amb_moth, cr = amb_cricket, hum = amb_hum;
    uint32_t i, k, pkt;
    while (plat_midi_in(&pkt, 0))
        ;
    while (ev_r != ev_w) {                               /* a new sound takes the quietest voice */
        voice_t *v = &vo_[0];
        for (k = 1; k < NV; k++)
            if (vo_[k].amp < v->amp) v = &vo_[k];
        k = ev_r % NEV;
        v->ph = 0; v->inc = evq[k].inc; v->slide = evq[k].slide; v->amp = evq[k].amp; v->decay = evq[k].decay; v->kind = evq[k].kind; v->lp = 0;
        ev_r = ev_r + 1u;
    }
    for (i = 0; i < n; i++) {
        float s = 0.0f, x;
        int32_t r;
        nz = nz * 1664525u + 1013904223u;
        r = (int32_t)nz;
        x = (float)r * (1.0f / 2147483648.0f);
        gain_now += (gain - gain_now) * 0.004f;
        for (k = 0; k < NV; k++) {
            voice_t *v = &vo_[k];
            float y;
            if (v->amp < 0.0004f)
                continue;
            v->ph += v->inc;
            v->inc += (uint32_t)v->slide;
            if (v->kind == SND_NOISE) {
                v->lp += (x - v->lp) * (float)(v->inc >> 16) * (1.0f / 16384.0f);
                y = v->lp * 1.6f;
            } else {
                int32_t p = (int32_t)v->ph;
                y = (float)(p < 0 ? ~p : p) * 9.313e-10f - 1.0f;             /* a triangle */
                if (v->kind == SND_SINE) y *= 1.5f - 0.5f * y * y;           /* rounded */
            }
            s += y * v->amp;
            v->amp *= v->decay;
        }
        /* the fire: a low rush, and pops */
        fire_lp += (x - fire_lp) * 0.035f;
        if ((nz >> 7 & 0x3FFFu) == 5u) pop = 0.25f + 0.5f * fm_fabsf(x);
        pop *= 0.9955f;
        s += fire * (fire_lp * 0.55f + x * pop * 0.5f);
        wind_lp += (x - wind_lp) * 0.004f;
        s += wind_lp * 0.22f;
        /* the moth's wings */
        moth_ph += 47.0f / 44100.0f;
        if (moth_ph >= 1.0f) moth_ph -= 1.0f;
        s += moth * (moth_ph < 0.3f ? fire_lp * 0.9f : 0.0f);
        if (hum > 0.0005f) {                             /* the refrigerator, humming to itself */
            hum_ph += 100.0f / 44100.0f;
            if (hum_ph >= 1.0f) hum_ph -= 1.0f;
            s += hum * ((hum_ph < 0.5f ? hum_ph : 1.0f - hum_ph) * 4.0f - 1.0f + (hum_ph < 0.25f ? 0.35f : -0.1f));
        }
        /* crickets: three quick chirps, a rest */
        amb_t++;
        if (amb_t >= 44100u) amb_t = 0;
        if (amb_t < 9000u && amb_t % 3000u < 1500u) {
            float e = (float)(amb_t % 3000u) * (1.0f / 1500.0f);
            cr_ph += 4350.0f / 44100.0f;
            if (cr_ph >= 1.0f) cr_ph -= 1.0f;
            s += cr * 0.05f * e * (1.0f - e) * 4.0f * fm_sin_turns(cr_ph);
        }
        s = fm_clampf(s, -1.0f, 1.0f) * gain_now;
        lr[2 * i] = lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    ev_r = ev_w;
    for (int k = 0; k < NV; k++) vo_[k].amp = 0.0f;
    amb_fire = amb_moth = amb_cricket = amb_hum = 0.0f;
}

/* ============================================================== the spider === */
enum { M_WALK, M_AIR, M_ZIP };
#define NLEG 8
#define PROBE 0.35f
typedef struct { v3 at, from, to; float t; } foot_t;     /* t < 1: stepping */
static struct {
    v3 p, n, f, vel;                     /* where it stands, away from the surface, ahead */
    v3 vp, vn, vf;                       /* the same as shown: gliding after */
    int mode, surf, turning;
    float air, speed, phase;             /* time off the ground; along f now */
    v3 silk;                             /* where the thread is fixed */
    foot_t ft[NLEG];
    light_t lt;
    uint32_t steps;                      /* (the simulator's checks) */
} spid;

static v3 turn_to(v3 v, v3 a, v3 b)      /* v turned as a turns to b (length 1) */
{
    v3 w = vcross(a, b), wv = vcross(w, v);
    float c = vdot(a, b);
    if (c < -0.98f)
        return vmul(v, -1.0f);
    return vadd(vadd(v, wv), vmul(vcross(w, wv), 1.0f / (1.0f + c)));
}
static void face(v3 n)                   /* onto another surface */
{
    spid.f = turn_to(spid.f, spid.n, n);
    spid.n = n;
    spid.f = unit(vmad(spid.f, n, -vdot(spid.f, n)));
}

static void keep_in(void)                /* never past the room's own walls, by however little */
{
    spid.p = v3_(fm_clampf(spid.p.x, 0.0f, RX * 0.1f), fm_clampf(spid.p.y, 0.0f, RY * 0.1f), fm_clampf(spid.p.z, 0.0f, RZ * 0.1f));
}

static void crawl(float s)               /* s along f (minus: back), over inner and outer corners */
{
    v3 dir = s < 0.0f ? vmul(spid.f, -1.0f) : spid.f, o = vmad(spid.p, spid.n, PROBE), q;
    float d = fm_fabsf(s);
    hit_t h;
    if (ray(o, dir, d + 0.12f, &h) && vdot(h.n, dir) < -0.12f) {
        spid.p = h.p;
        spid.surf = h.surf;
        face(h.n);
        return;
    }
    q = vmad(spid.p, dir, d);
    if (ray(vmad(q, spid.n, PROBE), vmul(spid.n, -1.0f), PROBE + 0.45f, &h)) {
        spid.p = h.p;
        spid.surf = h.surf;
        if (vdot(h.n, spid.n) < 0.9999f) face(h.n);
        return;
    }
    if (ray(vmad(q, spid.n, -0.25f), vmul(dir, -1.0f), d + 0.7f, &h)           /* over the edge */
        || ray(vmad(q, spid.n, -0.07f), vmul(dir, -1.0f), d + 0.7f, &h)) {     /* (of something thin: the lamp's stem) */
        spid.p = h.p;
        spid.surf = h.surf;
        face(h.n);
    }
}

static const float LEG_C[4] = {0.80f, 0.34f, -0.30f, -0.80f}, LEG_S[4] = {0.60f, 0.94f, 0.95f, 0.60f}, LEG_R[4] = {1.62f, 1.42f, 1.32f, 1.5f};
static v3 right_of(v3 n, v3 f) { return vcross(n, f); }

static v3 rest_foot(int i, float ahead)  /* where leg i wants to stand */
{
    int k = i & 3;
    float side = i < 4 ? 1.0f : -1.0f;
    v3 r = right_of(spid.n, spid.f), q = vmad(vmad(spid.p, spid.f, LEG_C[k] * LEG_R[k] + ahead), r, side * LEG_S[k] * LEG_R[k]);
    hit_t h;
    v3 o = vmad(spid.p, spid.n, 0.5f), d = vsub(vmad(q, spid.n, 0.35f), o);
    float l = len(d);
    if (ray(o, vmul(d, 1.0f / l), l, &h))                /* a wall in the way: a foot on it */
        return h.p;
    if (ray(vmad(q, spid.n, 0.35f), vmul(spid.n, -1.0f), 1.3f, &h))
        return h.p;
    return vmad(vmad(spid.p, vsub(q, spid.p), 0.72f), spid.n, -0.25f);             /* past an edge: hooked over it */
}

/* two sets of four legs take turns: one set swings forward while the other holds */
static void legs(float dt)
{
    static uint8_t next;                 /* the set whose turn it is */
    v3 want[NLEG];
    float err[NLEG], sp_ = fm_fabsf(spid.speed), rate = 9.0f + sp_ * 1.1f, lim = sp_ > 0.3f || spid.turning ? 0.05f : 0.012f, most[2] = {0.0f, 0.0f};
    int i, busy = 0;
    if (spid.mode != M_WALK) {             /* in the air: held out, trailing */
        v3 r = right_of(spid.vn, spid.vf);
        for (i = 0; i < NLEG; i++) {
            int k = i & 3;
            v3 w = vmad(vmad(vmad(spid.vp, spid.vf, LEG_C[k] * 1.25f - 0.25f), r, (i < 4 ? 1.0f : -1.0f) * LEG_S[k] * 1.05f), spid.vn, 0.05f);
            spid.ft[i].at = lerp(spid.ft[i].at, w, fm_minf(1.0f, dt * 22.0f));
            spid.ft[i].t = 1.0f;
        }
        return;
    }
    for (i = 0; i < NLEG; i++) {
        foot_t *ft = &spid.ft[i];
        if (ft->t >= 1.0f)
            continue;
        ft->t = fm_minf(1.0f, ft->t + dt * rate);
        ft->at = vmad(lerp(ft->from, ft->to, ft->t), spid.n, 1.3f * ft->t * (1.0f - ft->t));
        if (ft->t < 1.0f) busy = 1;
        else if (sp_ > 0.5f) snd(SND_NOISE, 2600.0f + rf() * 1800.0f, 0.03f, 5.0f, 0.0f);
    }
    if (busy)
        return;
    for (i = 0; i < NLEG; i++) {         /* where they should be; a step lands ahead, for the body is moving on */
        v3 e;
        want[i] = rest_foot(i, spid.speed * 1.35f / rate);
        e = vsub(want[i], spid.ft[i].at);
        err[i] = vdot(e, e);
        most[(i ^ (i >> 2)) & 1] = fm_maxf(most[(i ^ (i >> 2)) & 1], err[i]);
    }
    if (most[next] < lim) next ^= 1u;
    if (most[next] < lim)
        return;
    for (i = 0; i < NLEG; i++)
        if (((uint32_t)(i ^ (i >> 2)) & 1u) == next && err[i] > 0.004f) {
            spid.ft[i].from = spid.ft[i].at;
            spid.ft[i].to = want[i];
            spid.ft[i].t = 0.0f;
            spid.steps++;
        }
    next ^= 1u;
}

/* ================================================================ the moth === */
enum { FLY, REST, CAUGHT };
/* it loves a light: while the lamp is lit it sits under it, on the note; else by the candle */
static struct { v3 p, v; int st; float t, scare, flap; } mo;
static uint8_t mo_lamp;                  /* the lamp, as it last saw it */
static void moth_new(void) { mo.st = REST; mo.p = v3_(10.9f, 7.62f, 8.3f); mo.v = v3_(0, 0, 0); mo.t = mo.scare = 0.0f; mo_lamp = 1; }

static void moth_step(float dt, int lamp)
{
    v3 h = lamp ? v3_(10.9f, 7.62f, 8.3f) : v3_(36.6f, 4.72f, 19.8f), to = h, d;
    float dist = len(vsub(mo.p, spid.p));
    if (room != 0) return;
    mo.t += dt;
    mo.flap += dt * (mo.st == FLY ? 9.0f : 0.35f);
    if (mo.flap > 1.0f) mo.flap -= 1.0f;
    if (mo_lamp != (uint8_t)lamp) { mo_lamp = (uint8_t)lamp; mo.st = FLY; mo.t = 3.0f; mo.v = v3_(0, 6.0f, 0); }
    if (mo.st == FLY) {
        float dx = h.x - mo.p.x, dz = h.z - mo.p.z, far_ = dx * dx + dz * dz, l;
        v3 want;
        if (far_ > 8.0f) to.y = 14.0f;                                       /* high over the furniture first */
        else if (mo.t < 3.0f) to = v3_(h.x + 1.5f * fm_cosf(mo.t * 5.0f), h.y + 1.7f + 0.4f * fm_sinf(mo.t * 7.0f), h.z + 1.5f * fm_sinf(mo.t * 5.0f));
        d = vsub(to, mo.p);
        l = len(d);
        if (far_ <= 8.0f && mo.t >= 3.0f && l < 0.35f) {
            mo.p = h;
            mo.st = REST;
            mo.t = mo.scare = 0.0f;
            return;
        }
        want = vmul(d, fm_minf(8.0f, l * 3.0f + 1.0f) / (l + 1e-3f));
        if (l > 2.0f) {                                  /* it never flies straight */
            want.x += 3.0f * fm_sinf(mo.t * 7.3f);
            want.y += 2.6f * fm_sinf(mo.t * 9.1f + 1.0f);
            want.z += 3.0f * fm_cosf(mo.t * 6.1f);
        }
        mo.v = lerp(mo.v, want, fm_minf(1.0f, dt * 5.0f));
        mo.p = vmad(mo.p, mo.v, dt);
        mo.p = v3_(fm_clampf(mo.p.x, 0.6f, 51.4f), fm_clampf(mo.p.y, 0.05f, 26.0f), fm_clampf(mo.p.z, 0.6f, 39.4f));
    } else {
        if (dist < 3.6f) mo.scare += dt * (0.4f + fm_fabsf(spid.speed) * 0.3f);                       /* it feels footsteps; up, round, and back */
        if (mo.scare > 1.0f) { mo.st = FLY; mo.t = 0.0f; mo.v = v3_(0, 5.0f, 0); }
    }
}

/* ================================================================ the game === */
enum { ST_TITLE, ST_PLAY, ST_PAUSE };
enum { J_GRAB, J_REEL, J_HANG, J_CUT, J_MOTH, J_CLOCK, J_KEY, J_DOOR, J_FRIDGE, J_DINNER, J_FREE };   /* the web's four lessons, the library's puzzle, the kitchen's, then as you like */
enum { DID_GRAB = 1, DID_TIE = 2, DID_CUT = 4 };
static float leaf_a;                     /* the room's opening door: 0 shut .. 1 open */
static int leaf_st;                      /* 0 shut, 1 opening, 2 open */
static float case_a;                     /* the tall clock's case, the same */
static int case_st;
#define NEED 5.5f                        /* the weight the refrigerator's lever wants: more than the kitchen has */
#define DINNER v3_(4.3f, 6.75f, 19.6f)   /* what is in the refrigerator */
#define LOST_RING v3_(43.0f, 23.65f, 38.0f)
static struct {
    int st, job, ring;                   /* ring: the hidden one, found */
    uint32_t did;                        /* DID_*, since the job began */
    float hung;                          /* how long something has hung */
    float sag, load, fade;               /* the lever's give, and what hangs on it; the picture's fade, 0 none .. 1 black */
    int lamp, fire, drain, note, goal;   /* lit; burning; the plug pulled; the note read; the hour on it */
    float clock, right, kettle, water, burn, nag, stuck;     /* the tall clock, in minutes, and how long it has been right; the kettle's fall 0..1; the sink 1..0; a thread's burning; since the last nag; since the last headway */
    int go, start, from, eaten;          /* the room to go to (-1 none); where a game starts, and where this one did */
    uint32_t btn, keys, hit_b, hit_k, last, msg_until, sync_t;
    float time, tilt, dist;              /* the job's clock; the camera's */
    v3 cp, cn, cf;                       /* the camera's glide */
    v3 aim;                              /* where a thread would land */
    int aim_ok;
    float turn;                          /* still to turn */
    float eye_l;
    float lift;                          /* the camera raised out of a tight spot */
    float t;                             /* the room's own time */
    char msg[2][28], spoken[60];
    uint32_t us_draw, us_frame, frame_at;/* smoothed, microseconds */
    float fire_t;
} g;

static void put(char *d, uint32_t room, const char *s)
{
    uint32_t i = 0;
    while (d[i]) i++;
    for (; *s && i + 1u < room; i++) d[i] = *s++;
    d[i] = 0;
}
static char *num(char *d, uint32_t v)
{
    char t[10];
    int n = 0;
    do t[n++] = (char)('0' + v % 10u); while ((v /= 10u) && n < 9);
    while (n) *d++ = t[--n];
    *d = 0;
    return d;
}

void app_say(const char *a, const char *b)
{
    g.msg[0][0] = g.msg[1][0] = g.spoken[0] = 0;
    put(g.msg[0], sizeof g.msg[0], a ? a : "");
    put(g.msg[1], sizeof g.msg[1], b ? b : "");
    g.msg_until = plat_ms() + 3200u;
    put(g.spoken, sizeof g.spoken, g.msg[0]);
    put(g.spoken, sizeof g.spoken, " ");
    put(g.spoken, sizeof g.spoken, g.msg[1]);
    if (ann_on()) ann_say(g.spoken, 0, ANN_NOW);
}

static const char *const JOBS[11][3] = {
    {"GRAB THE WOOL", "LOOK AT IT, PRESS WEB", "GRAB THE WOOL"}, {"REEL IT IN", "TURN K2", "REEL IT IN: K2"},
    {"HANG IT UP", "AIM HIGH WITH K1, PRESS WEB", "HANG IT UP"}, {"CUT IT DOWN", "THE KEY AFTER WEB", "CUT IT DOWN"},
    {"READ THE NOTE", "A MOTH SITS ON IT", "READ THE NOTE"}, {"WHAT TIME IS IT?", "THE TALL CLOCK IS WRONG", "SET THE TALL CLOCK"},
    {"A KEY!", "THE DOOR HAS A LOCK", "UNLOCK THE DOOR"}, {"CLICK! IT OPENS", "GO THROUGH", "GO THROUGH THE DOOR"},
    {"OPEN THE FRIDGE", "ITS HANDLE NEEDS WEIGHT", "OPEN THE FRIDGE"}, {"IT IS OPEN!", "SOMETHING BUZZES INSIDE", "SOMETHING TO EAT"},
    {"DINNER!", "MORE OF THE HOUSE SOON", "THE HOUSE IS YOURS"}};
static void job(int j)
{
    g.job = j;
    g.did = 0;
    g.hung = g.stuck = 0.0f;
    app_say(JOBS[j][0], JOBS[j][1]);
}
static void nag(const char *a, const char *b)            /* said again only after a while */
{
    if (g.nag > 0.0f) return;
    g.nag = 4.0f;
    app_say(a, b);
}
static float water_y(void) { return 6.0f + 2.5f * g.water; }

static void chime(void)
{
    snd(SND_SINE, 523.0f, 0.22f, 260.0f, 0.0f);
    snd(SND_SINE, 659.0f, 0.18f, 380.0f, 0.0f);
    snd(SND_SINE, 988.0f, 0.14f, 620.0f, 0.0f);
}

#include "web.h"

static void stand(v3 p, v3 f)            /* the spider at a place on a floor, looking along f */
{
    int i;
    spid.p = p;
    spid.n = v3_(0, 1, 0);
    spid.f = unit(f);
    spid.vp = spid.p; spid.vn = spid.n; spid.vf = spid.f;
    spid.mode = M_WALK;
    spid.speed = 0.0f;
    spid.surf = -1;
    for (i = 0; i < NLEG; i++) {
        spid.ft[i].at = rest_foot(i, 0.0f);
        spid.ft[i].t = 1.0f;
    }
    g.cp = spid.p; g.cn = spid.n; g.cf = spid.f;
    g.turn = 0.0f;
    g.lift = 0.0f;
    g.eye_l = 4.0f;
}
static void place(void)                  /* where a game begins in this room */
{
    if (room == 0) stand(v3_(27.0f, 0.2f, 24.0f), v3_(-0.75f, 0, -0.66f));
    else stand(v3_(48.5f, 0.0f, 21.0f), v3_(-1, 0, 0));
}

/* what a room remembers while the spider is in the other */
static struct { loose_t lo[NLOOSE]; thread_t tied[NTHREAD]; int ntied, leaf, box; uint8_t kept; } kept[NROOM];

static void light_load(void)
{
    const uint16_t *l = room == 0 ? (g.lamp ? LIGHT0 : LIGHT3) : leaf_st ? LIGHT2 : g.fire ? LIGHT1 : LIGHT4;
    for (int t = 0; t < (int)ROOM_LUX[room]; t++) lightmap[t] = l[t];
}

static void fire_out(void)               /* the stove's flames, gone from its firebox */
{
    for (int i = 0; i < nquads; i++) if (slots[quads[i].tex] == T_FIRE) quads[i].flags |= QF_OFF;
}

static void room_load(int r)
{
    static const uint8_t EXTRA[NROOM][3] = {{T_TOY, T_COVER, T_VIEWK}, {T_TOY, T_VIEWL, T_WATER}};
    int i, t, x, y;
    room_make(r);
    for (i = 0; i < 3; i++) (void)slot_of(EXTRA[r][i]);
    for (t = 0; t < nslot; t++) {
        uint8_t *d = textures + (uint32_t)t * TEX_BYTES;
        const uint8_t *from = TEXTURES[slots[t]];
        for (x = 0; x < 4096; x++) d[x] = from[x];
        for (y = 0; y < 32; y++) for (x = 0; x < 32; x++) d[4096 + y * 32 + x] = d[y * 128 + x * 2];
        for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) d[5120 + y * 16 + x] = d[y * 256 + x * 4];
    }
    loose_place();
    if (r == 0) put_by(find(L_KEY));     /* it is in the clock */
    leaf_st = case_st = 0;
    if (kept[r].kept) {
        for (i = 0; i < NLOOSE; i++) {
            lo[i] = kept[r].lo[i];
            if (lo[i].shut) put_by(i); else loose_box(i);
        }
        for (i = 0; i < kept[r].ntied; i++) tied[i] = kept[r].tied[i];
        ntied = kept[r].ntied;
        leaf_st = kept[r].leaf ? 2 : 0;
        case_st = kept[r].box ? 2 : 0;
    }
    leaf_a = leaf_st ? 1.0f : 0.0f;
    case_a = case_st ? 1.0f : 0.0f;
    leaf_put(BF_LEAF, leaf_st);
    leaf_put(BF_CASE, case_st);
    water_put(water_y());
    if (r == 1 && !g.fire) fire_out();
    light_load();
    g.load = g.sag = 0.0f;
}
static void room_keep(void)
{
    int i;
    for (i = 0; i < NLOOSE; i++) kept[room].lo[i] = lo[i];
    for (i = 0; i < ntied; i++) kept[room].tied[i] = tied[i];
    kept[room].ntied = ntied;
    kept[room].leaf = leaf_st;
    kept[room].box = case_st;
    kept[room].kept = 1;
}
static void forget(void)                 /* the house as it was in the beginning */
{
    for (int r = 0; r < NROOM; r++) kept[r].kept = 0;
    g.lamp = g.fire = 1;
    g.drain = g.note = 0;
    g.clock = 100.0f;
    g.goal = 4 + (int)(rnd() % 7u);      /* four to ten o'clock */
    g.right = g.kettle = g.burn = g.nag = g.stuck = 0.0f;
    g.water = 1.0f;
}

static void leaf_open(void)              /* the room's door starts to swing */
{
    leaf_st = 1;
    leaf_put(BF_LEAF, 1);
    if (room == 1) light_load();         /* light falls out of it */
    snd(SND_TRI, 92.0f, 0.3f, 420.0f, 60.0f);
    snd(SND_NOISE, 420.0f, 0.25f, 380.0f, 500.0f);
}

static void title(void)
{
    g.st = ST_TITLE;
    g.msg_until = 0;
    g.go = -1;
    g.fade = 0.0f;
    forget();
    room_load(g.start == 2);
    place();
    moth_new();
    if (ann_on()) ann_say("DOWN UNDER. PRESS PLAY", 0, ANN_NOW);
}

static void play(void)                   /* g.start: 0 the web's lessons, 1 the library, 2 the kitchen */
{
    g.st = ST_PLAY;
    g.ring = g.eaten = 0;
    g.from = g.start;
    g.time = 0.0f;
    forget();
    room_load(g.start == 2);
    place();
    job(g.start == 0 ? J_GRAB : g.start == 1 ? J_MOTH : J_FRIDGE);
    snd(SND_TRI, 196.0f, 0.2f, 180.0f, 0.0f);
}

/* the walking keys: the five lowest white keys, and the five highest the other way round */
#define K_WALK (1u << 0 | 1u << 26)
#define K_BACK (1u << 2 | 1u << 24)
#define K_JUMP (1u << 4 | 1u << 23)
#define K_WEB (1u << 6 | 1u << 21)
#define K_CUT (1u << 7 | 1u << 19)
#define K_LEFT (1u << 1 | 1u << 22)
#define K_RIGHT (1u << 3 | 1u << 25)

static void poll(void)                   /* the panel, more than once a frame: a quick press is never missed */
{
    uint32_t b = plat_buttons(), k = plat_keys();
    g.hit_b |= b & ~g.btn;
    g.hit_k |= k & ~g.keys;
    g.btn = b;
    g.keys = k;
}

static void leap(void)
{
    if (spid.mode != M_WALK)
        return;
    spid.vel = vadd(vmul(spid.f, 10.0f + fm_maxf(spid.speed, 0.0f) * 0.4f), vmul(spid.n, spid.n.y < -0.5f ? 1.5f : 8.0f));
    spid.p = vmad(spid.p, spid.n, 0.4f);
    spid.silk = spid.p;
    spid.mode = M_AIR;
    spid.air = 0.0f;
    snd(SND_NOISE, 1500.0f, 0.2f, 60.0f, 9000.0f);
}

static void zip_to(v3 at)
{
    v3 o = vmad(spid.p, spid.n, 0.5f), d = vsub(at, o);
    float l = len(d);
    if (l < 1.2f || spid.mode == M_ZIP)
        return;
    spid.vel = vmul(d, 27.0f / l);
    spid.silk = at;
    spid.p = o;
    spid.mode = M_ZIP;
    spid.air = 0.0f;
}

static void web(void)                    /* tie what it holds; else catch a thing; else swing there itself */
{
    if (spid.mode == M_ZIP)
        return;
    snd(SND_TRI, 900.0f, 0.16f, 70.0f, 5200.0f);
    snd(SND_NOISE, 5000.0f, 0.12f, 40.0f, 0.0f);
    if (held.on) {
        if (!g.aim_ok) return;
        if (held.obj >= NLOOSE) app_say("IT IS FIXED", "PULL IT INSTEAD: K2");
        else if (lo[held.obj].mass > 5.0f) app_say("TOO HEAVY", "TRY SOMETHING LIGHTER");
        else tie(room == 1 && !leaf_st && len(vsub(g.aim, HANDLE)) < 2.4f ? HANDLE : g.aim);
    } else if (aim_obj >= 0) grab(aim_obj);
    else if (g.aim_ok) zip_to(g.aim);
}

static void land(const hit_t *h)
{
    float s = vdot(spid.n, h->n);
    v3 v = spid.vel;
    spid.p = h->p;
    if (s < -0.98f) {                    /* floor to ceiling or back: still going the same way */
        spid.n = h->n;
        spid.f = unit(vmad(spid.f, h->n, -vdot(spid.f, h->n)));
    } else
        face(h->n);
    v = vmad(v, h->n, -vdot(v, h->n));   /* it looks the way it was going, if it was going along */
    if (vdot(v, v) > 25.0f && s > 0.9f) spid.f = unit(v);
    spid.surf = h->surf;
    spid.mode = M_WALK;
    for (int i = 0; i < NLEG; i++) {
        spid.ft[i].from = spid.ft[i].at;
        spid.ft[i].to = rest_foot(i, 0.0f);
        spid.ft[i].t = 0.3f;
    }
    snd(SND_NOISE, 700.0f, 0.3f, 35.0f, 0.0f);
}

static void input(void)
{
    uint32_t b, k;
    int32_t d;
    poll();
    b = g.hit_b; k = g.hit_k;
    g.hit_b = g.hit_k = 0;
    if (b >> B_PLAY & 1u) {
        if (g.st == ST_TITLE) play();
        else { g.st = g.st == ST_PLAY ? ST_PAUSE : ST_PLAY; app_say(g.st == ST_PAUSE ? "PAUSED" : "", ""); }
    }
    if ((b >> B_HOME & 1u) && g.st != ST_TITLE) {
        if (set_dirty && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) set_dirty = 0;
        title();
    }
    d = plat_enc(EN_SELECT);
    if (d && g.st == ST_TITLE) {
        int was = g.start == 2;
        g.start = (g.start + (d > 0 ? 1 : 2)) % 3;
        if ((g.start == 2) != was) { room_load(g.start == 2); place(); }
    } else if (d) g.turn = fm_clampf(g.turn + (float)d * 0.21f, -3.2f, 3.2f);       /* 30 clicks a full turn */
    d = plat_enc(EN_K1);
    if (d) g.tilt = fm_clampf(g.tilt + (float)d * 0.06f, -0.35f, 1.15f);
    d = plat_enc(EN_K2);
    if (d && g.st == ST_PLAY) reel(d);
    d = plat_enc(EN_K3);
    if (d) g.dist = fm_clampf(g.dist - (float)d * 0.4f, 3.2f, 10.0f);
    d = plat_enc(EN_PRESET);
    if (d) { set.numbers = d > 0; set_dirty = 1; }
    d = plat_enc(EN_K4);
    if (d) { set.fast = d > 0; set_dirty = 1; app_say("DETAIL", set.fast ? "FAST" : "FINE"); }
    (void)plat_enc(EN_ALGO);
    if (g.st == ST_PLAY) {
        if (k & K_JUMP) leap();
        if (k & K_WEB) web();
        if (k & K_CUT) cut();
    }
}
void app_input_only(void) { poll(); }

static void spider_step(float dt)
{
    float want = 0.0f, a, left;
    hit_t h;
    int i;
    if (g.st == ST_PLAY) {
        if (g.keys & K_WALK) want = 7.5f;
        else if (g.keys & K_BACK) want = -4.5f;
        if (held.on && over > 0.4f && want * vdot(spid.f, vsub(thing_at(held.obj), spid.p)) < 0.0f) want *= fm_clampf(1.4f - over, 0.0f, 0.8f);
        if (g.keys & K_LEFT) g.turn -= 2.6f * dt;
        if (g.keys & K_RIGHT) g.turn += 2.6f * dt;
    }
    a = g.turn * fm_minf(1.0f, dt * 14.0f);
    g.turn -= a;
    spid.f = unit(vadd(vmul(spid.f, fm_cosf(a)), vmul(right_of(spid.n, spid.f), fm_sinf(a))));
    spid.speed += (want - spid.speed) * fm_minf(1.0f, dt * 11.0f);
    if (spid.mode == M_WALK) {
        left = spid.speed * dt;
        for (i = 0; i < 12 && fm_fabsf(left) > 1e-4f; i++) {                 /* short steps: no corner is jumped */
            float s = fm_clampf(left, -0.16f, 0.16f);
            crawl(s);
            keep_in();
            left -= s;
        }
        {                                /* what it stood on pulled from under it: it falls */
            static uint8_t gone;
            gone = ray(vmad(spid.p, spid.n, PROBE), vmul(spid.n, -1.0f), PROBE + 0.06f, &h) ? 0u : (uint8_t)(gone + 1u);
            if (gone >= 2u) {
                gone = 0;
                spid.p = vmad(spid.p, spid.n, 0.3f);
                spid.vel = vmul(spid.n, 2.0f);
                spid.silk = spid.p;
                spid.mode = M_AIR;
                spid.air = 0.0f;
            }
        }
    } else {
        float l;
        v3 d;
        spid.air += dt;
        if (spid.mode == M_AIR) spid.vel.y -= 21.0f * dt;
        d = vmul(spid.vel, dt);
        l = len(d);
        if (l > 1e-5f && ray(spid.p, vmul(d, 1.0f / l), l + 0.1f, &h)) land(&h);
        else spid.p = vadd(spid.p, d);
        if (spid.mode == M_ZIP && spid.air > 3.0f) spid.mode = M_AIR;
        if (spid.p.y < -1.0f || spid.p.y > 29.0f || spid.p.x < -1.0f || spid.p.x > 53.0f || spid.p.z < -1.0f || spid.p.z > 41.0f) place();   /* (never yet) */
    }
    a = fm_minf(1.0f, dt * (spid.mode == M_WALK ? 17.0f : 40.0f));
    spid.vp = lerp(spid.vp, spid.p, a);
    a = fm_minf(1.0f, dt * 13.0f);
    spid.vn = unit(vadd(lerp(spid.vn, spid.n, a), vmul(spid.f, vdot(spid.vn, spid.n) < -0.9f ? 0.1f : 0.0f)));
    spid.vf = lerp(spid.vf, spid.f, a);
    spid.vf = unit(vmad(spid.vf, spid.vn, -vdot(spid.vf, spid.vn)));
    spid.turning = g.turn > 0.02f || g.turn < -0.02f;
    legs(dt);
}

static void done(int next) { chime(); job(next); }

static void finish(void)                 /* the end of the house, so far */
{
    uint32_t t = (uint32_t)(g.time * 10.0f);
    char b[28] = "TIME ", *e = num(b + 5, t / 10u);
    *e++ = '.';
    num(e, t % 10u);
    if (g.from < 2 && (!set.best || t < set.best)) { set.best = t; set_dirty = 1; put(b, sizeof b, " BEST!"); }
    done(J_FREE);
    app_say("DINNER!", g.from < 2 ? b : "THE KITCHEN IS YOURS");
}

static int hot(v3 p)                     /* on the stove's top while the fire burns */
{
    return room == 1 && g.fire && p.x > 17.2f && p.x < 30.8f && p.z > 32.2f && p.y > 9.0f && p.y < 12.8f;
}
static void hop(v3 v, const char *a, const char *b)      /* thrown off something it cannot stand on */
{
    spid.p = vmad(spid.p, spid.n, 0.3f);
    spid.silk = spid.p;
    spid.vel = v;
    spid.mode = M_AIR;
    spid.air = 0.0f;
    app_say(a, b);
}

/* the cord, the kettle and the plug's chain; then heat and water */
static void pulls(float dt)
{
    int i;
    if (g.nag > 0.0f) g.nag -= dt;
    if (held.on && held.obj >= NLOOSE) {
        int f = fix_of(held.obj), go = 0;
        float d = len(vsub(vmad(spid.p, spid.n, 0.5f), thing_at(held.obj)));
        if (f == F_HAND) { held.len = fm_maxf(held.len, d); over = 0.0f; }
        else if (f == F_CORD) go = over > 0.8f;
        else if (f == F_CHAIN) {
            if (over > 0.8f) { if (spid.p.y > 10.6f) go = 1; else nag("IT CATCHES ON THE RIM", "PULL FROM HIGHER UP"); }
        } else if (spid.mode == M_AIR) {                 /* the kettle: only a good fall is pull enough */
            if (over > 0.0f && spid.vel.y < -9.5f) go = 1;
        } else if (over > 0.8f) nag("IT IS FULL AND HEAVY", "FALLING, YOU PULL HARDER");
        if (go) {
            held.on = 0;
            g.stuck = 0.0f;
            if (f == F_CORD) {
                g.lamp ^= 1;
                light_load();
                snd(SND_NOISE, 3000.0f, 0.4f, 12.0f, 0.0f);
            } else if (f == F_CHAIN) {
                g.drain = 1;
                chime();
                app_say("THE PLUG IS OUT", "DOWN IT GOES");
            } else {
                g.fire = 0;
                fire_out();
                light_load();
                chime();
                app_say("HISSSSS!", "THE FIRE IS OUT");
                snd(SND_NOISE, 5200.0f, 0.5f, 700.0f, -2500.0f);
                snd(SND_NOISE, 500.0f, 0.4f, 90.0f, 0.0f);
            }
        }
    }
    if (room != 1)
        return;
    if (!g.fire) g.kettle = fm_minf(1.0f, g.kettle + dt * 2.2f);
    if (g.drain && g.water > 0.0f) {
        g.water = fm_maxf(0.0f, g.water - dt * 0.33f);
        water_put(water_y());
        if (rf() < dt * 9.0f) snd(SND_SINE, 180.0f + rf() * 160.0f, 0.14f, 60.0f, 900.0f);          /* glug */
    }
    if (spid.mode == M_WALK) {
        if (hot(spid.p)) { hop(v3_(0, 8.0f, -11.0f), "OUCH! TOO HOT", "THE FIRE MUST GO OUT"); snd(SND_NOISE, 6000.0f, 0.3f, 90.0f, 0.0f); }
        else if (spid.surf >= 0 && spid.surf < NBOX * 6 && (BOXES[spid.surf / 6].flags & BF_WATER)) { hop(v3_(0, 9.0f, 9.5f), "SPLASH! TOO WET", "THE WATER MUST GO"); snd(SND_NOISE, 1600.0f, 0.4f, 120.0f, 0.0f); }
    }
    i = find(L_PAN);                                     /* silk does not last over a fire */
    if (i >= 0 && hot(lo[i].p)) {
        int j, n = 0, on = held.on && held.obj == i;
        for (j = 0; j < ntied; j++) on |= tied[j].obj == i;
        g.burn = on ? g.burn + dt : 0.0f;
        if (g.burn > 0.7f) {
            g.burn = 0.0f;
            if (held.on && held.obj == i) held.on = 0;
            for (j = 0; j < ntied; j++) if (tied[j].obj != i) tied[n++] = tied[j];
            ntied = n;
            app_say("YOUR THREAD BURNS", "THE FIRE MUST GO OUT");
            snd(SND_NOISE, 6500.0f, 0.3f, 160.0f, 0.0f);
        }
    }
}

static void hints(float dt)              /* no headway for a while: a word */
{
    const char *h = 0;
    g.stuck += dt;
    if (g.stuck < 70.0f)
        return;
    g.stuck = 0.0f;
    if (g.job < J_MOTH) h = "FOLLOW THE YELLOW MARK";
    else if (g.job == J_MOTH) h = "THE LAMP HAS A CORD";
    else if (g.job == J_CLOCK) h = "GRAB A HAND, TURN K2";
    else if (g.job == J_KEY) h = "TIE IT OVER THE DOOR";
    else if (g.job == J_FRIDGE) h = g.fire ? "THE KETTLE IS FULL OF WATER" : !g.drain ? "THE SINK HAS A PLUG CHAIN" : "BRING THE TOY BLOCK ACROSS";
    if (h) app_say("HINT", h);
}

#define NOTE_READ 4.6f                   /* from how near the note can be read, once the moth has left it */
static int note_near(float r) { return room == 0 && len(vsub(NOTE, spid.p)) < r && len(vsub(mo.p, NOTE)) > 4.0f; }

static void jobs(float dt)               /* has it done what the job asks */
{
    int i, up = 0;
    if (room == 0) {
        for (i = 0; i < ntied; i++) up |= tied[i].taut && !lo[tied[i].obj].ground;
        g.hung = up ? g.hung + dt : 0.0f;
        switch (g.job) {
        case J_GRAB: if (g.did & DID_GRAB) done(J_REEL); break;
        case J_REEL: if (held.on && held.obj < NLOOSE && len(vsub(lo[held.obj].p, spid.p)) < 3.4f && lo[held.obj].mass < 5.0f) done(J_HANG);
            else if (g.did & DID_TIE) done(J_HANG);
            break;
        case J_HANG: if (g.hung > 0.9f) done(J_CUT); break;
        case J_CUT: if (g.did & DID_CUT) { done(J_MOTH); g.time = 0.0f; set.learned = 1; set_dirty = 1; } break;
        default: break;
        }
        i = find(L_KEY);
        if (!leaf_st && i >= 0 && !lo[i].shut) {
            v3 d = vsub(lo[i].p, KEYHOLE);
            if (vdot(d, d) < 2.6f) {
                put_by(i);
                lo[i].what = NOTHING;
                snd(SND_NOISE, 900.0f, 0.5f, 60.0f, 0.0f);
                leaf_open();
                done(J_DOOR);
            }
        }
        if (!g.note && note_near(NOTE_READ)) {           /* whatever the job was: who gets here needs no more lessons */
            g.note = 1;
            chime();
            if (!set.learned) set.learned = set_dirty = 1;
            if (!case_st && g.job < J_CLOCK) job(J_CLOCK);
        }
        {                                                /* the clock, near enough the hour on the note, for a moment */
            float d = g.clock - (float)(g.goal * 60);
            g.right = fm_fabsf(d) < 11.0f && !case_st ? g.right + dt : 0.0f;
            if (g.right > 0.6f) {
                g.clock = (float)(g.goal * 60);
                loose_t *k = &lo[find(L_KEY)];
                case_st = 1;
                leaf_put(BF_CASE, 1);
                if (held.on && held.obj >= NLOOSE) held.on = 0;
                k->shut = 0;
                k->p = v3_(25.0f, 4.0f, 38.0f);           /* and out it tumbles */
                k->v = v3_(1.0f, 4.0f, -8.0f);
                k->still = 0.0f;
                loose_box(find(L_KEY));
                for (i = 0; i < 3; i++) snd(SND_SINE, 262.0f + 66.0f * (float)i, 0.2f, 900.0f, 0.0f);
                snd(SND_TRI, 120.0f, 0.3f, 300.0f, 80.0f);
                job(J_KEY);
            }
        }
        if (!g.ring && len(vsub(LOST_RING, spid.p)) < 1.5f) {
            g.ring = 1;
            chime();
            app_say("THE LOST RING!", "NOBODY TOLD YOU ABOUT THAT");
        }
    } else {
        float w = leaf_st ? 0.0f : load_on_handle();
        if (w > g.load + 0.1f) {
            snd(SND_TRI, 210.0f, 0.22f, 160.0f, -260.0f);
            if (w < NEED) app_say("CREAK...", w < 2.5f ? "IT DIPPED A LITTLE" : w < 4.1f ? "LOWER. MORE WEIGHT!" : "SO CLOSE! ONE MORE THING");
            g.stuck = 0.0f;
        }
        g.load = w;
        g.hung = w >= NEED ? g.hung + dt : 0.0f;
        if (g.hung > 0.5f && !leaf_st) {                 /* down it goes, and so does all that hung on it */
            int n = 0;
            for (i = 0; i < ntied; i++)
                if (len(vsub(tied[i].at, HANDLE)) < 0.5f) lo[tied[i].obj].still = 0.0f;
                else tied[n++] = tied[i];
            ntied = n;
            leaf_open();
            done(J_DINNER);
        }
        if (leaf_st == 2 && !g.eaten && len(vsub(DINNER, spid.p)) < 1.7f) {
            g.eaten = 1;
            finish();
        }
    }
    g.sag += ((leaf_st ? 0.5f : g.load * 0.075f) - g.sag) * fm_minf(1.0f, dt * 7.0f);
    pulls(dt);
    /* through the doorway */
    if (g.go < 0 && spid.p.z > 17.2f && spid.p.z < 24.8f && spid.p.y < 18.5f) {
        if (room == 0 && leaf_st == 2 && spid.p.x < 1.5f) g.go = 1;
        if (room == 1 && spid.p.x > 50.6f) g.go = 0;
    }
}

#ifdef PLAT_HOST
static int host_trips;
#endif
static void doors(float dt)              /* the swing of the one, and the going from room to room */
{
    if (leaf_st == 1) {
        leaf_a = fm_minf(1.0f, leaf_a + dt * (0.35f + 1.3f * leaf_a * (1.0f - leaf_a)));
        if (leaf_a >= 1.0f) { leaf_st = 2; leaf_put(BF_LEAF, 2); snd(SND_NOISE, 300.0f, 0.4f, 70.0f, 0.0f); }
    }
    if (case_st == 1) {
        case_a = fm_minf(1.0f, case_a + dt * 0.8f);
        if (case_a >= 1.0f) { case_st = 2; leaf_put(BF_CASE, 2); }
    }
    if (g.go >= 0) {
        g.fade += dt * 5.0f;
        if (g.fade >= 1.0f) {
            int to = g.go, bag = held.on && held.obj < NLOOSE && lo[held.obj].mass < 2.5f ? held.obj : -1;
            loose_t b = lo[0];
            if (bag >= 0) {                              /* what it leads on its thread comes too */
                b = lo[bag];
                put_by(bag);
                lo[bag].what = NOTHING;
            }
            g.go = -1;
            g.fade = 1.0f;
#ifdef PLAT_HOST
            host_trips++;
#endif
            room_keep();
            room_load(to);
            if (to == 0) {
                if (!leaf_st) {                          /* begun in the kitchen: the library's own work is done */
                    int k = find(L_KEY);
                    if (k >= 0) lo[k].what = NOTHING;
                    leaf_st = case_st = 2;
                    leaf_a = case_a = 1.0f;
                    leaf_put(BF_LEAF, 2);
                    leaf_put(BF_CASE, 2);
                    g.note = 1;
                }
                stand(v3_(2.8f, 0.0f, 21.0f), v3_(1, 0, 0));
            }
            else {
                place();
                if (g.job < J_FRIDGE) job(J_FRIDGE);
            }
            if (bag >= 0 && (bag = find(NOTHING)) >= 0) {
                b.p = vadd(spid.p, v3_(0.0f, b.e.y + 0.3f, 1.7f));
                b.v = v3_(0, 0, 0);
                b.still = 0.0f;
                lo[bag] = b;
                loose_box(bag);
                grab(bag);
            }
        }
    } else if (g.fade > 0.0f) g.fade = fm_maxf(0.0f, g.fade - dt * 4.0f);
}

/* ============================================================ light on it === */
static void light_on(v3 p, int surf, light_t *l, float k)
{
    v3 dl = vsub(SHADE, p), df = vsub(v3_(ROOMS[room].fire[0], ROOMS[room].fire[1], ROOMS[room].fire[2]), p);
    v3 dw = vsub(room == 1 && leaf_st ? v3_(6.0f, 12.0f, 19.6f) : v3_((ROOMS[room].win[0] + ROOMS[room].win[1]) * 0.5f, 16.5f, 0.5f), p);
    float wl = (room == 0 && !g.lamp ? 0.4f : ROOMS[room].lamp[0] * 1.2f) / (vdot(dl, dl) + 2.0f), wf = (room == 1 && !g.fire ? 0.1f : ROOMS[room].fire[3]) / (vdot(df, df) + 2.0f), w = 0, c = 0;
    l->wd = unit(vadd(vmul(unit(dl), wl), vmul(unit(df), wf)));
    l->cd = unit(dw);
    if (surf >= 0 && surf < NSURF && surf_quad[surf] >= 0) {                 /* as bright as what it stands on */
        const face_t *q = &quads[surf_quad[surf]];
        float a[3], s, t;
        int i, j;
        uint32_t x;
        a[0] = p.x; a[1] = p.y; a[2] = p.z;
        s = fm_clampf((a[q->au] - q->o[q->au]) / q->a, 0.0f, 1.0f);
        t = fm_clampf((a[q->av] - q->o[q->av]) / q->b, 0.0f, 1.0f);
        i = (int)(s * (float)(q->lw - 1) + 0.5f);
        j = (int)(t * (float)(q->lh - 1) + 0.5f);
        x = lightmap[q->lm + j * q->lw + i];
        w = (float)(x >> 8);
        c = (float)(x & 255u);
    } else {
        w = fm_minf(240.0f, 240.0f * fm_sqrtf(wl + wf));
        c = 60.0f + (room == 1 && leaf_st ? 164.0f * fm_minf(1.0f, 60.0f / (vdot(dw, dw) + 1.0f)) : 0.0f);
    }
    l->w += (fm_clampf(w * 1.12f + 26.0f, 0.0f, 240.0f) - l->w) * k;
    l->c += (fm_clampf(c * 1.1f + 22.0f, 0.0f, 224.0f) - l->c) * k;
}

/* ================================================================ drawing === */
static const uint8_t *skin(int i) { return SKINS[i]; }

static v3 shade_dir;                     /* towards the light the shadow comes from, kept off the horizon */
static v3 cast(v3 q) { return vmad(q, shade_dir, -vdot(vsub(q, spid.p), spid.n) / vdot(shade_dir, spid.n)); }
static void cast_limb(v3 a, v3 b, float w)
{
    v3 p[4], s;
    a = cast(a);
    b = cast(b);
    s = vcross(spid.n, vsub(b, a));
    s = vmul(s, w * fm_rsqrtf(vdot(s, s) + 1e-9f));
    p[0] = vadd(a, s); p[1] = vadd(b, s); p[2] = vsub(b, s); p[3] = vsub(a, s);
    r3_shadow(p, 4);
}
static void cast_blob(v3 c, v3 a, v3 b)
{
    static const float C8[8] = {1, 0.707f, 0, -0.707f, -1, -0.707f, 0, 0.707f}, S8[8] = {0, 0.707f, 1, 0.707f, 0, -0.707f, -1, -0.707f};
    v3 p[8];
    c = cast(c);
    for (int i = 0; i < 8; i++) p[i] = vadd(c, vadd(vmul(a, C8[i]), vmul(b, S8[i])));
    r3_shadow(p, 8);
}

static void limb(v3 a, v3 b, float r, const uint8_t *t, const light_t *l)
{
    v3 d = vmul(vsub(b, a), 0.5f), m = vadd(a, d), s = vcross(d, spid.vn), u;
    float ls = vdot(s, s);
    if (ls < 1e-7f) s = vcross(d, spid.vf);
    s = vmul(s, r * fm_rsqrtf(vdot(s, s) + 1e-12f));
    u = vcross(d, s);
    u = vmul(u, r * fm_rsqrtf(vdot(u, u) + 1e-12f));
    r3_ellipsoid(m, s, u, vmul(d, 1.08f), t, 0, l);
}

static void draw_spider(void)
{
    v3 n = spid.vn, f = spid.vf, r = right_of(n, f), b, hip[NLEG], kn[NLEG], an[NLEG];
    float bob = fm_sinf(g.t * 2.1f) * 0.015f, h = spid.mode == M_WALK ? 0.46f + bob : 0.4f;
    int i;
    light_t eye = spid.lt;
    b = vmad(spid.vp, n, h);
    for (i = 0; i < NLEG; i++) {
        int k = i & 3;
        float side = i < 4 ? 1.0f : -1.0f;
        v3 at = spid.ft[i].at, d;
        hip[i] = vmad(vmad(b, f, 0.42f - 0.15f * (float)k), r, side * 0.2f);
        d = vsub(at, hip[i]);
        kn[i] = vmad(vmad(hip[i], d, 0.36f), n, 0.42f);
        an[i] = vmad(vmad(hip[i], d, 0.78f), n, 0.2f);
        limb(hip[i], kn[i], 0.088f, skin(S_LEG), &spid.lt);
        limb(kn[i], an[i], 0.068f, skin(S_LEG), &spid.lt);
        limb(an[i], at, 0.042f, skin(S_LEG), &spid.lt);
    }
    r3_ellipsoid(vmad(vmad(b, f, -0.55f), n, 0.08f), vmul(r, 0.43f), vmul(n, 0.32f), vmul(f, 0.62f), skin(S_ABDOMEN), 0, &spid.lt);
    r3_ellipsoid(vmad(b, f, 0.25f), vmul(r, 0.31f), vmul(n, 0.2f), vmul(f, 0.36f), skin(S_FUR), 0, &spid.lt);
    for (i = 0; i < 2; i++) {            /* palps and fangs */
        float s = i ? 1.0f : -1.0f;
        v3 a = vmad(vmad(b, f, 0.52f), r, s * 0.1f), c = vmad(vmad(vmad(b, f, 0.86f), r, s * (0.17f + 0.02f * fm_sinf(g.t * 5.0f + s))), n, -0.1f);
        limb(a, c, 0.05f, skin(S_LEG), &spid.lt);
        limb(vmad(vmad(b, f, 0.5f), r, s * 0.07f), vmad(vmad(vmad(b, f, 0.66f), r, s * 0.06f), n, -0.17f), 0.065f, skin(S_FUR), &spid.lt);
    }
    eye.bright = 1;
    for (i = 0; i < 8; i++) {            /* two rows of four */
        float x = (float)((i & 3) * 2 - 3) * 0.052f, up = i < 4 ? 0.12f : 0.06f, z = 0.5f - (i < 4 ? 0.05f : 0.0f) - x * x * 2.0f;
        v3 e = vmad(vmad(vmad(b, f, z + 0.04f), r, x), n, up);
        r3_ellipsoid(e, vmul(r, 0.024f), vmul(n, 0.024f), vmul(f, 0.024f), skin(S_FLAME), 0, &eye);
    }
    if (spid.mode != M_WALK)
        return;
    {                                    /* its shadow, thrown by the nearer light */
        v3 l = spid.lt.w > spid.lt.c * 0.8f ? spid.lt.wd : spid.lt.cd;
        float up = vdot(l, spid.n);
        shade_dir = up < 0.5f ? unit(vadd(vmad(l, spid.n, -up), vmul(spid.n, 0.62f))) : l;
        if (up < -0.1f) shade_dir = spid.n;
        cast_blob(vmad(b, f, -0.55f), vmul(r, 0.42f), vmul(f, 0.6f));
        cast_blob(vmad(b, f, 0.25f), vmul(r, 0.3f), vmul(f, 0.36f));
        for (i = 0; i < NLEG; i++) {
            cast_limb(hip[i], kn[i], 0.07f);
            cast_limb(kn[i], an[i], 0.055f);
            cast_limb(an[i], spid.ft[i].at, 0.035f);
        }
    }
}

static void draw_moth(void)
{
    v3 n = v3_(0, 1, 0), f, r;
    light_t l;
    float a;
    int i;

    f = mo.st == FLY ? unit(v3_(mo.v.x + 0.01f, 0.0f, mo.v.z)) : v3_(0.6f, 0, 0.8f);
    r = right_of(n, f);
    l.w = l.c = 0.0f;
    l.bright = 0;
    light_on(mo.p, -1, &l, 1.0f);
    a = mo.st == FLY ? fm_sinf(mo.flap * 6.2831853f) * 0.85f : 0.12f + 0.06f * fm_sinf(mo.flap * 6.2831853f);
    r3_ellipsoid(vmad(mo.p, n, 0.14f), vmul(r, 0.11f), vmul(n, 0.11f), vmul(f, 0.4f), skin(S_FUR), 0, &l);
    for (i = 0; i < 2; i++) {
        float s = i ? 1.0f : -1.0f, c = fm_cosf(a), sn = fm_sinf(a);
        v3 out = vadd(vmul(r, s * c), vmul(n, sn)), up = vadd(vmul(r, -s * sn), vmul(n, c)), at = vmad(vmad(mo.p, n, 0.18f), out, 0.42f);
        r3_ellipsoid(vmad(at, f, 0.1f), vmul(out, 0.46f), vmul(up, 0.03f), vmul(f, 0.3f), skin(S_WING), 0, &l);
        r3_ellipsoid(vmad(vmad(mo.p, n, 0.16f), vadd(out, vmul(f, -0.8f)), 0.3f), vmul(out, 0.28f), vmul(up, 0.025f), vmul(f, 0.24f), skin(S_WING), 0, &l);
    }
}

static void draw_ring(void)
{
    light_t l;
    int i;
    if (g.ring || room != 0)
        return;
    l.w = 215.0f; l.c = 120.0f; l.bright = 0;
    l.wd = unit(v3_(0.2f, 0.8f, -0.5f)); l.cd = l.wd;
    for (i = 0; i < 14; i++) {
        float a = (float)i * 0.44880f, c = fm_cosf(a), s = fm_sinf(a);
        r3_ellipsoid(vadd(LOST_RING, v3_(0.42f * c, 0.5f + 0.42f * s, 0.0f)), v3_(-0.11f * s, 0.11f * c, 0), v3_(0, 0, 0.075f), v3_(0.075f * c, 0.075f * s, 0), skin(S_GOLD), 0, &l);
    }
    r3_ellipsoid(vadd(LOST_RING, v3_(0, 1.05f, 0)), v3_(0.14f, 0, 0), v3_(0, 0.14f, 0), v3_(0, 0, 0.14f), skin(S_GLOBE), 1, &l);
    r3_glow(vadd(LOST_RING, v3_(0, 0.7f, 0)), 1.6f + 0.4f * fm_sinf(g.t * 3.0f), ADD(80, 64, 24));
}

static void draw_library(void)           /* the room's round things and its little lights */
{
    light_t l;
    float sw_ = fm_sinf(g.t * 3.1416f) * 0.55f;
    static const v3 HUB = {2.9f, 25.2f, 2.9f};
    static const v3 SPOKE[9] = {{0, 27.6f, 5.4f}, {0, 24.4f, 6.4f}, {0, 21.4f, 3.6f}, {0.3f, 20.6f, 0}, {3.6f, 21.2f, 0}, {6.6f, 24.2f, 0}, {5.6f, 28, 0.6f}, {5.0f, 28, 4.0f}, {2.0f, 28, 6.0f}};
    int i, k;
    l.bright = 0;
    l.w = 150.0f; l.c = 70.0f;
    l.wd = unit(vsub(SHADE, GLOBE)); l.cd = unit(v3_(0.5f, 0.5f, -0.7f));
    {
        float a = g.t * 0.1f, c = fm_cosf(a) * GLOBE_R, s = fm_sinf(a) * GLOBE_R;   /* the globe turns, just */
        r3_ellipsoid(GLOBE, v3_(c, 0.2f * s, s), v3_(0, GLOBE_R, 0), v3_(-s, 0, c), skin(S_GLOBE), 1, &l);
    }
    l.w = 130.0f; l.c = 40.0f; l.wd = unit(v3_(0.3f, 0.3f, -1)); l.cd = l.wd;
    r3_ellipsoid(v3_(25, 17, 36.35f), v3_(1.9f, 0, 0), v3_(0, 0, 0.12f), v3_(0, 1.9f, 0), skin(S_GOLD), 0, &l);
    {                                    /* its hands, and the hours */
        float am = g.clock * (6.2831853f / 60.0f), ah = g.clock * (6.2831853f / 720.0f), px = 25.0f + sw_, pz = case_st ? 38.3f : 36.93f;
        v3 m = v3_(fm_sinf(am), fm_cosf(am), 0), h = v3_(fm_sinf(ah), fm_cosf(ah), 0), c = DIAL;
        r3_ellipsoid(vmad(c, m, 0.7f), v3_(m.y * 0.09f, -m.x * 0.09f, 0), v3_(0, 0, 0.05f), vmul(m, 0.95f), skin(S_IRONS), 0, &l);
        r3_ellipsoid(vmad(c, h, 0.42f), v3_(h.y * 0.14f, -h.x * 0.14f, 0), v3_(0, 0, 0.06f), vmul(h, 0.66f), skin(S_IRONS), 0, &l);
        for (i = 0; i < 12; i++) {
            float a = (float)i * 0.5235988f, r = i % 3 ? 0.06f : 0.12f;
            r3_ellipsoid(vadd(c, v3_(1.66f * fm_sinf(a), 1.66f * fm_cosf(a), 0.1f)), v3_(r, 0, 0), v3_(0, 0, 0.06f), v3_(0, r, 0), skin(S_IRONS), 0, &l);
        }
        r3_ellipsoid(v3_(px, 5.6f, pz), v3_(0.75f, 0, 0), v3_(0, 0, 0.1f), v3_(0, 0.75f, 0), skin(S_GOLD), 0, &l);
        r3_line(v3_(25, 13.5f, pz), v3_(px, 6.0f, pz), ADD(80, 60, 20));
    }
    r3_ellipsoid(swing(v3_(0.75f, 9.4f, 24.1f), 0, 0), v3_(0.42f, 0, 0), v3_(0, 0.42f, 0), v3_(0, 0, 0.42f), skin(S_GOLD), 0, &l);
    {                                    /* the lamp's cord and its bead; the note's writing */
        v3 b = fix_at(F_CORD);
        r3_line(v3_(9.2f, 9.8f, 7.3f), b, ADD(72, 60, 32));
        r3_ellipsoid(b, v3_(0.17f, 0, 0), v3_(0, 0.22f, 0), v3_(0, 0, 0.17f), skin(S_GOLD), 0, &l);
        l.w = 200.0f;
        r3_ellipsoid(v3_(10.9f, 7.6f, 8.3f), v3_(0.55f, 0, 0), v3_(0, 0.02f, 0), v3_(0, 0, 0.55f), skin(S_PLATE), 0, &l);
    }
    l.w = 60.0f; l.c = 60.0f;
    l.bright = (uint8_t)g.lamp;
    r3_ellipsoid(SHADE, v3_(SHADE_R, 0, 0), v3_(0, SHADE_R * 0.86f, 0), v3_(0, 0, SHADE_R), skin(S_SHADE), 1, &l);
    l.bright = 1;
    {
        float fl = 0.03f * fm_sinf(g.t * 11.0f) + 0.02f * fm_sinf(g.t * 17.3f);
        r3_ellipsoid(v3_(38.2f + fl, 6.12f, 20.8f), v3_(0.1f, 0, 0), v3_(0, 0, 0.1f), v3_(fl, 0.3f, 0), skin(S_FLAME), 0, &l);
    }
    /* an old web in the corner over the desk */
    if (eng.pos.x < 34.0f && eng.pos.z < 34.0f)
        for (i = 0; i < 9; i++) {
            v3 a = SPOKE[i], b = SPOKE[i == 8 ? 0 : i + 1];
            r3_line(HUB, a, ADD(56, 60, 72));
            for (k = 1; k < 6; k++) {
                float t = (float)k * 0.165f;
                r3_line(lerp(HUB, a, t), lerp(HUB, b, t), ADD(40, 44, 56));
            }
        }
}

static void draw_kitchen(void)
{
    static const struct { float x, y, r; } PLATE[7] = {{41.7f, 14.45f, 1.05f}, {45.6f, 14.45f, 1.05f}, {47.9f, 14.45f, 1.05f}, {41.9f, 18.35f, 1.15f}, {44.4f, 18.35f, 1.15f}, {46.9f, 18.35f, 1.15f}, {48.6f, 10.4f, 0.95f}};
    static const struct { float x, y, z, r, h; uint8_t s; } JAR[8] = {{16.4f, 18.3f, 38.8f, 0.75f, 1.0f, S_MUG}, {18.6f, 18.1f, 38.9f, 0.65f, 0.8f, S_ONION}, {20.8f, 18.2f, 38.8f, 0.7f, 0.9f, S_COPPER},
        {27.4f, 18.4f, 38.8f, 0.75f, 1.1f, S_WOOL}, {30.2f, 18.1f, 38.9f, 0.7f, 0.8f, S_MUG}, {4.8f, 16.4f, 38.8f, 0.8f, 1.0f, S_COPPER}, {7.4f, 16.2f, 38.9f, 0.65f, 0.8f, S_ONION}, {10.6f, 16.5f, 38.8f, 0.8f, 1.1f, S_MUG}};
    light_t l;
    v3 k = GLOBE, lamp = SHADE, t = v3_(22.0f, 9.0f, 0.62f);
    int i;
    float dr = g.t * 0.4f;
    l.bright = 0;
    l.w = 150.0f; l.c = 70.0f; l.wd = unit(v3_(0.5f, 0.2f, -0.8f)); l.cd = unit(v3_(0.1f, 0.6f, -0.8f));
    /* the kettle: its body, lid, spout and bail; tipped once pulled over, and what it held on the fire */
    {
        float a = g.kettle * 1.25f, c = fm_cosf(a), n = fm_sinf(a);
        v3 up = v3_(0, c, -n), fw = v3_(0, n, c);
        k = vadd(k, v3_(0, -0.1f * g.kettle, -0.9f * g.kettle));
        r3_ellipsoid(k, v3_(1.35f, 0, 0), vmul(up, 1.25f), vmul(fw, 1.35f), skin(S_IRONS), 0, &l);
        r3_ellipsoid(vmad(k, up, 1.2f), v3_(0.3f, 0, 0), vmul(up, 0.22f), vmul(fw, 0.3f), skin(S_GOLD), 0, &l);
        r3_ellipsoid(vadd(vmad(k, up, 0.35f), v3_(1.5f, 0, 0)), vmul(fw, 0.17f), vadd(v3_(-0.12f, 0, 0), vmul(up, 0.12f)), vadd(v3_(0.42f, 0, 0), vmul(up, 0.42f)), skin(S_IRONS), 0, &l);
        for (i = 0; i < 7; i++) {
            float b = (float)i * 0.5236f, cb = fm_cosf(b), sb = fm_sinf(b);
            r3_ellipsoid(vadd(vmad(k, up, 0.7f + 1.35f * sb), v3_(1.05f * cb, 0, 0)), vadd(v3_(0.07f * cb, 0, 0), vmul(up, 0.07f * sb)), vmul(fw, 0.09f), vadd(v3_(-0.36f * sb, 0, 0), vmul(up, 0.36f * cb)), skin(S_IRONS), 0, &l);
        }
        if (!g.fire && g.kettle < 1.0f)
            for (i = 0; i < 9; i++) {
                float q = (float)i * 0.11f + g.kettle * 0.3f;
                r3_ellipsoid(v3_(20.2f + 0.25f * (float)(i % 3), 9.8f - 5.0f * q, 32.6f - 0.5f * q), v3_(0.2f, 0, 0), v3_(0, 0, 0.12f), v3_(0, 0.45f, 0), skin(S_PLATE), 0, &l);
            }
    }
    if (!g.drain) {                      /* the plug's chain, up out of the water and over the rim */
        v3 a = v3_(23.0f, 7.6f, 3.4f), b = v3_(25.75f, 9.12f, 2.9f), e = fix_at(F_CHAIN);
        for (i = 0; i < 9; i++) {
            v3 q = i < 6 ? lerp(a, b, (float)i * 0.2f) : lerp(b, e, (float)(i - 5) * 0.25f);
            r3_ellipsoid(q, v3_(0.1f, 0, 0), v3_(0, 0.08f, 0), v3_(0, 0, 0.1f), skin(S_GOLD), 0, &l);
        }
        r3_ellipsoid(e, v3_(0.24f, 0, 0), v3_(0, 0.2f, 0), v3_(0, 0, 0.24f), skin(S_GOLD), 0, &l);
    }
    /* plates on the dresser, facing the room; jars on the shelves */
    l.w = 120.0f; l.c = 60.0f; l.wd = unit(v3_(-0.6f, 0.2f, 0.7f)); l.cd = l.wd;
    for (i = 0; i < 7; i++) r3_ellipsoid(v3_(PLATE[i].x, PLATE[i].y, 0.85f), v3_(PLATE[i].r, 0, 0), v3_(0, 0.03f, 0.13f), v3_(0, PLATE[i].r, -0.12f), skin(S_PLATE), 0, &l);
    l.wd = unit(v3_(0.3f, 0.2f, -0.9f)); l.cd = l.wd;
    for (i = 0; i < 8; i++) {
        r3_ellipsoid(v3_(JAR[i].x, JAR[i].y, JAR[i].z), v3_(JAR[i].r, 0, 0), v3_(0, JAR[i].h, 0), v3_(0, 0, JAR[i].r), skin(JAR[i].s), 1, &l);
        r3_ellipsoid(v3_(JAR[i].x, JAR[i].y + JAR[i].h, JAR[i].z), v3_(JAR[i].r * 0.55f, 0, 0), v3_(0, 0.13f, 0), v3_(0, 0, JAR[i].r * 0.55f), skin(S_LEG), 0, &l);
    }
    /* a loaf on the board */
    l.w = 215.0f; l.c = 60.0f; l.wd = v3_(0, 1, 0);
    r3_ellipsoid(v3_(32.6f, 8.95f, 19.1f), v3_(0, 0, 0.75f), v3_(0, 0.72f, 0), v3_(1.35f, 0, 0), skin(S_ONION), 0, &l);
    /* the tap, and its drip */
    l.w = 90.0f; l.c = 150.0f; l.cd = unit(v3_(-0.2f, 0.7f, -0.3f));
    r3_ellipsoid(vadd(t, v3_(0, 1.0f, 0)), v3_(0.18f, 0, 0), v3_(0, 0, 0.18f), v3_(0, 1.05f, 0), skin(S_GOLD), 0, &l);
    r3_ellipsoid(vadd(t, v3_(0, 1.95f, 0.95f)), v3_(0.15f, 0, 0), v3_(0, 0.15f, 0), v3_(0, 0, 1.05f), skin(S_GOLD), 0, &l);
    r3_ellipsoid(vadd(t, v3_(0, 1.65f, 1.85f)), v3_(0.15f, 0, 0), v3_(0, 0, 0.15f), v3_(0, 0.34f, 0), skin(S_GOLD), 0, &l);
    r3_ellipsoid(vadd(t, v3_(0, 1.35f, 0.1f)), v3_(0.5f, 0, 0), v3_(0, 0.09f, 0), v3_(0, 0, 0.09f), skin(S_GOLD), 0, &l);
    dr -= fm_floorf(dr);
    {
        float f = dr > 0.8f ? (dr - 0.8f) * 2.5f : 0.0f, y = 10.3f - 21.0f * f * f;
        if (y > water_y() + 0.1f) r3_ellipsoid(v3_(22.0f, y, 2.47f), v3_(0.05f + 0.05f * dr, 0, 0), v3_(0, 0, 0.05f + 0.05f * dr), v3_(0, 0.09f + 0.05f * dr, 0), skin(S_PLATE), 0, &l);
    }
    /* what is in the refrigerator: milk, a cheese, and a fly too cold to fly */
    if (leaf_st) {
        l.w = 60.0f; l.c = 224.0f; l.wd = l.cd = unit(v3_(0.3f, 0.9f, 0));
        r3_ellipsoid(v3_(3.6f, 13.0f, 17.6f), v3_(0.8f, 0, 0), v3_(0, 1.5f, 0), v3_(0, 0, 0.8f), skin(S_MUG), 0, &l);
        r3_ellipsoid(v3_(3.6f, 12.25f, 21.3f), v3_(1.1f, 0, 0), v3_(0, 0.75f, 0), v3_(0, 0, 1.1f), skin(S_WOOL), 1, &l);
        r3_ellipsoid(v3_(3.4f, 2.1f, 21.0f), v3_(1.2f, 0, 0), v3_(0, 0.75f, 0), v3_(0, 0, 1.2f), skin(S_GOLD), 0, &l);
        if (!g.eaten) {
            v3 d = DINNER;
            float b = 0.12f * fm_sinf(g.t * 70.0f) * (fm_sinf(g.t * 2.3f) > 0.55f ? 1.0f : 0.0f);
            r3_ellipsoid(d, v3_(0, 0, 0.3f), v3_(0, 0.27f, 0), v3_(0.45f, 0, 0), skin(S_IRONS), 0, &l);
            r3_ellipsoid(vadd(d, v3_(0.52f, 0.05f, 0)), v3_(0, 0, 0.24f), v3_(0, 0.2f, 0), v3_(0.17f, 0, 0), skin(S_WOOL), 0, &l);
            for (i = 0; i < 2; i++) {
                float s = i ? 1.0f : -1.0f;
                r3_ellipsoid(vadd(d, v3_(-0.3f, 0.27f + b, s * 0.26f)), v3_(0, 0, 0.15f), v3_(0, 0.02f, 0), v3_(-0.42f, 0, s * 0.12f), skin(S_PLATE), 0, &l);
            }
        }
    }
    /* the lamp on its wire */
    l.bright = 1;
    r3_line(v3_(lamp.x, 28.0f, lamp.z), v3_(lamp.x, lamp.y + 1.2f, lamp.z), ADD(40, 30, 20));
    r3_ellipsoid(lamp, v3_(SHADE_R, 0, 0), v3_(0, SHADE_R * 0.8f, 0), v3_(0, 0, SHADE_R), skin(S_SHADE), 1, &l);
}
static void draw_things(void) { leaf_draw(); if (room == 0) draw_library(); else draw_kitchen(); }

static void draw_glows(void)
{
    int i;
    float wx = ROOMS[room].win[0] + 0.4f, ww = ROOMS[room].win[1] - ROOMS[room].win[0] - 0.8f, wy = ROOMS[room].win[2], wh = ROOMS[room].win[3] - ROOMS[room].win[2] - 0.4f;
    if (room == 1 || g.lamp) r3_glow(SHADE, 4.6f, ADD(80, 52, 24));
    if (room == 0) {
        r3_glow(v3_(48.6f, 3.4f, 20.0f), 7.0f, ADD(72, 36, 12));
        r3_glow(v3_(38.2f, 6.1f, 20.8f), 1.5f, ADD(80, 52, 20));
        if (leaf_st == 2) r3_glow(v3_(0.8f, 8.0f, 21.0f), 5.0f, ADD(40, 36, 24));
    } else {
        if (g.fire) r3_glow(v3_(21.6f, 4.8f, 32.4f), 3.4f, ADD(72, 32, 8));
        else if (g.kettle < 1.0f) r3_glow(v3_(21.6f, 5.0f + 4.0f * g.kettle, 31.5f), 2.0f + 5.0f * g.kettle, ADD(56, 56, 56));
        for (i = 0; i < 4 && g.fire; i++) {        /* steam */
            float t = g.t * 0.5f + (float)i * 0.25f;
            t -= fm_floorf(t);
            r3_glow(v3_(22.5f + 0.5f * t + 0.2f * fm_sinf(g.t + (float)i * 2.0f), 11.9f + 3.0f * t, 36.0f), 0.35f + 0.8f * t, t < 0.6f ? ADD(32, 32, 32) : ADD(16, 16, 16));
        }
        if (leaf_st) r3_glow(v3_(7.4f, 9.0f, 19.6f), 8.0f * leaf_a, ADD(40, 52, 64));
    }
    for (i = 0; i < 70; i++) {           /* dust, turning in the moonlight */
        uint32_t h = (uint32_t)i * 2654435761u;
        float a = (float)(h >> 24) * (1.0f / 256.0f), b = (float)(h >> 16 & 255u) * (1.0f / 256.0f), t = g.t * 0.02f + (float)(h >> 8 & 255u) * (1.0f / 256.0f);
        v3 p;
        t -= fm_floorf(t);
        p = v3_(wx + ww * a + t * 5.4f, wy + wh * b - t * 12.0f, 0.6f + t * 17.4f);
        p.x += 0.4f * fm_sinf(g.t * 0.7f + a * 20.0f);
        p.y += 0.4f * fm_sinf(g.t * 0.5f + b * 20.0f);
        if (p.y > 0.2f) r3_dot(p, i & 1 ? ADD(56, 72, 112) : ADD(32, 44, 80));
    }
}

static void fire_step(void)              /* flames climbing: each point the one below it, cooler, and a step aside */
{
    uint8_t *t = textures + (uint32_t)slot_of(T_FIRE) * TEX_BYTES;
    int x, y;
    for (x = 0; x < 64; x++) {
        int e = x < 32 ? x : 63 - x;
        heat[63 * 64 + x] = (uint8_t)(e < 5 ? 0 : 170u + (rnd() & 63u) + (e > 14 ? 20u : 0u));
    }
    for (y = 0; y < 63; y++) {
        uint32_t r = rnd();
        for (x = 0; x < 64; x++) {
            int s;
            r = r * 1664525u + 1013904223u;
            s = heat[(y + 1) * 64 + ((x + (int)(r >> 30) - 1 + (int)(r >> 29 & 1u) - 1) & 63)] - (int)((r >> 20 & 7u) * (x < 16 || x > 47 ? 5u : 3u) >> 2);
            heat[y * 64 + x] = (uint8_t)(s < 0 ? 0 : s);
        }
    }
    for (y = 0; y < 4096; y++) {
        uint32_t h = heat[y];
        t[y] = (uint8_t)(h < 92u ? 255u : 5u * 8u + (h >= 204u ? 7u : 3u + (h - 92u) / 28u));
    }
    for (y = 0; y < 32; y++) for (x = 0; x < 32; x++) t[4096 + y * 32 + x] = t[y * 128 + x * 2];
    for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) t[5120 + y * 16 + x] = t[y * 256 + x * 4];
}

/* ================================================================= camera === */
/* from u, over the spider's back, out to where the camera would like to be: how far before something is in the way */
static float view_room(v3 u, float tilt, v3 *dir)
{
    v3 eye = vmad(vmad(g.cp, g.cf, -g.dist * fm_cosf(tilt)), g.cn, 0.9f + g.dist * fm_sinf(tilt)), d;
    float l;
    hit_t h;
    eye = v3_(fm_clampf(eye.x, 0.35f, 51.65f), fm_clampf(eye.y, 0.35f, 27.65f), fm_clampf(eye.z, 0.35f, 39.65f));
    d = vsub(eye, u);
    l = len(d);
    d = vmul(d, 1.0f / (l + 1e-6f));
    if (ray(u, d, l + 0.3f, &h)) l = fm_maxf(h.t - 0.3f, 0.5f);
    *dir = d;
    return l;
}

static void camera_(float dt)
{
    v3 u, at, d;
    float k, l;
    hit_t h;
    if (g.st == ST_TITLE) {              /* the title: a slow look round the room */
        float a = g.t * 0.09f + 2.6f;
        eng.pos = v3_(26.0f + 15.0f * fm_cosf(a), 9.5f + 3.0f * fm_sinf(g.t * 0.13f), 20.0f + 9.0f * fm_sinf(a));
        at = v3_(26.0f - 12.0f * fm_cosf(a), 8.0f, 20.0f - 12.0f * fm_sinf(a));
        u = v3_(0, 1, 0);
        eng.d = unit(vsub(at, eng.pos));
    } else {
        k = fm_minf(1.0f, dt * 6.5f);
        g.cn = lerp(g.cn, spid.n, k);
        if (vdot(g.cn, g.cn) < 0.04f) g.cn = vmad(g.cn, spid.f, 0.3f);
        g.cn = unit(g.cn);
        g.cf = lerp(g.cf, spid.f, fm_minf(1.0f, dt * 8.0f));
        g.cf = vmad(g.cf, g.cn, -vdot(g.cf, g.cn));
        if (vdot(g.cf, g.cf) < 0.01f) g.cf = vmad(right_of(g.cn, spid.f), g.cn, 0.01f);
        g.cf = unit(g.cf);
        g.cp = lerp(g.cp, spid.vp, fm_minf(1.0f, dt * 14.0f));
        at = vmad(vmad(g.cp, g.cn, 1.0f + (g.tilt < 0.0f ? -9.0f * g.tilt : 0.0f)), g.cf, 1.3f);     /* tilted right down: it looks up */
        u = vmad(g.cp, g.cn, 0.9f);
        l = view_room(u, g.tilt + g.lift, &d);
        if (l < 2.6f) g.lift = fm_minf(g.lift + dt * 3.0f, 1.3f - g.tilt);   /* cramped: look from higher up */
        else if (g.lift > 0.0f) {
            v3 e;
            if (view_room(u, g.tilt + g.lift - 0.2f, &e) > 3.2f) g.lift = fm_maxf(g.lift - dt * 1.5f, 0.0f);
        }
        l = view_room(u, g.tilt + g.lift, &d);
        g.eye_l = l < g.eye_l ? l : fm_minf(l, g.eye_l + dt * 7.0f);         /* in at once, out gently */
        l = g.eye_l;
        eng.pos = vmad(u, d, l);
        u = g.cn;
        eng.d = unit(vsub(at, eng.pos));
    }
    eng.r = unit(vcross(u, eng.d));
    eng.u = vcross(eng.d, eng.r);
    /* where the thread goes: under the mark, a little over the middle */
    g.aim_ok = 0;
    if (g.st == ST_PLAY && ray(eng.pos, unit(vmad(eng.d, eng.u, 0.34f)), 60.0f, &h)) {
        v3 o = vmad(spid.p, spid.n, 0.5f), e = vsub(h.p, o);
        l = len(e);
        if (l > 1.2f) {
            ray(o, vmul(e, 1.0f / l), l + 0.5f, &h);
            g.aim = h.p;
            g.aim_ok = 1;
        }
    }
}

static void camera(float dt)
{
    ray_skip = -2;                       /* (loose things are no wall to it) */
    camera_(dt);
    ray_skip = -1;
    aim_things();
}

/* =================================================================== words === */
static int32_t words(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x + 1, y + 1, f, s, C_BLACK);
    return cv_text(x, y, f, s, c);
}
static void mid(int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { words(120 - text_w(f, s) / 2, y, f, s, c); }
static void dim_rows(int y0, int y1)     /* the picture darker behind words */
{
    if (y0 < cv_y0) y0 = cv_y0;
    if (y1 > cv_y1) y1 = cv_y1;
    uint16_t *p = cv_px + y0 * SCR, *e = cv_px + y1 * SCR;                   /* (fm1-base's canvas: no whole-word address promised) */
    for (; p < e; p++) *p = swap16((swap16(*p) >> 1) & 0x7BEFu);
}

static void big_name(int32_t y)          /* the name at twice the big face, in lamplight */
{
    static const char *const N[2] = {"DOWN", "UNDER"};
    for (int k = 0; k < 2; k++) {
        int32_t x = 120 - text_w(&FONT_L, N[k]);
        for (const char *s = N[k]; *s; s++) {
            uint32_t gi = glyph(&FONT_L, (uint8_t)*s), w = FONT_L.bw[gi], bpr = (w + 1u) / 2u;
            const uint8_t *gd = FONT_L.data + FONT_L.off[gi];
            for (uint32_t gy = 0; gy < FONT_L.h; gy++)
                for (uint32_t gx = 0; gx < w; gx++) {
                    uint32_t a = gd[gy * bpr + gx / 2u] >> (gx & 1u ? 0 : 4) & 15u;
                    int32_t px = x + 2 * ((int32_t)gx - FONT_L.pad), py = y + k * 50 + 2 * (int32_t)gy;
                    if (a < 5u) continue;
                    cv_rect(px + 2, py + 2, 2, 2, C_BLACK);
                    cv_rect(px, py, 2, 2, RGB(255, (uint32_t)(222 - (int32_t)gy * 3), (uint32_t)(150 - (int32_t)gy * 4)));
                }
            x += 2 * FONT_L.adv[gi];
        }
    }
}

static void marker(v3 p, uint16_t c)     /* the job, on the screen or at its edge */
{
    float x, y;
    int front = r3_project(p, &x, &y);
    if (!front) {
        float m = fm_maxf(fm_fabsf(x), fm_fabsf(y)) + 1e-6f;
        x = 119.5f + x / m * 200.0f;
        y = 119.5f - y / m * 200.0f;
    }
    if (front && x > 14.0f && x < 226.0f && y > 34.0f && y < 214.0f) {       /* seen: a small bracket over it */
        cv_rect((int32_t)x - 4, (int32_t)y - 15, 9, 2, c);
        cv_rect((int32_t)x - 2, (int32_t)y - 13, 5, 2, c);
        cv_rect((int32_t)x, (int32_t)y - 11, 1, 2, c);
    } else {
        int32_t xi = (int32_t)fm_clampf(x, 10.0f, 229.0f), yi = (int32_t)fm_clampf(y, 34.0f, 214.0f);
        cv_rect(xi - 5, yi - 5, 11, 11, C_BLACK);
        cv_rect(xi - 3, yi - 3, 7, 7, c);
    }
}

/* a clock face on a card: the note, held up to the light; or the tall clock's own, as large, to set beside it */
static void clock_card(int32_t x, int32_t y, float minutes, uint16_t paper, uint16_t edge, const char *name)
{
    const int32_t w = 84, cx = x + 42, cy = y + 42;
    const uint16_t ink = RGB(40, 34, 60);
    float am = minutes * (6.2831853f / 60.0f), ah = minutes * (6.2831853f / 720.0f);
    int i;
    cv_rect(x + 3, y + 3, w, w + 14, C_BLACK);
    cv_rect(x - 2, y - 2, w + 4, w + 18, edge);
    cv_rect(x, y, w, w + 14, paper);
    for (i = 0; i < 60; i++) {
        float b = (float)i * 0.1047198f, s = fm_sinf(b), c = fm_cosf(b);
        cv_rect(cx + (int32_t)(36.0f * s + 40.5f) - 40, cy - (int32_t)(36.0f * c + 40.5f) + 40, 2, 2, ink);
        if (i % 5 == 0) cv_rect(cx + (int32_t)(31.0f * s + 40.5f) - 40, cy - (int32_t)(31.0f * c + 40.5f) + 40, i % 15 ? 2 : 4, i % 15 ? 2 : 4, ink);
    }
    for (i = 0; i < 27; i++) cv_rect(cx + (int32_t)((float)i * fm_sinf(am) + 40.5f) - 40, cy - (int32_t)((float)i * fm_cosf(am) + 40.5f) + 40, 2, 2, ink);
    for (i = 0; i < 17; i++) cv_rect(cx - 1 + (int32_t)((float)i * fm_sinf(ah) + 40.5f) - 40, cy - 1 - (int32_t)((float)i * fm_cosf(ah) + 40.5f) + 40, 4, 4, ink);
    cv_text(cx - text_w(&FONT_XS, name) / 2, y + w - 1, &FONT_XS, name, ink);
}

static void hud(void)
{
    static const char *const FROM[3] = {"THE WEB: FIRST LESSONS", "THE LIBRARY", "THE KITCHEN"};
    uint32_t now = plat_ms();
    char b[32];
    if (g.st == ST_TITLE) {
        big_name(16);
        dim_rows(158, 222);
        mid(162, &FONT_M, "PRESS PLAY", C_WHITE);
        words(24, 185, &FONT_S, "<", RGB(255, 190, 100));
        words(210, 185, &FONT_S, ">", RGB(255, 190, 100));
        mid(185, &FONT_S, FROM[g.start], RGB(255, 190, 100));
        b[0] = 0;
        if (set.best) { char *e; put(b, sizeof b, "BEST TIME "); e = num(b + 10, set.best / 10u); *e++ = '.'; num(e, set.best % 10u); put(b, sizeof b, "  -  TEST 8"); }
        else put(b, sizeof b, "SELECT: START - TEST 8");
        mid(206, &FONT_XS, b, RGB(214, 206, 190));
    } else {
        const char *say = 0;
        int kk = find(L_KEY), key = held.on && kind(held.obj) == L_KEY;
        for (int i = 0; i < ntied; i++) key |= kind(tied[i].obj) == L_KEY;
        if (room == 1) {
            if (g.job == J_FRIDGE) marker(HANDLE, RGB(255, 214, 120));
            else if (g.job == J_DINNER) marker(vadd(DINNER, v3_(0, 0.5f, 0)), RGB(255, 214, 120));
        } else if (g.job >= J_DOOR && g.job != J_FREE) marker(v3_(1.0f, 9.0f, 21.0f), RGB(255, 214, 120));
        else if (g.job == J_GRAB) marker(vmad(lo[find(L_WOOL) < 0 ? 0 : find(L_WOOL)].p, v3_(0, 1, 0), 0.7f), RGB(255, 214, 120));
        else if (g.job == J_MOTH) marker(vadd(NOTE, v3_(0, 0.6f, 0)), RGB(255, 214, 120));
        else if (g.job == J_CLOCK) marker(vadd(DIAL, v3_(0, 2.4f, 0)), RGB(255, 214, 120));
        else if (g.job == J_KEY && kk >= 0) marker(key ? KEYHOLE : vmad(lo[kk].p, v3_(0, 1, 0), 0.4f), RGB(255, 214, 120));
        if (spid.mode != M_WALK) ;
        else if (held.on && held.obj >= NLOOSE) say = fix_of(held.obj) == F_HAND ? "K2: TURN THE HANDS   CUT: LET GO" : "K2: PULL   CUT: LET GO";
        else if (held.on) say = lo[held.obj].mass > 5.0f ? "K2: GO TO IT   CUT: LET GO" : "WEB: TIE IT THERE   K2: REEL   CUT: LET GO";
        else if (!g.note && note_near(12.0f)) say = "A NOTE! COME CLOSER TO READ IT";
        else if (aim_obj >= NLOOSE) { static const char *const F[4] = {"WEB: THE LAMP'S CORD", "WEB: THE CLOCK'S HAND", "WEB: THE KETTLE", "WEB: THE PLUG'S CHAIN"}; say = F[fix_of(aim_obj)]; }
        else if (aim_obj >= 0) say = "WEB: GRAB IT";
        else if (ntied) say = "WEB: SWING THERE   K2: HOIST   CUT: DROP";
        else if (g.time < 60.0f) say = "WEB: SWING THERE";
        if (aim_obj >= 0) {                              /* brackets round what it would catch */
            float x, y;
            if (r3_project(thing_at(aim_obj), &x, &y)) {
                float z = vdot(vsub(thing_at(aim_obj), eng.pos), eng.d);
                int32_t r = (int32_t)fm_clampf(thing_r(aim_obj) * 1.3f * FOCAL / z, 6.0f, 60.0f), xi = (int32_t)x, yi = (int32_t)y, l = r / 2;
                uint16_t c = RGB(255, 236, 170);
                for (int k = 0; k < 4; k++) {
                    int32_t cx = xi + (k & 1 ? r : -r), cy = yi + (k & 2 ? r : -r);
                    cv_rect(k & 1 ? cx - l + 1 : cx, cy, l, 1, c);
                    cv_rect(cx, k & 2 ? cy - l + 1 : cy, 1, l, c);
                }
            }
        }
        if (g.aim_ok && spid.mode == M_WALK && aim_obj < 0) {             /* the thread's mark */
            float x, y;
            if (r3_project(g.aim, &x, &y) && x > 4 && y > 4 && x < 236 && y < 236) {
                int32_t xi = (int32_t)x, yi = (int32_t)y;
                uint16_t c = RGB(210, 226, 255);
                cv_rect(xi - 4, yi, 3, 1, c); cv_rect(xi + 2, yi, 3, 1, c); cv_rect(xi, yi - 4, 1, 3, c); cv_rect(xi, yi + 2, 1, 3, c);
            }
        }
        words(8, 5, &FONT_XS, JOBS[g.job][2], RGB(255, 226, 170));
        if (say) { dim_rows(206, 221); mid(206, &FONT_XS, say, RGB(214, 224, 240)); }
        if (now < g.msg_until && g.msg[0][0]) {
            dim_rows(24, 72);
            mid(27, &FONT_M, g.msg[0], C_WHITE);
            mid(52, &FONT_S, g.msg[1], RGB(255, 200, 120));
        }
        if (room == 0 && held.on && held.obj >= NLOOSE && fix_of(held.obj) == F_HAND) {
            clock_card(g.note ? 28 : 78, 78, g.clock, RGB(236, 196, 104), g.right > 0.0f ? RGB(120, 255, 140) : RGB(120, 72, 24), "THE CLOCK");
            if (g.note) clock_card(128, 78, (float)(g.goal * 60), RGB(236, 222, 184), RGB(150, 136, 100), "THE NOTE");
        } else if (g.note && note_near(NOTE_READ)) clock_card(78, 78, (float)(g.goal * 60), RGB(236, 222, 184), RGB(150, 136, 100), "THE NOTE");
        for (int k = 1; k <= 4; k++) if (g.fade * 4.4f > (float)k) dim_rows(0, SCR);
        if (g.fade > 0.95f) dim_rows(0, SCR);
        if (g.st == ST_PAUSE) { dim_rows(100, 140); mid(108, &FONT_M, "PAUSED", C_WHITE); }
    }
#ifndef PLAT_HOST
    if (set.numbers) {                   /* what this FM-1 manages: pictures a second, and ms to draw one */
        uint32_t fps = g.us_frame ? 10000000u / g.us_frame : 0u;
        char *e = num(b, fps / 10u);
        *e++ = '.'; e = num(e, fps % 10u); *e = 0;
        put(b, sizeof b, " FPS  DRAW ");
        e = b; while (*e) e++;
        num(e, g.us_draw / 1000u);
        put(b, sizeof b, set.fast ? " MS  FAST" : " MS  FINE");
        dim_rows(222, 240);
        words(8, 223, &FONT_XS, b, RGB(170, 255, 190));
    }
#endif
}

/* =================================================================== frame === */
#ifdef PLAT_HOST
static int host_stray, host_stuck, host_still, host_n, host_sum;
static uint32_t host_kpx;
static v3 host_was;
#endif

static void scene(void)                  /* the band eng.y0 .. eng.y1 */
{
    r3_zclear();
    r3_quads(quads);
    poll();
    draw_things();
    draw_spider();
    draw_moth();
    draw_ring();
    loose_draw();
    if (spid.mode != M_WALK) r3_line(vmad(spid.vp, spid.vf, -0.6f), spid.silk, ADD(120, 130, 150));
    draw_glows();
    if (eng.fast)
        for (int y = eng.y0; y < eng.y1; y += 2) {
            const uint16_t *a = cv_px + y * SCR;
            uint16_t *b = cv_px + (y + 1) * SCR;
            for (int x = 0; x < SCR; x++) b[x] = a[x];
        }
    hud();
}

void app_frame(void)
{
    uint32_t now = plat_ticks24(), t0, us;
    float dt;
    us = (now - g.frame_at) / PLAT_TICKS_PER_US;
    g.frame_at = now;
    dt = fm_clampf((float)us * 1e-6f, 0.004f, 0.06f);
#ifdef PLAT_HOST
    dt = 0.032f;                        /* the simulator's frames are all alike */
    if (plat_ms() - g.last < 31u) return;
    g.last = plat_ms();
#endif
    if (us < 1000000u) g.us_frame = g.us_frame ? g.us_frame + ((int32_t)(us - g.us_frame) >> 4) : us;
    input();
    eng.fast = set.fast;
    if (g.st != ST_PAUSE) {
        g.t += dt;
        if (g.t > 4000.0f) g.t = 0.0f;
        if (g.st == ST_PLAY && g.job != J_FREE) g.time += dt;
        if (g.go < 0) spider_step(dt);
        doors(dt);
        moth_step(dt, g.lamp);
        loose_step(dt);
        if (g.st == ST_PLAY && g.go < 0) { jobs(dt); hints(dt); }
        for (int k = 0; k < NLOOSE; k++) light_on(lo[k].p, -1, &lo[k].lt, 1.0f);
        light_on(spid.p, spid.surf, &spid.lt, fm_minf(1.0f, dt * 7.0f));
#ifdef PLAT_HOST
        if (spid.mode == M_WALK) {
            hit_t h;
            static int bad_run;
            int ok = ray(vmad(spid.p, spid.n, PROBE), vmul(spid.n, -1.0f), PROBE + 0.03f, &h) && fm_fabsf(vdot(spid.f, spid.n)) < 0.01f && fm_fabsf(vdot(spid.f, spid.f) - 1.0f) < 0.01f;
            bad_run = ok ? 0 : bad_run + 1;
            if (bad_run == 3) { host_stray++; printf("  stray at %.2f %.2f %.2f n %.0f %.0f %.0f\n", spid.p.x, spid.p.y, spid.p.z, spid.n.x, spid.n.y, spid.n.z); }
            v3 dd = vsub(spid.p, host_was);
            if ((g.keys & K_WALK) && vdot(dd, dd) < 0.0004f && over < 0.3f) { if (++host_still == 25) { host_stuck++; printf("  stuck at %.2f %.2f %.2f n %.1f %.1f %.1f f %.2f %.2f %.2f\n", spid.p.x, spid.p.y, spid.p.z, spid.n.x, spid.n.y, spid.n.z, spid.f.x, spid.f.y, spid.f.z); } } else host_still = 0;
            host_was = spid.p;
        }
        host_kpx = eng.pixels / 1000u > host_kpx ? eng.pixels / 1000u : host_kpx;
        host_sum += eng.pixels / 1000u; host_n++;
#endif
        g.fire_t += dt;
        if (g.fire_t > 0.055f) { g.fire_t = 0.0f; fire_step(); }
        {                                /* what is near is what is heard */
            v3 a = vsub(spid.p, v3_(ROOMS[room].fire[0], ROOMS[room].fire[1], ROOMS[room].fire[2])), c = vsub(spid.p, mo.p);
            static int32_t tick;
            int32_t tk = (int32_t)(g.t + 0.5f);
            float cl;
            amb_fire = room == 0 ? 0.06f + 14.0f / (vdot(a, a) + 45.0f) : g.fire ? 0.03f + 5.0f / (vdot(a, a) + 45.0f) : 0.0f;
            amb_moth = room == 0 && mo.st == FLY ? 5.0f / (vdot(c, c) + 9.0f) : 0.0f;
            amb_cricket = spid.p.z < 6.0f ? 0.8f : 0.4f;
            a = vsub(spid.p, v3_(25.0f, 10.0f, 37.0f));
            cl = 5.0f / (vdot(a, a) + 50.0f);
            if (room == 1) {
                static float was;
                float dr = g.t * 0.4f;
                dr -= fm_floorf(dr);
                a = vsub(spid.p, v3_(22.0f, 6.0f, 2.5f));
                if (dr < was) snd(SND_SINE, 1150.0f, 6.0f / (vdot(a, a) + 40.0f), 26.0f, 9000.0f);           /* plink */
                was = dr;
                a = vsub(spid.p, v3_(4.0f, 4.0f, 19.6f));
                amb_hum = 3.0f / (vdot(a, a) + 60.0f);
            } else amb_hum = 0.0f;
            if (tk != tick && room == 0) { tick = tk; snd(SND_TRI, tk & 1 ? 1250.0f : 980.0f, cl, 9.0f, 0.0f); }
        }
    }
    camera(dt);
    eng.flick = (uint32_t)(int)(250.0f + 6.0f * fm_sinf(g.t * 9.3f) + 5.0f * fm_sinf(g.t * 14.9f + 1.0f));
    loose_faces();
    /* the picture in two bands: while one goes out to the screen the other is drawn, and nobody waits. A band's memory
     * is free once the next one's sending has begun, which itself waits for it (lcd_blit) */
    us = 0;
    for (int k = 0; k < 2; k++) {
        t0 = plat_ticks24();
        cv_w = cv_h = SCR;
        cv_oy = 0;
        eng.y0 = cv_y0 = k * (SCR / 2);
        eng.y1 = cv_y1 = (k + 1) * (SCR / 2);
        scene();
        us += (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
        lcd_blit(0, (uint32_t)eng.y0, SCR, SCR / 2, cv_px + eng.y0 * SCR);
    }
    g.us_draw = g.us_draw ? g.us_draw + ((int32_t)(us - g.us_draw) >> 3) : us;
    plat_glow(1);
    plat_leds((g.st == ST_TITLE ? 1u << B_PLAY : 0u) | g.btn, g.st == ST_PLAY ? K_WALK | K_BACK | K_JUMP | K_WEB | K_CUT : 0u);
    ann_tick(plat_ms());
    if (ann_on() && ann_where()) ann_say(g.st == ST_TITLE ? "DOWN UNDER. PRESS PLAY" : g.spoken, 0, ANN_NOW);
}

/* =================================================================== start === */
static void lut_make(void)
{
    /* the ramps' brightest colours, as light: mahogany, oak, green paper, red, cream, gold, blue, spider and stone */
    static const float R[8][3] = {{0.52f, 0.20f, 0.085f}, {0.74f, 0.42f, 0.19f}, {0.24f, 0.46f, 0.27f}, {0.72f, 0.10f, 0.075f},
                                  {0.92f, 0.82f, 0.62f}, {1.0f, 0.66f, 0.17f}, {0.16f, 0.25f, 0.60f}, {0.66f, 0.52f, 0.38f}};
    static const float WC[3] = {1.0f, 0.60f, 0.27f}, CC[3] = {0.24f, 0.42f, 0.95f};
    for (int t = 0; t < 64; t++) {
        float sh = fm_powf(((float)(t & 7) + 0.75f) / 7.75f, 1.75f);
        for (int w = 0; w < 16; w++)
            for (int c = 0; c < 8; c++) {
                float lw = (float)w / 15.0f, lc = (float)c / 7.0f, v[3];
                for (int k = 0; k < 3; k++) {
                    float e = R[t >> 3][k] * sh * (lw * lw * 3.4f * WC[k] + lc * lc * 1.5f * CC[k]);
                    if ((t >> 3) == 5) e += 0.35f * lw * lw * sh * sh * (k == 2 ? 0.5f : 1.0f);   /* gold and flame, whiter at the top */
                    e = 1.0f - fm_expf(-1.7f * e);
                    v[k] = fm_powf(e + 1e-5f, 0.4545f) * 255.0f;
                }
                lut[w << 9 | c << 6 | t] = swap16(RGB((uint32_t)v[0], (uint32_t)v[1], (uint32_t)v[2]));
            }
    }
}

void app_init(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC) {
        set.magic = SET_MAGIC;
        set.best = 0;
        set.fast = 0;
        set.numbers = 1;                 /* (on while the room is a test) */
        set.learned = set.rsv = 0;
    }
}

void app_ui_init(void)
{
    int t;
    g.start = set.learned ? 1 : 0;
    room_load(0);
    lut_make();
    eng.fb = cv_px;
    eng.zb = zbuf;
    eng.tex = textures;
    eng.lm = lightmap;
    eng.lut = lut;
    eng.flick = 256u;
    for (t = 0; t < 40; t++) fire_step();
    g.tilt = 0.36f;
    g.dist = 4.5f;
    spid.lt.w = 100.0f;
    g.frame_at = plat_ticks24();
    title();
}

int app_expect(const char *what, int *got)
{
#ifdef PLAT_HOST
    struct { const char *n; int v; } E[] = {
        {"state", g.st}, {"job", g.job}, {"held", held.on ? held.obj : -1}, {"tied", ntied}, {"aimobj", aim_obj}, {"hung", (int)(g.hung * 10.0f)}, {"keyy", find(L_KEY) < 0 ? -1 : (int)lo[find(L_KEY)].p.y}, {"lamp", g.lamp}, {"fire", g.fire}, {"water", (int)(g.water * 10.0f)}, {"note", g.note}, {"case", case_st}, {"goal", g.goal}, {"minutes", (int)g.clock}, {"clockok", (int)g.clock == g.goal * 60}, {"has_block", find(L_BLOCK) >= 0}, {"woolx", (int)lo[L_WOOL].p.x}, {"ring", g.ring}, {"mode", spid.mode}, {"steps", (int)spid.steps},
        {"x", (int)spid.p.x}, {"y", (int)spid.p.y}, {"z", (int)spid.p.z}, {"nx", (int)(spid.n.x * 1.01f)}, {"ny", (int)(spid.n.y * 1.01f)}, {"nz", (int)(spid.n.z * 1.01f)},
        {"quads", nquads == (int)ROOM_QUADS[room] && nlux == (int)ROOM_LUX[room]}, {"room", room}, {"leaf", leaf_st}, {"eaten", g.eaten}, {"load", (int)(g.load * 10.0f)}, {"start", g.start}, {"slots", nslot}, {"trips", host_trips}, {"moth", mo.st}, {"fast", set.fast}, {"drawn", (int)eng.drawn}, {"kpx_most", (int)host_kpx}, {"kpx_mean", host_n ? host_sum / host_n : 0}, {"stray", host_stray}, {"stuck", host_stuck},
    };
    if (!strncmp(what, "pose", 4)) {     /* poseN: stand it somewhere */
        static const struct { v3 o, d, f; } PO[] = {
            {{44, 4, 14}, {0, -1, 0}, {0.7f, 0, 0.7f}}, {{0.5f, 14, 10}, {-1, 0, 0}, {0, 0.7f, 0.7f}}, {{24, 20, 20}, {0, 1, 0}, {0.7f, 0, 0.7f}},
            {{14, 12, 9}, {0, -1, 0}, {-0.8f, 0, -0.6f}}, {{36, 25, 38}, {0, -1, 0}, {1, 0, 0}}, {{20, 14, 35}, {0, 0, 1}, {0.6f, 0.8f, 0}},
            {{15, 15, 6.2f}, {0, -1, 0}, {1, 0, 0}}, {{38, 12, 30}, {0, -1, 0}, {1, 0, -0.9f}}, {{24, 9, 5}, {0, -1, 0}, {0.1f, 0, -1}}, {{45, 10, 25}, {1, 0, 0}, {0, 0.4f, -1}}};
        int k = what[4] - '0';
        hit_t h;
        if (ray(PO[k].o, PO[k].d, 60, &h)) {
            spid.p = h.p; spid.n = h.n; spid.surf = h.surf; spid.mode = M_WALK; spid.f = unit(vmad(PO[k].f, h.n, -vdot(PO[k].f, h.n)));
            spid.vp = spid.p; spid.vn = spid.n; spid.vf = spid.f; g.cp = spid.p; g.cn = spid.n; g.cf = spid.f; g.turn = 0;
            for (int i = 0; i < NLEG; i++) { spid.ft[i].at = rest_foot(i, 0); spid.ft[i].t = 1; }
        }
        *got = k;
        return 1;
    }
    if (!strncmp(what, "near", 4)) {     /* nearN: stand it a little way from thing N, looking at it */
        int i = what[4] - '0';
        hit_t h;
        v3 d = kind(i) == L_KEY ? v3_(0.9f, 0, -0.45f) : v3_(0.5f, 0, 0.86f);
        ray_skip = -2;
        ray(vadd(vmad(lo[i].p, d, kind(i) == L_KEY ? 2.4f : 4.5f), v3_(0, 1.5f, 0)), v3_(0, -1, 0), 40, &h);
        ray_skip = -1;
        place();
        spid.p = h.p; spid.n = h.n; spid.surf = h.surf; spid.f = unit(vmul(d, -1.0f)); spid.vp = spid.p; spid.vf = spid.f; g.cp = spid.p; g.cf = spid.f; g.cn = spid.n = h.n;
        for (int k = 0; k < NLEG; k++) spid.ft[k].at = rest_foot(k, 0);
        *got = 1;
        return 1;
    }
    if (!strcmp(what, "grabkey")) { grab(find(L_KEY)); *got = 1; return 1; }
    if (!strcmp(what, "grabblock")) { grab(find(L_BLOCK)); *got = 1; return 1; }
    if (!strncmp(what, "grab", 4)) { grab(what[4] - '0'); *got = 1; return 1; }
    if (!strncmp(what, "at", 2) && what[2] >= '0' && what[2] <= '9') {       /* atX.Y.Z.D: drop it on what is below there, looking D degrees round */
        int v[4] = {0, 0, 0, 0}, k = 0;
        hit_t h;
        for (const char *c = what + 2; *c; c++) if (*c == '.') k++; else v[k] = v[k] * 10 + *c - '0';
        *got = 0;
        if (ray(v3_((float)v[0], (float)v[1], (float)v[2]), v3_(0, -1, 0), 40, &h)) {
            stand(h.p, v3_(cosf((float)v[3] / 57.296f), 0, sinf((float)v[3] / 57.296f)));
            spid.surf = h.surf;
            *got = 1;
        }
        return 1;
    }
    if (!strcmp(what, "opened")) { if (!leaf_st) leaf_open(); *got = 1; return 1; }
    if (!strcmp(what, "onhandle")) { tie(HANDLE); *got = 1; return 1; }
    if (!strcmp(what, "settime")) { g.clock = (float)(g.goal * 60); *got = 1; return 1; }
    if (!strcmp(what, "overdoor")) { tie(v3_(0.62f, 19.5f, 24.1f)); *got = 1; return 1; }
    if (!strcmp(what, "tochance")) { v3 a = v3_(20.0f, 26.6f, 20.0f); tie(a); *got = 1; return 1; }
    if (!strcmp(what, "inside")) {       /* things that have got out of the room, or into something */
        *got = 0;
        for (int i = 0; i < NLOOSE; i++) {
            v3 p = lo[i].p;
            if (lo[i].shut) continue;
            if (p.x < 0.1f || p.x > 51.9f || p.y < 0.1f || p.y > 27.9f || p.z < 0.1f || p.z > 39.9f || p.x != p.x) (*got)++;
        }
        return 1;
    }
    for (unsigned i = 0; i < sizeof E / sizeof E[0]; i++)
        if (!strcmp(what, E[i].n)) { *got = E[i].v; return 1; }
#endif
    (void)what; (void)got;
    return 0;
}
