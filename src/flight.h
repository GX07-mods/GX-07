/* Flight model for the gimbal bike. Pure maths: no game calls, so the same code runs in the test simulator.
   Units: metres, seconds, radians. Axes as in the game: R right, F forward, U up. */
#ifndef FLIGHT_H
#define FLIGHT_H
#include <math.h>
typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vmul(V3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static inline V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float x, float a, float b) { float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
#define DEG 0.01745329252f
#define GRAV 20.0f              /* the game's gravity: 0.008 units/step^2 at 50 steps a second */
#define NOZ_DOWN 90.f
#define NOZ_MAX  108.f          /* past straight down: thrust points slightly backwards, for braking */

typedef struct { float topSpeed, climb, nozzleRate, agility; int autoCatch; } FlightCfg;
typedef struct {
    float nozzle;               /* degrees: 0 = straight back, 90 = straight down */
    int   engaged;              /* turbines running */
    int   autoMode;             /* 0 = pilot holds the nozzles, 1 = swinging down to hover, 2 = swinging back to cruise */
    float spool;                /* 0..1 turbine speed */
    float thrust;               /* m/s^2, current */
    float vecYaw, vecPitch;     /* inner gimbal deflection for display, -1..1 */
    float load;                 /* thrust / full thrust, for flames and sound */
    float groundTime, airTime;
    int   mode;                 /* M_LAND, M_SURF, M_DIVE */
    float ski, fin, cleat, canopy;      /* 0 folded .. 1 out: water skis, dive planes, tyre cleats */
    float launch;               /* seconds of forced climb when leaving the water */
    int   surfacing, caught;    /* rising from a dive to take off; saved from a long fall */
    float noseHold, waveV, waveOld; int waveHas, brakeHeld;
    int   manual;               /* pilot is turning the nozzles by hand (Hydra style) instead of the easy flight computer */
    float holdZ, accel; int holdOn;
    float turbo;                /* shift: afterburner, on the road and in the air */
    int   down;                 /* asked to land: sinks to the ground by itself and is a motorcycle again */
    float rollStep;             /* barrel roll: how far to turn the body round its nose this step (the plugin does it, the game would damp it) */
    float spin, spinA; int spinWas;         /* barrel roll: direction, how far round */
    float turn, roll, brake, wing, flapP;   /* smoothed steering; what the flaps show: roll, air brake, wings 0..1, pitch */
    int   event;                /* one-shot for effects: 1 splash, 2 dived, 3 came up, 4 caught a fall */
} Flight;
enum { M_LAND, M_SURF, M_DIVE };
typedef struct { float throttle, steer, pitch, rudder, gimbal; int toggle, pilot; float dive; int getOff; float lift; int autop; V3 want; float height; int boost; } FlightIn;  /* -1..1 each; pitch + = nose up; gimbal + = down; dive: +1 go down, -1 come up */
typedef struct {
    V3 R, F, U;                 /* orientation */
    V3 v, w;                    /* velocity, spin before the game's own step */
    V3 vGame, wGame;            /* after the game's own step (tyres, springs, gravity already in) */
    int contact;                /* any wheel on something, or in water */
    float height;               /* above ground or water, large if unknown */
    int overWater;
    int hasWater; float sub, depth;   /* water here; how far the wheels' lowest point is under the surface; water depth */
    int loose;                  /* wheels on sand, dirt, grass, mud */
} Body;

static void flightControls(Flight *s, const FlightIn *in, const Body *b, const FlightCfg *c, float dt) {
    float vf = vdot(b->v, b->F), g = in->gimbal;
    if (!in->pilot) { s->engaged = 0; s->autoMode = 0; }
    else {
        if (!s->engaged && (g > 0.15f || in->toggle)) { s->engaged = 1; if (in->toggle) s->autoMode = 1; }
        else if (in->toggle) s->autoMode = (s->autoMode == 1 || (s->autoMode == 0 && s->nozzle > 45.f)) ? 2 : 1;
        if (fabsf(g) > 0.15f) s->autoMode = 0;
    }
    if (c->autoCatch && in->pilot && !s->engaged && s->airTime > 1.5f && b->v.z < -14.f && b->height > 9.f) { s->engaged = 1; s->autoMode = 1; s->caught = 1; s->event = 4; }
    if (s->caught && (b->contact || b->v.z > -1.5f || in->throttle > 0.3f)) s->caught = 0;
    float want = s->nozzle, rate = c->nozzleRate;
    if (s->caught) rate = 170.f;
    if (!s->engaged) { want = 0.f; rate = 60.f; }
    else if (s->autoMode == 1) want = vf > 14.f ? lerpf(NOZ_DOWN, NOZ_MAX, smooth(vf, 14.f, 30.f)) : NOZ_DOWN;
    else if (s->autoMode == 2) {
        /* never swing back faster than the airflow can take over the weight */
        want = b->contact ? 0.f : lerpf(48.f, 0.f, smooth(vf, 16.f, 34.f));
        if (want < 0.5f && s->nozzle < 0.6f) { want = 0.f; s->autoMode = 0; }
    } else if (fabsf(g) > 0.15f) want = g > 0 ? NOZ_MAX : 0.f, rate *= fabsf(g);
    s->nozzle += clampf(want - s->nozzle, -rate * dt, rate * dt);
    s->nozzle = clampf(s->nozzle, 0.f, NOZ_MAX);
    s->groundTime = b->contact ? s->groundTime + dt : 0.f;
    s->airTime = b->contact ? 0.f : s->airTime + dt;
    if (s->engaged && s->nozzle < 1.f && s->groundTime > 0.5f && s->autoMode != 1 && g < 0.15f) { s->engaged = 0; s->autoMode = 0; }
    s->spool += clampf((s->engaged ? 1.f : 0.f) - s->spool, -1.1f * dt, 1.6f * dt);
}

/* Returns 1 and writes vOut/wOut if the turbines are doing anything this step. */
static int flyStep(Flight *s, const FlightIn *in, const Body *b, const FlightCfg *c, float dt, V3 *vOut, V3 *wOut) {
    flightControls(s, in, b, c, dt);
    if (s->spool < 0.01f || dt <= 0.f) { s->thrust = 0; s->load = 0; s->vecYaw *= 0.8f; s->vecPitch *= 0.8f; return 0; }
    const float Tmax = 34.f, th = s->nozzle * DEG, sn = sinf(th), cs = cosf(th);
    V3 d = vadd(vmul(b->F, cs), vmul(b->U, sn));
    V3 v = b->contact ? b->vGame : b->v;
    float vf = vdot(v, b->F), wing = smooth(vf, 6.f, 32.f), hov = clampf(sn, 0.f, 1.f);
    float up = in->throttle > 0 ? in->throttle : 0, dn = in->throttle < 0 ? -in->throttle : 0;

    /* --- throttle: the flight computer holds height, the pilot asks for climb or sink */
    float climb = up * c->climb - dn * c->climb * 0.8f;
    if (s->launch > 0) { s->launch -= dt; climb = fmaxf(climb, 5.f); }
    if (b->height < 7.f && climb < 0) climb = -lerpf(1.6f, -climb, smooth(b->height, 1.f, 7.f));       /* soft touchdown */
    if (b->overWater && b->height < 1.4f && climb < 1.f && dn < 0.1f) climb = (1.4f - b->height) * 3.f; /* hands off it hovers over water; S sets it down */
    float need = GRAV * (1.f - wing) + clampf((climb - v.z) * 3.2f, -14.f, 14.f);
    float Tv = d.z > 0.2f ? clampf(need / d.z, 0.f, Tmax) * smooth(hov, 0.12f, 0.45f) : 0.f;
    if (b->contact && up < 0.05f && !b->overWater && s->launch <= 0) Tv = fminf(Tv, GRAV * 0.30f) * smooth(hov, 0.86f, 0.99f);  /* idling on its wheels: no creep */
    float Tf = Tmax * (s->autoMode == 2 ? fmaxf(up, 0.8f) : up) * clampf(cs, 0.f, 1.f);
    float T = clampf(fmaxf(Tv, Tf), 0.f, Tmax) * s->spool;
    s->thrust += clampf(T - s->thrust, -110.f * dt, 110.f * dt);
    s->load = clampf(s->thrust / Tmax, 0.f, 1.f);
    v = vadd(v, vmul(d, s->thrust * dt));

    if (!b->contact) {
        v.z -= GRAV * dt;
        v.z += GRAV * wing * dt;                                                                       /* body lift at speed */
        v = vadd(v, vmul(b->F, -GRAV * 0.30f * b->F.z * wing * dt));                                    /* climbing costs speed, diving gives it */
        float sp = vlen(v), k = Tmax / (c->topSpeed * c->topSpeed);
        float drag = k * sp + dn * (1.f - hov) * 0.55f;                                                 /* S in cruise = air brake */
        v = vmul(v, 1.f / (1.f + drag * dt));
        /* hover: settle sideways and forward drift; cruise: the bike goes where its nose points */
        float hd = 1.f - expf(-0.75f * hov * (1.f - wing) * dt * (fabsf(in->pitch) > 0.1f ? 0.6f : 1.6f));
        if (s->autoMode != 2) { v.x -= v.x * hd; v.y -= v.y * hd; }
        float f2 = vdot(v, b->F); V3 side = vsub(v, vmul(b->F, f2)); float keep = expf(-2.4f * wing * dt);
        if (f2 > 0) { float s0 = vlen(v); v = vadd(vmul(b->F, f2), vmul(side, keep)); float s1 = vlen(v); if (s1 > 0.1f) v = vmul(v, lerpf(1.f, s0 / s1, 0.8f)); }
        float latv = vdot(v, b->R); v = vsub(v, vmul(b->R, latv * (1.f - expf(-1.2f * dt))));
        if (b->v.z > 0 && b->height > 900.f) v.z *= expf(-1.5f * dt);
    }

    /* --- attitude */
    float pitch = asinf(clampf(b->F.z, -1.f, 1.f)), bank = atan2f(-b->R.z, b->U.z);
    float ag = c->agility;
    float bankT = in->steer * lerpf(15.f, 58.f, wing) * DEG;
    float yawR = (in->steer * lerpf(1.55f, 0.95f, wing) + in->rudder * lerpf(0.9f, 0.35f, wing)) * ag;
    float pHover = (in->pitch * 20.f * DEG - pitch) * 3.5f;
    float pCruise = in->pitch * 1.15f * ag + (fabsf(in->pitch) < 0.08f ? -pitch * 0.45f - clampf(v.z, -8.f, 8.f) * 0.05f : 0.f);  /* hands off: ease back to level flight */
    if ((pitch > 68.f * DEG && pCruise > 0) || (pitch < -68.f * DEG && pCruise < 0)) pCruise = 0;
    float pRate = lerpf(pHover, pCruise, wing), bRate = clampf((bankT - bank) * 4.2f, -3.f, 3.f);
    V3 w = vadd(vadd(v3(0, 0, -yawR), vmul(b->R, clampf(pRate, -2.2f, 2.2f))), vmul(b->F, bRate));
    s->vecYaw += (clampf(in->steer * 0.7f + in->rudder * 0.6f + (bankT - bank) * 0.5f, -1.f, 1.f) - s->vecYaw) * (1.f - expf(-9.f * dt));
    s->vecPitch += (clampf(pRate * 0.7f, -1.f, 1.f) - s->vecPitch) * (1.f - expf(-9.f * dt));
    if (b->contact) {                    /* wheels down: tyres and springs keep control, turbines only steady it as they take the weight */
        float k = smooth(s->load, 0.40f, 0.62f) * 0.25f * hov;
        *wOut = vadd(vmul(b->wGame, 1.f - k), vmul(w, k));
    } else {
        float k = (1.f - expf(-11.f * dt)) * s->spool;
        *wOut = vadd(vmul(b->w, 1.f - k), vmul(w, k));
    }
    *vOut = v;
    return 1;
}

/* ------------------------------------------------------------------ easy flight: W/S speed, A/D turn, Space up, C down, hands off = hover. The nozzles swing by themselves. */
static int easyStep(Flight *s, const FlightIn *in, const Body *b, const FlightCfg *c, float dt, V3 *vOut, V3 *wOut) {
    int fly = in->pilot || in->autop;
    if (!fly) { s->engaged = 0; s->autoMode = 0; }
    else if (in->toggle) { if (s->engaged && b->contact) s->engaged = 0; else if (!s->engaged) { s->engaged = 1; s->launch = b->contact || b->height < 2.f ? 0.9f : 0.f; s->holdOn = 0; } }
    if (in->autop && !s->engaged && !in->pilot) { s->engaged = 1; s->launch = b->contact ? 0.5f : 0; s->holdOn = 0; }
    if (c->autoCatch && in->pilot && !s->engaged && s->airTime > 1.5f && b->v.z < -14.f && b->height > 9.f) { s->engaged = 1; s->caught = 1; s->down = 1; s->event = 4; s->holdOn = 0; }     /* he was only driving: it softens the fall and is a bike again */
    s->groundTime = b->contact ? s->groundTime + dt : 0.f; s->airTime = b->contact ? 0.f : s->airTime + dt;
    if (s->launch > 0) s->launch -= dt;
    /* wheels down and nobody asking to climb: it is a motorcycle again, still rolling */
    if (s->engaged && s->launch <= 0 && b->contact && !b->overWater && in->lift < 0.1f && s->groundTime > (s->down || in->lift < -.1f ? 0.04f : 0.22f)) { s->engaged = 0; s->down = 0; }
    s->spool += clampf((s->engaged ? 1.f : 0.f) - s->spool, (b->contact && !s->engaged ? -6.f : -1.3f) * dt, (s->launch > 0 || s->caught ? 5.f : 2.2f) * dt);
    V3 v = b->contact ? b->vGame : b->v, fl = v3(b->F.x, b->F.y, 0); float l = vlen(fl); fl = l > 0.05f ? vmul(fl, 1.f / l) : v3(0, 1, 0); V3 rt = v3(fl.y, -fl.x, 0);
    float f = vdot(v, fl), r = vdot(v, rt), pitch = asinf(clampf(b->F.z, -1, 1)), bank = atan2f(-b->R.z, b->U.z), fast = smooth(f, 9.f, 34.f), nozT;
    if (!s->engaged) {
        s->nozzle += clampf(0.f - s->nozzle, -c->nozzleRate * 1.3f * dt, c->nozzleRate * 1.3f * dt); s->thrust = 0; s->load *= expf(-(b->contact ? 22.f : 6.f) * dt); s->vecYaw *= 0.85f; s->vecPitch *= 0.85f; s->caught = 0; s->holdOn = 0; return 0;
    }
    float up = in->throttle > 0 ? in->throttle : 0, dn = in->throttle < 0 ? -in->throttle : 0, f0 = f;
    float yawR = 0, pT, bT;
    if (in->autop && !in->pilot) {
        V3 wv = in->want, d = v3(wv.x - v.x, wv.y - v.y, 0); float m = vlen(d), k = m > 1e-3f ? fminf(1.f, 9.f * dt / m) : 0; v.x += d.x * k; v.y += d.y * k; f = vdot(v, fl); r = vdot(v, rt);
        float sp = sqrtf(wv.x * wv.x + wv.y * wv.y); if (sp > 1.f) { float a = atan2f(fl.x * wv.y - fl.y * wv.x, fl.x * wv.x + fl.y * wv.y); yawR = -clampf(a * 2.5f, -2.f, 2.f); }
    } else {
        /* --- along the nose */
        if (up > 0.02f) f += up * lerpf(23.f, 26.f, s->wing) * (1.f - (f / c->topSpeed) * fabsf(f / c->topSpeed)) * dt; if (s->turbo > .01f) { float top = c->topSpeed * 1.22f; if (f < top) f += s->turbo * 17.f * (1.f - f / top) * 2.f * dt; }
        else if (dn > 0.02f) { if (f > 0.5f) f -= fminf(f, (22.f + 0.22f * f) * dn * dt); else f = fmaxf(f - 7.f * dn * dt, -8.f * dn); }
        else f *= expf(-lerpf(1.7f, 0.24f, smooth(f, 10.f, 30.f)) * dt);                                  /* let go: glides on when fast, stops and hovers when slow */
        { float r0 = r, s0 = sqrtf(f * f + r * r); r *= expf(-lerpf(3.6f, 5.5f, fast) * dt); if (f > 1.f && fabsf(r0) > 0.01f) f += (sqrtf(fmaxf(s0 * s0 - r * r, 0.f)) - f) * 0.92f * fast; }   /* turns keep their speed */
        { float k = 1.f - expf(-(fabsf(in->steer) > fabsf(s->turn) || in->steer * s->turn < 0 ? lerpf(6.5f, 3.6f, fast) : lerpf(8.5f, 4.6f, fast)) * dt); s->turn += (in->steer - s->turn) * k; if (fabsf(s->turn) < 0.002f) s->turn = 0; }   /* eases into and out of a turn */
        if (s->down && f > 30.f && b->height < 45.f) f -= fminf(f - 30.f, 26.f * dt);                    /* not faster than it can ride away */
        if (!b->contact && !s->down) f -= 9.f * clampf(b->v.z / (f + 8.f), -.8f, .8f) * fast * dt;        /* climbing costs speed, diving gives it */
        yawR = (s->turn * lerpf(1.9f, 1.12f, fast) * (1.f + 0.25f * dn * fast)) * c->agility;
        v = vadd(vmul(fl, f), vmul(rt, r));
    }
    {   /* Q / E at speed: a full barrel roll, or round and round while held */
        int k = in->pilot ? (in->rudder > .5f) - (in->rudder < -.5f) : 0;
        if (k && !s->spinWas && s->spin == 0 && !b->contact && b->height > 2.5f) { s->spin = (float)k; s->spinA = 0; s->event = 5; }
        if (s->spin != 0) { float ra = lerpf(3.2f, 7.4f, clampf(fminf(s->spinA / .7f, (6.2831853f - s->spinA) / 1.1f), 0.f, 1.f)) * dt; if ((float)k == s->spin && s->spinA > 3.f) ra = 7.4f * dt; if (s->spinA + ra >= 6.2831853f && (float)k != s->spin) ra = 6.2831853f - s->spinA + 1e-4f; s->spinA += ra; s->rollStep = ra * s->spin; if (s->spinA >= 6.2831853f) { if ((float)k == s->spin) s->spinA -= 6.2831853f; else s->spin = 0; } if (b->contact) s->spin = 0; }
        s->spinWas = k;
        if (s->spin != 0) { yawR = s->turn * 0.5f; float a = clampf(s->spinA, 0, 6.2831853f); v = vadd(v, vmul(rt, s->spin * 26.f * sinf(a) * dt)); }     /* carves a corkscrew, not just a spin on the spot */
    }
    s->accel += ((f - f0) / dt - s->accel) * (1.f - expf(-7.f * dt));
    /* --- up and down: hold the height it was left at */
    float vz = b->v.z, vzT, lift = in->lift; if (b->contact) vz = b->vGame.z;
    if (in->autop && !in->pilot) vzT = in->want.z;
    else {
        float nose = fabsf(in->pitch) > 0.08f ? in->pitch * (4.f + 0.45f * fmaxf(f, 0.f)) : 0.f;           /* arrow keys: climb and dive with the nose */
        { float cl = fmaxf(c->climb * (lift > 0 ? 1.f : 1.25f), 0.42f * f); vzT = lift * fminf(cl, 32.f); } vzT += nose;   /* the faster it flies, the harder it climbs and dives */ vzT = clampf(vzT, -45.f, 40.f);
        if (s->caught) { vzT = 0; if (vz > -1.5f || (fabsf(lift) > .1f && !s->down)) s->caught = 0; }
        if (s->launch > 0) s->holdOn = 0; else if (fabsf(vzT) < 0.05f) { if (!s->holdOn && fabsf(vz) < 1.2f) { s->holdOn = 1; s->holdZ = in->height; } if (s->holdOn) vzT = clampf((s->holdZ - in->height) * 1.6f, -3.f, 3.f); } else s->holdOn = 0;
        if (s->launch > 0) vzT = fmaxf(vzT, 4.6f);
        if (b->overWater && b->height < 1.6f && lift > -0.1f && in->pitch > -0.1f) vzT = fmaxf(vzT, (1.6f - b->height) * 3.f);
        else if (!b->overWater && b->height < 1.1f && lift > -0.1f && in->pitch > -0.1f && s->launch <= 0) vzT = fmaxf(vzT, (1.1f - b->height) * 2.5f);
    }
    if (s->spin != 0) vzT += 5.f * sinf(clampf(s->spinA, 0, 6.2831853f)), s->holdOn = 0, vzT = b->height < 6.f ? fmaxf(vzT, 2.f) : vzT;
    if (b->height < 8.f && vzT < 0) vzT = -fminf(-vzT, lerpf(1.5f, 12.f, smooth(b->height, 0.6f, 8.f)));     /* always a soft touchdown */
    float az = clampf((vzT - vz) * (b->height < 12.f ? 5.0f : lerpf(5.0f, 2.5f, fast)), -34.f, 38.f) * clampf(s->spool * 1.4f, 0.f, 1.f); if (s->spool < 0.7f) az -= GRAV * (1.f - s->spool / 0.7f);
    vz += az * dt; v.z = vz;
    if (in->height > 900.f && v.z > 0) v.z *= expf(-2.f * dt);
    /* --- what it looks like: nozzles follow the speed, body leans into what it does */
    nozT = lerpf(NOZ_DOWN, 0.f, smooth(f + s->accel * 0.5f, 7.f, 30.f)); if (dn > 0.1f && f > 4.f) nozT = NOZ_MAX; if (f < -1.f) nozT = NOZ_MAX; if (s->launch > 0 && f < 14.f) nozT = NOZ_DOWN;
    s->nozzle += clampf((nozT - s->nozzle) * 5.f, -c->nozzleRate * 1.5f, c->nozzleRate * 1.5f) * dt; s->nozzle = clampf(s->nozzle, 0.f, NOZ_MAX);
    float climbA = atan2f(v.z, fmaxf(fabsf(f), 12.f));
    pT = lerpf(clampf(-s->accel * 1.3f, -16.f, 14.f) * DEG, clampf(climbA * 0.95f, -65.f * DEG, 60.f * DEG), fast); if (b->contact) pT = 0.10f * clampf(s->spool, 0, 1) * (s->launch > 0);
    bT = clampf(yawR, -1.5f, 1.5f) * lerpf(10.f, 48.f, fast) * DEG;
    V3 w = vadd(vadd(v3(0, 0, -yawR), vmul(b->R, clampf((pT - pitch) * 5.f, -2.8f, 2.8f))), vmul(b->F, clampf((bT - bank) * 5.5f, -3.6f, 3.6f)));
    if (s->spin != 0) w = vadd(vadd(v3(0, 0, -yawR), vmul(rt, clampf((pT * .5f - pitch) * 4.f, -2.f, 2.f))), v3(0, 0, 0));
    s->roll += (clampf(s->spin != 0 ? s->spin : (bT - bank) * 1.6f + s->turn * 0.45f, -1.f, 1.f) - s->roll) * (1.f - expf(-10.f * dt)); s->flapP += (clampf((pT - pitch) * 2.4f + clampf(in->lift + in->pitch, -1, 1) * 0.45f, -1.f, 1.f) - s->flapP) * (1.f - expf(-10.f * dt)); s->brake += ((dn > 0.1f && f > 5.f ? dn : 0.f) - s->brake) * (1.f - expf(-7.f * dt));
    s->thrust = clampf(sqrtf((GRAV * (1.f - 0.8f * fast) + az) * (GRAV * (1.f - 0.8f * fast) + az) + s->accel * s->accel), 0.f, 40.f); float L = clampf(s->thrust / 34.f + 0.35f * up * fast, 0.12f, 1.f) * s->spool; s->load += (L - s->load) * (1.f - expf(-10.f * dt));
    s->vecYaw += (clampf(yawR * 0.7f + (bT - bank) * 0.5f, -1.f, 1.f) - s->vecYaw) * (1.f - expf(-9.f * dt)); s->vecPitch += (clampf((pT - pitch) * 2.f, -1.f, 1.f) - s->vecPitch) * (1.f - expf(-9.f * dt));
    { float k = (1.f - expf(-(b->contact ? 5.f : 11.f) * dt)) * clampf(s->spool, 0, 1); *wOut = vadd(vmul(b->contact ? b->wGame : b->w, 1.f - k), vmul(w, k)); }
    *vOut = v; return 1;
}

/* ------------------------------------------------------------------ on and under water */
static void attitude(const Body *b, float *pitch, float *bank) { *pitch = asinf(clampf(b->F.z, -1.f, 1.f)); *bank = atan2f(-b->R.z, b->U.z); }
static V3 spin(const Body *b, float yawR, float pRate, float bRate) { return vadd(vadd(v3(0, 0, -yawR), vmul(b->R, clampf(pRate, -2.4f, 2.4f))), vmul(b->F, clampf(bRate, -3.f, 3.f))); }

static void leaveWater(Flight *s, int fly) {
    s->mode = M_LAND; s->surfacing = 0; s->noseHold = 0; s->autoMode = 0; s->manual = 0; s->holdOn = 0; s->groundTime = 0; s->airTime = 0; s->thrust = 0;
    if (fly) { s->engaged = 1; s->autoMode = 1; s->launch = 1.6f; s->nozzle = fmaxf(s->nozzle, 60.f); s->spool = 1.f; } else s->engaged = 0;
}
static int waterStep(Flight *s, const FlightIn *in, const Body *b, const FlightCfg *c, float dt, V3 *vOut, V3 *wOut) {
    float up = in->throttle > 0 ? in->throttle : 0, dn = in->throttle < 0 ? -in->throttle : 0, pitch, bank; attitude(b, &pitch, &bank);
    V3 v = b->v; const float ag = c->agility;
    s->engaged = in->pilot; s->autoMode = 0; s->spool += clampf((in->pilot ? 1.f : 0.f) - s->spool, -0.9f * dt, 2.2f * dt);
    s->nozzle += clampf(0.f - s->nozzle, -140.f * dt, 140.f * dt); s->airTime = 0;
    /* how fast the surface itself is moving under the bike (waves), smoothed */
    float wz = b->sub; float sv = s->waveHas ? clampf((wz - s->waveOld) / dt + b->v.z, -5.f, 5.f) : 0.f; s->waveOld = wz; s->waveHas = 1; s->waveV += (sv - s->waveV) * (1.f - expf(-8.f * dt));
    float vf = vdot(v, b->F);

    if (s->mode == M_SURF) {
        if (b->contact && b->depth < 0.55f) { leaveWater(s, 0); return 0; }                              /* rode up the beach: plain motorcycle again */
        if (!b->hasWater || b->depth < 0.05f) { leaveWater(s, 0); return 0; }
        if ((in->pilot && (in->toggle || in->gimbal > 0.3f || in->lift > 0.5f)) || in->autop) { leaveWater(s, 1); return -1; }
        s->noseHold = (in->pitch < -0.8f && b->sub > -0.3f) ? s->noseHold + dt : 0.f;
        if (in->pilot && b->depth > 2.2f && b->sub > -0.4f && (in->dive > 0.5f || s->noseHold > 0.7f)) { s->mode = M_DIVE; s->event = 2; v.z = fminf(v.z, -2.5f); }
    }
    if (s->mode == M_DIVE) {
        if (!b->hasWater) { leaveWater(s, 0); return 0; }
        if (in->pilot && (in->toggle || in->gimbal > 0.3f)) s->surfacing = 1;
        if (in->dive > 0.5f) s->surfacing = 0;
        if (in->getOff) s->surfacing = 2;                                                               /* wants off: take CJ up to air first */
        if (b->sub < 0.45f && in->dive < 0.5f && (v.z > -0.5f || b->depth < 1.2f)) {
            int fly = s->surfacing == 1; s->event = v.z > 5.f ? 1 : 3; s->mode = M_SURF; s->surfacing = 0; if (fly) { leaveWater(s, 1); return -1; }
        }
    }
    V3 w;
    if (s->mode == M_SURF) {
        /* --- skis: the hull sits a little deep at rest and climbs onto its foils with speed */
        float sp = fabsf(vf), plane = smooth(sp, 5.f, 16.f), target = lerpf(0.06f, -0.10f, plane), err = b->sub - target;
        int airborne = b->sub < -0.55f; float az;
        if (airborne) az = -GRAV;
        else { az = err * 85.f - (v.z - s->waveV) * 13.f; az = clampf(az, -GRAV, 60.f); }
        V3 fl = v3(b->F.x, b->F.y, 0); float l = vlen(fl); fl = l > 0.05f ? vmul(fl, 1.f / l) : v3(0, 1, 0); V3 rt = v3(fl.y, -fl.x, 0);
        float f = vdot(v, fl), r = vdot(v, rt), vmax = 58.f; if (dn < 0.1f) s->brakeHeld = 0;
        s->thrust = (26.f * up + 26.f * s->turbo * (1.f - dn)) * s->spool;       /* water jets push it along; shift lights the burners */
        if (!airborne) {
            f += s->thrust * dt; f -= f * fabsf(f) * (26.f / (vmax * vmax)) * dt; f *= expf(-0.10f * dt);
            if (dn > 0) { if (f > 0.5f) f -= fminf(f, 15.f * dn * dt); else if (!s->brakeHeld) f = fmaxf(f - 6.f * dn * dt, -6.f); else f *= expf(-2.f * dt); }
            r *= expf(-lerpf(1.6f, 3.0f, plane) * dt);
        }
        v = vadd(vadd(vmul(fl, f), vmul(rt, r)), v3(0, 0, v.z + az * dt));
        float yawR = (in->steer * lerpf(1.15f, 1.0f, plane) + in->rudder * 0.6f) * ag * clampf(0.35f + sp / 8.f, 0.f, 1.f) * (f < -0.5f ? -1.f : 1.f);
        float slope = clampf(s->waveV / fmaxf(sp, 4.f), -0.22f, 0.22f);
        float pT = airborne ? in->pitch * 28.f * DEG : (up * (1.f - plane) * 6.f + plane * 2.5f + s->turbo * 3.f + in->pitch * 6.f) * DEG + (f < 0 ? -slope : slope);
        w = spin(b, airborne ? yawR * 0.4f : yawR, (pT - pitch) * 5.f, (in->steer * lerpf(5.f, 27.f, plane) * DEG - bank) * 5.f);
        s->load = clampf(fmaxf(up * 0.45f, s->turbo) + 0.08f, 0.f, 1.f) * s->spool;
        s->vecYaw += (clampf(in->steer + in->rudder * 0.6f, -1, 1) - s->vecYaw) * (1.f - expf(-9.f * dt)); s->vecPitch *= expf(-6.f * dt);
        s->ski += clampf((airborne && b->sub < -6.f ? 0.f : 1.f) - s->ski, -2.2f * dt, 2.8f * dt); s->fin += clampf(-s->fin, -2.f * dt, 0.f);
    } else {
        /* --- under water: no weight, water jets push, dive planes steer */
        if (b->contact) { v = b->vGame; v.z += GRAV * dt; }                                              /* touching the bottom: the tyres still hold us off it */
        float vzT = in->dive > 0 ? -4.5f * in->dive : in->dive < 0 ? -4.5f * in->dive : 0.f; if (s->surfacing) vzT = s->surfacing == 1 ? 9.f : 6.5f; if (!in->pilot) vzT = 1.2f;
        s->thrust = (18.f * up - 9.f * dn) * s->spool; v = vadd(v, vmul(b->F, s->thrust * dt));
        float f = vdot(v, b->F); V3 side = vsub(v, vmul(b->F, f)); side = vmul(side, expf(-2.6f * dt));
        f -= f * fabsf(f) * (18.f / (31.f * 31.f)) * dt; f *= expf(-0.25f * dt); v = vadd(vmul(b->F, f), side);
        v.z += clampf((vzT - (v.z - b->F.z * f)) * 2.4f, -12.f, 14.f) * dt;
        if (b->sub < 1.0f && v.z > 0 && v.z < 4.f && in->dive > -0.5f && !s->surfacing && in->pilot && pitch < 0.15f) v.z *= expf(-3.f * dt);
        float pr = in->pitch * 1.0f * ag + (fabsf(in->pitch) < 0.08f ? -pitch * 0.35f : 0.f); if ((pitch > 1.15f && pr > 0) || (pitch < -1.15f && pr < 0)) pr = 0;
        { float clear = b->depth - b->sub, need = fmaxf(-v.z, 0.f) * 0.9f + 1.5f;                       /* pulls its own nose up before the sea bed */
          if (clear < 1.05f && v.z < 1.2f) v.z += (fminf((1.05f - clear) * 3.f, 1.6f) - v.z) * (1.f - expf(-9.f * dt));      /* never lies in the sand: it hangs half a metre above the bottom */
          if (clear < need && pitch < 0.05f) { float k = clampf((need - clear) / need * 2.5f, 0.f, 1.f); pr = lerpf(pr, 2.1f, k); v.z += (fmaxf(v.z, -1.f) - v.z) * (1.f - expf(-5.f * k * dt)); } }
        if (s->surfacing) pr = (0.45f - pitch) * 2.f;
        w = spin(b, (in->steer * 1.0f + in->rudder * 0.5f) * ag, pr, (in->steer * lerpf(8.f, 32.f, smooth(vf, 2.f, 15.f)) * DEG - bank) * 3.5f);
        s->load = clampf(fabsf(s->thrust) / 18.f + 0.08f, 0.f, 1.f) * s->spool;
        s->vecYaw += (clampf(in->steer + in->rudder * 0.6f, -1, 1) - s->vecYaw) * (1.f - expf(-7.f * dt)); s->vecPitch += (clampf(pr, -1, 1) - s->vecPitch) * (1.f - expf(-7.f * dt));
        s->ski += clampf(-s->ski, -2.f * dt, 0.f); s->fin += clampf(1.f - s->fin, 0.f, 2.4f * dt);
    }
    { float k = 1.f - expf(-10.f * dt); *wOut = vadd(vmul(b->w, 1.f - k), vmul(w, k)); }
    *vOut = v; return 1;
}

/* One step of everything. Picks land/air, surface or dive from where the bike actually is. */
static int flightStep(Flight *s, const FlightIn *in0, const Body *b, const FlightCfg *c, float dt, V3 *vOut, V3 *wOut) {
    int r = 0; s->rollStep = 0; if (dt <= 0.f) return 0;
    { float t = in0->pilot && in0->boost && s->mode != M_DIVE ? 1.f : 0.f; s->turbo += clampf(t - s->turbo, -7.f * dt, 4.5f * dt); }
    FlightIn i1 = *in0; const FlightIn *in = &i1;
    if (i1.toggle && i1.pilot && s->engaged && !s->manual && s->mode == M_LAND && !b->contact && s->launch <= 0) { s->down = !s->down; i1.toggle = 0; }       /* tap in the air: land. Tap again or go up: stay in the air */
    if (!i1.pilot || !s->engaged || s->manual || s->mode != M_LAND || i1.lift > .3f) s->down = 0;
    if (s->down && fabsf(i1.lift) < .3f) i1.lift = -1.f;
    {   /* the canopy shuts before CJ's head goes under, also just before a nose dive hits the water */
        int hit = s->mode == M_LAND && s->engaged && b->hasWater && b->depth > 3.f && b->v.z < -7.f && b->F.z < -0.30f && -b->sub < -b->v.z * 0.8f, shut = in->pilot && (s->mode == M_DIVE || hit);
        s->canopy += clampf((shut ? 1.f : 0.f) - s->canopy, -0.95f * dt, (hit ? 2.2f : 1.25f) * dt);
    }
    if (s->mode == M_LAND && b->hasWater && b->depth > 0.7f && s->launch <= 0.f) {
        float vf = vdot(b->v, b->F); int hovering = s->engaged && s->nozzle > 45.f;
        if (b->sub > (hovering ? 0.f : 0.02f) || (hovering && b->sub > -0.25f && (in->throttle < -0.1f || in->lift < -0.1f))) {
            int nose = in->pilot && b->depth > 3.f && ((b->F.z < -0.38f && b->v.z < -7.f) || b->sub > 2.5f);
            s->mode = nose ? M_DIVE : M_SURF; s->event = b->v.z < -2.5f || vf > 8.f || nose ? 1 : 0; s->waveHas = 0; s->surfacing = 0; s->caught = 0; s->noseHold = 0; s->brakeHeld = in->throttle < -0.1f;
        }
    }
    if (s->mode != M_LAND) { if (s->down) { s->down = 0; i1.lift = in0->lift; } s->wing += clampf(-s->wing, -3.f * dt, 0.f); s->roll *= expf(-6.f * dt); s->brake *= expf(-6.f * dt); s->flapP = s->vecPitch; r = waterStep(s, in, b, c, dt, vOut, wOut); if (r > 0) { s->cleat += clampf(-s->cleat, -3.f * dt, 0.f); return 1; } }
    s->waveHas = 0;
    FlightIn i2 = *in; if (r) { i2.toggle = 0; i2.gimbal = 0; }
    if (fabsf(i2.gimbal) > 0.15f && i2.pilot) { if (!s->manual) { s->manual = 1; s->autoMode = 0; } } else if (s->manual && (i2.toggle || !s->engaged)) { s->manual = 0; if (i2.toggle && s->engaged) i2.toggle = 0; }
    if (s->manual) { if (fabsf(i2.lift) > 0.1f && s->nozzle > 45.f) i2.throttle = i2.lift; r = flyStep(s, &i2, b, c, dt, vOut, wOut); } else r = easyStep(s, &i2, b, c, dt, vOut, wOut);
    /* skis come out early when setting down on water, and fold as soon as the bike is ashore or up and away */
    {   int out = r && s->engaged && s->mode == M_LAND && !b->contact && in->pilot && b->height > 2.2f && !(b->height < 7.f && (in->lift < -0.1f || b->v.z < -4.f)); float f = vdot(b->v, b->F); static const float on = 13.f, off = 8.f;
        s->wing += clampf((out && f > (s->wing > .5f ? off : on) ? 1.f : 0.f) - s->wing, -1.0f * dt, .95f * dt); if (!r || !s->engaged) { s->roll *= expf(-6.f * dt); s->flapP *= expf(-6.f * dt); s->brake *= expf(-6.f * dt); s->turn *= expf(-6.f * dt); } }
    int soon = s->engaged && b->hasWater && b->depth > 0.9f && b->sub > -5.f && b->v.z < -0.4f && (in->throttle < -0.1f || in->lift < -0.1f);
    s->ski += clampf((soon ? 1.f : 0.f) - s->ski, -1.3f * dt, 2.2f * dt); s->fin += clampf(s->wing - s->fin, -2.f * dt, 2.f * dt);
    s->cleat += clampf((b->loose && b->contact ? 1.f : b->contact ? 0.f : s->cleat) - s->cleat, -2.5f * dt, 4.f * dt);
    return r;
}
#endif
