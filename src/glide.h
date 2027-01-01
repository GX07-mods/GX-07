/* The jetpack: hovering and gliding on the wings. Pure maths, shared with the simulator. */
#ifndef GLIDE_H
#define GLIDE_H
#include "flight.h"
typedef struct {
    float wing, sweep;          /* wings 0 folded .. 1 out; 0 slow .. 1 dive */
    int wings, gliding;         /* asked for; actually flying on them */
    float V, gam, psi, bank;    /* glide: speed, path angle (+ up), heading (0 = +y, left positive), bank (+ right) */
    float lean, side, prone;    /* body: tilt forward and sideways when hovering; 1 = lying flat */
    float load, tilt, holdZ; int holdOn, up;
    float spin, spinA; int spinWas, whoosh;      /* barrel roll */
    float tuck;                 /* 1 = wings pulled in, walls close by */
    float aimK;                 /* 1 = upright, shooting */
    float gamR, turnS, turnM, dCam, slow;     /* steering with the keys and with the mouse; how far the camera should swing along; seconds spent slow with S held */
    float open;                 /* seconds since the wings opened */
    V3 vel; float psiR, aoa;    /* the way his weight is really moving; turn rate; nose above the path */
} Pack;
typedef struct { float roll; float fwd, side, lift, boost; float nearL, nearR;         /* metres to a wall on each side, 9 = clear */
    float camPsi, camPitch; int camTurn; int standing, aim; float height, z; } PackIn;   /* -1..1; height over ground */
static float wrap_(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
/* returns 1 when it sets the velocity itself */
static int packStep(Pack *p, const PackIn *in, V3 v, float dt, V3 *out, float *heading) {
    int air = !in->standing; float k; p->aimK += ((in->aim && p->spin == 0 ? 1.f : 0.f) - p->aimK) * (1.f - expf(-(in->aim ? 11.f : 4.f) * dt)); if (p->aimK < .01f) p->aimK = 0;
    if (p->wings && in->standing) p->wings = 0;
    p->wing += clampf((p->wings ? 1.f : 0.f) - p->wing, -1.35f * dt, 1.20f * dt);
    if (p->wings && !p->gliding && p->wing > 0.45f && air) {
        float h = sqrtf(v.x * v.x + v.y * v.y); p->gliding = 1; p->V = fmaxf(vlen(v), 14.f); p->turnS = p->turnM = p->gamR = 0; p->holdOn = 0; p->slow = 0; p->psi = h > 3.f ? atan2f(-v.x, v.y) : *heading; p->gam = clampf(asinf(clampf(v.z / p->V, -1.f, 1.f)), -0.5f, 0.4f); p->open = 0; p->vel = v; p->psiR = 0; p->aoa = 0;
    }
    if (!p->wings && p->gliding) { p->gliding = 0; p->holdOn = 0; }
    if (air && (p->gliding || p->spin != 0)) {      /* Q / E: a roll, only when flying on the wings; hanging in the air it would point the jets at the sky */
        int q = (in->roll > .5f) - (in->roll < -.5f); if (q && !p->spinWas && p->spin == 0) { p->spin = (float)q; p->spinA = 0; p->whoosh = 1; } p->spinWas = q;
        if (p->spin != 0) { p->spinA += (2.4f + 6.f * sinf(clampf(p->spinA / 2.f, 0.1f, 3.05f))) * dt; if (p->spinA >= 6.2831853f) { if ((float)q == p->spin && p->gliding) p->spinA -= 6.2831853f; else { p->spin = 0; p->spinA = 0; } } }
    } else { p->spin = 0; p->spinA = 0; }
    if (p->gliding) {
        p->open += dt; float w = clampf(in->fwd, 0, 1), s = clampf(-in->fwd, 0, 1), real = vlen(v); p->dCam = 0;
        if (p->open > .6f && real < p->V * .80f) {      /* touched something: slide along it, don't stop dead */
            float h = sqrtf(v.x * v.x + v.y * v.y); if (h > 4.f) { float d = wrap_(atan2f(-v.x, v.y) - p->psi); p->psi = wrap_(p->psi + clampf(d, -.6f, .6f) * (1.f - expf(-16.f * dt))); }
            p->V += (fmaxf(real, 9.f) - p->V) * (1.f - expf(-9.f * dt));
        }
        /* He has weight: CJ and the pack are one mass with its centre between his chest and the pack. Engines push it, gravity pulls it, the wings have to roll and turn it, and it keeps going the way it was going.
           speed: W builds up to cruising speed, W twice to full power. Hands off he coasts. Diving adds speed, climbing and hard turns cost it. */
        float gl = 1.f / fmaxf(cosf(p->bank), .42f) - 1.f, air_ = smooth(p->V, 10.f, 26.f);      /* gl: extra load in a turn */
        float land = in->lift < -.5f && in->height < 26.f ? 1.f - smooth(in->height, 4.f, 26.f) : 0.f, vt = in->boost > 0 ? 84.f : w > .1f ? lerpf(24.f, 62.f, w) : 22.f, ac = p->V < vt ? clampf((vt - p->V) * 1.1f, 0.f, in->boost > 0 ? 27.f : 17.f) * (1.f - land) : -(p->V - vt) * .09f;
        ac -= 13.f * sinf(p->gam) + gl * 3.2f + s * (p->V > 13.f ? 21.f : p->V < 12.f ? -6.f : 0.f) + land * 1.1f * fmaxf(p->V - 13.f, 0.f); p->V = clampf(p->V + ac * dt, 7.f, 98.f);
        p->slow = s > .1f && p->V < 13.6f ? p->slow + dt : 0; if (p->slow > 1.1f) { p->wings = 0; p->slow = 0; }        /* S slows him to a crawl for tight places; held on, he folds the wings and hovers */
        /* up and down: he flies where the camera looks. The camera normally looks a little down on him, so that counts as level. Space and C add to it. */
        float look = in->camPitch > 2.f * DEG ? (in->camPitch - 2.f * DEG) * 1.25f : in->camPitch < -16.f * DEG ? (in->camPitch + 16.f * DEG) * 1.35f : 0.f; float gT = clampf((in->lift > 0 ? in->lift * 40.f : in->lift * 46.f) * DEG + look, -72.f * DEG, 62.f * DEG);
        if (gT > 0) gT = fminf(gT, lerpf(0.f, 62.f, smooth(p->V, 12.f, 26.f)) * DEG);                                 /* too slow to climb: the nose drops */
        int level = fabsf(gT) < .02f && p->spin == 0; float low = smooth(in->height, 4.f, 12.f);
        if (level && w > .1f && gl < .25f) { if (!p->holdOn && fabsf(p->gam) < .07f && fabsf(p->gamR) < .1f) { p->holdOn = 1; p->holdZ = in->z; } if (p->holdOn) gT = clampf((p->holdZ - in->z) * .6f / fmaxf(p->V, 8.f), -.12f, .12f); } else p->holdOn = 0;      /* engines carry him level */
        if (level && w <= .1f) gT -= low * lerpf(7.f, 3.5f, smooth(p->V, 16.f, 32.f)) * DEG;                             /* no engines: he glides down */
        if (in->lift <= 0) gT -= low * fminf(gl, 1.2f) * (w > .1f ? 4.5f : 8.f) * DEG;                                   /* banked hard, the wings no longer carry all of him */
        { float hh = in->height - fmaxf(-p->vel.z, 0.f) * .38f, mx = lerpf(2.f, 62.f, smooth(hh, 1.5f, 48.f)), lim = -asinf(clampf(mx / fmaxf(p->V, 8.f), 0.f, 1.f)); if (gT < lim) gT = lim; if (in->height < 2.6f && in->lift > -.5f) gT = fmaxf(gT, 6.f * DEG); }      /* flares out over the ground; only C sets him down */
        /* turning is banking: the mass has to be rolled over first, swings a little past, and only then do the wings pull him round. Wide at speed, tight when slow */
        p->turnS += (in->side - p->turnS) * (1.f - expf(-(fabsf(in->side) > .1f ? 12.f : 4.f) * dt)); if (fabsf(p->turnS) < .01f) p->turnS = 0;
        float keys = clampf(fabsf(p->turnS) * 2.f, 0.f, 1.f), turned = 0; int n_ = (int)(dt / .012f) + 1; float h_ = dt / n_;
        for (int i = 0; i < n_; i++) {
            float pull = in->height < 45.f && gT > p->gam ? 1.7f : 1.f, mxr = clampf(48.f / p->V, .72f, 1.6f) * pull, wp_ = lerpf(3.2f, 3.9f, air_) * sqrtf(pull); p->gamR += (wp_ * wp_ * (gT - p->gam) - 2.f * .68f * wp_ * p->gamR) * h_; p->gamR = clampf(p->gamR, -mxr, mxr); p->gam += p->gamR * h_;
            float err = in->camTurn ? wrap_(p->psi + p->psiR * .28f - in->camPsi) * (1.f - keys) : 0.f, bT = clampf(in->side * 1.08f + err * clampf(p->V * .055f, 1.6f, 3.4f), -1.12f, 1.12f), wr = lerpf(5.8f, 5.0f, air_);
            p->turnM += (wr * wr * (bT - p->bank) - 2.f * .56f * wr * p->turnM) * h_; p->turnM = clampf(p->turnM, -2.9f, 2.9f); p->bank += p->turnM * h_;
            float mt = lerpf(3.2f, 1.5f, smooth(p->V, 14.f, 34.f)); p->psiR = clampf(-lerpf(34.f, 28.f, air_) * tanf(clampf(p->bank, -1.2f, 1.2f)) / fmaxf(p->V, 11.f), -mt, mt); p->psi = wrap_(p->psi + p->psiR * h_); turned += p->psiR * h_;
        }
        p->dCam = turned * keys; p->aoa += (clampf(p->gamR * p->V * .0042f + gl * .07f, -.14f, .24f) + .16f * (1.f - smooth(p->V, 12.f, 30.f)) - p->aoa) * (1.f - expf(-6.f * dt));
        float c = cosf(p->gam), sag = -2.f * (1.f - smooth(p->V, 8.f, 13.f)); if (in->height < 4.f) sag = 0; V3 vw = v3(-sinf(p->psi) * c * p->V, cosf(p->psi) * c * p->V, sinf(p->gam) * p->V + sag);
        { float n = fminf(in->nearL, in->nearR), lat = (in->nearL < 4.f ? (3.4f - in->nearL) * 4.2f : 0.f) - (in->nearR < 4.f ? (3.4f - in->nearR) * 4.2f : 0.f); p->tuck += ((n < 4.f ? 1.f : 0.f) - p->tuck) * (1.f - expf(-(n < 4.f ? 13.f : 3.f) * dt)); vw.x += cosf(p->psi) * lat; vw.y += sinf(p->psi) * lat; }      /* walls close by: wings in, and a little nudge towards the middle */
        /* momentum: the mass keeps its old direction for a moment and drifts wide before it follows the nose */
        if (vlen(vsub(v, p->vel)) > 2.5f + .10f * p->V) p->vel = v; k = 1.f - expf(-lerpf(11.f, 4.2f, smooth(p->V, 13.f, 42.f)) * dt); p->vel = vadd(p->vel, vmul(vsub(vw, p->vel), k)); *out = p->vel; *heading = p->psi;
        p->sweep += (smooth(p->V, 34.f, 70.f) - p->sweep) * (1.f - expf(-2.2f * dt)); p->load += ((in->boost > 0 ? 1.f : w > .1f ? .7f : in->lift > 0 ? .55f : .22f) - p->load) * (1.f - expf(-8.f * dt)); p->tilt *= expf(-6.f * dt);
        p->prone += (1.f - p->prone) * (1.f - expf(-4.5f * dt)); p->lean *= expf(-5.f * dt); p->side *= expf(-5.f * dt); return 1;
    }
    p->tuck *= expf(-4.f * dt); p->sweep *= expf(-4.f * dt); p->prone *= expf(-5.f * dt); p->bank *= expf(-5.f * dt); if (p->prone < 0.002f) p->prone = 0;
    if (in->standing && in->lift < 0.1f) { p->up = 0; p->holdOn = 0; p->load += (0.f - p->load) * (1.f - expf(-5.f * dt)); p->lean *= expf(-8.f * dt); p->side *= expf(-8.f * dt); p->tilt *= expf(-8.f * dt); return 0; }
    /* --- hover: WASD moves the way the camera looks, Space up, C down, hands off = hangs there */
    p->up = 1; float m = sqrtf(in->fwd * in->fwd + in->side * in->side); if (m > 1.f) m = 1.f; float sp = in->boost > 0 ? 42.f : 22.f, cs = cosf(in->camPsi), sn = sinf(in->camPsi), mf = in->fwd, ms = in->side, n = sqrtf(mf * mf + ms * ms); if (n > 1.f) { mf /= n; ms /= n; }
    V3 want = v3((-sn * mf + cs * ms) * sp, (cs * mf + sn * ms) * sp, 0); float dx = want.x - v.x, dy = want.y - v.y, dl = sqrtf(dx * dx + dy * dy), am = fminf(dl * (1.f - expf(-2.5f * dt)), 27.f * dt); k = dl > 1e-4f ? am / dl : 0; float ax = dx * k / dt, ay = dy * k / dt; v.x += dx * k; v.y += dy * k;
    float vz = in->lift > 0 ? in->lift * (in->boost > 0 ? 22.f : 14.f) : in->lift * 15.f;
    if (fabsf(in->lift) < 0.05f) { if (!p->holdOn && fabsf(v.z) < 1.5f) { p->holdOn = 1; p->holdZ = in->z; } if (p->holdOn) vz = clampf((p->holdZ - in->z) * 2.f, -4.f, 4.f); } else p->holdOn = 0;
    if (in->height < 9.f && vz < 0) vz = -fminf(-vz, lerpf(1.8f, 15.f, smooth(in->height, 0.3f, 9.f)));
    float az = clampf((vz - v.z) * (in->height < 9.f ? 6.f : 3.8f), -24.f, 28.f); v.z += az * dt; *out = v;
    float af = -sinf(*heading) * ax + cosf(*heading) * ay, as = cosf(*heading) * ax + sinf(*heading) * ay, vf = -sinf(*heading) * v.x + cosf(*heading) * v.y, vs = cosf(*heading) * v.x + sinf(*heading) * v.y;
    k = 1.f - expf(-6.f * dt); float cap = in->aim ? 0.12f : 0.62f; p->lean += (clampf(vf * 0.017f + af * 0.010f, -0.35f, cap) - p->lean) * k; p->side += (clampf(vs * 0.013f + as * 0.008f, -0.35f, 0.35f) - p->side) * k; p->tilt += (clampf(vf * 0.02f + af * 0.03f, -0.7f, 0.7f) - p->tilt) * k;
    p->load += (clampf(0.52f + az * 0.02f + 0.018f * sqrtf(ax * ax + ay * ay) + in->boost * 0.15f, 0.15f, 1.f) - p->load) * (1.f - expf(-10.f * dt));
    if (in->standing) p->load = fmaxf(p->load, 0.5f);
    return 1;
}
#endif
