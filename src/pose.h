/* Where every part of the bike is: riding, flying, on skis, as a submarine, and folded into the jetpack.
   One set of real parts; each form is those parts moved. All matrices are relative to the bike (x right, y forward, z up). */
#include <math.h>
#include <string.h>
#include <stdint.h>
#ifndef POSE_H
#define POSE_H
typedef struct { float r[3], u[3], a[3], p[3]; } PM;
enum { I_CHASSIS, I_NOSE, I_TAIL, I_TANKL, I_TANKR, I_FLANKL, I_FLANKR, I_SKIRTL, I_SKIRTR, I_BELLYL, I_BELLYR, I_PAD, I_HUMP,
       I_FORK, I_MUD, I_BARS, I_SWING, I_WF, I_WR, I_RING, I_NOZ = I_RING + 4, I_SKI = I_NOZ + 4, I_STRUT = I_SKI + 2, I_FIN = I_STRUT + 4, I_CLEAT = I_FIN + 4, I_HOOP = I_CLEAT + 2, I_SHELL = I_HOOP + 3, I_EXO, I_GUN = I_EXO + 12, I_BARREL, I_LAUN, I_FAN = I_LAUN + 2, I_ARM = I_FAN + 4, NARM = 15, I_CAP = I_ARM + 2 * NARM, I_STERN, NI };     /* ARM: folding arms, two rods each, that carry the parts while it changes form */
   /* EXO: hip, breather, then per side (right, left) thigh, shin, boot, upper arm, forearm */
#define EXON 12
static const int exoBone[EXON] = { 1, 5, 51, 52, 53, 22, 23, 41, 42, 43, 32, 33 };      /* the bone each piece rides on */
typedef struct {
    float nozzle, spool, vecPitch, vecYaw, ski, fin, cleat, canopy, fold, wing, sweep, tilt, tiltSide, arm, gunYaw, gunPitch, gunSpin, airw, roll, flap, brake, prop, propV, clamp, shake[4], fan;   /* clamp: exoskeleton legs holding the rider on in the air */
      /* airw: wings on the bike; roll, flap, brake: how the surfaces are set; prop: turn of the two wheel thrusters */   /* sweep 0 = slow glide, 1 = dive */
    PM node[6];               /* fork, mudguard, bars, swingarm, front wheel, rear wheel, from the game's suspension and steering */
    PM bone[EXON];            /* those bones, same space as everything else */
    PM pack;                  /* the space the jetpack sits in on CJ's back */
} PoseIn;
static const float pod_[4][3] = { { -0.52f, 0.70f, 0.15f }, { 0.52f, 0.70f, 0.15f }, { -0.50f, -0.93f, 0.20f }, { 0.50f, -0.93f, 0.20f } };
static float ss_(float x, float a, float b) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * x * (x * (x * 6 - 15) + 10); }
static float bk_(float x, float a, float b) { x = (x - a) / (b - a); if (x <= 0) return 0; if (x >= 1) return 1; float s = x * x * x * (x * (x * 6 - 15) + 10), o = sinf(3.14159265f * x); return s + .030f * o * o * x * x; }
static float clamp_(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float mx_(float a, float b, float t) { return a + (b - a) * t; }
static PM pmI(float x, float y, float z) { PM m; memset(&m, 0, sizeof m); m.r[0] = m.u[1] = m.a[2] = 1; m.p[0] = x; m.p[1] = y; m.p[2] = z; return m; }
static PM pmMul(const PM *A, const PM *B) {   /* apply B, then A */
    PM o; const float *b[4] = { B->r, B->u, B->a, B->p }; float *q[4] = { o.r, o.u, o.a, o.p };
    for (int k = 0; k < 4; k++) for (int i = 0; i < 3; i++) q[k][i] = A->r[i] * b[k][0] + A->u[i] * b[k][1] + A->a[i] * b[k][2] + (k == 3 ? A->p[i] : 0);
    return o;
}
static PM pmRot(int ax, float t) { PM m = pmI(0, 0, 0); float c = cosf(t), s = sinf(t); if (ax == 0) { m.u[1] = c; m.u[2] = s; m.a[1] = -s; m.a[2] = c; } else if (ax == 1) { m.r[0] = c; m.r[2] = -s; m.a[0] = s; m.a[2] = c; } else { m.r[0] = c; m.r[1] = s; m.u[0] = -s; m.u[1] = c; } return m; }
static PM pmScale(PM m, float x, float y, float z) { for (int i = 0; i < 3; i++) { m.r[i] *= x; m.u[i] *= y; m.a[i] *= z; } return m; }
static PM pmAbout(PM R, float px, float py, float pz, float tx, float ty, float tz) { PM a = pmI(-px, -py, -pz), b = pmMul(&R, &a); b.p[0] += px + tx; b.p[1] += py + ty; b.p[2] += pz + tz; return b; }

static PM pmInvS(const PM *A) {     /* inverse of turn + size + move */
    float s[3]; const float *c[3] = { A->r, A->u, A->a }; PM o; for (int k = 0; k < 3; k++) { s[k] = c[k][0] * c[k][0] + c[k][1] * c[k][1] + c[k][2] * c[k][2] + 1e-12f; }
    for (int i = 0; i < 3; i++) { o.r[i] = c[i][0] / s[i]; o.u[i] = c[i][1] / s[i]; o.a[i] = c[i][2] / s[i]; o.p[i] = -(c[i][0] * A->p[0] + c[i][1] * A->p[1] + c[i][2] * A->p[2]) / s[i]; } return o;
}
static PM packAt(PM R, float s, const float c[3], float x, float y, float z);
/* ---- the canopy's shape: half width, sill height and roof height along the bike. a: 0 = hugging the windscreen, 1 = spread over CJ */
#define YF 0.76f
#define YE (-0.745f)
#define Y0 0.50f
static const float cp_[12][4] = { { 0.76f, .140f, .530f, .605f }, { 0.66f, .285f, .470f, .705f }, { 0.56f, .405f, .428f, .785f }, { 0.44f, .446f, .426f, .845f }, { 0.30f, .452f, .424f, .885f }, { 0.12f, .420f, .418f, .912f },
    { -0.04f, .388f, .440f, .915f }, { -0.20f, .356f, .458f, .895f }, { -0.36f, .320f, .474f, .860f }, { -0.52f, .275f, .492f, .805f }, { -0.66f, .222f, .515f, .740f }, { -0.76f, .182f, .535f, .690f } };
#ifdef _WIN32
static
#endif
void prof(float y, float a, float *w, float *zb, float *zt) {
    float v[3]; int i = 0; while (i < 10 && y < cp_[i + 1][0]) i++;
    float t = (cp_[i][0] - y) / (cp_[i][0] - cp_[i + 1][0]); t = t < 0 ? 0 : t > 1 ? 1 : t; int h = i ? i - 1 : 0, j = i < 10 ? i + 2 : 11;
    for (int k = 0; k < 3; k++) { float p0 = cp_[h][k + 1], p1 = cp_[i][k + 1], p2 = cp_[i + 1][k + 1], p3 = cp_[j][k + 1]; v[k] = 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t); }
    float s = (YF - y) / (YF - Y0); s = s < 0 ? 0 : s > 1.4f ? 1.4f : s;          /* the windscreen's own line */
    float ww = .128f - .012f * s, wb = .555f + .085f * s, wt = .622f + .150f * s;
    *w = mx_(ww, v[0], a); *zb = mx_(wb, v[1], a); *zt = mx_(wt, v[2], a);
}
#ifdef _WIN32
static
#endif
void arch(float w, float zb, float zt, float u, float lift, float *x, float *z) {     /* u 0..1 from the right sill over the top to the left one */
    float t = u * 3.14159265f, c = cosf(t), s = sinf(t), h = zt - zb, e = 0.80f, X = (c < 0 ? -1.f : 1.f) * powf(fabsf(c), e), Z = powf(s < 0 ? 0 : s, e);
    float bulge = 1.f + 0.075f * sinf(3.14159f * (Z < .7f ? Z / .7f : 1.f)) * (Z < .7f); X *= bulge;
    float nx = X / (w + .01f), nz = Z / (h + .01f), l = sqrtf(nx * nx + nz * nz) + 1e-6f; *x = X * w + lift * nx / l; *z = zb + Z * h + lift * nz / l;
}
static const float hoopY[3] = { 0.30f, -0.10f, -0.745f };
static float canEdge(float c) { return mx_(Y0, YE, ss_(c, 0.34f, 0.92f)); }         /* how far back the last frame has run */
static float canSpread(float c) { return ss_(c, 0.05f, 0.40f); }

/* ---- blend two placements of the same part about its own middle */
static void pmQ(const PM *m, float q[4], float s[3]) {
    const float *c[3] = { m->r, m->u, m->a }; float n[3][3]; for (int k = 0; k < 3; k++) { s[k] = sqrtf(c[k][0] * c[k][0] + c[k][1] * c[k][1] + c[k][2] * c[k][2]) + 1e-9f; for (int i = 0; i < 3; i++) n[k][i] = c[k][i] / s[k]; }
    float cr = n[0][1] * n[1][2] - n[0][2] * n[1][1], cr1 = n[0][2] * n[1][0] - n[0][0] * n[1][2], cr2 = n[0][0] * n[1][1] - n[0][1] * n[1][0];
    if (cr * n[2][0] + cr1 * n[2][1] + cr2 * n[2][2] < 0) { s[0] = -s[0]; for (int i = 0; i < 3; i++) n[0][i] = -n[0][i]; }
    float T = n[0][0] + n[1][1] + n[2][2], w;
    if (T > 0) { w = sqrtf(T + 1) * 2; q[3] = w / 4; q[0] = (n[1][2] - n[2][1]) / w; q[1] = (n[2][0] - n[0][2]) / w; q[2] = (n[0][1] - n[1][0]) / w; }
    else if (n[0][0] > n[1][1] && n[0][0] > n[2][2]) { w = sqrtf(1 + n[0][0] - n[1][1] - n[2][2]) * 2; q[3] = (n[1][2] - n[2][1]) / w; q[0] = w / 4; q[1] = (n[1][0] + n[0][1]) / w; q[2] = (n[2][0] + n[0][2]) / w; }
    else if (n[1][1] > n[2][2]) { w = sqrtf(1 + n[1][1] - n[0][0] - n[2][2]) * 2; q[3] = (n[2][0] - n[0][2]) / w; q[0] = (n[1][0] + n[0][1]) / w; q[1] = w / 4; q[2] = (n[2][1] + n[1][2]) / w; }
    else { w = sqrtf(1 + n[2][2] - n[0][0] - n[1][1]) * 2; q[3] = (n[0][1] - n[1][0]) / w; q[0] = (n[2][0] + n[0][2]) / w; q[1] = (n[2][1] + n[1][2]) / w; q[2] = w / 4; }
}
static PM pmBlend(const PM *A, const PM *B, const float c[3], float t, float hop) {
    float qa[4], qb[4], sa[3], sb[3], q[4], s[3], d = 0, l = 0; pmQ(A, qa, sa); pmQ(B, qb, sb); for (int i = 0; i < 4; i++) d += qa[i] * qb[i];
    for (int i = 0; i < 4; i++) { q[i] = mx_(qa[i], d < 0 ? -qb[i] : qb[i], t); l += q[i] * q[i]; } l = 1.f / sqrtf(l + 1e-12f); for (int i = 0; i < 4; i++) q[i] *= l;
    for (int k = 0; k < 3; k++) s[k] = mx_(fabsf(sa[k]), fabsf(sb[k]), t);
    float x = q[0], y = q[1], z = q[2], w = q[3]; PM o; o.r[0] = 1 - 2 * (y * y + z * z); o.r[1] = 2 * (x * y + z * w); o.r[2] = 2 * (x * z - y * w); o.u[0] = 2 * (x * y - z * w); o.u[1] = 1 - 2 * (x * x + z * z); o.u[2] = 2 * (y * z + x * w); o.a[0] = 2 * (x * z + y * w); o.a[1] = 2 * (y * z - x * w); o.a[2] = 1 - 2 * (x * x + y * y); o.p[0] = o.p[1] = o.p[2] = 0;
    o = pmScale(o, s[0], s[1], s[2]);
    for (int i = 0; i < 3; i++) { float ca = A->r[i] * c[0] + A->u[i] * c[1] + A->a[i] * c[2] + A->p[i], cb = B->r[i] * c[0] + B->u[i] * c[1] + B->a[i] * c[2] + B->p[i]; o.p[i] = mx_(ca, cb, t) - (o.r[i] * c[0] + o.u[i] * c[1] + o.a[i] * c[2]); }
    o.p[2] += hop * 4 * t * (1 - t); return o;
}
/* the jetpack: the same parts, nose up. s: size, rotation, and where the part's middle c goes in pack space */
static PM packAt(PM R, float s, const float c[3], float x, float y, float z) { PM m = pmScale(R, s, s, s); for (int i = 0; i < 3; i++) m.p[i] = (i == 0 ? x : i == 1 ? y : z) - (m.r[i] * c[0] + m.u[i] * c[1] + m.a[i] * c[2]); return m; }
static const float mid_[NI][3] = { { 0, 0, .25f }, { 0, .70f, .42f }, { 0, -.95f, .52f }, { -.25f, .34f, .36f }, { .25f, .34f, .36f }, { -.10f, -.65f, .38f }, { .10f, -.65f, .38f }, { -.14f, 0, -.07f }, { .14f, 0, -.07f }, { -.14f, 0, -.09f }, { .14f, 0, -.09f }, { 0, -.80f, .53f }, { 0, -.85f, .5f },
    { 0, 0, 0 }, { 0, 0, .2f }, { 0, -.13f, .42f }, { 0, -.3f, -.03f } };
#ifndef _WIN32
#define EXPORT_
#else
#define EXPORT_ static
#endif
/* wings: the water skis swing out from beside the pack and run out to full length; rear armour and skirts unfold behind them as flaps */
static void wingPose(PM T[NI], uint8_t in[NI], float w, float sweep) {
    static const float ms[3] = { 0, -.10f, .01f }; float a = bk_(w, 0, .66f), e = bk_(w, .30f, .95f), f = ss_(w, .45f, 1.f); PM X = pmRot(0, 1.5707963f);
    for (int k = 0; k < 2; k++) {
        float s = k ? 1.f : -1.f, ang = 1.5707963f * a; PM r0 = packAt(X, .50f, ms, s * .160f, -.425f, -.030f), D = pmI(0, 0, 0), F = D, q = pmRot(1, s * ang), z = pmRot(2, 0), R;
        (void)r0; D.r[0] = 1; D.u[1] = 0; D.u[2] = 1; D.a[1] = -1; D.a[2] = 0;                /* upright: length up, sole towards CJ */
        R = pmMul(&q, &D); R = pmMul(&z, &R); float L = mx_(.50f, 1.f, e), h = .705f * L, cx = s * (.160f + (h - .02f) * sinf(ang)), cz = -.030f + .13f * a + h * 0 * cosf(ang);
        T[I_SKI + k] = packAt(R, L, ms, cx, mx_(-.425f, -.480f, a), cz); in[I_SKI + k] = 1;
        F.r[0] = 0; F.r[1] = s; F.u[0] = -s; F.u[1] = 0; F.a[2] = 1; PM F1 = pmRot(1, s * .15f), F2 = pmRot(1, -s * .13f); F1 = pmMul(&F1, &F); F1 = pmMul(&z, &F1); F2 = pmMul(&F2, &F); F2 = pmMul(&z, &F2);
        PM fl = packAt(F1, .96f, mid_[I_FLANKL + k], s * .600f, -.470f, -.050f), sk = packAt(F2, .96f, mid_[I_SKIRTL + k], s * 1.180f, -.474f, -.065f);
        PM fl0 = packAt(F1, .05f, mid_[I_FLANKL + k], s * .16f, -.40f, -.02f), sk0 = packAt(F2, .05f, mid_[I_SKIRTL + k], s * .34f, -.46f, .06f);
        for (int j = 0; j < 2; j++) {   /* braces: the ski struts again */
            float zz = j ? -.055f : .105f, p[3] = { s * .085f, -.340f, zz }, q1[3] = { s * mx_(.12f, j ? .30f : .36f, a), mx_(-.36f, j ? -.478f : -.492f, a), zz }, d[3], l; for (int i = 0; i < 3; i++) d[i] = q1[i] - p[i]; l = sqrtf(d[0] * d[0] + d[1] * d[1]) + 1e-6f;
            PM m = pmI(p[0], p[1], p[2]); for (int i = 0; i < 3; i++) m.a[i] = d[i]; m.r[0] = 0; m.r[1] = 0; m.r[2] = 1; m.u[0] = d[1] / l; m.u[1] = -d[0] / l; m.u[2] = 0; T[I_STRUT + k * 2 + j] = m; in[I_STRUT + k * 2 + j] = w > .04f; }
        if (w > .35f) { T[I_FLANKL + k] = pmBlend(&fl0, &fl, mid_[I_FLANKL + k], ss_(w, .35f, .92f), 0); T[I_SKIRTL + k] = pmBlend(&sk0, &sk, mid_[I_SKIRTL + k], f, 0); in[I_FLANKL + k] = 1; in[I_SKIRTL + k] = w > .46f; }
        /* the whole wing: swept back, tips raised, hinged at its root */
        { PM A = pmRot(1, s * mx_(.44f, .96f, sweep) * a), B = pmRot(2, -s * mx_(.20f, .07f, sweep) * a), G; G = pmMul(&B, &A); G = pmAbout(G, s * .17f, -.47f, .13f, 0, 0, .05f * a);
          T[I_SKI + k] = pmMul(&G, &T[I_SKI + k]); if (w > .35f) { T[I_FLANKL + k] = pmMul(&G, &T[I_FLANKL + k]); T[I_SKIRTL + k] = pmMul(&G, &T[I_SKIRTL + k]); } }
    }
}
EXPORT_ void packPose(PM T[NI], uint8_t in[NI], float wing, float sweep, float tilt, float tiltSide) {            /* finished jetpack, in pack space; in[] = parts that are still seen in it */
    memset(in, 0, NI); PM X = pmRot(0, 1.5707963f), Z = pmRot(2, 1.5707963f); float o[3] = { 0, 0, 0 };
    for (int i = 0; i < I_SHELL; i++) T[i] = packAt(X, 0.03f, mid_[i], 0, -.285f, -.05f);        /* everything else tucks inside the shell */
    T[I_NOSE] = packAt(X, .52f, mid_[I_NOSE], 0, -.330f, .262f); T[I_TAIL] = packAt(X, .52f, mid_[I_TAIL], 0, -.300f, -.315f); in[I_NOSE] = in[I_TAIL] = 1;
    PM jet = pmRot(0, 1.5707963f - tilt), sw = pmRot(1, -tiltSide), jn = pmRot(0, 1.5707963f - tilt * .5f); PM jr = jet; jet = pmMul(&sw, &jet);
    for (int k = 0; k < 2; k++) { float s = k ? 1.f : -1.f;
        T[I_TANKL + k] = packAt(X, .60f, mid_[I_TANKL + k], s * .178f, -.290f, -.040f); in[I_TANKL + k] = 1;
        T[I_RING + k] = packAt(jr, .72f, o, s * .400f, -.320f, .150f); T[I_NOZ + k] = packAt(jet, .72f, o, s * .400f, -.320f, .150f); T[I_RING + 2 + k] = T[I_NOZ + 2 + k] = packAt(jn, .44f, o, s * .222f, -.305f, -.245f);
        in[I_RING + k] = in[I_NOZ + k] = in[I_RING + 2 + k] = in[I_NOZ + 2 + k] = 1; }
    T[I_WF] = packAt(Z, .30f, o, 0, -.418f, .012f); T[I_WR] = packAt(Z, .30f, o, 0, -.418f, -.206f); in[I_WF] = in[I_WR] = 1;
    T[I_SHELL] = pmI(0, 0, 0); in[I_SHELL] = 1; wingPose(T, in, wing, sweep);
}

EXPORT_ void poseAll(const PoseIn *q, PM M[NI], uint8_t vis[NI]) {
    PM I = pmI(0, 0, 0); for (int i = 0; i < NI; i++) { M[i] = I; vis[i] = i < I_SHELL; }      /* arms and the rest: hidden until used */
    for (int i = 0; i < 6; i++) M[I_FORK + i] = q->node[i];
    float c = q->canopy, sp = canSpread(c), tk = bk_(c, 0.03f, 0.42f), fl = bk_(c, 0.10f, 0.52f), sk = bk_(c, 0.28f, 0.66f);
    /* ---- submarine: side armour slides out into a hull */
    for (int k = 0; k < 2; k++) { float s = k ? 1.f : -1.f;
        M[I_TANKL + k] = pmI(s * .165f * tk, 0, -.040f * tk);
        M[I_FLANKL + k] = pmAbout(pmRot(2, -s * .171f * fl), 0, 0, 0, s * .301f * fl, .290f * fl, .070f * fl);
        M[I_BELLYL + k] = pmI(s * .205f * fl, -.260f * fl, .020f * fl);
        M[I_SKIRTL + k] = pmAbout(pmRot(0, .13f * sk), 0, -.03f, 0, s * .200f * fl, -.270f * fl, .010f * fl + .215f * sk);
    }
    { float edge = canEdge(c), g = 0.012f; for (int i = 0; i < 3; i++) { float y = edge + (2 - i) * g; if (y < hoopY[i]) y = hoopY[i]; float w, b, t, w1, b1, t1; prof(y, sp, &w, &b, &t); prof(hoopY[i], 1, &w1, &b1, &t1); PM m = pmI(0, y, 0); m.r[0] = w / w1; m.a[2] = (t - b) / (t1 - b1); m.p[2] = b - b1 * m.a[2]; if (sp < .5f) m.u[1] = .55f + .9f * sp; M[I_HOOP + i] = m; } }
    /* ---- under water the wheels become thrusters: the rear one turns to face backwards as a ducted propeller, the front one folds flat as a lift fan */
    { float k = bk_(c, .22f, .82f); if (k > .001f) {
        static const float o[3] = { 0, 0, 0 }; PM R = pmRot(2, 1.5707963f), F = pmRot(1, 1.5707963f), sr = pmRot(0, q->prop), sf = pmRot(0, q->propV), A; R = pmMul(&R, &sr); R.p[0] = 0; R.p[1] = -1.045f; R.p[2] = -.105f; A = M[I_WR]; M[I_WR] = pmBlend(&A, &R, o, k, 0);
        F = pmMul(&F, &sf); F.p[0] = 0; F.p[1] = .735f; F.p[2] = -.150f; A = M[I_WF]; M[I_WF] = pmBlend(&A, &F, o, k, 0); M[I_FORK].p[2] += .095f * k; M[I_FORK].p[1] -= .02f * k; M[I_MUD].p[2] += .035f * k; }
    }
    /* ---- air brakes: the rear armour opens at the back */
    if (q->brake > .01f && c < .02f) for (int k = 0; k < 2; k++) { float s = k ? 1.f : -1.f; M[I_FLANKL + k] = pmAbout(pmRot(2, s * .34f * q->brake), s * .12f, -.22f, 0, 0, 0, 0); }
    /* ---- gimbals */
    float th = q->nozzle * 0.0174532925f;
    for (int i = 0; i < 4; i++) {
        float side = i & 1 ? 1.f : -1.f, fr = i < 2 ? 1.f : -1.f, sh = q->shake[i];
        float a = th + q->spool * (q->vecPitch * 0.10f * -fr * sinf(th) - q->vecYaw * 0.13f * side * sinf(th)) + sh, y = q->spool * q->vecYaw * 0.26f * (0.35f + 0.65f * cosf(th)) + q->spool * 0.05f * side * sinf(th) - sh;
        PM R = pmRot(0, a), N = pmRot(2, y); R.p[0] = pod_[i][0]; R.p[1] = pod_[i][1]; R.p[2] = pod_[i][2]; M[I_RING + i] = R; M[I_NOZ + i] = pmMul(&R, &N);
    }
    /* ---- water skis on their struts */
    float t = q->ski * q->ski * (3.f - 2.f * q->ski);
    for (int i = 0; i < 2; i++) {
        float s = i ? 1.f : -1.f, ph = -s * 1.5707963f * (1.f - t), cs = cosf(ph), n = sinf(ph); PM m = pmI(s * (mx_(0.222f, 0.46f, t) + 0.06f * sinf(3.14159f * t) + .200f * fl * (1 - t)), -0.03f - .16f * fl * (1 - t), mx_(-0.20f, -0.56f, t)); m.r[0] = cs; m.r[2] = -n; m.a[0] = n; m.a[2] = cs; M[I_SKI + i] = m;
        for (int k = 0; k < 2; k++) {
            float y = k ? -0.31f : 0.27f, a[3] = { s * 0.13f, y, -0.24f }, d[3] = { m.p[0] + m.a[0] * .052f - a[0], 0, m.p[2] + m.a[2] * .052f - a[2] }, l = sqrtf(d[0] * d[0] + d[2] * d[2]); if (l < .02f) l = .02f;
            PM e = pmI(a[0], a[1], a[2]); e.a[0] = d[0]; e.a[1] = 0; e.a[2] = d[2]; e.r[0] = d[2] / l; e.r[1] = 0; e.r[2] = -d[0] / l; M[I_STRUT + i * 2 + k] = e; vis[I_STRUT + i * 2 + k] = t > 0.03f;
        }
    }
    /* ---- wings: the skis swing out and back, the belly skirts slide behind them as flaps that work with every move */
    if (q->airw > .005f) {
        static const float ms[3] = { 0, -.10f, .01f }; float a = bk_(q->airw, 0, .78f), e = bk_(q->airw, .35f, 1.f);
        for (int k = 0; k < 2; k++) {
            float s = k ? 1.f : -1.f; PM D = pmI(0, 0, 0), F = D, G, H, T; D.r[0] = 0; D.r[1] = -s; D.u[0] = s; D.u[1] = 0; D = packAt(D, 1.f, ms, s * .70f, 0, 0);
            float def = clamp_(q->flap * -.42f + q->roll * s * -.42f + q->brake * .75f, -.62f, .85f) * e; F.r[0] = 0; F.r[2] = -s; F.u[0] = -s; F.u[1] = 0; F.a[1] = 1; F.a[2] = 0; F = packAt(F, .98f, mid_[I_SKIRTL + k], s * .86f, -.120f, 0);
            H = pmRot(0, def); F = pmMul(&H, &F); F.p[1] -= .062f; F.p[2] += .006f;
            PM Z = pmRot(2, -s * .56f), Y = pmRot(1, -s * .13f); G = pmMul(&Z, &Y); G.p[0] = s * .215f; G.p[1] = .17f; G.p[2] = -.165f;
            D = pmMul(&G, &D); T = M[I_SKI + k]; M[I_SKI + k] = pmBlend(&T, &D, ms, a, 0); F = pmMul(&G, &F); T = M[I_SKIRTL + k]; M[I_SKIRTL + k] = pmBlend(&T, &F, mid_[I_SKIRTL + k], e, 0);
        }
    }
    /* the ski struts stay on while the skis swing out and brace them as wings */
    if (q->airw > .005f && t < .03f) for (int i = 0; i < 2; i++) for (int k = 0; k < 2; k++) { float s = i ? 1.f : -1.f, y = k ? .12f : -.36f, a[3] = { s * .13f, k ? .10f : -.04f, -.20f }, d[3], l; const PM *S = &M[I_SKI + i]; for (int j = 0; j < 3; j++) d[j] = S->u[j] * y + S->a[j] * .03f + S->p[j] - a[j]; l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-5f;
        PM e = pmI(a[0], a[1], a[2]); float x0 = d[1] / l, x1 = -d[0] / l, xl = sqrtf(x0 * x0 + x1 * x1); if (xl < .05f) { x0 = 1; x1 = 0; xl = 1; } x0 /= xl; x1 /= xl; for (int j = 0; j < 3; j++) e.a[j] = d[j]; e.r[0] = x0; e.r[1] = x1; e.r[2] = 0; e.u[0] = d[1] / l * 0 - d[2] / l * x1; e.u[1] = d[2] / l * x0; e.u[2] = d[0] / l * x1 - d[1] / l * x0; M[I_STRUT + i * 2 + k] = e; vis[I_STRUT + i * 2 + k] = 1; }
    /* ---- dive planes and tyre cleats */
    float f = q->fin * q->fin * (3.f - 2.f * q->fin); int fv = f > 0.02f; if (f < 0.02f) f = 0.02f;
    for (int i = 0; i < 4; i++) { float s = i & 1 ? 1.f : -1.f, bow = i < 2 ? 1.f : -1.f, d = (q->flap * 0.50f * bow - q->roll * 0.40f * s + q->brake * .35f * bow) * q->fin, cs = cosf(d), n = sinf(d); PM m = i < 2 ? pmI(s * 0.115f, 0.79f, 0.335f) : pmI(s * 0.065f, -1.00f, 0.50f);
        m.r[0] = s * f; m.u[1] = cs; m.u[2] = n; m.a[1] = s > 0 ? -n : n; m.a[2] = s > 0 ? cs : -cs; M[I_FIN + i] = m; vis[I_FIN + i] = (uint8_t)fv; }
    for (int i = 0; i < 2; i++) { float k = 0.885f + 0.115f * q->cleat; M[I_CLEAT + i] = pmScale(M[I_WF + i], 1, k, k); vis[I_CLEAT + i] = q->cleat > 0.03f; }
    /* ---- weapons: the gun drops out of the nose and turns to the target, the missile racks slide out of the tanks */
    if (q->arm > 0.01f && q->fold < .40f) {
        float g = bk_(q->arm, 0, .75f), l = bk_(q->arm, .20f, 1.f), e = ss_(q->arm, .55f, 1.f); PM y = pmRot(2, q->gunYaw * e), x = pmRot(0, q->gunPitch * e), s = pmRot(1, q->gunSpin), t = pmMul(&y, &x);
        t.p[0] = 0; t.p[1] = mx_(.70f, 1.030f, g); t.p[2] = mx_(.405f, .288f, ss_(q->arm, .10f, .75f)); M[I_GUN] = t; M[I_BARREL] = pmMul(&t, &s); vis[I_GUN] = vis[I_BARREL] = 1;
        { float z = q->arm < .12f ? q->arm / .12f : 1.f; if (z < .05f) z = .05f; if (z < 1.f) { M[I_GUN] = pmScale(M[I_GUN], z, z, z); M[I_BARREL] = pmScale(M[I_BARREL], z, z, z); } }
        for (int k = 0; k < 2; k++) { M[I_LAUN + k] = pmI((k ? .108f : -.108f) * l, 0, 0); vis[I_LAUN + k] = 1; }
    }
    /* ---- in the air: the exoskeleton legs come out of the belly armour and lock him to the bike, hips first, boots last */
    if (q->clamp > .01f && q->fold < .001f) for (int e = 0; e < EXON; e++) {
        int leg = e == 0 ? 0 : (e >= 2 && e <= 4) ? e - 1 : (e >= 7 && e <= 9) ? e - 6 : -1; if (leg < 0) continue; static const float zc[3] = { .15f, 0, 0 };
        float g = ss_(q->clamp, .02f + .16f * leg, .46f + .18f * leg); if (g < .02f) g = .02f; M[I_EXO + e] = pmScale(q->bone[e], g, g, g); vis[I_EXO + e] = g > .10f; (void)zc;      /* each piece unrolls from the joint of the one before */
    }
    /* ---- folding onto CJ's back. Nothing ever floats: small parts stay on their big one, every big one hangs on a folding arm from the carrier on his back */
    if (q->fold > 0.001f) {
        PM T[NI], B0[NI], G[NI]; uint8_t in[NI]; float fo = q->fold; packPose(T, in, q->wing, q->sweep, q->tilt, q->tiltSide); memcpy(B0, M, sizeof B0); int fast = q->wing > .5f;
        for (int e = 0; e < EXON; e++) {      /* exoskeleton: unrolls along each limb from the joint before it */
            static const float at[EXON] = { .04f, .74f, .10f, .24f, .38f, .40f, .58f, .10f, .24f, .38f, .40f, .58f }; float g = ss_(fo, at[e], at[e] + .26f); int i = I_EXO + e;
            if (q->clamp > .5f && (e == 0 || (e >= 2 && e <= 4) || (e >= 7 && e <= 9))) g = 1;      /* already locked on */
            if (g < .02f) g = .02f; M[i] = pmScale(q->bone[e], g, g, g); vis[i] = g > .10f;
        }
        /* the carrier rises out of the seat and settles on his back; the frame of the bike draws itself into it */
        static const float seat[3] = { 0, -.62f, .47f }, sc_[3] = { 0, -.25f, -.02f }; float ks = ss_(fo, .0f, .42f), gs = mx_(.16f, 1.f, ss_(fo, .0f, .60f)), c1[3]; for (int k = 0; k < 3; k++) c1[k] = q->pack.r[k] * sc_[0] + q->pack.u[k] * sc_[1] + q->pack.a[k] * sc_[2] + q->pack.p[k];
        float cs[3]; for (int k = 0; k < 3; k++) cs[k] = mx_(seat[k], c1[k], ks); { PM u = pmScale(q->pack, gs, gs, gs); for (int k = 0; k < 3; k++) u.p[k] = cs[k] - (u.r[k] * sc_[0] + u.u[k] * sc_[1] + u.a[k] * sc_[2]); M[I_SHELL] = u; vis[I_SHELL] = 1; }
        float sb = mx_(1.f, .02f, ss_(fo, .10f, .66f)); PM body = pmI(0, 0, 0); body = pmScale(body, sb, sb, sb); for (int k = 0; k < 3; k++) body.p[k] = cs[k] - seat[k] * sb;
        for (int i = 0; i < I_EXO; i++) G[i] = body;
        /* the big parts, each on its own path */
        static const uint8_t big[] = { I_NOSE, I_TAIL, I_TANKL, I_TANKR, I_WF, I_WR, I_NOZ, I_NOZ + 1, I_NOZ + 2, I_NOZ + 3, I_SKI, I_SKI + 1, I_FLANKL, I_FLANKR, I_SKIRTL, I_SKIRTR };
        for (int n = 0; n < (int)sizeof big; n++) {
            int i = big[n]; if (!fast && (i == I_FLANKL || i == I_FLANKR || i == I_SKIRTL || i == I_SKIRTR)) continue;
            float a = .12f, b = .92f, ax = 0, ay = 0, az = 0, side = mid_[i][0] < -.02f ? -1.f : mid_[i][0] > .02f ? 1.f : 0; if (i >= I_NOZ && i < I_SKI) { side = (i - I_NOZ) & 1 ? 1.f : -1.f; a = .10f + .03f * ((i - I_NOZ) & 3); b = a + .78f; } if (i == I_SKI || i == I_SKI + 1) side = i - I_SKI ? 1.f : -1.f;
            if (i == I_WF) { a = .08f; b = .80f; ay = -.40f; az = -.60f; } else if (i == I_WR) { a = .10f; b = .80f; ay = -.16f; } else if (i == I_NOSE) { a = .14f; b = .97f; az = .47f; ay = .02f; } else if (i == I_TAIL) { a = .20f; b = .96f; ay = -.10f; } else { ax = side * (i >= I_NOZ && i < I_SKI ? .16f : .26f); ay = -.06f; }
            float k = bk_(fo, a, b), w4 = k < 0 || k > 1 ? 0 : 4 * k * (1 - k); w4 = w4 * (1.5f - .5f * w4); PM W = pmMul(&q->pack, &T[i]), o = pmBlend(&B0[i], &W, mid_[i], k, 0);
            if (i == I_NOSE) { float z = 1.f - .36f * w4; const float *c0 = mid_[i]; PM s = pmScale(o, z, z, z); for (int j = 0; j < 3; j++) s.p[j] += (1.f - z) * (o.r[j] * c0[0] + o.u[j] * c0[1] + o.a[j] * c0[2]); o = s; }
            o.p[0] += ax * w4; o.p[1] += ay * w4; o.p[2] += az * w4; M[i] = o; if (i >= I_NOZ && i < I_SKI) { PM r = pmMul(&q->pack, &T[i - 4]); r = pmBlend(&B0[i - 4], &r, mid_[i], k, 0); r.p[0] += ax * w4; r.p[1] += ay * w4; M[i - 4] = r; }
            PM iv = pmInvS(&B0[i]); G[i] = pmMul(&o, &iv);
        }
        /* the small parts: fixed to their big one and drawn into it */
        static const uint8_t kid[][2] = { { I_FORK, I_WF }, { I_MUD, I_WF }, { I_BARS, I_WF }, { I_CLEAT, I_WF }, { I_SWING, I_WR }, { I_CLEAT + 1, I_WR }, { I_PAD, I_TAIL }, { I_HUMP, I_TAIL }, { I_FIN, I_NOSE }, { I_FIN + 1, I_NOSE }, { I_FIN + 2, I_TAIL }, { I_FIN + 3, I_TAIL }, { I_HOOP, I_NOSE }, { I_HOOP + 1, I_NOSE }, { I_HOOP + 2, I_NOSE }, { I_GUN, I_NOSE }, { I_BARREL, I_NOSE }, { I_LAUN, I_TANKL }, { I_LAUN + 1, I_TANKR } };
        for (int n = 0; n < (int)(sizeof kid / 2); n++) { int i = kid[n][0], h = kid[n][1]; float z = mx_(1.f, .02f, ss_(fo, .22f, .70f)), h0[3]; for (int k = 0; k < 3; k++) h0[k] = B0[h].r[k] * mid_[h][0] + B0[h].u[k] * mid_[h][1] + B0[h].a[k] * mid_[h][2] + B0[h].p[k];
            PM s = pmI(0, 0, 0); s = pmScale(s, z, z, z); for (int k = 0; k < 3; k++) s.p[k] = h0[k] * (1.f - z); s = pmMul(&G[h], &s); M[i] = pmMul(&s, &B0[i]); if (z < .03f) vis[i] = 0; }
        /* frame, belly, side armour, canopy frames: with the carrier */
        for (int i = 0; i < I_EXO; i++) { if (i == I_CHASSIS || i == I_BELLYL || i == I_BELLYR || (!fast && (i == I_FLANKL || i == I_FLANKR || i == I_SKIRTL || i == I_SKIRTR))) { M[i] = pmMul(&body, &B0[i]); if (sb < .03f) vis[i] = 0; }
            if (i >= I_STRUT && i < I_FIN) { if (in[i]) { PM W = pmMul(&q->pack, &T[i]); M[i] = W; vis[i] = fo > .90f; } else vis[i] = vis[i] && fo < .05f; } }
        if (fo > .985f) for (int i = 0; i < I_EXO; i++) vis[i] = in[i];
        /* the arms */
        static const struct { uint8_t part; float at[3], from[3], bend[3]; } arm[NARM] = {
            { I_NOSE, { -.17f, .60f, .46f }, { -.17f, -.27f, .17f }, { -1, 0, .5f } }, { I_NOSE, { .17f, .60f, .46f }, { .17f, -.27f, .17f }, { 1, 0, .5f } },
            { I_TANKL, { -.25f, .30f, .36f }, { -.15f, -.27f, .04f }, { -1, -.5f, 0 } }, { I_TANKR, { .25f, .30f, .36f }, { .15f, -.27f, .04f }, { 1, -.5f, 0 } },
            { I_NOZ, { 0, .02f, 0 }, { -.16f, -.27f, .10f }, { -.7f, -1, .2f } }, { I_NOZ + 1, { 0, .02f, 0 }, { .16f, -.27f, .10f }, { .7f, -1, .2f } }, { I_NOZ + 2, { 0, .02f, 0 }, { -.14f, -.27f, -.18f }, { -.7f, -1, -.3f } }, { I_NOZ + 3, { 0, .02f, 0 }, { .14f, -.27f, -.18f }, { .7f, -1, -.3f } },
            { I_WF, { 0, 0, 0 }, { .06f, -.30f, -.20f }, { .3f, -1, -.5f } }, { I_WR, { 0, 0, 0 }, { -.06f, -.30f, -.16f }, { -.3f, -1, 0 } }, { I_TAIL, { 0, -.85f, .50f }, { 0, -.30f, -.12f }, { 0, -1, 0 } },
            { I_SKI, { 0, 0, .02f }, { -.13f, -.32f, -.04f }, { -1, -.8f, 0 } }, { I_SKI + 1, { 0, 0, .02f }, { .13f, -.32f, -.04f }, { 1, -.8f, 0 } }, { I_FLANKL, { -.13f, -.60f, .36f }, { -.13f, -.32f, -.10f }, { -1, -1, 0 } }, { I_FLANKR, { .13f, -.60f, .36f }, { .13f, -.32f, -.10f }, { 1, -1, 0 } } };
        float th = ss_(fo, .01f, .13f) * (1.f - ss_(fo, .90f, .985f));
        for (int n = 0; n < NARM; n++) {
            int h = arm[n].part; if (th < .03f || (!fast && h >= I_FLANKL && h <= I_FLANKR)) continue; const PM *S = &M[I_SHELL]; float P[3], Q[3], D[3], E[3], Bn[3], d = 0, bd = 0, bl = 0; const float *f = arm[n].from, *t2 = arm[n].at, *bb = arm[n].bend;
            for (int k = 0; k < 3; k++) { P[k] = S->r[k] * f[0] + S->u[k] * f[1] + S->a[k] * f[2] + S->p[k]; Q[k] = M[h].r[k] * t2[0] + M[h].u[k] * t2[1] + M[h].a[k] * t2[2] + M[h].p[k]; D[k] = Q[k] - P[k]; d += D[k] * D[k]; Bn[k] = q->pack.r[k] * bb[0] + q->pack.u[k] * bb[1] + q->pack.a[k] * bb[2]; }
            d = sqrtf(d) + 1e-5f; for (int k = 0; k < 3; k++) bd += Bn[k] * D[k] / d; for (int k = 0; k < 3; k++) { Bn[k] -= bd * D[k] / d; bl += Bn[k] * Bn[k]; } bl = sqrtf(bl) + 1e-5f;
            for (int k = 0; k < 3; k++) E[k] = (P[k] + Q[k]) * .5f + Bn[k] / bl * (.05f + .20f * d) * th;
            for (int j = 0; j < 2; j++) { const float *s0 = j ? Q : P; PM m = pmI(s0[0], s0[1], s0[2]); float l = 0, z[3], x[3], lx = 0; for (int k = 0; k < 3; k++) { m.a[k] = E[k] - s0[k]; l += m.a[k] * m.a[k]; } l = sqrtf(l) + 1e-6f; for (int k = 0; k < 3; k++) z[k] = m.a[k] / l;
                float rf[3] = { 0, 0, 0 }; rf[fabsf(z[0]) < .7f ? 0 : 1] = 1; x[0] = rf[1] * z[2] - rf[2] * z[1]; x[1] = rf[2] * z[0] - rf[0] * z[2]; x[2] = rf[0] * z[1] - rf[1] * z[0]; lx = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]); float tk2 = 1.0f * th;
                for (int k = 0; k < 3; k++) { m.r[k] = x[k] / lx * tk2; } m.u[0] = (z[1] * x[2] - z[2] * x[1]) / lx * tk2; m.u[1] = (z[2] * x[0] - z[0] * x[2]) / lx * tk2; m.u[2] = (z[0] * x[1] - z[1] * x[0]) / lx * tk2; M[I_ARM + n * 2 + j] = m; vis[I_ARM + n * 2 + j] = 1; }
        }
    }
    /* ---- the fans turn inside the engines, in every form */
    for (int i = 0; i < 4; i++) { PM r = pmRot(1, (i & 1 ? 1.f : -1.f) * q->fan); M[I_FAN + i] = pmMul(&M[I_NOZ + i], &r); vis[I_FAN + i] = vis[I_NOZ + i]; }
    /* ---- jetpack with the wings out: the same gun rises out of its back and the missile racks fold out at its sides, all pointing the way he flies */
    if (q->fold > .999f && q->arm > .01f) {
        float g = bk_(q->arm, 0, .8f), l = bk_(q->arm, .15f, 1.f), e = ss_(q->arm, .5f, 1.f), z0 = .25f + .75f * g; PM X = pmRot(0, 1.5707963f), y = pmRot(2, q->gunYaw * e), x = pmRot(0, q->gunPitch * e), sp_ = pmRot(1, q->gunSpin), t = pmMul(&y, &x); t = pmMul(&X, &t); t = pmScale(t, z0, z0, z0); t.p[0] = 0; t.p[1] = -.30f - .24f * g; t.p[2] = .08f;
        M[I_GUN] = pmMul(&q->pack, &t); t = pmMul(&t, &sp_); M[I_BARREL] = pmMul(&q->pack, &t); vis[I_GUN] = vis[I_BARREL] = 1;
        for (int k = 0; k < 2; k++) { float s1 = k ? 1.f : -1.f, z1 = .3f + .7f * l; PM c1 = pmI(-s1 * .215f, -.32f, -.35f), r = pmScale(X, z1, z1, z1); r.p[0] = s1 * (.14f + .20f * l); r.p[1] = -.22f; r.p[2] = .04f; r = pmMul(&r, &c1); M[I_LAUN + k] = pmMul(&q->pack, &r); vis[I_LAUN + k] = 1; }
    }
    /* ---- submarine: a solid cap rises out of the tail and closes the glass behind CJ's back */
    if (q->fold < .01f && q->canopy > .06f) {
        float k = bk_(q->canopy, .18f, .80f), h = .30f + .70f * k, u = bk_(q->canopy, .10f, .56f), n = .30f + .70f * u; PM m = pmI(0, 0, 0); m.r[0] = .45f + .55f * k; m.a[2] = h; m.p[2] = .475f * (1.f - h); M[I_CAP] = m; vis[I_CAP] = q->canopy > .18f;
        m = pmI(0, .02f * (1.f - u), .47f * (1.f - n)); m.r[0] = .36f + .64f * u; m.a[2] = n; M[I_STERN] = m; vis[I_STERN] = 1; }
}
/* glass between the windscreen and the last frame. rows x (cols+1) points and normals; returns rows, 0 when stowed */
#define GL_R 26
#define GL_C 24
EXPORT_ int glassMesh(float c, float P[GL_R * (GL_C + 1)][3], float N[GL_R * (GL_C + 1)][3]) {
    if (c < 0.04f) return 0; float e = canEdge(c), sp = canSpread(c), w, b, t;
    for (int r = 0; r < GL_R; r++) { float y = mx_(YF, e, (float)r / (GL_R - 1)); prof(y, sp, &w, &b, &t); for (int k = 0; k <= GL_C; k++) { float *p = P[r * (GL_C + 1) + k]; arch(w, b, t, (float)k / GL_C, 0, &p[0], &p[2]); p[1] = y; } }
    for (int r = 0; r < GL_R; r++) for (int k = 0; k <= GL_C; k++) { int r0 = r ? r - 1 : 0, r1 = r < GL_R - 1 ? r + 1 : r, k0 = k ? k - 1 : 0, k1 = k < GL_C ? k + 1 : k, W = GL_C + 1; float *a = P[r0 * W + k], *b1 = P[r1 * W + k], *c1 = P[r * W + k0], *d = P[r * W + k1], u[3], v[3], *n = N[r * W + k];
        for (int i = 0; i < 3; i++) { u[i] = b1[i] - a[i]; v[i] = d[i] - c1[i]; } n[0] = u[1] * v[2] - u[2] * v[1]; n[1] = u[2] * v[0] - u[0] * v[2]; n[2] = u[0] * v[1] - u[1] * v[0]; float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-9f, o = n[0] * P[r * W + k][0] + n[2] * (P[r * W + k][2] - .5f) < 0 ? -1.f : 1.f; for (int i = 0; i < 3; i++) n[i] *= o / l; }
    return GL_R;
}
#endif
