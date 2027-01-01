/* GX-07 - one military bike that rides, flies, floats, dives and folds into a jetpack with wings. GTA San Andreas 1.0 US.
   Everything is in this one file: model, textures, sounds. It needs no other mod, only something that loads .asi files.
   A normal NRG-500 underneath, so wheels, suspension and riding animations are the game's own.
   flight.h / glide.h = how it flies, pose.h = where every moving part goes. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "flight.h"
#include "glide.h"
#include "pose.h"

#undef THIS
#define THIS __attribute__((thiscall))
#define F32(p, o) (*(float*)((uint8_t*)(p) + (o)))
#define U8(p, o)  (*(uint8_t*)((uint8_t*)(p) + (o)))
#define I32(p, o) (*(int32_t*)((uint8_t*)(p) + (o)))
#define PTR(p, o) (*(void**)((uint8_t*)(p) + (o)))
#define FN(ret, addr, ...) ((ret (__cdecl*)(__VA_ARGS__))(addr))
#define MT(ret, addr, ...) ((ret (THIS*)(void*, ##__VA_ARGS__))(addr))

/* ---- game addresses (1.0 US), checked at start-up against the first bytes of each function */
enum {
    G_TIMESTEP = 0xB7CB5C, G_TIMEMS = 0xB7CB84, G_USERPAUSE = 0xB7CB49, G_CODEPAUSE = 0xB7CB48, G_MENUACTIVE = 0xBA67A4, G_SFXVOL = 0xBA6797,
    G_AREA = 0xB72914, G_CAMERA = 0xB6F028, G_FXMAN = 0xA9AE80, G_ENGINE = 0xC97B24, VT_BIKE = 0x871360,
    CALL_RENDERPACK = 0x5E793E, CALL_ROLL = 0x5E65E9, CALL_THRUST = 0x68036A, CALL_HIDEGUN = 0x68025A, CALL_GUNINFO = 0x67E7E0, CALL_DROP1 = 0x67E840, CALL_DROP2 = 0x5707AE,
    CALL_PROCESS = 0x53E981, CALL_EFFECTS = 0x53E175, MODEL_NRG = 522
};
typedef struct { V3 right; uint32_t flags; V3 up; uint32_t p1; V3 at; uint32_t p2; V3 pos; uint32_t p3; } RwMat;
typedef struct { float x, y, z, nx, ny, nz; uint32_t col; float u, v; } Vtx;

static const int partNode[6] = { 2, 6, 7, 3, 4, 5 };              /* CBike node behind each entry of PoseIn.node */
static const V3 homeSpot = { 2505.75f, -1695.25f, 16.96f };      /* the flat roof of CJ's garage, beside the house */

#define MAXBIKES 8
#define MAXHIDE 48
typedef struct {
    uint8_t *veh; void *clump;
    void *hide[MAXHIDE]; int nHide;
    void *fr[NI], *at[NI]; PM pose[NI]; uint8_t vis[NI];
    void *spray[2]; RwMat sprayM[2];   /* wake behind each ski */
    Flight f;
    void *dust; float dustK;
    float dist;                    /* to camera */
    int offPend, offWater, off, offHave; PM offPack; float stand;      /* asked to get off; pack being put down by CJ; parked on its skis */
    int wasPilot, jump, blowNow, blown;      /* asked to jump off; about to explode; exploded */
    struct { PM w; V3 v, ax; float rate, gz, life; } deb[6];
    int knockSaved; uint8_t knockOld;
    float ground, water; int overWater, hasWater, piloted; float sub;
    int sealed; uint32_t proofPed, proofVeh;   /* canopy shut: CJ protected; what his own protection was before */
    float foldWing, foldSweep, foldTilt;      /* the jetpack it is turning into, or was */
    float fold; int foldTo;        /* 0 bike .. 1 folded on CJ's back */
    int fetch; float fetchT, cruiseZ; V3 fetchAt;     /* flying itself over to CJ */
    int toldDive;
    float fan, fanV;               /* the fans in the four engines */
    float clamp;                   /* exoskeleton legs locked round the rider */
    float prop, propV;             /* wheel thrusters */
    float arm, armWant, gunYaw, gunPitch, gunSpin, gunRate; V3 muzzle; PM world;      /* weapons: 0 inside .. 1 out */
    int home;                      /* parked on the garage roof, nobody has taken it yet */
    int deployed;                  /* last commanded state of skis/planes/cleats, for the servo sound */
} Bike;
static Bike bikes[MAXBIKES];
static uint8_t *latest;            /* newest bike we called up: kept from despawning */

static HMODULE self; static char dir[MAX_PATH];
static void *tmplClump, *tmplAtomic[NI], *texFlame, *texHud, *packClump, *packFrame[NI], *packAtomic[NI]; static int assets;      /* 0 not tried, 1 ok, -1 failed */
static FlightCfg cfg = { 78.f, 11.f, 75.f, 1.f, 1 };
static int keyMain = 'B', keyUp = VK_SPACE, keyDown = 'C', keyTurbo = VK_SHIFT, keyRollL = 'Q', keyRollR = 'E', keyPack = 0, homeOn = 1, showHelp = 1, dustOn = 1, lightOn = 1, blurOn = 0; static float volume = 1.f, invert = 1.f;
static int broken;

static void logf_(const char *fmt, ...) {
    static int started; char path[MAX_PATH]; snprintf(path, sizeof path, "%sGX-07.log", dir);
    FILE *f = fopen(path, started ? "a" : "w"); if (!f) return; started = 1;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc('\n', f); fclose(f);
}

static int down(int vk); static int gameHasFocus(void); static void show(void *atomic, int on);
/* ------------------------------------------------------------------ assets */
#ifndef EMBED
#define EMBED(sym, file) __asm__(".section .rdata,\"dr\"\n.balign 16\n.globl _" #sym "\n_" #sym ":\n.incbin \"" file "\"\n.globl _" #sym "_end\n_" #sym "_end:\n.byte 0\n.text\n"); extern const uint8_t sym[], sym##_end[]
#define EMBED_PART(sym, file, from, size) __asm__(".section .rdata,\"dr\"\n.balign 16\n.globl _" #sym "\n_" #sym ":\n.incbin \"" file "\", " #from ", " #size "\n.globl _" #sym "_end\n_" #sym "_end:\n.byte 0\n.text\n"); extern const uint8_t sym[], sym##_end[]
#endif
EMBED(a_clump, "../assets/gx07.rwclump"); EMBED(a_tex, "../assets/gx07.rwtex");
EMBED_PART(a_jet, "../assets/gx07.sounds", 16, 705644); EMBED_PART(a_splash, "../assets/gx07.sounds", 705660, 141164); EMBED_PART(a_servo, "../assets/gx07.sounds", 846824, 54728); EMBED_PART(a_fold, "../assets/gx07.sounds", 901552, 119114); EMBED_PART(a_wing, "../assets/gx07.sounds", 1020666, 75014); EMBED_PART(a_canopy, "../assets/gx07.sounds", 1095680, 110294); EMBED_PART(a_tick, "../assets/gx07.sounds", 1205974, 4454); EMBED_PART(a_lock, "../assets/gx07.sounds", 1210428, 32504);
typedef struct { uint8_t *start; uint32_t length; } RwMemory;
static void *__cdecl collectCB(void *atomic, void *data) {
    const char *n = FN(const char*, 0x72FB30, void*)(PTR(atomic, 4));       /* GetFrameNodeName(atomic's frame) */
    if (n && !strncmp(n, "gb_", 3)) { int i = atoi(n + 3); if (i >= 0 && i < NI) { ((void**)data)[i] = atomic; } }
    return atomic;
}
static int loadAssets(void) {
    if (assets) return assets > 0;
    assets = -1; RwMemory m; void *s, *dict = NULL;
    void *old = FN(void*, 0x7F3A90, void)();                                             /* current texture dictionary */
    m.start = (uint8_t*)a_tex; m.length = (uint32_t)(a_tex_end - a_tex); s = FN(void*, 0x7ECEF0, int, int, const void*)(3, 1, &m);              /* RwStreamOpen: memory, read */
    if (s) { if (FN(int, 0x7ED2D0, void*, uint32_t, uint32_t*, uint32_t*)(s, 0x16, NULL, NULL)) dict = FN(void*, 0x804C30, void*)(s); FN(int, 0x7ECE20, void*, void*)(s, NULL); }
    if (!dict) { logf_("texture file did not load"); return 0; }
    texFlame = FN(void*, 0x7F39F0, void*, const char*)(dict, "gb_flame"); texHud = FN(void*, 0x7F39F0, void*, const char*)(dict, "gb_hud");
    {
        m.start = (uint8_t*)a_clump; m.length = (uint32_t)(a_clump_end - a_clump); FN(void*, 0x7F3A70, void*)(dict);
        s = FN(void*, 0x7ECEF0, int, int, const void*)(3, 1, &m);
        if (s) { if (FN(int, 0x7ED2D0, void*, uint32_t, uint32_t*, uint32_t*)(s, 0x10, NULL, NULL)) tmplClump = FN(void*, 0x74B420, void*)(s); FN(int, 0x7ECE20, void*, void*)(s, NULL); }
        FN(void*, 0x7F3A70, void*)(old);
    }
    if (!tmplClump) { logf_("model file did not load"); return 0; }
    FN(void*, 0x749B70, void*, void*, void*)(tmplClump, collectCB, tmplAtomic);
    for (int i = 0; i < NI; i++) {
        if (!tmplAtomic[i]) { logf_("model part %d not found", i); return 0; }
        FN(void, 0x5D5B20, void*)(tmplAtomic[i]);                                        /* same paint/reflection pipeline as every other vehicle */
    }
    /* copied only now: the copy takes the paint set-up with it. Without it other shader mods drew the jetpack plain white */
    packClump = FN(void*, 0x749F70, void*)(tmplClump);                                   /* second copy, worn on CJ's back */
    if (packClump) { FN(void*, 0x749B70, void*, void*, void*)(packClump, collectCB, packAtomic); for (int i = 0; i < NI; i++) if (packAtomic[i]) packFrame[i] = PTR(packAtomic[i], 4); }
    for (int i = 0; i < NI; i++) if (!packAtomic[i]) { logf_("jetpack part %d not found", i); return 0; }
    assets = 1; logf_("model and textures loaded"); return 1;
}

/* ------------------------------------------------------------------ attaching the body */
static void *__cdecl hideCB(void *atomic, void *data) { Bike *b = data; if (b->nHide < MAXHIDE) b->hide[b->nHide++] = atomic; return atomic; }
static void hideOriginal(Bike *b) { for (int i = 0; i < b->nHide; i++) U8(b->hide[i], 2) = 0; }
static void *addPart(Bike *b, int part, void *frame) {
    void *a = FN(void*, 0x749E60, void*)(tmplAtomic[part]); if (!a) return NULL;         /* RpAtomicClone */
    FN(void*, 0x74BF20, void*, void*)(a, frame); FN(void*, 0x74A490, void*, void*)(b->clump, a); return a;
}
static void setFrame(void *frame, const RwMat *m) { FN(void*, 0x7F0F70, void*, const RwMat*, int)(frame, m, 0); }
static RwMat matIdent(V3 pos) { RwMat m; memset(&m, 0, sizeof m); m.right.x = m.up.y = m.at.z = 1; m.pos = pos; m.flags = 3; return m; }
static int attachBody(Bike *b) {
    if (!loadAssets()) return 0;
    uint8_t *v = b->veh; b->clump = PTR(v, 0x18); if (!b->clump || U8(b->clump, 0) != 2) return 0;
    b->nHide = 0; memset(b->fr, 0, sizeof b->fr); memset(b->at, 0, sizeof b->at);
    if (!PTR(v, 0x5A4)) return 0; for (int i = 0; i < 6; i++) if (!PTR(v, 0x5A0 + partNode[i] * 4)) { logf_("bike node %d missing", partNode[i]); return 0; }
    FN(void*, 0x749B70, void*, void*, void*)(b->clump, hideCB, b);
    void *ch = PTR(v, 0x5A4); RwMat m = matIdent(v3(0, 0, 0));
    for (int i = 0; i < NI; i++) {
        void *f = FN(void*, 0x7F0410, void)(); if (!f) return 0;
        FN(void*, 0x7F0B00, void*, void*)(ch, f); setFrame(f, &m); if (!(b->at[i] = addPart(b, i, f))) return 0; b->fr[i] = f; U8(b->at[i], 2) = 0;
    }
    hideOriginal(b); return 1;
}
static Bike *find(uint8_t *veh) { for (int i = 0; i < MAXBIKES; i++) if (bikes[i].veh == veh) return &bikes[i]; return NULL; }

/* ------------------------------------------------------------------ sound: a small mixer of our own on the plain Windows wave device */
#include <mmsystem.h>
typedef struct { const int16_t *d; uint32_t n; int ch; } Wav;
static Wav wavs[8]; enum { S_SPLASH, S_SERVO, S_FOLD, S_WING, S_CANOPY, S_JET, S_TICK, S_LOCK };
static struct { volatile float vol, pitch, pan; volatile int one[8]; volatile float oneV[8]; volatile uint32_t onePos[8]; HWAVEOUT h; HANDLE ev; int tried; } snd;
static volatile DWORD lastFrame;
static float sfx(void) { return volume * (*(uint8_t*)G_SFXVOL / 64.f); }
static Wav wavOf(const uint8_t *a, const uint8_t *e) {
    Wav w = { 0 }; int ch = 1; const uint8_t *p = a + 12; while (p + 8 < e) { uint32_t n; memcpy(&n, p + 4, 4); if (!memcmp(p, "fmt ", 4)) ch = p[10]; if (!memcmp(p, "data", 4)) { w.d = (const int16_t*)(p + 8); if (n > (uint32_t)(e - p - 8)) n = (uint32_t)(e - p - 8); w.n = n / (2 * ch); w.ch = ch; break; } p += 8 + n + (n & 1); }
    return w;
}
#define SFR 1024
static DWORD WINAPI mixer(LPVOID x) {
    (void)x; static int16_t buf[4][SFR * 2]; static WAVEHDR hd[4]; float cv = 0, cp = 1; double pos = 0;
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 44100, 44100 * 4, 4, 16, 0 }; snd.ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&snd.h, WAVE_MAPPER, &f, (DWORD_PTR)snd.ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { logf_("no sound device"); return 0; }
    for (int i = 0; i < 4; i++) { hd[i].lpData = (LPSTR)buf[i]; hd[i].dwBufferLength = sizeof buf[i]; waveOutPrepareHeader(snd.h, &hd[i], sizeof hd[i]); hd[i].dwFlags |= WHDR_DONE; }
    logf_("sound ready");
    for (;;) {
        for (int i = 0; i < 4; i++) if (hd[i].dwFlags & WHDR_DONE) {
            const Wav *j = &wavs[S_JET]; int quiet = GetTickCount() - lastFrame > 350; float tv = quiet ? 0 : snd.vol, tp = snd.pitch;   /* game paused or alt-tabbed: silence */
            for (int k = 0; k < SFR; k++) {
                float l = 0, r = 0; cv += (tv - cv) * 0.0012f; cp += (tp - cp) * 0.0010f;
                if (cv > 0.0005f && j->n) { uint32_t a = (uint32_t)pos, b = a + 1 < j->n ? a + 1 : 0; float t = (float)(pos - a); int c = j->ch; l = (j->d[a * c] * (1 - t) + j->d[b * c] * t) * cv; r = (j->d[a * c + c - 1] * (1 - t) + j->d[b * c + c - 1] * t) * cv; pos += cp; if (pos >= j->n) pos -= j->n; }
                for (int o = 0; o < 8; o++) if (snd.one[o]) { const Wav *w = &wavs[snd.one[o] - 1]; uint32_t q = snd.onePos[o]; if (q >= w->n) { snd.one[o] = 0; continue; } float g = quiet ? 0 : snd.oneV[o]; l += w->d[q * w->ch] * g; r += w->d[q * w->ch + w->ch - 1] * g; snd.onePos[o] = q + 1; }
                buf[i][k * 2] = (int16_t)clampf(l * (snd.pan > 0 ? 1 - snd.pan * .6f : 1), -32000, 32000); buf[i][k * 2 + 1] = (int16_t)clampf(r * (snd.pan < 0 ? 1 + snd.pan * .6f : 1), -32000, 32000);
            }
            hd[i].dwFlags &= ~WHDR_DONE; if (waveOutWrite(snd.h, &hd[i], sizeof hd[i]) != MMSYSERR_NOERROR) { hd[i].dwFlags |= WHDR_DONE; Sleep(200); }
        }
        WaitForSingleObject(snd.ev, 100);
    }
}
static void soundStart(void) {
    if (snd.tried) return; snd.tried = 1; if (volume <= 0.f) return;
    wavs[S_SPLASH] = wavOf(a_splash, a_splash_end); wavs[S_SERVO] = wavOf(a_servo, a_servo_end); wavs[S_FOLD] = wavOf(a_fold, a_fold_end); wavs[S_WING] = wavOf(a_wing, a_wing_end); wavs[S_CANOPY] = wavOf(a_canopy, a_canopy_end); wavs[S_JET] = wavOf(a_jet, a_jet_end); wavs[S_TICK] = wavOf(a_tick, a_tick_end); wavs[S_LOCK] = wavOf(a_lock, a_lock_end);
    HANDLE t = CreateThread(NULL, 0, mixer, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(t); }
}
static void sound(float vol, float pitch, float pan) { if (vol > 0.f) soundStart(); snd.vol = clampf(vol, 0, 1); snd.pitch = clampf(pitch, 0.2f, 3.f); snd.pan = clampf(pan, -1, 1); }
static void shot(int i, float vol) { soundStart(); for (int o = 0; o < 8; o++) if (!snd.one[o]) { snd.onePos[o] = 0; snd.oneV[o] = clampf(vol * sfx(), 0, 1); snd.one[o] = i + 1; return; } }

/* ------------------------------------------------------------------ helpers */
static uint8_t *player(void) { return FN(uint8_t*, 0x56E210, int)(-1); }
static V3 camPos(void) { void *m = PTR(G_CAMERA, 0x14); return m ? *(V3*)((uint8_t*)m + 0x30) : *(V3*)(G_CAMERA + 4); }
#define pilotCam() PTR(G_CAMERA, 0x14)
static int gameHasFocus(void) { DWORD pid = 0; HWND w = GetForegroundWindow(); if (!w) return 0; GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId(); }
static int down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static void help(const char *t) { if (showHelp) FN(void, 0x588BE0, const char*, int, int, int)(t, 0, 0, 0); }
static void tip(int *n, const char *t) { if (*n < 3) { ++*n; help(t); } }
static uint8_t *foldDone;           /* bike that has finished folding: swapped for the jetpack by the frame hook */
static Pack pk; static int packOn, packWant; static float packT, packIn, packKick; static uint8_t *packPed;   /* the jetpack CJ is wearing */
static int exitPulse; static int swingPressed;           /* set by the frame hook, used by the next physics step */
static int finite3(V3 a) { return a.x == a.x && a.y == a.y && a.z == a.z && fabsf(a.x) < 1e4f && fabsf(a.y) < 1e4f && fabsf(a.z) < 1e4f; }

#define PROOFS 0x00BC0000u        /* bullets, fire, collisions, melee, explosions */
static void seal(Bike *b, uint8_t *ped, int on) {
    uint8_t *v = b->veh;
    if (on && ped) {
        if (!b->sealed) { b->sealed = 1; b->proofPed = (uint32_t)I32(ped, 0x40) & PROOFS; b->proofVeh = (uint32_t)I32(v, 0x40) & PROOFS; }
        I32(ped, 0x40) |= PROOFS; I32(v, 0x40) |= PROOFS; I32(v, 0x4F8) = 4;                  /* 4 = locked with the player inside: no stepping out at depth */
        MT(void, 0x60A8A0)(ped);                                                         /* breath stays full */
    } else if (b->sealed) {
        b->sealed = 0; I32(v, 0x4F8) = 1; I32(v, 0x40) = (int32_t)(((uint32_t)I32(v, 0x40) & ~PROOFS) | b->proofVeh);
        if (ped) I32(ped, 0x40) = (int32_t)(((uint32_t)I32(ped, 0x40) & ~PROOFS) | b->proofPed);
    }
}
static void killDust(Bike *b) { if (b->dust) { MT(void, 0x4AA3F0)(b->dust); b->dust = NULL; } b->dustK = 0; }
static void killSpray(Bike *b) { for (int i = 0; i < 2; i++) if (b->spray[i]) { MT(void, 0x4AA3F0)(b->spray[i]); b->spray[i] = NULL; } }
static void knock(Bike *b, uint8_t *ped, int on) {                                       /* do not fall off the saddle in mid-air */
    if (!ped) { b->knockSaved = 0; return; }
    if (on) { if (!b->knockSaved) { b->knockSaved = 1; b->knockOld = U8(ped, 0x477) & 0x18; } U8(ped, 0x477) = (U8(ped, 0x477) & ~0x18) | 0x08; }
    else if (b->knockSaved) { b->knockSaved = 0; U8(ped, 0x477) = (U8(ped, 0x477) & ~0x18) | b->knockOld; }
}

/* ------------------------------------------------------------------ hooks on the bike */
typedef void (THIS *tVoidM)(void*); typedef void *(THIS *tDtor)(void*, int); typedef void (__cdecl *tVoid)(void);
static tVoidM origPC, origPR; static tDtor origDtor; static tVoid origProcess, origEffects;

/* Coming to CJ by itself: up over the roofs, across, and down beside him. */
static float groundZ(float x, float y, float z, int *ok) { uint8_t hit = 0; float g = FN(float, 0x5696C0, float, float, float, uint8_t*, void**)(x, y, z, &hit, NULL); *ok = hit; return hit ? g : -1000.f; }
static void wakeUp(uint8_t *v);
static void fetchStep(Bike *b, V3 pos, FlightIn *in) {
    V3 t = b->fetchAt; float dx = t.x - pos.x, dy = t.y - pos.y, d = sqrtf(dx * dx + dy * dy), dt = *(float*)G_TIMESTEP / 50.f; b->fetchT += dt; in->autop = 1; V3 w = { 0, 0, 0 };
    if (d > 1.0f && !(d < 2.2f && pos.z < t.z + 5.f)) { w.z = clampf((b->cruiseZ - pos.z) * 1.6f, -7.f, 11.f); if (pos.z > b->cruiseZ - 2.5f) { float v = clampf(d * 0.9f, 1.5f, 22.f); w.x = dx / d * v; w.y = dy / d * v; } }
    else { float h = pos.z - 0.5f - t.z; w.x = clampf(dx, -1.5f, 1.5f); w.y = clampf(dy, -1.5f, 1.5f); w.z = -clampf(h * 1.1f, 1.4f, 9.f); if (U8(b->veh, 0x804) && b->fetchT > 1.f) { b->fetch = 0; in->autop = 0; } }
    if (b->fetchT > 11.f && d > 2.5f) { logf_("the bike got stuck on its way (%.0f m off): set down from above", d); MT(void, 0x6BCFC0, V3, int)(b->veh, v3(t.x, t.y, t.z + 5.f), 1); *(V3*)(b->veh + 0x44) = v3(0, 0, 0); b->cruiseZ = t.z + 5.f; b->fetchT = 2.f; }
    if (b->fetchT > 20.f) b->fetch = 0;
    in->want = w;
}

static void THIS hkProcessControl(uint8_t *v) {
    Bike *b = broken ? NULL : find(v);
    if (!b) { origPC(v); return; }
    Body bd; memset(&bd, 0, sizeof bd);
    float ts = *(float*)G_TIMESTEP, dt = ts / 50.f;
    bd.v = vmul(*(V3*)(v + 0x44), 50.f); bd.w = vmul(*(V3*)(v + 0x50), 50.f);
    if (b->f.engaged || b->fetch) U8(v, 0xB8) = 0;                                                   /* a hovering bike must not be put to sleep as "parked" */
    origPC(v);
    if (find(v) != b || !PTR(v, 0x14)) return;
    uint8_t *mat = PTR(v, 0x14), *ped = player(), *drv = PTR(v, 0x460);
    if (b->blown) { b->f.engaged = 0; b->f.spool = 0; b->f.load = 0; b->f.down = 0; b->fetch = 0; b->armWant = 0; b->fold = 0; b->foldTo = 0; }
    int wreck = (U8(v, 0x36) >> 3) == 5, pilot = !wreck && drv && drv == ped && (U8(v, 0x36) >> 3) == 0;
    bd.R = *(V3*)mat; bd.F = *(V3*)(mat + 0x10); bd.U = *(V3*)(mat + 0x20); V3 pos = *(V3*)(mat + 0x30);
    bd.vGame = vmul(*(V3*)(v + 0x44), 50.f); bd.wGame = vmul(*(V3*)(v + 0x50), 50.f);
    bd.contact = U8(v, 0x804) != 0; b->piloted = pilot;
    if (bd.contact) for (int i = 0; i < 4; i++) if (F32(v, 0x720 + i * 4) < 1.f) {        /* what the tyres are standing on */
        int grp = MT(int, 0x55E5C0, uint32_t)((void*)0xB79538, U8(v, 0x660 + i * 0x2C + 0x24)); if (grp == 3 || grp == 4 || grp == 5) bd.loose = 1;
    }
    if (!finite3(bd.v) || !finite3(bd.w) || !finite3(bd.F)) return;

    FlightIn in; memset(&in, 0, sizeof in); in.pilot = pilot;
    if (pilot) {
        uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0);
        in.throttle = (MT(int16_t, 0x5403F0)(pad) - MT(int16_t, 0x540080)(pad)) / 255.f;
        in.steer = clampf(MT(int16_t, 0x53FB80)(pad) / 128.f, -1, 1);
        in.pitch = clampf(MT(int16_t, 0x53FBD0)(pad) / 128.f, -1, 1) * invert;
        in.gimbal = clampf(MT(int16_t, 0x53FC10)(pad) / 128.f, -1, 1);
        int l = MT(uint8_t, 0x53FDD0)(pad) & 1, r = MT(uint8_t, 0x53FE10)(pad) & 1; { int fo = gameHasFocus(); l |= fo && down(keyRollL); r |= fo && down(keyRollR); } in.rudder = (float)((r != 0) - (l != 0));
        in.toggle = swingPressed; swingPressed = 0; b->fetch = 0; b->home = 0;
        int foc = gameHasFocus(); in.lift = (float)((foc && down(keyUp)) - (foc && down(keyDown))); in.boost = foc && down(keyTurbo) && b->fold < .02f;
        static int triWas; int tri = *(int16_t*)(pad + 0x1E) != 0; in.getOff = tri && !triWas && b->f.mode == M_DIVE; if (in.getOff) b->offPend = 1; triWas = tri; if (in.getOff) help("Taking you up first.");
        *(int16_t*)(pad + 6) = 0;                                                        /* nozzle keys turn the nozzles, not the camera */
        if (b->f.engaged) { *(int16_t*)(pad + 0xA) = 0; *(int16_t*)(pad + 0xE) = 0; }
        if (in.throttle > 1) in.throttle = 1; if (in.throttle < -1) in.throttle = -1;
    }
    in.dive = pilot ? -in.lift : 0.f; in.height = pos.z;
    if (b->fold > 0.02f && pilot) { in.dive = 0; in.lift = 0; in.toggle = 0; in.rudder = 0; }
    if (!pilot && !wreck && !b->fetch && b->f.engaged && !bd.contact && b->f.mode == M_LAND && !(drv && b->fold > 0)) { int ok; float g = groundZ(pos.x, pos.y, pos.z, &ok); if (ok) { b->fetch = 1; b->fetchT = 2.f; b->fetchAt = v3(pos.x, pos.y, g); b->cruiseZ = pos.z; } }   /* he stepped off in the air: it sets itself down */
    if (b->fetch && !pilot && !wreck) fetchStep(b, pos, &in);
    /* ground and water under the bike */
    bd.height = 1e4f;
    {
        uint8_t hit = 0; float g = FN(float, 0x5696C0, float, float, float, uint8_t*, void**)(pos.x, pos.y, pos.z + 0.3f, &hit, NULL), w = 0, base = pos.z - 0.5f;
        if (!hit) g = -1000.f;
        int wet = FN(uint8_t, 0x6EB690, float, float, float, float*, int, void*)(pos.x, pos.y, pos.z, &w, b->f.mode != M_LAND, NULL) != 0 && w > g + 0.05f;
        b->water = w; b->hasWater = bd.hasWater = bd.overWater = b->overWater = wet; b->ground = wet ? w : g;
        if (wet) { bd.sub = b->sub = w - base; bd.depth = w - g; } else b->sub = -99.f;
        if (b->ground > -999.f) bd.height = base - b->ground;
    }
    int was = b->f.engaged; V3 nv, nw;
    int on = flightStep(&b->f, &in, &bd, &cfg, clampf(dt, 0.f, 0.08f), &nv, &nw);
    static int told; if (pilot && !was && b->f.engaged && b->f.mode == M_LAND && b->fold < .02f && told++ < 3) help("Flying. ~h~W~w~ / ~h~S~w~ speed, ~h~A~w~ / ~h~D~w~ turn, ~h~Space~w~ up, ~h~C~w~ down, ~h~Q E~w~ barrel roll. Let go and it hovers. Tap ~h~B~w~ to land and drive.");
    static int toldW; if (b->f.mode == M_SURF && pilot && b->f.event && toldW < 2) { toldW++; help("Water skis out. ~h~C~w~ dives, ~h~Space~w~ takes off, ~h~Shift~w~ turbo."); }
    static int toldD; if (b->f.mode == M_DIVE && pilot && b->f.canopy > .97f) { if (!b->toldDive) { b->toldDive = 1; tip(&toldD, "Submarine. ~h~W~w~ drives, ~h~C~w~ deeper, ~h~Space~w~ up. CJ is sealed in and safe."); } } else if (b->f.mode != M_DIVE) b->toldDive = 0;
    { float c = b->f.canopy, k = c * c * (3 - 2 * c); if (k > 0.01f) { F32(v, 0x658) = 0.42f * k; F32(v, 0x650) = 0.42f * k; F32(v, 0x648) *= 1 - k; F32(v, 0x64C) *= 1 - k; F32(v, 0x654) *= 1 - k; } }   /* CJ tucks down under the glass */
    if (pilot && b->f.engaged && b->f.mode == M_LAND && !bd.contact && b->f.canopy < .01f && b->fold < .01f) {       /* he rides it: tucks down with speed, hangs into turns, sits up under braking */
        float sp = vlen(bd.v), tk = 0.36f * smooth(sp, 10.f, 38.f) * (1.f - .8f * b->f.brake), ln = clampf(b->f.turn * .62f + b->f.roll * .15f, -.75f, .75f); F32(v, 0x658) = tk; F32(v, 0x650) = tk; F32(v, 0x654) = ln; }
    F32(v, 0x794) = 1.f + 0.35f * b->f.cleat;                                            /* cleats bite: more grip on loose ground */
    if (!on && pilot && b->f.mode == M_LAND && b->f.turbo > .01f && !b->f.engaged) {          /* turbo on the road: pushes along the nose, the wheels do the rest */
        float fw = vdot(bd.vGame, bd.F), top = 68.f; if (fw < top) { V3 F = bd.F; if (bd.contact && F.z > .12f) F.z = .12f; *(V3*)(v + 0x44) = vadd(*(V3*)(v + 0x44), vmul(F, b->f.turbo * 21.f * (1.f - fmaxf(fw, 0.f) / top) * 1.35f * (*(float*)G_TIMESTEP / 50.f) / 50.f)); }
        static int n; tip(&n, "Turbo.");
    }
    if (on && b->f.rollStep != 0) {                                                       /* barrel roll: turned here, exactly */
        float cs = cosf(b->f.rollStep), sn = sinf(b->f.rollStep); V3 F = bd.F, *ax[2] = { (V3*)mat, (V3*)(mat + 0x20) }; for (int i = 0; i < 2; i++) { V3 a = *ax[i]; *ax[i] = vadd(vmul(a, cs), vmul(vcross(F, a), sn)); }
    }
    if (on && finite3(nv) && finite3(nw)) {
        *(V3*)(v + 0x44) = vmul(nv, 1.f / 50.f); *(V3*)(v + 0x50) = vmul(nw, 1.f / 50.f);
        if (!bd.contact) {
            F32(v, 0x49C) = 0; F32(v, 0x4A0) = 0;                                        /* no revving the wheel or squealing the brake in the air */
            F32(v, 0x648) *= 0.6f; F32(v, 0x64C) *= 0.6f;                                /* the whole bike banks, so the rider leans less */
        }
    }
    seal(b, ped, pilot && (b->f.canopy > 0.5f || b->f.mode == M_DIVE));
    if (pilot && !b->sealed) {                                                           /* the leg locks hold in the air: no stepping off by accident */
        /* the exit key gets him off safely in every form: it lands or stops first. Pressed again in the air: he jumps */
        int air = b->f.engaged && !bd.contact && b->f.mode == M_LAND, surf = b->f.mode == M_SURF, lockd = air || surf; I32(v, 0x4F8) = lockd ? 4 : 1; static int fWas; static uint32_t fT; int fk = lockd && *(int16_t*)(FN(uint8_t*, 0x53FB70, int)(0) + 0x1E) != 0; uint32_t t = *(uint32_t*)G_TIMEMS;
        if (fk && !fWas && b->fold < .02f) { if (air && b->offPend && t - fT < 2500) { b->offPend = 0; b->jump = 1; } else { b->offPend = 1; fT = t; if (air) b->f.down = 1; static int n; if (air && n++ < 6) help("Landing to let you off. Press again to jump."); } } fWas = fk;
        if (b->offPend) {
            V3 *ve = (V3*)(v + 0x44); float dt = *(float*)G_TIMESTEP / 50.f, sp = vlen(*ve) * 50.f;
            if (t - fT > 30000 || in.toggle || in.lift > .3f || in.throttle > .3f || (air && !b->f.down && t - fT > 250)) b->offPend = 0;      /* changed his mind */
            else if (surf) { *ve = vmul(*ve, expf(-2.2f * dt)); if (sp < 2.5f) { b->offPend = 0; b->offWater = 1; } }
            else if (!air && bd.contact) { *ve = vmul(*ve, expf(-3.f * dt)); if (sp < 2.f) { b->offPend = 0; exitPulse = 2; } }
        }
    } else if (!pilot && !b->sealed && b->wasPilot) I32(v, 0x4F8) = 1;
    b->wasPilot = pilot != 0;
    if (!drv && !wreck && bd.contact && !b->f.engaged) { F32(v, 0x648) *= .85f; F32(v, 0x64C) *= .85f; }      /* parked: upright */
    if (pilot) knock(b, ped, b->f.mode != M_LAND || (b->f.engaged && !bd.contact)); else if (b->knockSaved) knock(b, ped, 0);
}

/* The game's own water step sinks a bike and throws the rider off. Ours swims, so it skips that step; every other bike keeps it. */
static tVoidM origBuoy;
static void THIS hkBuoyancy(uint8_t *v) { if (broken || !find(v)) { origBuoy(v); return; } U8(v, 0x42B) &= ~0x40; }

static void flameLight(Bike *b, V3 *tip, V3 *dirw) {
    float L = clampf(b->f.load, 0.10f * b->f.spool, 1.f); uint32_t t = *(uint32_t*)G_TIMEMS; V3 c = { 0, 0, 0 };
    if (b->f.mode == M_DIVE) {                                                            /* no fire down here: bubbles, and the headlight comes on by itself */
        static float mult[7] = { 1, 1, 1, 0.35f, 0.22f, 0, 0.7f }; void *bub = PTR(0xA9AE00, 8);
        for (int i = 0; bub && i < 4; i++) if ((t / 16 + i) % 3 == 0 || L > 0.5f) {
            V3 vel = vadd(vmul(dirw[i], 3.5f * L), v3(0, 0, 0.9f)); mult[4] = 0.14f + 0.16f * L;
            if (tip[i].z < b->water - 0.1f) MT(void, 0x4AA440, V3*, V3*, float, float*, float, float, float, int)(bub, &tip[i], &vel, 0.f, mult, -1.f, 1.2f, 0.6f, 0);
        }
        if (bub && b->f.canopy > .7f) { PM pw = pmMul(&b->world, &b->pose[I_WR]); float a = (rand() % 628) * .01f, rr = .27f; V3 p = v3(pw.p[0] + (pw.u[0] * cosf(a) + pw.a[0] * sinf(a)) * rr, pw.p[1] + (pw.u[1] * cosf(a) + pw.a[1] * sinf(a)) * rr, pw.p[2] + (pw.u[2] * cosf(a) + pw.a[2] * sinf(a)) * rr), vv = vadd(vmul(v3(b->world.u[0], b->world.u[1], b->world.u[2]), -2.f - 4.f * L), v3(0, 0, .5f)); mult[4] = .10f + .08f * L; if (p.z < b->water - .1f) MT(void, 0x4AA440, V3*, V3*, float, float*, float, float, float, int)(bub, &p, &vv, 0.f, mult, -1.f, 1.2f, 0.6f, 0); }
        
        return;
    }
    for (int i = 0; i < 4; i++) {
        c = vadd(c, vmul(tip[i], 0.25f)); float fl = 0.92f + 0.08f * sinf(t * 0.05f + i * 1.7f);
        FN(void, 0x6FC580, uint32_t, void*, int, int, int, int, V3*, float, float, int, int, int, int, int, float, int, float, int, float, int, int)
            ((uint32_t)(uintptr_t)b->veh + 0x60 + i, NULL, (int)(255 * L * fl), (int)(150 * L * fl), (int)(90 * L * fl), 255, &tip[i], 0.16f + 0.30f * L, 150.f, 1, 0, 0, 0, 0, 0.f, 0, 0.25f, 0, 30.f, 0, 0);
    }
    c = vadd(c, vmul(dirw[0], 0.8f));
    
}

static void wake(Bike *b) {
    uint8_t *v = b->veh; float sp = vlen(*(V3*)(v + 0x44)) * 50.f; int on = b->f.mode == M_SURF && b->sub > -0.4f && sp > 1.5f && b->dist < 90.f;
    if (!on) { killSpray(b); return; }
    for (int i = 0; i < 2; i++) {
        if (!b->fr[I_SKI + i]) return;
        RwMat *w = FN(RwMat*, 0x7F0990, void*)(b->fr[I_SKI + i]); b->sprayM[i] = *w; b->sprayM[i].pos = vadd(w->pos, vmul(w->up, -0.70f)); b->sprayM[i].pos.z = b->water + 0.02f; b->sprayM[i].flags = 0;
        if (!b->spray[i]) {
            V3 z = { 0, 0, 0 }; b->spray[i] = MT(void*, 0x4A9BE0, const char*, V3*, void*, int)((void*)G_FXMAN, "boat_prop", &z, &b->sprayM[i], 1);
            if (b->spray[i]) MT(void, 0x4AA2F0)(b->spray[i]);
        }
        if (b->spray[i]) MT(void, 0x4AA6C0, int, float)(b->spray[i], 1, clampf(sp / 28.f, 0.08f, 1.f));
    }
}
static void splash(Bike *b, V3 pos, int e) {
    if (e == 5) { if (b->dist < 60.f) shot(S_WING, .6f); return; }
    if (!b->hasWater || e == 4) return;
    float sp = vlen(*(V3*)(b->veh + 0x44)) * 50.f, k = clampf(sp / 25.f, 0.25f, 1.f) * (e == 1 ? 1.f : 0.55f); int n = e == 1 ? 3 : 1;
    for (int i = 0; i < n; i++) { V3 p = { pos.x, pos.y, b->water }; V3 f = *(V3*)((uint8_t*)PTR(b->veh, 0x14) + 0x10); p = vadd(p, vmul(v3(f.x, f.y, 0), (i - (n - 1) * 0.5f) * 1.1f)); MT(void, 0x4A1070, V3*)((void*)0xA9AE00, &p); }
    if (b->dist < 60.f) shot(S_SPLASH, k * clampf(10.f / (b->dist + 4.f), 0, 1));
}

static void dust(Bike *b, V3 pos) {
    float h = pos.z - 0.5f - b->ground, k = (dustOn && b->f.mode == M_LAND && b->ground > -999.f && b->dist < 60.f) ? smooth(7.f - h, 0.f, 6.f) * b->f.spool * sinf(clampf(b->f.nozzle, 0, 90) * DEG) * clampf(b->f.load * 1.3f, 0, 1) : 0;
    if (k < 0.03f) { if (b->dustK < 0.03f) { killDust(b); return; } }
    b->dustK += (k - b->dustK) * 0.08f;
    if (!b->dust) {
        V3 z = { 0, 0, 0 }; b->dust = MT(void*, 0x4A9BE0, const char*, V3*, void*, int)((void*)G_FXMAN, "heli_dust", &z, NULL, 1);
        if (!b->dust) return;
        MT(void, 0x4AA910, int)(b->dust, 1); MT(void, 0x4AA2F0)(b->dust);
    }
    V3 g = { pos.x, pos.y, b->ground };
    MT(void, 0x4AA6C0, int, float)(b->dust, 1, clampf(b->dustK * 0.55f, 0, 1)); MT(void, 0x4AA660, V3*)(b->dust, &g);
    MT(void, 0x4AA610, int, int)(b->dust, 0, !b->overWater); MT(void, 0x4AA610, int, int)(b->dust, 1, 0); MT(void, 0x4AA610, int, int)(b->dust, 2, b->overWater);
}

static void show(void *atomic, int on) { if (atomic) U8(atomic, 2) = on ? 5 : 0; }
/* ---- matrices between the game's layout and pose.h */
static PM pmOf(const RwMat *m) { PM p; memcpy(p.r, &m->right, 12); memcpy(p.u, &m->up, 12); memcpy(p.a, &m->at, 12); memcpy(p.p, &m->pos, 12); return p; }
static RwMat rwOf(const PM *p) { RwMat m; memset(&m, 0, sizeof m); memcpy(&m.right, p->r, 12); memcpy(&m.up, p->u, 12); memcpy(&m.at, p->a, 12); memcpy(&m.pos, p->p, 12); return m; }
static PM pmInv(const PM *A) {                             /* of a turn + move */
    PM o; const float *c[3] = { A->r, A->u, A->a }; for (int i = 0; i < 3; i++) { o.r[i] = c[i][0]; o.u[i] = c[i][1]; o.a[i] = c[i][2]; o.p[i] = -(c[i][0] * A->p[0] + c[i][1] * A->p[1] + c[i][2] * A->p[2]); } return o;
}
static int boneMats(uint8_t *ped, PM *root, PM bone[EXON], PM *spine) {      /* world placement of CJ's bones, as last drawn */
    void *cl = PTR(ped, 0x18); if (!cl) return 0; void *h = FN(void*, 0x734A40, void*)(cl); if (!h) return 0; RwMat *m = FN(RwMat*, 0x7C5120, void*)(h); if (!m) return 0;
    int i = FN(int, 0x7C51A0, void*, int)(h, 3); if (i < 0) return 0; *spine = pmOf(&m[i]); *root = pmOf(&m[0]);
    for (int e = 0; e < EXON; e++) { i = FN(int, 0x7C51A0, void*, int)(h, exoBone[e]); if (i < 0) return 0; bone[e] = pmOf(&m[i]); }
    return 1;
}
typedef struct { int id, index, flags; void *frame; } Node; typedef struct { int flags, n; RwMat *m; void *raw; Node *node; } Hier;
static struct { int on, n, have; float t, T; V3 at, off; PM m[64], rootRel; } bl;      /* the body as it was when the form changed */
static Hier *hierOf(uint8_t *ped) { void *cl = PTR(ped, 0x18); Hier *h = cl ? FN(Hier*, 0x734A40, void*)(cl) : NULL; if (!h || !FN(RwMat*, 0x7C5120, void*)(h) || h->n < 2 || h->n > 64 || !h->node) return NULL; return h; }
static V3 entPos(uint8_t *e) { return *(V3*)((uint8_t*)PTR(e, 0x14) + 0x30); }
static float s5(float x) { x = clampf(x, 0, 1); return x * x * x * (x * (x * 6 - 15) + 10); }
static void bodyKeep(uint8_t *ped, uint8_t *anchor, float T) {      /* anchor: what he moves with right now */
    Hier *h = hierOf(ped); bl.on = 0; if (!h || !PTR(anchor, 0x14)) return; RwMat *m = FN(RwMat*, 0x7C5120, void*)(h); for (int i = 0; i < h->n; i++) bl.m[i] = pmOf(&m[i]);
    bl.n = h->n; bl.at = vsub(entPos(anchor), vmul(*(V3*)(anchor + 0x44), *(float*)G_TIMESTEP)); bl.off = entPos(anchor); bl.t = 0; bl.T = T; bl.on = 1; bl.have = 0;
    if (vlen(vsub(v3(bl.m[0].p[0], bl.m[0].p[1], bl.m[0].p[2]), bl.at)) > 6.f) bl.on = 0;      /* not drawn lately */
}
static void bodyMoved(uint8_t *to) { bl.off = vsub(entPos(to), bl.off); }                        /* how far his new anchor is from the old one */
static V3 bodyShift(uint8_t *ped) { uint8_t *a = U8(ped, 0x46D) & 1 ? PTR(ped, 0x58C) : ped; return vsub(vsub(entPos(a), bl.off), bl.at); }
static tVoidM origAnim;
static void THIS hkAnim(uint8_t *ped) {
    origAnim(ped); if (!bl.on || broken || ped != player()) return; Hier *h = hierOf(ped); if (!h || h->n != bl.n) { bl.on = 0; return; }
    RwMat *m = FN(RwMat*, 0x7C5120, void*)(h); static PM c[64], o[64]; int par[64], st[64], sp = 0, p = -1; static const float z[3] = { 0, 0, 0 }; float k = s5(bl.t / bl.T); V3 d = bodyShift(ped);
    for (int i = 0; i < h->n; i++) { par[i] = p; if (h->node[i].flags & 2) { if (sp > 63) { bl.on = 0; return; } st[sp++] = p; } if (h->node[i].flags & 1) { if (sp < 1) { if (i < h->n - 1) { bl.on = 0; return; } } else p = st[--sp]; } else p = i; c[i] = pmOf(&m[i]); }
    if (!finite3(d)) { bl.on = 0; return; }
    for (int i = 0; i < h->n; i++) {
        PM a = bl.m[i]; if (fabsf(c[i].r[0]) + fabsf(c[i].r[1]) + fabsf(c[i].r[2]) < 1e-4f) { o[i] = c[i]; continue; }
        if (par[i] < 0) { a.p[0] += d.x; a.p[1] += d.y; a.p[2] += d.z; o[i] = pmBlend(&a, &c[i], z, k, 0); }
        else { PM ia = pmInv(&bl.m[par[i]]), ic = pmInv(&c[par[i]]), la = pmMul(&ia, &a), lc = pmMul(&ic, &c[i]), l; if (par[i] > 0) { float *ca[3] = { la.r, la.u, la.a }; for (int q = 0; q < 3; q++) { float e = sqrtf(ca[q][0] * ca[q][0] + ca[q][1] * ca[q][1] + ca[q][2] * ca[q][2]) + 1e-9f; for (int w = 0; w < 3; w++) ca[q][w] /= e; } memcpy(la.p, lc.p, 12); }      /* bones turn, they never get longer */
            l = pmBlend(&la, &lc, z, k, 0); o[i] = pmMul(&o[par[i]], &l); }
    }
    for (int i = 0; i < h->n; i++) { memcpy(&m[i].right, o[i].r, 12); memcpy(&m[i].up, o[i].u, 12); memcpy(&m[i].at, o[i].a, 12); memcpy(&m[i].pos, o[i].p, 12); }
    PM ic = pmInv(&c[0]); bl.rootRel = pmMul(&ic, &o[0]); bl.have = 1;                                 /* where his hips are, measured from where they belong */
}
/* The game glues a rider's hands to the handlebars, even if that pulls his arms long. While the bike folds away from him, or he is still moving into the saddle, he lets go */
typedef void (THIS *tHands)(uint8_t*, uint8_t*); static tHands origHands; static float handsMax;
static float boneGap(const RwMat *a, const RwMat *b) { return vlen(vsub(a->pos, b->pos)); }
static void THIS hkHands(uint8_t *v, uint8_t *ped) {
    Bike *b = broken ? NULL : find(v); Hier *h = b ? hierOf(ped) : NULL; if (!h) { origHands(v, ped); return; }
    static const int id[2][5] = { { 22, 23, 24, 25, 26 }, { 32, 33, 34, 35, 36 } }; RwMat *m = FN(RwMat*, 0x7C5120, void*)(h), was[2][5]; int at[2][5];
    for (int s = 0; s < 2; s++) for (int i = 0; i < 5; i++) { at[s][i] = FN(int, 0x7C51A0, void*, int)(h, id[s][i]); if (at[s][i] < 0) { origHands(v, ped); return; } was[s][i] = m[at[s][i]]; }
    float go = b->fold > 0 ? s5(b->fold / .2f) : 0; if (bl.on && ped == player()) go = fmaxf(go, 1.f - s5((bl.t / bl.T - .65f) / .35f));
    origHands(v, ped); static const float z[3] = { 0, 0, 0 };
    for (int s = 0; s < 2; s++) {
        RwMat *a[3] = { &m[at[s][0]], &m[at[s][1]], &m[at[s][2]] }; float n1 = boneGap(&was[s][0], &was[s][1]), n2 = boneGap(&was[s][1], &was[s][2]), r = fmaxf(boneGap(a[0], a[1]) / (n1 + 1e-4f), boneGap(a[1], a[2]) / (n2 + 1e-4f)); if (r > handsMax) handsMax = r;
        float k = fmaxf(go, b->f.engaged ? clampf((r - 1.12f) / .2f, 0, 1) : 0);       /* on the road it is the game's own business */ if (!(k > 0)) continue;
        for (int i = 0; i < 5; i++) { RwMat *q = &m[at[s][i]]; PM A = pmOf(q), B = pmOf(&was[s][i]), o = k >= 1.f ? B : pmBlend(&A, &B, z, k, 0); memcpy(&q->right, o.r, 12); memcpy(&q->up, o.u, 12); memcpy(&q->at, o.a, 12); memcpy(&q->pos, o.p, 12); }
    }
}
static PM packOn_(const PM *spine) { PM t = pmI(0.1f, 0.08f, 0), r = pmRot(1, 1.5707963f); t = pmMul(spine, &t); return pmMul(&t, &r); }     /* the same place the game hangs a jetpack */
/* CJ's hips on the NRG-500, from the game's own riding animation */
static const PM seatRoot = { { -0.0506f, 0.7165f, -0.6957f }, { -0.9987f, -0.0371f, 0.0344f }, { -0.0011f, 0.6966f, 0.7175f }, { 0, -0.401f, 0.47f } };

/* ---- jets: every running nozzle this frame, from bikes and from the jetpack */
typedef struct { V3 o, d, r, a; float L, k, spool; int dive, seed; } Jet;
static Jet jets[MAXBIKES * 4 + 4]; static int nJets;
static struct { V3 p; float a, r; } glow[MAXBIKES + 1]; static int nGlow;
static void addGlow(V3 p, float ground, float L) { float h = p.z - ground; if (!lightOn || nGlow > MAXBIKES || h < 0 || h > 7.f || ground < -900.f) return; float k = 1.f - h / 7.f; glow[nGlow].p = v3(p.x, p.y, ground + 0.04f); glow[nGlow].a = 95.f * k * k * L; glow[nGlow].r = 1.3f + h * 0.32f; nGlow++; }
static int packGlow;
static void addJet(const PM *w, float L, float spool, int dive, int seed) {
    int keep = nJets; if (seed >= 8) for (int i = 0; i < nJets; i++) if (jets[i].seed == seed) { nJets = i; break; }      /* people are drawn several times a frame (shadows, reflections): the last one counts */
    if (nJets >= (int)(sizeof jets / sizeof jets[0])) return; Jet *j = &jets[nJets++]; float k = sqrtf(w->u[0] * w->u[0] + w->u[1] * w->u[1] + w->u[2] * w->u[2]) + 1e-6f;
    j->d = vmul(v3(w->u[0], w->u[1], w->u[2]), -1.f / k); j->r = vmul(v3(w->r[0], w->r[1], w->r[2]), 1.f / k); j->a = vmul(v3(w->a[0], w->a[1], w->a[2]), 1.f / k); j->k = k; j->o = vadd(v3(w->p[0], w->p[1], w->p[2]), vmul(j->d, 0.165f * k)); j->L = L; j->spool = spool; j->dive = dive; j->seed = seed; if (nJets < keep) nJets = keep;
}
static void puff(V3 p, V3 v, float size, float life, float a) {        /* one of the game's own smoke puffs */
    static float m[7] = { .75f, .75f, .72f, .5f, .3f, 0, .5f }; void *s = PTR(0xA9AE00, 0x24); if (!s) return; m[3] = a; m[4] = size; m[6] = life; MT(void, 0x4AA440, V3*, V3*, float, float*, float, float, float, int)(s, &p, &v, 0.f, m, -1.f, 1.2f, 0.6f, 0);
}

static void THIS hkPreRender(uint8_t *v) {
    origPR(v);
    Bike *b = broken ? NULL : find(v); if (!b) return;
    if (PTR(v, 0x18) != b->clump && !attachBody(b)) { b->clump = NULL; return; }        /* the game rebuilt the model: dress it again */
    hideOriginal(b);
    uint8_t *drv = PTR(v, 0x460); uint32_t t = *(uint32_t*)G_TIMEMS; float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f);
    /* fold / unfold: 0.95 s to the back, 0.8 s back to a bike */
    if (b->foldTo != (b->fold >= 1.f) || (b->fold > 0 && b->fold < 1)) { float was = b->fold; b->fold = clampf(b->fold + (b->foldTo ? dt / 1.15f : -dt / 1.05f), 0, 1); (void)was; }
    PoseIn q; memset(&q, 0, sizeof q); q.nozzle = b->f.nozzle; q.spool = b->f.spool; q.vecPitch = b->f.vecPitch; q.vecYaw = b->f.vecYaw; { int park = !drv && !b->blown && U8(v, 0x804) && !b->f.engaged && b->fold < .01f && vlen(*(V3*)(v + 0x44)) * 50.f < 1.2f; b->stand += clampf((park ? .68f : 0.f) - b->stand, -1.9f * dt, .85f * dt); } q.ski = fmaxf(b->f.ski, b->stand); q.fin = b->f.fin; q.cleat = b->f.cleat; q.canopy = b->f.canopy; q.fold = b->fold; q.wing = b->foldWing; q.sweep = b->foldSweep; q.tilt = b->foldTilt;
    b->arm += clampf((b->fold > .001f ? 0.f : b->armWant) - b->arm, (b->fold > .001f ? -3.2f : -1.5f) * dt, 2.3f * dt); b->gunSpin += b->gunRate * dt; if (b->gunSpin > 6.2831853f) b->gunSpin -= 6.2831853f; q.airw = b->f.wing; q.roll = b->f.roll; q.flap = b->f.flapP; q.brake = b->f.brake;
    { V3 ve = *(V3*)(v + 0x44); float sp = vlen(ve) * 50.f; b->prop += (4.f + 26.f * b->f.load + sp * .5f) * dt * (b->f.mode == M_DIVE); b->propV += (3.f + fabsf(ve.z) * 50.f * 5.f) * dt; if (b->prop > 6.2831853f) b->prop -= 6.2831853f; if (b->propV > 6.2831853f) b->propV -= 6.2831853f; q.prop = b->prop; q.propV = b->propV; }
    q.arm = b->arm; q.gunYaw = b->gunYaw; q.gunPitch = b->gunPitch; q.gunSpin = b->gunSpin;
    for (int i = 0; i < 4; i++) q.shake[i] = b->f.spool * 0.006f * sinf(t * 0.11f + i * 2.1f);
    FN(void*, 0x7F0910, void*)(PTR(b->clump, 4));
    PM chW = pmOf(FN(RwMat*, 0x7F0990, void*)(PTR(v, 0x5A4))), inv = pmInv(&chW);
    for (int i = 0; i < 6; i++) { PM n = pmOf(FN(RwMat*, 0x7F0990, void*)(PTR(v, 0x5A0 + partNode[i] * 4))); q.node[i] = pmMul(&inv, &n); }
    { int hold = drv && b->piloted && b->f.engaged && b->f.mode == M_LAND && b->fold < .5f && (b->clamp > .02f ? U8(v, 0x804) == 0 || b->f.launch > 0 : U8(v, 0x804) == 0); float was = b->clamp; b->clamp = clampf(b->clamp + (hold || (b->fold > .001f && b->clamp > .9f) ? dt / .75f : -dt / .55f), 0, 1); if (!drv) b->clamp = 0; q.clamp = b->clamp; if (b->dist < 30.f && ((was < .1f && b->clamp >= .1f) || (was > .9f && b->clamp <= .9f))) shot(S_SERVO, .5f); }
    if (b->fold > 0 || b->clamp > .01f) {
        PM root, sp; if (drv && boneMats(drv, &root, q.bone, &sp)) { PM ri = pmInv(&root), k = pmMul(&seatRoot, &ri);
            if (bl.on && bl.have) { k = pmMul(&bl.rootRel, &ri); k = pmMul(&seatRoot, &k); } else if (bl.on) { V3 d = bodyShift(drv); PM T = pmI(d.x, d.y, d.z); k = pmMul(&inv, &T); }      /* he is still moving into the saddle */
             for (int e = 0; e < EXON; e++) q.bone[e] = pmMul(&k, &q.bone[e]); sp = pmMul(&k, &sp); q.pack = packOn_(&sp); }
        else if (b->off && player() && boneMats(player(), &root, q.bone, &sp)) { for (int e = 0; e < EXON; e++) q.bone[e] = pmMul(&inv, &q.bone[e]); if (!b->offHave) { b->offHave = 1; sp = pmMul(&inv, &sp); b->offPack = packOn_(&sp); } q.pack = b->offPack; }
        else { q.pack = pmI(0, -0.4f, 1.0f); for (int e = 0; e < EXON; e++) q.bone[e] = pmI(0, -0.3f, 0.6f); }
    }
    { float pw = fmaxf(b->f.spool, b->f.turbo), want = pw > .02f ? 7.f + 10.f * clampf(fmaxf(b->f.load, b->f.turbo), 0, 1) : 0; if (!b->blown) b->fanV += (want - b->fanV) * (1.f - expf(-(want > b->fanV ? 3.f : .9f) * dt)); else b->fanV = 0; b->fan += fminf(b->fanV * dt, .30f); if (b->fan > 6.2831853f) b->fan -= 6.2831853f; q.fan = b->fan; }
    poseAll(&q, b->pose, b->vis); b->world = chW;
    if (b->blown) {
        if (!b->deb[0].life) for (int i = 0; i < 6; i++) { PM w = pmMul(&b->world, &b->pose[i < 4 ? I_NOZ + i : I_SKI + i - 4]); V3 c = v3(b->deb[i].w.p[0], b->deb[i].w.p[1], b->deb[i].w.p[2]); w.p[0] = c.x; w.p[1] = c.y; w.p[2] = c.z; b->deb[i].w = w; }
        for (int i = 0; i < 6; i++) {
            PM *w = &b->deb[i].w; V3 *ve = &b->deb[i].v, ax = b->deb[i].ax; b->deb[i].life += dt; ve->z -= 20.f * dt; w->p[0] += ve->x * dt; w->p[1] += ve->y * dt; w->p[2] += ve->z * dt; float gz = b->deb[i].gz + .16f;
            if (w->p[2] < gz) { w->p[2] = gz; if (ve->z < 0) ve->z *= -.38f; ve->x *= .6f; ve->y *= .6f; b->deb[i].rate *= .45f; if (ve->z < 1.2f) { *ve = v3(0, 0, 0); b->deb[i].rate = 0; } }
            float an = b->deb[i].rate * dt, cs = cosf(an), sn = sinf(an); float *col[3] = { w->r, w->u, w->a }; for (int k = 0; k < 3; k++) { V3 q0 = v3(col[k][0], col[k][1], col[k][2]), cr = vcross(ax, q0), o = vadd(vadd(vmul(q0, cs), vmul(cr, sn)), vmul(ax, vdot(ax, q0) * (1.f - cs))); col[k][0] = o.x; col[k][1] = o.y; col[k][2] = o.z; }
            if (b->deb[i].life < 2.5f && rand() % 3 == 0) puff(v3(w->p[0], w->p[1], w->p[2]), v3(0, 0, .8f), .3f, .9f, .5f);
            PM l = pmMul(&inv, w); if (i < 4) { b->pose[I_NOZ + i] = l; b->pose[I_RING + i] = l; b->pose[I_FAN + i] = l; } else b->pose[I_SKI + i - 4] = l;
        }
    }
    for (int i = 0; i < NI; i++) { RwMat m = rwOf(&b->pose[i]); setFrame(b->fr[i], &m); show(b->at[i], b->vis[i]); }
    FN(void*, 0x7F0910, void*)(PTR(b->clump, 4));
    V3 pos = *(V3*)((uint8_t*)PTR(v, 0x14) + 0x30), tipp[4], dw[4]; b->dist = vlen(vsub(pos, camPos()));
    int road = b->f.mode == M_LAND && !b->f.engaged, sea = b->f.mode == M_SURF; if ((road || sea) && b->f.turbo > .03f && !b->blown) {
        for (int i = 2; i < 4; i++) { PM w = pmMul(&chW, &b->pose[I_NOZ + i]); addJet(&w, b->f.turbo, b->f.turbo, 0, i); } killDust(b);
    } else if (b->f.spool > 0.02f && !sea && !(road && U8(v, 0x804))) {          /* on the water it runs on its water jets: no flames unless he asks for them */
        float fk = 1.f - .6f * sinf(3.14159f * clampf(b->fold, 0, 1)); for (int i = 0; i < 4; i++) { PM w = pmMul(&chW, &b->pose[I_NOZ + i]); addJet(&w, clampf(b->f.load, 0.12f * b->f.spool, 1.f) * fk, b->f.spool * fk, b->f.mode == M_DIVE, i); Jet *j = &jets[nJets - 1]; dw[i] = j->d; tipp[i] = vadd(j->o, vmul(j->d, 0.025f)); }
        flameLight(b, tipp, dw); dust(b, pos); if (b->f.mode == M_LAND) addGlow(vadd(pos, v3(0, 0, -.3f)), b->ground, clampf(b->f.load, 0, 1) * fk * sinf(clampf(b->f.nozzle, 0, 90) * DEG));
    } else killDust(b);
    wake(b); if (b->f.event) { splash(b, pos, b->f.event); b->f.event = 0; }
    int cmd = (b->f.ski > 0.02f && b->f.mode != M_DIVE) | (b->f.mode == M_DIVE) << 1 | (b->f.cleat > 0.5f) << 2 | (b->f.wing > 0.12f) << 3;
    if (cmd != b->deployed) { if (b->dist < 40.f) { int ch = cmd ^ b->deployed; if (ch & 8) shot(S_WING, .45f); if (ch & 2) shot(S_CANOPY, 0.8f); else if (ch & 5) shot(S_SERVO, ch & 1 ? 0.55f : 0.22f); } b->deployed = cmd; }
}

static void *THIS hkDtor(uint8_t *v, int flags) {
    Bike *b = find(v);
    if (b) { seal(b, player(), 0); killDust(b); killSpray(b); if (b->knockSaved) knock(b, player(), 0); memset(b, 0, sizeof *b); }
    if (latest == v) latest = NULL; if (foldDone == v) foldDone = NULL;
    return origDtor(v, flags);
}

/* ------------------------------------------------------------------ flames, drawn with the game's other effects */
static Vtx vb[((MAXBIKES * 4 + 4) * 3 + MAXBIKES + 1) * 4]; static uint16_t ib[sizeof vb / sizeof vb[0] * 2]; static int nq;
static void quad(V3 a, V3 b, V3 c, V3 d, uint32_t c0, uint32_t c1, float u0, float u1) {
    if ((nq + 1) * 4 > (int)(sizeof vb / sizeof vb[0])) return;
    Vtx *q = &vb[nq * 4]; V3 p[4] = { a, b, c, d };
    for (int i = 0; i < 4; i++) { q[i].x = p[i].x; q[i].y = p[i].y; q[i].z = p[i].z; q[i].nx = q[i].ny = 0; q[i].nz = 1; q[i].col = i < 2 ? c0 : c1; q[i].u = i & 1 ? u1 : u0; q[i].v = i < 2 ? 0.02f : 0.98f; }
    uint16_t *x = &ib[nq * 6], o = (uint16_t)(nq * 4); x[0] = o; x[1] = o + 1; x[2] = o + 2; x[3] = o + 1; x[4] = o + 3; x[5] = o + 2; nq++;
}
static uint32_t argb(float a, int r, int g, int b) { return ((uint32_t)clampf(a, 0, 255) << 24) | (r << 16) | (g << 8) | b; }
static void drawFlames(void) {
    V3 cam = camPos(); uint32_t t = *(uint32_t*)G_TIMEMS; nq = 0;
    for (int i = 0; i < nJets; i++) {
        Jet *j = &jets[i]; float L = j->L, k = j->k; int dive = j->dive; V3 d = j->d, o = j->o; if (j->spool < 0.03f || vlen(vsub(o, cam)) > 220.f) continue;
        float fl = 0.90f + 0.10f * sinf(t * 0.083f + j->seed * 2.3f) * sinf(t * 0.047f + j->seed), len = (0.22f + 1.05f * L) * fl * (0.35f + 0.65f * k);
        V3 s = vcross(d, vsub(cam, o)); float sl = vlen(s); if (sl < 1e-3f) continue; s = vmul(s, k / sl);
        /* outer plume (orange), inner cone (hot), both facing the camera along the jet */
        V3 e = vadd(o, vmul(d, len)), sw = vmul(s, 0.080f), se = vmul(s, 0.055f + 0.05f * L);
        quad(vsub(o, sw), vadd(o, sw), vsub(e, se), vadd(e, se), dive ? argb(70 * L + 12, 150, 205, 225) : argb(150 * L + 45 * j->spool, 255, 140, 60), dive ? argb(0, 120, 190, 220) : argb(0, 255, 90, 30), 0.0f, 0.5f);
        V3 e2 = vadd(o, vmul(d, len * 0.55f)); sw = vmul(s, 0.056f); se = vmul(s, 0.020f);
        quad(vsub(o, sw), vadd(o, sw), vsub(e2, se), vadd(e2, se), dive ? argb(90 * L, 200, 235, 245) : argb(215 * L + 30 * j->spool, 190, 215, 255), argb(dive ? 0 : 40 * L, 150, 180, 255), 0.0f, 0.5f);
        /* glowing disc inside the petals, seen from behind */
        V3 r = vmul(j->r, 0.075f * k), a = vmul(j->a, 0.075f * k), m = vsub(o, vmul(d, 0.02f * k)); uint32_t dc = dive ? argb(35 * L, 170, 220, 235) : argb(120 * L + 70 * j->spool, 255, 170, 100);
        quad(vsub(vsub(m, r), a), vadd(vsub(m, a), r), vadd(vsub(m, r), a), vadd(vadd(m, r), a), dc, dc, 0.5f, 1.0f);
    }
    nJets = 0;
    for (int i = 0; i < nGlow; i++) { V3 p = glow[i].p; float r = glow[i].r; uint32_t c = argb(glow[i].a, 255, 165, 95); quad(vadd(p, v3(-r, r, 0)), vadd(p, v3(r, r, 0)), vadd(p, v3(-r, -r, 0)), vadd(p, v3(r, -r, 0)), c, c, 0.5f, 1.0f); }
    nGlow = 0;
    if (!nq || !texFlame) return;
    uint8_t *eng = PTR(G_ENGINE, 0); if (!eng) return;
    int (__cdecl *set)(int, void*) = PTR(eng, 0x20); int (__cdecl *get)(int, void*) = PTR(eng, 0x24); if (!set || !get) return;
    static const int st[] = { 1, 6, 8, 10, 11, 12, 14, 20 }; void *sv[8] = { 0 };
    for (int i = 0; i < 8; i++) if (!get(st[i], &sv[i])) return;
    set(1, PTR(texFlame, 0)); set(6, (void*)1); set(8, (void*)0); set(10, (void*)5); set(11, (void*)2); set(12, (void*)1); set(14, (void*)0); set(20, (void*)1);
    if (FN(void*, 0x7EF450, Vtx*, uint32_t, void*, uint32_t)(vb, nq * 4, NULL, 1)) { FN(int, 0x7EF550, int, uint16_t*, int)(3, ib, nq * 6); FN(int, 0x7EF520, void)(); }
    for (int i = 7; i >= 0; i--) set(st[i], sv[i]);
}
/* the canopy glass, drawn last so CJ shows through it: clear face-on, brighter towards the edges like real curved glass. Then the instruments, green, on its inside */
static Vtx gv[GL_R * (GL_C + 1)]; static uint16_t gi[(GL_R - 1) * GL_C * 6];
static Vtx hv[4 * 24]; static uint16_t hi[6 * 24]; static int nh;
static void hudQuad(const PM *w, float cx, float cz, float rx, float rz, float u0, float v0, float u1, float v1, uint32_t col, float roll) {
    if (nh >= 24) return; float c = cosf(roll), s = sinf(roll); static const float q[4][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, -1 } };
    for (int i = 0; i < 4; i++) { float x = q[i][0] * rx, z = q[i][1] * rz, p[3] = { cx + x * c - z * s, 0.44f - 0.35f * (cz + x * s + z * c - 0.70f), cz + x * s + z * c }; Vtx *o = &hv[nh * 4 + i]; float *f = &o->x; for (int k = 0; k < 3; k++) f[k] = w->r[k] * p[0] + w->u[k] * p[1] + w->a[k] * p[2] + w->p[k]; o->nx = o->ny = 0; o->nz = 1; o->col = col; o->u = i & 1 ? u1 : u0; o->v = i < 2 ? v0 : v1; }
    uint16_t *x = &hi[nh * 6], b = (uint16_t)(nh * 4); x[0] = b; x[1] = b + 1; x[2] = b + 2; x[3] = b + 1; x[4] = b + 3; x[5] = b + 2; nh++;
}
static void hudNumber(const PM *w, float cx, float cz, int n, uint32_t col) { char t[8]; int l = snprintf(t, sizeof t, "%d", n < 0 ? 0 : n > 999 ? 999 : n); for (int i = 0; i < l; i++) { int d = t[i] - '0'; float u = 0.5f + (d % 5) * 0.0996f, v = (d / 5) * 0.25f; hudQuad(w, cx + (i - (l - 1) * .5f) * 0.034f, cz, 0.022f, 0.027f, u, v, u + 0.0996f, v + 0.25f, col, 0); } }
static void drawGlass(void) {
    uint8_t *eng = PTR(G_ENGINE, 0); if (!eng) return; V3 cam = camPos(); int began = 0; uint32_t t = *(uint32_t*)G_TIMEMS;
    int (__cdecl *set)(int, void*) = PTR(eng, 0x20); int (__cdecl *get)(int, void*) = PTR(eng, 0x24); if (!set || !get) return;
    static const int st[] = { 1, 6, 8, 10, 11, 12, 14, 20 }; void *sv[8] = { 0 }; static float P[GL_R * (GL_C + 1)][3], N[GL_R * (GL_C + 1)][3];
    for (int k = 0; k < MAXBIKES; k++) {
        Bike *b = &bikes[k]; if (!b->veh || !b->clump || PTR(b->veh, 0x18) != b->clump || b->f.canopy < 0.04f || b->dist > 150.f || !PTR(b->veh, 0x5A4)) continue;
        if (!glassMesh(b->f.canopy, P, N)) continue;
        if (!began) { for (int i = 0; i < 8; i++) if (!get(st[i], &sv[i])) return; began = 1; }
        set(1, NULL); set(6, (void*)1); set(8, (void*)0); set(10, (void*)5); set(11, (void*)6); set(12, (void*)1); set(14, (void*)0); set(20, (void*)1);
        PM w = pmOf(FN(RwMat*, 0x7F0990, void*)(PTR(b->veh, 0x5A4))); int n = GL_R * (GL_C + 1), ni = 0;
        for (int i = 0; i < n; i++) {
            Vtx *o = &gv[i]; float *f = &o->x, *g = &o->nx; for (int c = 0; c < 3; c++) { f[c] = w.r[c] * P[i][0] + w.u[c] * P[i][1] + w.a[c] * P[i][2] + w.p[c]; g[c] = w.r[c] * N[i][0] + w.u[c] * N[i][1] + w.a[c] * N[i][2]; }
            V3 e = vsub(cam, v3(o->x, o->y, o->z)); e = vmul(e, 1.f / (vlen(e) + 1e-4f)); float fr = 1.f - fabsf(e.x * o->nx + e.y * o->ny + e.z * o->nz); fr = fr * fr; float sh = clampf(o->nz * 0.8f + o->nx * 0.35f, 0, 1); sh = sh * sh * sh * sh;
            o->u = o->v = 0; o->col = argb(14 + 100 * fr + 42 * sh, (int)(120 + 90 * sh), (int)(170 + 60 * sh), (int)(180 + 60 * sh));
        }
        for (int r = 0; r < GL_R - 1; r++) for (int a = 0; a < GL_C; a++) { uint16_t i0 = (uint16_t)(r * (GL_C + 1) + a), i1 = (uint16_t)(i0 + GL_C + 1); gi[ni++] = i0; gi[ni++] = i0 + 1; gi[ni++] = i1; gi[ni++] = i0 + 1; gi[ni++] = i1 + 1; gi[ni++] = i1; }
        if (FN(void*, 0x7EF450, Vtx*, uint32_t, void*, uint32_t)(gv, n, NULL, 0)) { FN(int, 0x7EF550, int, uint16_t*, int)(3, gi, ni); FN(int, 0x7EF520, void)(); }
        float h = ss_(b->f.canopy, 0.90f, 1.f); if (h > 0.01f && b->piloted && texHud && b->dist < 40.f) {
            float fl = h < 1.f ? h * (((t / 45) & 1) ? 1.f : .35f) : 0.90f + 0.10f * sinf(t * 0.021f); uint32_t g = argb(215 * fl, 90, 255, 150), dim = argb(140 * fl, 80, 235, 150); float roll = atan2f(-w.r[2], w.a[2]); nh = 0;
            hudQuad(&w, 0, 0.735f, 0.082f, 0.082f, 0, 0, 0.5f, 1.f, g, -roll);
            hudQuad(&w, -0.205f, 0.665f, 0.060f, 0.030f, 0.5f, 0.72f, 0.75f, 1.f, dim, 0); hudNumber(&w, -0.205f, 0.665f, (int)(b->sub > 0 ? b->sub : 0), g); hudQuad(&w, -0.205f, 0.712f, 0.048f, 0.013f, 0.5f, 0.565f, 0.75f, 0.685f, dim, 0);
            hudQuad(&w, 0.205f, 0.665f, 0.060f, 0.030f, 0.5f, 0.72f, 0.75f, 1.f, dim, 0); hudNumber(&w, 0.205f, 0.665f, (int)(vlen(*(V3*)(b->veh + 0x44)) * 180.f), g); hudQuad(&w, 0.205f, 0.712f, 0.048f, 0.013f, 0.75f, 0.565f, 1.f, 0.685f, dim, 0);
            set(1, PTR(texHud, 0)); set(11, (void*)2);
            if (FN(void*, 0x7EF450, Vtx*, uint32_t, void*, uint32_t)(hv, nh * 4, NULL, 1)) { FN(int, 0x7EF550, int, uint16_t*, int)(3, hi, nh * 6); FN(int, 0x7EF520, void)(); }
        }
    }
    if (began) for (int i = 7; i >= 0; i--) set(st[i], sv[i]);
}
static void drawSight(void);
static void __cdecl hkEffects(void) { origEffects(); if (!broken) { drawFlames(); drawGlass(); drawSight(); } }

/* ------------------------------------------------------------------ calling the bike */
static int waterAt(V3 p, float *w) {                       /* deep enough to swim, and CJ is at the surface or in it */
    uint8_t hit = 0; float g = FN(float, 0x5696C0, float, float, float, uint8_t*, void**)(p.x, p.y, p.z + 0.3f, &hit, NULL); if (!hit) g = -1000.f;
    return FN(uint8_t, 0x6EB690, float, float, float, float*, int, void*)(p.x, p.y, p.z, w, 1, NULL) && *w - g > 1.2f && p.z < *w + 1.0f;
}
static void mount(uint8_t *ped, uint8_t *v) {              /* same steps as the game's "warp into car" script command */
    uint32_t task[16] = { 0 }; void *intel = PTR(ped, 0x47C); if (!intel || PTR(v, 0x460)) return;
    MT(void, 0x601640, int)(intel, 0); MT(void*, 0x6470E0, void*, void*)(task, v, NULL); U8(task, 0x18) = 1; MT(int, 0x64B950, void*)(task, ped); MT(void, 0x647170)(task);
}
/* A bike made the way the game makes its own, at an exact place. */
static uint8_t *makeBike(V3 pos, float heading) {
    if (!loadAssets()) { help("GX-07: the model did not load. See GX-07.log next to the mod."); return NULL; }
    Bike *b = find(NULL); if (!b) return NULL;
    FN(void, 0x4087E0, int, int)(MODEL_NRG, 2); FN(void, 0x40EA10, int)(0); if (*(uint8_t*)(0x8E4CD0 + MODEL_NRG * 20) != 1) { logf_("NRG-500 did not load yet"); return NULL; }
    uint8_t *v = FN(uint8_t*, 0x6E2D50, uint32_t)(0x814); if (!v) { logf_("no room for another vehicle"); return NULL; }
    MT(void*, 0x6BF430, int, uint8_t)(v, MODEL_NRG, 1); U8(v, 0x614) |= 0x10;
    if (PTR(v, 0) != (void*)VT_BIKE || I32(v, 0x590) != 9) { logf_("unexpected vehicle class"); return NULL; }
    MT(void, 0x4241C0, V3*)(v, &pos); MT(void, 0x439A80, float, float, float)(v, 0.f, 0.f, heading);
    U8(v, 0x36) = (U8(v, 0x36) & 7) | 0x20; I32(v, 0x4F8) = 1; FN(void, 0x563220, void*)(v);
    memset(b, 0, sizeof *b); b->veh = v;
    if (!attachBody(b)) { b->veh = NULL; logf_("body could not be attached"); FN(void, 0x563280, void*)(v); origDtor((void*)v, 1); return NULL; }
    if (latest && latest != v && find(latest)) U8(latest, 0x4A4) = 1;                    /* the old one may despawn like normal traffic */
    latest = v; U8(v, 0x4A4) = 2; U8(v, 0x42A) |= 2; U8(v, 0x429) |= 0x80; U8(v, 0x42B) |= 0x80;               /* keep it, it's CJ's, sturdier than a stock NRG */
    return v;
}
static void removeBike(uint8_t *v) { FN(void, 0x563280, void*)(v); FN(void, 0x565510, void*)(v); (*(tDtor**)v)[0](v, 1); }
static void wakeUp(uint8_t *v) { if (I32(v, 0x1C) & 4) { I32(v, 0x1C) &= ~4; } MT(void, 0x542800)(v); U8(v, 0xB8) = 0; }
static float headingOf(uint8_t *e) { uint8_t *m = PTR(e, 0x14); V3 f = m ? *(V3*)(m + 0x10) : v3(0, 1, 0); return atan2f(-f.x, f.y); }
static V3 posOf(uint8_t *e) { uint8_t *m = PTR(e, 0x14); return m ? *(V3*)(m + 0x30) : *(V3*)(e + 4); }
static void smokeRing(V3 p, int n, float sp, float size) { for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n; puff(vadd(p, v3(cosf(a) * .3f, sinf(a) * .3f, 0)), v3(cosf(a) * sp, sinf(a) * sp, 0.4f), size, .45f, .35f); } }

/* ---- hold the key on foot: it comes to CJ from wherever it is */
static void callBike(uint8_t *ped) {
    V3 pp = posOf(ped); float w = 0, hd = F32(ped, 0x558); int swim = waterAt(pp, &w), ok; Bike *b = latest ? find(latest) : NULL;
    if (b && ((U8(latest, 0x36) >> 3) == 5 || !PTR(latest, 0x14))) b = NULL; if (b && PTR(latest, 0x460)) return;
    if (swim) {                                                                          /* in the water it surfaces under him on its skis */
        V3 to = { pp.x - sinf(hd) * 1.2f, pp.y + cosf(hd) * 1.2f, w + 0.55f }; uint8_t *v;
        if (b) { v = latest; MT(void, 0x6BCFC0, V3, int)(v, to, 1); MT(void, 0x439A80, float, float, float)(v, 0.f, 0.f, hd); b->fetch = 0; b->home = 0; } else { v = makeBike(to, hd); if (!v) return; b = find(v); }
        memset(&b->f, 0, sizeof b->f); b->f.mode = M_SURF; b->f.event = 1; mount(ped, v); return;
    }
    /* a clear, level spot near him */
    { uint8_t *cm = pilotCam(); if (cm) { V3 f = *(V3*)(cm + 0x10); if (f.x * f.x + f.y * f.y > .05f) hd = atan2f(-f.x, f.y); } }      /* in front of the camera, so that he sees it come */
    V3 best = pp; int got = 0; static const float an[8] = { .5f, -.5f, 1.2f, -1.2f, 0, 2.2f, -2.2f, 3.14f };
    for (int r = 0; r < 3 && !got; r++) for (int i = 0; i < 8 && !got; i++) { float a = hd + an[i], d = 3.2f + r * 1.8f; V3 c = { pp.x - sinf(a) * d, pp.y + cosf(a) * d, pp.z }; float g = groundZ(c.x, c.y, pp.z + 1.2f, &ok); if (!ok || fabsf(g - (pp.z - 1.f)) > 1.1f) continue; float g2 = groundZ(c.x + .9f, c.y, pp.z + 1.2f, &ok), g3 = groundZ(c.x, c.y + .9f, pp.z + 1.2f, &ok); if (fabsf(g2 - g) > .5f || fabsf(g3 - g) > .5f) continue; best = v3(c.x, c.y, g); got = 1; }
    if (!got) best = v3(pp.x - sinf(hd) * 3.f, pp.y + cosf(hd) * 3.f, pp.z - 1.f);
    float roof = groundZ(best.x, best.y, best.z + 60.f, &ok); int open = !ok || roof < best.z + 1.5f;
    if (!open) {                                                                         /* under a bridge or a roof: simply roll it in beside him */
        V3 to = v3(best.x, best.y, best.z + 0.55f); if (b) { MT(void, 0x6BCFC0, V3, int)(latest, to, 1); MT(void, 0x439A80, float, float, float)(latest, 0.f, 0.f, hd); memset(&b->f, 0, sizeof b->f); b->home = 0; } else if (!makeBike(to, hd)) return; smokeRing(to, 8, 1.5f, .4f); return;
    }
    if (b && vlen(vsub(posOf(latest), best)) > 70.f) { b->fetch = 0; }
    if (!b || vlen(vsub(posOf(latest), best)) > 70.f) {                                   /* far away or none yet: it drops in from the sky */
        V3 to = v3(best.x - sinf(hd) * 30.f, best.y + cosf(hd) * 30.f, best.z + 15.f); { int o2; float gt = groundZ(to.x, to.y, best.z + 60.f, &o2); if (o2 && gt + 4.f > to.z) to.z = gt + 4.f; }
        if (b) { MT(void, 0x6BCFC0, V3, int)(latest, to, 1); MT(void, 0x439A80, float, float, float)(latest, 0.f, 0.f, hd + 3.14159f); } else { uint8_t *v = makeBike(to, hd + 3.14159f); if (!v) return; b = find(v); }
        memset(&b->f, 0, sizeof b->f); b->f.engaged = 1; b->f.spool = 1; b->f.nozzle = 90; *(V3*)(b->veh + 0x44) = v3(0, 0, -.1f);
    }
    V3 from = posOf(b->veh); float top = fmaxf(best.z + 3.f, from.z + 1.0f); for (int i = 1; i < 12; i++) { float t = i / 12.f, g = groundZ(from.x + (best.x - from.x) * t, from.y + (best.y - from.y) * t, fmaxf(from.z, best.z) + 40.f, &ok); if (ok && g + 3.5f > top) top = g + 3.5f; }
    b->home = 0; b->fetch = 1; b->fetchT = 0; b->fetchAt = best; b->cruiseZ = top; U8(b->veh, 0x36) = (U8(b->veh, 0x36) & 7) | 0x20; wakeUp(b->veh);
    static int n; tip(&n, "The GX-07 is on its way.");
}

/* ---- its parking place: the garage roof. There whenever CJ is around and has not left it somewhere else */
static void homeTick(uint8_t *ped) {
    static uint32_t next; static int said; uint32_t t = *(uint32_t*)G_TIMEMS; if (t - next < 700 && next) return; next = t;
    V3 p = posOf(ped); float d = sqrtf((p.x - homeSpot.x) * (p.x - homeSpot.x) + (p.y - homeSpot.y) * (p.y - homeSpot.y)); Bike *b = latest ? find(latest) : NULL;
    if (b && !PTR(latest, 0x460)) { float far_ = vlen(vsub(posOf(latest), p)); if (b->fetch ? far_ > 260.f : (b->home && d > 170.f) || far_ > 260.f || ((U8(latest, 0x36) >> 3) == 5 && far_ > 60.f)) { uint8_t *v = latest; latest = NULL; removeBike(v); return; } }
    if (!latest && !packOn && homeOn && d < 140.f && d > 1.5f) {
        int ok; float g = groundZ(homeSpot.x, homeSpot.y, homeSpot.z + 1.5f, &ok); if (!ok || fabsf(g - homeSpot.z) > 1.2f) { static int once; if (ok && !once++) logf_("garage roof not where expected (%.2f)", g); if (!ok || g < 11.f) return; }
        uint8_t *v = makeBike(v3(homeSpot.x, homeSpot.y, g + 0.53f), 0.f); if (v) { find(v)->home = 1; logf_("parked on the garage roof at %.2f", g); }
    }
    if (latest && b && b->home && d < 45.f && !said && !(U8(ped, 0x46D) & 1)) { said = 1; help("The ~h~GX-07~w~ is on CJ's garage roof. Hold ~h~B~w~ and it comes down to you."); }
}

/* ------------------------------------------------------------------ the jetpack */
static int feelOn = 1, debugOn; static int packOk; typedef void (THIS *tTaskPed)(void*, uint8_t*); static tTaskPed origRenderPack, origRoll, origThrust, origDrop, origDrop2; typedef void (THIS *tPedInt)(uint8_t*, int); static tPedInt origHideGun; typedef uint32_t *(__cdecl *tGun)(int, int); static tGun origGunInfo;
/* The game keeps CJ's actions in layers. A bump, a hit or a moment of falling goes on top of the jetpack and used to look as if the jetpack was gone. */
static int taskType(void *t) { return ((int (THIS*)(void*))(*(void***)t)[4])(t); }
static void *packTask(uint8_t *ped) { uint8_t *i = PTR(ped, 0x47C); if (i) for (int s = 0; s < 5; s++) { void *t = MT(void*, 0x681A00, int)(i + 4, s); if (t && taskType(t) == 0x517) return t; } return NULL; }
static int packClear(uint8_t *ped) {                       /* take those reactions off again, so that he keeps flying */
    uint8_t *i = PTR(ped, 0x47C); int n = 0; if (i) for (int s = 0; s < 3; s++) { void *t = MT(void*, 0x681A00, int)(i + 4, s); if (!t || taskType(t) == 0x517) continue; ((int (THIS*)(void*, uint8_t*, int, void*))(*(void***)t)[6])(t, ped, 2, NULL); MT(void, 0x681AF0, void*, int, int)(i + 4, NULL, s, 0); n++; } return n;
}
static int packGive(uint8_t *ped) {                        /* straight into his hands, not through the game's event queue, which may turn it down in mid-air */
    uint8_t *i = PTR(ped, 0x47C); if (!i) return 0; packClear(ped); void *t = FN(void*, 0x61A5A0, int)(0x70); if (!t) return 0;
    MT(void*, 0x67B4E0, void*, float, int, void*)(t, NULL, 10.f, 0, NULL); MT(void, 0x681AF0, void*, int, int)(i + 4, t, 3, 0); return packTask(ped) != NULL;
}
static int mine(uint8_t *ped) { return packOn && ped == packPed; }
static int packWalk, packLand; static void packOff(void) { packOn = 0; packWalk = 0; packLand = 0; packWant = 0; packPed = NULL; memset(&pk, 0, sizeof pk); }

static float bikeHp = 1000.f, fallT, recentT, safeT; static int catchOn = 1, ejectOn = 1, jumped; static int32_t safeOld;
static int liftOff(uint8_t *ped, uint8_t *v, V3 p) {        /* CJ off the bike, placed at p */
    I32(v, 0x4F8) = 1; MT(void, 0x5E4110, V3, int)(ped, p, 0);
    if ((U8(ped, 0x46D) & 1) || PTR(v, 0x460) == ped) {                                  /* still counted as riding: take him off the way the game does, then place him again */
        uint32_t t[16] = { 0 }; MT(void*, 0x6478B0, void*, int, int)(t, v, 10, 0); U8(t, 0x11) = 1; MT(int, 0x647D10, void*)(t, ped); MT(void, 0x5E4110, V3, int)(ped, p, 0); logf_("took CJ off the bike by hand");
    }
    if ((U8(ped, 0x46D) & 1) || PTR(v, 0x460) == ped) { logf_("could not take CJ off the bike"); return 0; } return 1;
}
/* jumping off in the air, or thrown clear when it explodes */
static int bailOut(uint8_t *ped, uint8_t *v, int thrown) {
    Bike *b = find(v); if (!b) return 0; RwMat *m = PTR(v, 0x14); V3 vel = *(V3*)(v + 0x44), up = m->at.z > .3f ? m->at : v3(0, 0, 1), r = m->right, p = vadd(posOf(v), vadd(vmul(up, 1.5f), vmul(r, -.7f))); float hd = headingOf(v);
    seal(b, ped, 0); if (b->knockSaved) knock(b, ped, 0); if (!liftOff(ped, v, p)) return 0; MT(void, 0x5E6490)(ped);
    F32(ped, 0x558) = F32(ped, 0x55C) = hd; *(V3*)(ped + 0x44) = vadd(vel, vmul(vadd(vmul(r, -2.5f), v3(0, 0, thrown ? 10.f : 5.f)), 1.f / 50.f)); U8(ped, 0x46C) &= ~1;
    U8(v, 0x36) = (U8(v, 0x36) & 7) | 0x20; b->clamp = 0; jumped = 1; fallT = 0; recentT = 45.f; shot(S_SERVO, .7f); return 1;
}
typedef void (THIS *tBlow)(uint8_t*, void*, int); static tBlow origBlow;
static void burst(Bike *b) {                                /* the four turbines and the skis fly off */
    V3 vel = vmul(*(V3*)(b->veh + 0x44), 50.f), c = posOf(b->veh); b->blown = 1;
    for (int i = 0; i < 6; i++) { PM w = pmMul(&b->world, &b->pose[i < 4 ? I_NOZ + i : I_SKI + i - 4]); V3 p = v3(w.p[0], w.p[1], w.p[2]), o = vsub(p, c); float l = vlen(o) + .1f; int ok; b->deb[i].w = pmI(p.x, p.y, p.z); b->deb[i].v = vadd(vel, vadd(vmul(o, (6.f + rand() % 5) / l), v3(0, 0, 5.f + rand() % 5))); b->deb[i].ax = vmul(v3(o.y, -o.x, .3f * l), 1.f / l); b->deb[i].rate = 5.f + rand() % 9; b->deb[i].gz = groundZ(p.x, p.y, p.z + .5f, &ok); if (!ok) b->deb[i].gz = -1000.f; b->deb[i].life = 0; }
}
static void THIS hkBlow(uint8_t *v, void *who, int quiet) {
    Bike *b = broken ? NULL : find(v); uint8_t *ped = player();
    if (b && !b->blown && ejectOn && ped && PTR(v, 0x460) == ped && F32(ped, 0x540) >= 1.f) { b->blowNow = 1; if (F32(v, 0x4C0) < 1.f) F32(v, 0x4C0) = 1.f; return; }     /* a moment later, from the frame hook: first he is thrown clear */
    if (b && !b->blown) burst(b); origBlow(v, who, quiet);
}
static void safeEnd(uint8_t *ped) { if (safeT > 0) { safeT = 0; if (ped) I32(ped, 0x40) = (int32_t)(((uint32_t)I32(ped, 0x40) & ~PROOFS) | ((uint32_t)safeOld & PROOFS)); } }
static void damage(uint8_t *ped) {
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); if (safeT > 0 && ped) { if (safeT <= dt || (U8(ped, 0x46D) & 1)) safeEnd(ped); else { safeT -= dt; I32(ped, 0x40) |= PROOFS; } }
    if (packOn && bikeHp < 1000.f) bikeHp = fminf(1000.f, bikeHp + 15.f * dt);              /* mends itself slowly while it is folded */
    for (int i = 0; i < MAXBIKES; i++) {
        Bike *b = &bikes[i]; uint8_t *v = b->veh; if (!v || !PTR(v, 0x14)) continue; int rides = ped && PTR(v, 0x460) == ped;
        if (b->offWater) { b->offWater = 0; if (rides) { RwMat *m = PTR(v, 0x14); V3 p = vadd(posOf(v), vmul(m->right, -1.5f)); p.z = b->water - .35f; seal(b, ped, 0); if (b->knockSaved) knock(b, ped, 0); if (liftOff(ped, v, p)) { MT(void, 0x5E6490)(ped); U8(v, 0x36) = (U8(v, 0x36) & 7) | 0x20; } } continue; }
        if (b->off && b->fold <= 0) b->off = 0;
        if (b->jump) { b->jump = 0; if (rides) bailOut(ped, v, 0); continue; }
        if (b->blowNow) { b->blowNow = 0; if (rides && bailOut(ped, v, 1)) { if (safeT <= 0) safeOld = I32(ped, 0x40); safeT = 1.5f; I32(ped, 0x40) |= PROOFS; static int n; tip(&n, "Thrown clear. Hold ~h~B~w~ for a new GX-07."); } b->fold = 0; b->foldTo = 0; b->pose[0].r[0] != 0 ? burst(b) : (void)(b->blown = 1); logf_("the bike blew up"); origBlow(v, NULL, 0); continue; }
        float hp = F32(v, 0x4C0); if (b->blown || hp > 650.f || b->dist > 90.f || b->fold > .5f) continue; int bad = hp < 250.f;
        if (rand() % (bad ? 2 : hp < 450.f ? 5 : 12) == 0) { PM w = pmMul(&b->world, &b->pose[I_NOZ + rand() % 4]); puff(v3(w.p[0], w.p[1], w.p[2]), v3(0, 0, 1.2f), bad ? .7f : .4f, 1.1f, bad ? .75f : .4f); }
        if (bad && rides) { static float al; if ((al -= dt) < 0) { al = .45f; shot(S_LOCK, .3f); } static int n; tip(&n, "On fire! Get off, or press ~h~F~w~ twice in the air. If it explodes you are thrown clear."); }
    }
}
static void camKeep(uint8_t*); static void camMoved(uint8_t*);
/* bike has closed round him: swap it for the game's jetpack task, wearing our model */
static void finishFold(uint8_t *ped, uint8_t *v) {
    Bike *b = find(v); if (!b) return; V3 p = posOf(v), vel = *(V3*)(v + 0x44); float hd = headingOf(v); int air = b->f.engaged && !U8(v, 0x804); float lean = 0.30f;
    seal(b, ped, 0); if (b->knockSaved) knock(b, ped, 0); p.z += 0.52f; { int ok; float g = groundZ(p.x, p.y, p.z + .5f, &ok); if (ok && p.z < g + 1.0f) p.z = g + 1.0f; }
    float fw = b->foldWing, ld = b->f.load; bodyKeep(ped, v, .55f); camKeep(v);
    if (!liftOff(ped, v, p)) { b->foldTo = 0; bl.on = 0; return; }
    bodyMoved(ped); camMoved(ped); if (debugOn) logf_("arms were pulled to %.2f times their length", handsMax); handsMax = 0;
    bikeHp = F32(v, 0x4C0);
    MT(void, 0x5E6490)(ped);                                                             /* gun back in his hand */
    F32(ped, 0x558) = F32(ped, 0x55C) = hd; *(V3*)(ped + 0x44) = vel;
    if (latest == v) latest = NULL; removeBike(v); nJets = 0; if (!packGive(ped)) { logf_("jetpack by the event queue"); FN(void, 0x439600, void)(); }
    memset(&pk, 0, sizeof pk); packOn = 1; packPed = ped; packT = 0; packKick = air ? 0.f : 0.f; pk.lean = lean; pk.up = air; pk.load = air ? fmaxf(ld, .3f) : 0; pk.psi = hd; smokeRing(vadd(p, v3(0, 0, -.3f)), 10, 1.6f, .35f);
    { V3 w = vmul(vel, 50.f); float h = sqrtf(w.x * w.x + w.y * w.y); pk.wing = fw; if (air && h > 13.f) { pk.wings = pk.gliding = 1; pk.V = clampf(vlen(w), 15.f, 90.f); pk.psi = atan2f(-w.x, w.y); pk.gam = clampf(asinf(clampf(w.z / pk.V, -1, 1)), -.7f, .7f); pk.prone = .85f; pk.holdOn = 0; shot(S_WING, .9f); } }     /* at speed the wings are out at once: he flies on, no braking */
    static int n; tip(&n, "Jetpack. ~h~Space~w~ up, ~h~Shift~w~ down, ~h~WASD~w~ move, guns work. Tap ~h~B~w~ in the air for ~h~wings~w~. Hold ~h~B~w~ for the bike.");
}
/* and back: the bike opens out from under the harness with CJ already in the saddle */
static void unfold(uint8_t *ped) {
    void *task = packTask(ped); V3 p = posOf(ped), vel = *(V3*)(ped + 0x44); float hd = pk.gliding ? pk.psi : F32(ped, 0x558), w = 0; int st = U8(ped, 0x46C) & 1, wet = waterAt(p, &w), ok; float g = groundZ(p.x, p.y, p.z + .3f, &ok);
    V3 at = v3(p.x, p.y, p.z - 0.45f); if (ok && at.z < g + 0.53f) at.z = g + 0.53f; if (wet && at.z < w + .5f) at.z = w + .5f;
    if (task) MT(int, 0x67E6E0, uint8_t*, int, void*)(task, ped, 1, NULL);
    Pack old = pk; bodyKeep(ped, ped, .75f); camKeep(ped); packOff(); uint8_t *v = makeBike(at, hd); if (!v) { bl.on = 0; return; } Bike *b = find(v); bodyMoved(v); camMoved(v);
    b->foldWing = old.wing; b->foldSweep = old.sweep; b->foldTilt = old.tilt; if (old.gliding && old.wing > .5f && old.V > 13.f) b->f.wing = 1.f; safeEnd(ped); F32(v, 0x4C0) = bikeHp; bikeHp = 1000.f; jumped = 0; b->fold = 1; b->foldTo = 0; b->clamp = st ? 0.f : 1.f; mount(ped, v); *(V3*)(v + 0x44) = vel;
    if (wet) { b->f.mode = M_SURF; b->f.event = 1; } else if (!st || old.up) { float s = sqrtf(vel.x * vel.x + vel.y * vel.y) * 50.f; b->f.engaged = 1; b->f.spool = 1; b->f.nozzle = lerpf(90.f, 0.f, smooth(s, 8.f, 30.f)); b->f.load = .5f; }
    shot(S_FOLD, 0.9f); smokeRing(at, 8, 1.4f, .35f);
}
static int offKey;
typedef struct { uint8_t *obj; uint8_t *map; int n; } Pool;
static int alive_(uint8_t *e, int isPed) { return isPed ? F32(e, 0x540) >= 1.f && !(U8(e, 0x46D) & 1) : (U8(e, 0x36) >> 3) != 5 && F32(e, 0x4C0) > 0.f; }
static int clearWay(V3 a, V3 b) { return FN(int, 0x56A490, V3*, V3*, int, int, int, int, int, int, int)(&a, &b, 1, 1, 0, 1, 0, 0, 0) & 0xFF; }
/* takes the pack off: it opens into the bike behind him and he stays on his feet */
static int putDown(uint8_t *ped, int there) {
    V3 p = posOf(ped); float hd = F32(ped, 0x558); int ok; V3 f = v3(-sinf(hd), cosf(hd), 0), r = v3(cosf(hd), sinf(hd), 0), at = p;
    if (!there) { static const float pl[4][2] = { { 1.05f, -.25f }, { -1.05f, -.25f }, { 0, -1.55f }, { 1.05f, .9f } }; int n = 0; for (; n < 4; n++) { at = vadd(p, vadd(vmul(r, pl[n][0]), vmul(f, pl[n][1]))); V3 a = vadd(at, vmul(f, 1.15f)), b = vsub(at, vmul(f, 1.15f)); int k2; float g2 = groundZ(at.x, at.y, p.z + .6f, &k2); if (k2 && fabsf(g2 - (p.z - 1.f)) < .8f && clearWay(p, at) && clearWay(at, a) && clearWay(at, b) && clearWay(vadd(at, vmul(r, .5f)), vsub(at, vmul(r, .5f)))) break; } if (n == 4) at = vsub(p, vmul(f, 1.55f)); }
    float g = groundZ(at.x, at.y, p.z + .6f, &ok); if (!ok || fabsf(g - (p.z - 1.f)) > 1.3f) { if (!there) return 0; g = p.z - 1.f; } at.z = g + .55f;
    void *task = packTask(ped); if (task) MT(int, 0x67E6E0, uint8_t*, int, void*)(task, ped, 1, NULL); Pack old = pk; packOff(); uint8_t *v = makeBike(at, hd); if (!v) return 0; Bike *b = find(v); F32(v, 0x4C0) = bikeHp; bikeHp = 1000.f; b->foldWing = old.wing; b->fold = 1; b->foldTo = 0; b->off = !there; if (there) b->fold = 0; shot(S_FOLD, .9f); return 1;
}
static int carNear(uint8_t *ped) { Pool *p = *(Pool**)0xB74494; V3 c = posOf(ped); if (p && p->obj && p->map) for (int i = 0; i < p->n; i++) if (!(p->map[i] & 0x80)) { uint8_t *e = p->obj + i * 0xA18; if (PTR(e, 0x14) && alive_(e, 0) && vlen(vsub(posOf(e), c)) < 5.f) return 1; } return 0; }
/* ---- safety net: CJ falling without bike or jetpack. It comes to him folded and opens round him */
/* the real bike, if it is near: it dives after him and comes up under him */
static struct { int on; uint8_t *v; float t, T; V3 from, last; float h0; } dv;
static void diveEnd(void) { if (dv.on && find(dv.v)) { I32(dv.v, 0x1C) |= 1; } dv.on = 0; }
static int diveStep(uint8_t *ped) {
    if (!dv.on) return 0; Bike *b = find(dv.v); float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); RwMat *m = b ? PTR(dv.v, 0x14) : NULL;
    if (!b || b->blown || !m || PTR(dv.v, 0x460) || (U8(ped, 0x46D) & 1) || (U8(ped, 0x46C) & 1)) { diveEnd(); return 0; }
    dv.t += dt; float k = s5(dv.t / dv.T), hd = F32(ped, 0x558), h = dv.h0 + wrap_(hd - dv.h0) * k; V3 pp = posOf(ped), v = *(V3*)(ped + 0x44), to = v3(pp.x, pp.y, pp.z - .55f - 1.1f * (1.f - k)), p = vadd(vmul(dv.from, 1.f - k), vmul(to, k));
    float pit = -.9f * sinf(3.14159f * clampf(dv.t / dv.T, 0, 1)) * (to.z < dv.from.z ? 1.f : -.5f), cp = cosf(pit), sp = sinf(pit); V3 F = v3(-sinf(h) * cp, cosf(h) * cp, sp), R = v3(cosf(h), sinf(h), 0); m->right = R; m->up = F; m->at = vcross(R, F);
    V3 mv = dt > 1e-4f ? vmul(vsub(p, dv.last), 1.f / (50.f * dt)) : v; if (vlen(mv) > 2.2f) mv = vmul(mv, 2.2f / vlen(mv)); dv.last = p; m->pos = vsub(p, vmul(mv, *(float*)G_TIMESTEP * 0.f)); *(V3*)(dv.v + 0x44) = mv; *(V3*)(dv.v + 0x50) = v3(0, 0, 0); b->f.engaged = 1; b->f.spool = 1; b->f.load = 1; b->f.nozzle = 20; b->fetch = 1; b->fetchT = 2.f; b->fetchAt = p; b->cruiseZ = p.z;
    if (dv.t < dv.T) return 1;
    uint8_t *v2 = dv.v; diveEnd(); bodyKeep(ped, ped, .5f); camKeep(ped); b->fetch = 0; if (v.z < -.24f) v.z = -.24f; mount(ped, v2); bodyMoved(v2); camMoved(v2); *(V3*)(v2 + 0x44) = v; b->f.holdOn = 0; b->f.nozzle = 60; b->clamp = 0; jumped = 0; fallT = 0; shot(S_SERVO, .8f); logf_("the bike dived after CJ and caught him"); return 1;
}
static int diveStart(uint8_t *ped, float left) {
    Bike *b = latest ? find(latest) : NULL; if (!b || b->blown || (U8(latest, 0x36) >> 3) == 5 || PTR(latest, 0x460) || !PTR(latest, 0x14)) return 0; V3 p = posOf(latest); float d = vlen(vsub(p, posOf(ped))), T = clampf(.45f + d * .008f, .5f, 1.1f); if (d > 90.f || left < T + .35f) return 0;
    dv.on = 1; dv.v = latest; dv.t = 0; dv.T = T; dv.from = dv.last = p; dv.h0 = headingOf(latest); I32(latest, 0x1C) &= ~1; wakeUp(latest); shot(S_WING, 1.f); return 1;      /* passes through things on the way, it has no time to go round them */
}
static void safetyNet(uint8_t *ped, int key) {
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); recentT -= dt; V3 v = vmul(*(V3*)(ped + 0x44), 50.f), p = posOf(ped); float w;
    if (diveStep(ped)) return;
    if ((U8(ped, 0x46C) & 1) || v.z > -7.f || (I32(ped, 0x40) & 0x100)) { fallT = 0; if (U8(ped, 0x46C) & 1) jumped = 0; return; } fallT += dt; if (!catchOn && !key) return;
    int ok; float g = groundZ(p.x, p.y, p.z, &ok), h = ok ? p.z - g - 1.f : 200.f; if (waterAt(p, &w)) return; if (FN(uint8_t, 0x6EB690, float, float, float, float*, int, void*)(p.x, p.y, p.z, &w, 1, NULL) && p.z - w < h) h = p.z - w;
    int chute = I32(ped, 0x5A0 + 11 * 0x1C) == 46; float left = h / -v.z;                /* he has a parachute: leave him the jump, step in only at the last moment */
    if (h < 1.5f || !(key || (recentT > 0 && !chute && !jumped && fallT > .45f) || (recentT > 0 && left < (chute ? .95f : 1.75f) && v.z < -14.f))) return;
    Bike *b = latest ? find(latest) : NULL; if (b && PTR(latest, 0x460)) return; if (diveStart(ped, left)) return; float hp = 1000.f; if (b && (U8(latest, 0x36) >> 3) != 5) { hp = fmaxf(F32(latest, 0x4C0), 400.f); uint8_t *o = latest; latest = NULL; removeBike(o); }
    if (v.z < -14.f) v.z = -14.f; *(V3*)(ped + 0x44) = vmul(v, 1.f / 50.f); memset(&pk, 0, sizeof pk); pk.up = 1; fallT = 0; jumped = 0; bikeHp = hp; logf_("caught CJ falling, %.0f m up", h); unfold(ped); static int n; tip(&n, "Got you.");
}
static void THIS hkDrop(void *task, uint8_t *ped) { if (mine(ped)) { packWant = 1; return; } origDrop(task, ped); }
static void THIS hkHideGun(uint8_t *ped, int jet) { if (mine(ped)) return; origHideGun(ped, jet); }     /* both hands are free: he keeps the gun he is holding */
/* CJ's gun while he flies: the game takes the muzzle from before this frame's move, over a metre behind him at speed */
typedef int (THIS *tFire)(void*, uint8_t*, V3*, V3*, void*, V3*, V3*); static tFire origFire;
static int THIS hkFire(void *gun, uint8_t *who, V3 *from, V3 *muzzle, void *target, V3 *at, V3 *alt) {
    if (!mine(who) || !pk.up || !from) return origFire(gun, who, from, muzzle, target, at, alt);
    V3 d = vmul(*(V3*)(who + 0x44), *(float*)G_TIMESTEP), a = vadd(*from, d), b; if (muzzle) b = vadd(*muzzle, d); return origFire(gun, who, &a, muzzle ? &b : NULL, target, at, alt);
}
static uint32_t *__cdecl hkGunInfo(int type, int skill) {
    uint32_t *i = origGunInfo(type, skill); if (!packOn || !i) return i; static uint32_t c[7]; memcpy(c, i, sizeof c);
    if ((i[0] == 1 || i[0] == 3) && !(i[6] & 4)) { c[0] = 1; c[6] |= 2; } else if ((i[6] & 4) && !pk.gliding) { c[0] = 1; c[6] |= 2; }      /* and the scoped ones while he hovers: sniper rifle, rocket launchers */
    /* (the game itself turns the view into the scope, see scope()) */                                /* any gun that is not a scoped one */
    return c;
}
static float sideRoom(V3 p, V3 ahead, V3 dir) { static const float r[3] = { 1.3f, 2.3f, 3.3f }; if (!clearWay(p, vadd(p, ahead))) ahead = v3(0, 0, 0); for (int i = 0; i < 3; i++) if (!clearWay(p, vadd(p, vmul(dir, r[i]))) || (i == 2 && !clearWay(vadd(p, ahead), vadd(vadd(p, ahead), vmul(dir, 3.f))))) return r[i]; return 9.f; }
static int riseOk, firstView;                 /* firstView: looking through a scope */
/* the game switches to the scope by itself, but only its walking code ever switches back, turns him with the view and hides his head */
static void scope(uint8_t *ped) {
    static int mine_, hid; int16_t wm = *(int16_t*)(G_CAMERA + 0x830); uint8_t *ac = (uint8_t*)G_CAMERA + 0x174 + (U8(G_CAMERA, 0x59) & 3) * 0x238; int md = *(uint16_t*)(ac + 0xC), sc = md == 7 || md == 8 || md == 34 || md == 46 || md == 51, air = ped && packOn && ped == packPed && !packWalk && pk.up;
    if (air && (wm == 7 || wm == 8 || wm == 34 || wm == 46 || wm == 51)) { mine_ = 1; uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0); if (pk.gliding || *(int16_t*)(pad + 0xC) == 0) { MT(void, 0x50AB10)((void*)G_CAMERA); mine_ = 0; if (I32(ped, 0x530) == 12) I32(ped, 0x530) = 1; } } else if (mine_) { mine_ = 0; if (!packWalk) MT(void, 0x50AB10)((void*)G_CAMERA); if (ped && I32(ped, 0x530) == 12) I32(ped, 0x530) = 1; }      /* 12: "looking through a scope" */
    firstView = sc && packOn && ped == packPed; int hide = firstView && air; if (hide && !hid) { if (!(U8(ped, 0x474) & 2)) { U8(ped, 0x474) |= 2; hid = 1; } } else if (!hide && hid) { hid = 0; if (ped) U8(ped, 0x474) &= ~2; }
}
static void THIS hkThrust(void *task, uint8_t *ped) {
    if (!mine(ped)) { origThrust(task, ped); return; }
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0.001f, 0.08f); uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0); PackIn in; memset(&in, 0, sizeof in); V3 p = posOf(ped), v = vmul(*(V3*)(ped + 0x44), 50.f), o = v; int ok, foc = gameHasFocus(), dis = *(uint16_t*)(pad + 0x10E) != 0;
    in.standing = U8(ped, 0x46C) & 1; in.z = p.z; float g = groundZ(p.x, p.y, p.z, &ok); in.height = ok ? p.z - 1.f - g : 500.f; if (in.height > 1.2f) in.standing = 0; else if (!pk.up && !pk.gliding) in.standing = 1;
    if (!dis && F32(ped, 0x540) >= 1.f) {
        in.fwd = clampf(-MT(int16_t, 0x53FD30)(pad) / 128.f, -1, 1); in.side = clampf(MT(int16_t, 0x53FC90)(pad) / 128.f, -1, 1); int up = (foc && down(keyUp)) || *(int16_t*)(pad + 0x20) != 0, jb = *(int16_t*)(pad + 0x1C) != 0, dn = (foc && down(keyDown)) || jb, sh = 0;      /* the game's own jetpack buttons: sprint = up, jump = down, whatever keys or pad they are on */
        { static float tW, since; static int wW, full; int w = in.fwd > .5f; since += dt; if (w && !wW) { full = since - tW < .32f; tW = since; } if (!w) full = 0; wW = w; sh = full; }
             /* W twice and hold: full power */
        in.lift = (float)(up - dn); if (packKick > 0) { packKick -= dt; in.lift = 1; } if (packLand) { if (in.lift > 0 || in.fwd > .3f) packLand = 0; else { in.lift = -1; if (pk.gliding && in.height < 9.f && pk.V > 15.f) in.fwd = -1; } } in.boost = (float)sh; in.aim = *(int16_t*)(pad + 0x0C) != 0 || (*(int16_t*)(pad + 0x22) != 0 && U8(ped, 0x718) > 1); in.roll = (float)((foc && down(keyRollR)) - (foc && down(keyRollL))); if (pk.gliding && in.roll != 0) { *(int16_t*)(pad + 0xA) = 0; *(int16_t*)(pad + 0xE) = 0; }      /* Q / E roll here, they don't change the weapon */
    }
    uint8_t *cm = PTR(G_CAMERA, 0x14); V3 cf = cm ? *(V3*)(cm + 0x10) : v3(0, 1, 0); in.camPsi = atan2f(-cf.x, cf.y); in.camPitch = asinf(clampf(cf.z, -1, 1));
    uint8_t *ac = (uint8_t*)G_CAMERA + 0x174 + (U8(G_CAMERA, 0x59) & 3) * 0x238; { int md = *(uint16_t*)(ac + 0xC); in.camTurn = md == 4 || md == 53; } float hd = F32(ped, 0x558);
    in.nearL = in.nearR = 9.f; if (pk.gliding) { V3 rt = v3(cosf(pk.psi), sinf(pk.psi), 0), ah = vmul(v3(-sinf(pk.psi), cosf(pk.psi), 0), pk.V * .28f); in.nearR = sideRoom(p, ah, rt); in.nearL = sideRoom(p, ah, vmul(rt, -1.f)); }
    if (firstView) { in.aim = 1; hd = in.camPsi; }
    int was = pk.gliding, r = packStep(&pk, &in, v, dt, &o, &hd);
    if (r && pk.gliding && in.camTurn && pk.dCam != 0) { float *beta = (float*)(ac + 0xBC); if (fabsf(*beta) < 100.f) *beta += pk.dCam; }        /* the camera comes round with him */
    if (r && finite3(o)) { *(V3*)(ped + 0x44) = vadd(vmul(o, 1.f / 50.f), v3(0, 0, 0.008f * *(float*)G_TIMESTEP)); if (pk.gliding || was) F32(ped, 0x558) = F32(ped, 0x55C) = wrap_(hd + wrap_(in.camPsi - hd) * pk.aimK); else if (firstView) F32(ped, 0x558) = F32(ped, 0x55C) = in.camPsi; }
    if (debugOn) { static float acc, old; static V3 set; static int n; acc += dt; if (acc > .25f && n < 4000) { acc = 0; n++;      /* flight recorder */
        logf_("%s V%.0f real%.0f lost%.1f gam%.0f vz%.1f psi%.0f cam%.0f/%.0f bank%.0f h%.0f hold%d in%.0f,%.0f,%.0f,%.0f aim%d md%d st%d dt%.3f", pk.gliding ? "W" : "J", pk.V, vlen(v), vlen(vsub(v, set)), pk.gam / DEG, v.z, hd / DEG, in.camPsi / DEG, in.camPitch / DEG, pk.bank / DEG, in.height, pk.holdOn, in.fwd, in.side, in.lift, in.boost, in.aim, *(uint16_t*)(ac + 0xC), in.standing, dt); } set = o; (void)old; }
    /* the game never lets a player rise faster than 12.5 m/s. With the pack on he may, as fast as he is flying */
    if (riseOk) *(float*)0x5E91D1 = r ? fmaxf(.25f, F32(ped, 0x4C)) : .25f;
    U8(task, 0xD) = 0; U8(task, 0xE) = (uint8_t)(r && (pk.gliding || in.lift > 0 || in.height > .35f)); F32(task, 0x10) = 0; F32(task, 0x14) = 0; packIn = in.height;
    if (r && in.lift > 0) U8(ped, 0x46C) &= ~1;
    MT(void, 0x60A8A0)(ped);                                                             /* the breather: his air never runs down */
    if (pk.whoosh) { pk.whoosh = 0; shot(S_WING, .55f); }
    if (pk.gliding && !was) { static int n; tip(&n, "Wings. Look where you want to fly. ~h~W~w~ faster, twice for full power, ~h~S~w~ slower, ~h~Space~w~ up, ~h~Shift~w~ down. Tap ~h~B~w~ to hover."); }
}
static void THIS hkRoll(void *task, uint8_t *ped) {
    if (!mine(ped)) { origRoll(task, ped); return; } if (firstView) return;
    void *cl = PTR(ped, 0x18); if (!cl) return; uint8_t *f = PTR(cl, 4); RwMat *m = (RwMat*)(f + 0x10); float fr = 1.f - pk.aimK, pr = pk.prone * fr, a = pk.lean * (1.f - pk.prone) * fr + pr * (80.f * DEG - pk.gam - pk.aoa), bk = (pk.side + pk.bank) * (1.f - .9f * pk.aimK) + pk.spin * pk.spinA;     /* he rises upright to shoot, so that the gun points where the sight is */
    if (fabsf(a) < .003f && fabsf(bk) < .003f) return;
    PM M = pmOf(m), X = pmRot(0, -a), Y = pmRot(1, bk), R = pmMul(&Y, &X); M = pmMul(&M, &R); RwMat n = rwOf(&M);
    /* he turns about his centre of gravity, between his chest and the pack, not about his hips */
    const float cy = -.14f, cz = .30f; V3 c0 = vadd(vmul(m->up, cy), vmul(m->at, cz)), c1 = vadd(vmul(n.up, cy), vmul(n.at, cz)); m->pos = vadd(m->pos, vsub(c0, c1)); m->right = n.right; m->up = n.up; m->at = n.at; m->flags = 0; MT(void, 0x532B00)(ped);
}
static struct { float want, arm, yaw, pit, spin, rate; PM gun, rack[2]; int have; } pa;      /* the gun and the racks on the jetpack, used when the wings are out */
static float packFan, packFanV;      /* on the ground he walks, runs and jumps as usual with it on his back */
static void drawPack(uint8_t *ped) {
    if (firstView) return; PoseIn q; memset(&q, 0, sizeof q); PM root, sp; if (!boneMats(ped, &root, q.bone, &sp)) return;
    V3 o = v3(sp.p[0], sp.p[1], sp.p[2]); sp.p[0] = sp.p[1] = sp.p[2] = 0; for (int e = 0; e < EXON; e++) { q.bone[e].p[0] -= o.x; q.bone[e].p[1] -= o.y; q.bone[e].p[2] -= o.z; }
    q.fold = 1; q.pack = packOn_(&sp); q.wing = pk.wing * (1.f - .62f * pk.tuck); q.sweep = fmaxf(pk.sweep, pk.tuck); q.tilt = pk.tilt + (pk.gliding ? .65f * pk.aimK : 0); q.tiltSide = pk.gliding ? 0 : pk.side; q.fan = packFan; q.arm = pa.arm; q.gunYaw = pa.yaw; q.gunPitch = pa.pit; q.gunSpin = pa.spin; static PM M[NI]; static uint8_t vis[NI]; poseAll(&q, M, vis);
    if ((pa.have = pa.arm > .01f)) { V3 e = vsub(o, posOf(ped)); pa.gun = M[I_GUN]; pa.rack[0] = M[I_LAUN]; pa.rack[1] = M[I_LAUN + 1]; PM *g[3] = { &pa.gun, &pa.rack[0], &pa.rack[1] }; for (int i = 0; i < 3; i++) { g[i]->p[0] += e.x; g[i]->p[1] += e.y; g[i]->p[2] += e.z; } }      /* kept relative to him */
    RwMat r = matIdent(o); setFrame(PTR(packClump, 4), &r); for (int i = 0; i < NI; i++) { RwMat m = rwOf(&M[i]); setFrame(packFrame[i], &m); show(packAtomic[i], vis[i]); }
    FN(void*, 0x7F0910, void*)(PTR(packClump, 4)); FN(void*, 0x749B20, void*)(packClump);
    if (pk.load > .03f) { if (!pk.gliding && packIn < 7.f && !packGlow++) addGlow(vadd(posOf(ped), v3(0, 0, -.2f)), posOf(ped).z - 1.f - packIn, pk.load); for (int i = 0; i < 4; i++) { PM w = M[I_NOZ + i]; w.p[0] += o.x; w.p[1] += o.y; w.p[2] += o.z; addJet(&w, pk.load * (i < 2 ? 1.f : .8f), clampf(pk.load * 3.f, 0, 1), 0, 8 + i); }
         }
}
static void THIS hkRenderPack(void *task, uint8_t *ped) {
    if (!mine(ped) || !packClump) { origRenderPack(task, ped); return; }
    for (int o = 0x64; o <= 0x68; o += 4) if (PTR(task, o)) { MT(void, 0x4AA3F0)(PTR(task, o)); PTR(task, o) = NULL; }      /* the game's own jetpack flames can never show */
    F32(task, 0x3C) = F32(ped, 0x558); drawPack(ped);
}
static tVoidM origPedRender; static void THIS hkPedRender(uint8_t *ped) { origPedRender(ped); if (packWalk && packClump && !broken && mine(ped) && !(U8(ped, 0x46D) & 1)) drawPack(ped); }
static void packWalkOn(uint8_t *ped, void *task) {          /* feet on the ground: give him his legs back */
    uint8_t *i = PTR(ped, 0x47C); static int hooked; if (!hooked) { hooked = 1; void **vt = *(void***)ped; DWORD old, ig; if (vt && VirtualProtect(vt + 18, 4, PAGE_EXECUTE_READWRITE, &old)) { origPedRender = (tVoidM)vt[18]; vt[18] = (void*)hkPedRender; VirtualProtect(vt + 18, 4, old, &ig); } }
    if (!i || !origPedRender) return; MT(int, 0x67E6E0, uint8_t*, int, void*)(task, ped, 2, NULL); MT(void, 0x681AF0, void*, int, int)(i + 4, NULL, 3, 0); if (packTask(ped)) return;
    packWalk = 1; pk.up = 0; pk.wings = 0; pk.gliding = 0; pk.holdOn = 0; pk.spin = pk.spinA = 0;
}
static int packFly(uint8_t *ped, float kick) { if (!packGive(ped)) return 0; packWalk = 0; packT = .2f; pk.up = 1; pk.holdOn = 0; packKick = kick; U8(ped, 0x46C) &= ~1; return 1; }
/* ------------------------------------------------------------------ weapons. Hold right mouse = lock on, left mouse then sends a homing missile. Left mouse alone = the chin gun, helped onto what CJ looks at */
static struct { uint8_t *t; int ped, locked, side; float lock, idle, tick; uint32_t gun, rocket; V3 aim, tp; int show, out; } wp;
static int armsOn = 1; static float assist = 1.f;
static uint8_t *scan(uint8_t *me, uint8_t *ped, V3 c, V3 f, float cone, float range, uint8_t *keep, int *isPed) {
    uint8_t *best = NULL; float bs = 1e9f;
    for (int k = 0; k < 2; k++) {
        Pool *p = *(Pool**)(k ? 0xB74490 : 0xB74494); int sz = k ? 0x7C4 : 0xA18; if (!p || !p->obj || !p->map) continue;
        for (int i = 0; i < p->n; i++) {
            if (p->map[i] & 0x80) continue; uint8_t *e = p->obj + i * sz; if (e == me || e == ped || !PTR(e, 0x14) || !alive_(e, k) || U8(e, 0x2F) != 0) continue;
            V3 d = vsub(posOf(e), c); float l = vlen(d), r = k ? range * 0.6f : range; if (l < 4.f || l > r) continue; float a = acosf(clampf(vdot(d, f) / l, -1, 1)), lim = e == keep ? cone * 1.6f : cone; if (a > lim) continue;
            float s = a + l * 0.0006f + (k ? 0.03f : 0) - (e == keep ? 0.07f : 0) - (!k && PTR(e, 0x460) ? 0.03f : 0); if (s >= bs) continue;
            V3 a0 = vadd(posOf(me), v3(0, 0, 1.3f)), b0 = vadd(posOf(e), v3(0, 0, .5f)); if (!(FN(int, 0x56A490, V3*, V3*, int, int, int, int, int, int, int)(&a0, &b0, 1, 0, 0, 0, 0, 0, 0) & 0xFF)) continue;
            bs = s; best = e; *isPed = k;
        }
    }
    return best;
}
#define GUN_SIDE 1.22f      /* 70 degrees each way */
#define GUN_DOWN .78f
#define GUN_UP .33f
static int lmb, rmb;
static void armsInput(uint8_t *ped) {                    /* before the game reads its pad: these buttons belong to the bike now, not to drive-by shooting or the brake */
    lmb = rmb = 0; if (armsOn && ped && mine(ped) && pk.gliding && !(U8(ped, 0x46D) & 1)) {      /* wings: he lies flat and flies, so the guns are the pack's own and CJ does not have to stand up in the air to aim */
        if (!gameHasFocus() || *(uint8_t*)G_USERPAUSE || *(uint8_t*)G_CODEPAUSE || *(uint8_t*)G_MENUACTIVE || *(uint8_t*)0xB5F851) return; uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0); if (*(uint16_t*)(pad + 0x10E)) return;
        lmb = down(VK_LBUTTON) || down(VK_LCONTROL); rmb = down(VK_RBUTTON); *(int16_t*)(pad + 0x22) = 0; *(int16_t*)(pad + 0xC) = 0; *(int16_t*)(pad + 8) = 0; return;
    }
    if (!armsOn || !ped || !(U8(ped, 0x46D) & 1)) return; uint8_t *v = PTR(ped, 0x58C); Bike *b = v ? find(v) : NULL; if (!b || PTR(v, 0x460) != ped || b->f.mode == M_DIVE || b->fold > .02f) return;
    if (!gameHasFocus() || *(uint8_t*)G_USERPAUSE || *(uint8_t*)G_CODEPAUSE || *(uint8_t*)G_MENUACTIVE || *(uint8_t*)0xB5F851) return; uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0); if (*(uint16_t*)(pad + 0x10E)) return;
    if (down(keyTurbo)) *(int16_t*)(pad + 0x24) = 0; lmb = down(VK_LBUTTON) || down(VK_LCONTROL); rmb = down(VK_RBUTTON); *(int16_t*)(pad + 0x22) = 0; *(int16_t*)(pad + 8) = 0; if (rmb && !down(keyUp)) *(int16_t*)(pad + 0xC) = 0;
}
/* next / previous weapon while he wears the jetpack: only those that can be fired from it. With the wings out Q and E roll, so there it is the mouse wheel */
static void packSwitch(uint8_t *ped) {
    static int was; static int other = -1; if (other < 0) other = GetModuleHandleA("VoidWeaponWheel.asi") != NULL; if (!ped || !mine(ped) || packWalk || (U8(ped, 0x46D) & 1) || other || !PTR(ped, 0x480)) { was = 0; return; }      /* (that mod changes weapons itself) */
    uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0); int l = *(int16_t*)(pad + 0xA) != 0, r = *(int16_t*)(pad + 0xE) != 0, dir = r - l; if (*(uint16_t*)(pad + 0x10E)) { was = 0; return; } *(int16_t*)(pad + 0xA) = 0; *(int16_t*)(pad + 0xE) = 0;
    if (pk.gliding && gameHasFocus() && (down(keyRollL) || down(keyRollR))) dir = 0; int go = dir && !was; was = dir; if (!go || *(int16_t*)(pad + 0xC) != 0 || F32(ped, 0x540) < 1.f) return;
    int at = (int8_t)U8(ped, 0x718), n = at; for (int k = 0; k < 13; k++) { n = (n + dir + 13) % 13; if (n == at) return; uint8_t *w = ped + 0x5A0 + n * 0x1C; int type = I32(w, 0); if (n == 0) break; if (!type || I32(w, 0xC) <= 0) continue; uint32_t *i = FN(uint32_t*, 0x743C60, int, int)(type, 1); if (i && (i[0] == 1 || i[0] == 3 || (i[6] & 4))) break; }
    MT(void, 0x5F0250, int, float)(ped, at, -1000.f); U8(PTR(ped, 0x480), 0x20) = (uint8_t)n; MT(void, 0x60B460, int)(ped, I32(ped, 0x5A0 + n * 0x1C));
}
/* a rocket leaves at a fixed speed: at 250 km/h he would fly into his own */
static void rocketFrom(uint8_t *who, V3 p, V3 dir, V3 vel, void *target) {
    uint8_t *before[32]; for (int i = 0; i < 32; i++) before[i] = U8((uint8_t*)0xC891A8 + i * 0x24, 0x10) ? PTR(0xC89110, i * 4) : NULL;
    FN(int, 0x737C80, void*, int, V3, float, const V3*, void*)(who, 20, p, 0.f, &dir, target);
    for (int i = 0; i < 32; i++) { uint8_t *in = (uint8_t*)0xC891A8 + i * 0x24, *o = PTR(0xC89110, i * 4); if (!U8(in, 0x10) || !o || o == before[i] || PTR(in, 4) != who) continue; float sp = fmaxf(vdot(vel, dir), 0.f) + .55f; *(V3*)(o + 0x44) = vmul(dir, sp); }
}
static void packWeapons(uint8_t *ped) {
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); uint32_t t = *(uint32_t*)G_TIMEMS; static int wasR; wp.show = 0;
    if (!pk.gliding || pk.wing < .6f) { pa.want = 0; if (pa.arm <= 0) { wp.t = NULL; wp.lock = 0; wp.locked = 0; wasR = 0; } }
    else if (lmb || rmb) { if (pa.want < .5f) shot(S_SERVO, .6f); wp.idle = 0; pa.want = 1; } else if ((wp.idle += dt) > 5.f) pa.want = 0;
    pa.arm += clampf(pa.want - pa.arm, -2.2f * dt, 3.4f * dt); pa.rate += ((lmb && !rmb && pa.want > .5f ? 38.f : 0.f) - pa.rate) * (1.f - expf(-(lmb ? 11.f : 2.5f) * dt)); pa.spin += pa.rate * dt; if (pa.spin > 6.2831853f) pa.spin -= 6.2831853f;
    if (pa.want < .5f || !pa.have) { pa.yaw *= expf(-6.f * dt); pa.pit *= expf(-6.f * dt); return; }
    uint8_t *cm = pilotCam(); if (!cm) return; V3 c = *(V3*)(cm + 0x30), f = *(V3*)(cm + 0x10), me = posOf(ped), vel = *(V3*)(ped + 0x44), o = vmul(vel, *(float*)G_TIMESTEP); int isPed = wp.ped; float l = vlen(f); if (l < .5f) return; f = vmul(f, 1.f / l);
    uint8_t *n = scan(ped, ped, c, f, rmb ? 0.28f : 0.13f * assist, 240.f, wp.t, &isPed); if (n != wp.t || wasR != rmb) { wp.lock = 0; wp.locked = 0; } wp.t = n; wp.ped = isPed; wasR = rmb;
    if (n) { V3 tv = *(V3*)(n + 0x44); wp.tp = vadd(posOf(n), v3(0, 0, isPed ? .25f : .15f)); (void)tv; } wp.aim = n ? wp.tp : vadd(c, vmul(f, 150.f)); wp.show = rmb ? 2 : 1;
    if (rmb && n) { wp.lock += dt / 0.6f; if (!wp.locked) { if ((wp.tick += dt) > .13f) { wp.tick = 0; shot(S_TICK, .28f); } if (wp.lock >= 1.f) { wp.locked = 1; shot(S_LOCK, .4f); } } }
    /* the turret: ahead along his flight, 40 degrees to each side */
    V3 fw = v3(-sinf(pk.psi) * cosf(pk.gam), cosf(pk.psi) * cosf(pk.gam), sinf(pk.gam)), g = vadd(vadd(me, o), v3(pa.gun.p[0], pa.gun.p[1], pa.gun.p[2])), d = vsub(wp.aim, g); l = vlen(d); if (l < 1.f || !finite3(d)) return; d = vmul(d, 1.f / l);
    float cb = cosf(pk.bank), sb = sinf(pk.bank); V3 r0 = vcross(fw, v3(0, 0, 1)); r0 = vmul(r0, 1.f / (vlen(r0) + 1e-4f)); V3 u0 = vcross(r0, fw), rt = vsub(vmul(r0, cb), vmul(u0, sb)), up = vadd(vmul(u0, cb), vmul(r0, sb));
    float x = vdot(d, rt), y = vdot(d, fw), z = vdot(d, up), yw = clampf(atan2f(-x, y), -.70f, .70f), pt = clampf(atan2f(z, sqrtf(x * x + y * y)), -.45f, .70f), k = 1.f - expf(-16.f * dt); pa.yaw += (yw - pa.yaw) * k; pa.pit += (pt - pa.pit) * k;
    { float cp = cosf(pa.pit); V3 bd = vadd(vadd(vmul(rt, -sinf(pa.yaw) * cp), vmul(fw, cosf(pa.yaw) * cp)), vmul(up, sinf(pa.pit))); wp.out = vdot(bd, d) < .985f; if (wp.out) { d = bd; l = 130.f; } }
    if (lmb && !rmb && pa.arm > .8f && pa.rate > 18.f && t - wp.gun > 60) {
        wp.gun = t; V3 m = vadd(g, vmul(d, .42f)), m0 = vadd(m, vmul(d, fmaxf(0.f, vdot(vel, d) * 50.f) * .055f)); float s = l * .0035f, r1 = (rand() % 201 - 100) * .01f, r2 = (rand() % 201 - 100) * .01f; V3 e = vadd(vadd(m, vmul(d, l + 40.f)), vadd(vmul(rt, r1 * s), vmul(up, r2 * s)));
        uint32_t w[8] = { 0 }; MT(void*, 0x73B430, int, uint32_t)(w, 38, 5000); MT(void, 0x73CBA0, V3, V3, void*, void*)(w, m0, e, ped, ped); MT(void, 0x506F40, int, int, void*)((void*)0xB6BC90, 149, 31, ped);
        PM fl = pmI(m.x, m.y, m.z); V3 a = vcross(rt, d); fl.u[0] = -d.x * .5f; fl.u[1] = -d.y * .5f; fl.u[2] = -d.z * .5f; fl.r[0] = rt.x * .5f; fl.r[1] = rt.y * .5f; fl.r[2] = rt.z * .5f; fl.a[0] = a.x * .5f; fl.a[1] = a.y * .5f; fl.a[2] = a.z * .5f; addJet(&fl, .10f + .2f * (rand() & 1), 1.f, 0, rand() & 7);
    }
    if (rmb && lmb && pa.arm > .9f && t - wp.rocket > 420) {
        wp.rocket = t; wp.side ^= 1; PM *rk = &pa.rack[wp.side]; float q[3] = { wp.side ? .215f : -.215f, .60f, .35f }; V3 p; float *pp = &p.x; for (int i = 0; i < 3; i++) pp[i] = rk->r[i] * q[0] + rk->u[i] * q[1] + rk->a[i] * q[2] + rk->p[i];
        p = vadd(vadd(p, me), vadd(o, vmul(fw, .6f))); V3 dir = vsub(wp.aim, p); dir = vmul(dir, 1.f / (vlen(dir) + 1e-3f)); if (vdot(dir, fw) < .5f) dir = fw; rocketFrom(ped, p, dir, vel, wp.locked ? wp.t : NULL); for (int i = 0; i < 4; i++) puff(vsub(p, vmul(fw, .6f)), vadd(vmul(fw, -2.5f - i), v3(0, 0, .2f)), .3f, .45f, .4f);
    }
    static int n1, out; if (pa.arm < .3f) out = 0; else if (pa.arm > .5f && !out) { out = 1; tip(&n1, "With the wings out the jetpack shoots. ~h~Left mouse~w~ gun. Hold ~h~right mouse~w~ to lock on, then ~h~left mouse~w~ for a missile."); }
}
static void weapons(uint8_t *ped, Bike *b) {
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); uint32_t t = *(uint32_t*)G_TIMEMS; static int wasR; wp.show = 0;
    if (!b || !armsOn || b->f.mode == M_DIVE || b->fold > .02f) { if (b) b->armWant = 0; wp.t = NULL; wp.lock = 0; wp.locked = 0; wasR = 0; return; }
    if (lmb || rmb) { if (b->armWant < .5f) shot(S_SERVO, .6f); wp.idle = 0; b->armWant = 1; } else if ((wp.idle += dt) > 5.f) b->armWant = 0;
    b->gunRate += ((lmb && !rmb ? 38.f : 0.f) - b->gunRate) * (1.f - expf(-(lmb ? 9.f : 2.5f) * dt)); if (b->armWant < .5f && b->arm < .02f) return;
    uint8_t *cm = pilotCam(); if (!cm) return; V3 c = *(V3*)(cm + 0x30), f = *(V3*)(cm + 0x10); int isPed = wp.ped; float l = vlen(f); if (l < .5f) return; f = vmul(f, 1.f / l);
    uint8_t *n = scan(b->veh, ped, c, f, rmb ? 0.26f : 0.115f * assist, 190.f, wp.t, &isPed);
    if (n != wp.t || !rmb) { if (n != wp.t || wasR != rmb) { wp.lock = 0; wp.locked = 0; } } wp.t = n; wp.ped = isPed; wasR = rmb;
    if (n) wp.tp = vadd(posOf(n), v3(0, 0, isPed ? .25f : .15f)); wp.aim = n ? wp.tp : vadd(c, vmul(f, 130.f)); wp.show = rmb ? 2 : 1;
    if (rmb && n) { wp.lock += dt / 0.6f; if (!wp.locked) { if ((wp.tick += dt) > .13f) { wp.tick = 0; shot(S_TICK, .28f); } if (wp.lock >= 1.f) { wp.locked = 1; shot(S_LOCK, .4f); } } }
    /* turn the gun */
    PM inv = pmInv(&b->world), gw = pmMul(&b->world, &b->pose[I_GUN]); V3 g = v3(gw.p[0], gw.p[1], gw.p[2]), d = vsub(wp.aim, g), q; q.x = inv.r[0] * d.x + inv.u[0] * d.y + inv.a[0] * d.z; q.y = inv.r[1] * d.x + inv.u[1] * d.y + inv.a[1] * d.z; q.z = inv.r[2] * d.x + inv.u[2] * d.y + inv.a[2] * d.z;
    float yawT = atan2f(-q.x, q.y), pitT = atan2f(q.z, sqrtf(q.x * q.x + q.y * q.y)), yaw = clampf(yawT, -GUN_SIDE, GUN_SIDE), pit = clampf(pitT, -GUN_DOWN, GUN_UP), k = 1.f - expf(-16.f * dt);     /* the mount has stops: it never swings into the wheel, the mudguard or the nose */
    if (fabsf(yawT) > 2.6f) yaw = b->gunYaw < 0 ? -GUN_SIDE : GUN_SIDE;                    /* target right behind: stay on the side it is on */
    wp.out = fabsf(yawT - yaw) > .07f || fabsf(pitT - pit) > .07f; b->gunYaw += (yaw - b->gunYaw) * k; b->gunPitch += (pit - b->gunPitch) * k;
    V3 vel = *(V3*)(b->veh + 0x44); l = vlen(d); if (l < 1.f || !finite3(d)) return; d = vmul(d, 1.f / l);
    { float cy = cosf(b->gunYaw), sy = sinf(b->gunYaw), cp = cosf(b->gunPitch), sp = sinf(b->gunPitch), L[3] = { -sy * cp, cy * cp, sp }; V3 bd; float *o = &bd.x; for (int i = 0; i < 3; i++) o[i] = b->world.r[i] * L[0] + b->world.u[i] * L[1] + b->world.a[i] * L[2]; if (vdot(bd, d) < .985f) { d = bd; l = 130.f; } }     /* bullets go where the barrels point */
    if (lmb && !rmb && b->arm > .85f && b->gunRate > 18.f && t - wp.gun > 65) {
        wp.gun = t; V3 m = vadd(vadd(g, vmul(d, .42f)), vmul(vel, *(float*)G_TIMESTEP)), m0 = vadd(m, vmul(d, fmaxf(0.f, vdot(vel, d) * 50.f) * .055f));     /* at speed the streak starts ahead, or the bike would fly past it */ float s = l * .006f, r1 = (rand() % 201 - 100) * .01f, r2 = (rand() % 201 - 100) * .01f; V3 rt = vcross(d, v3(0, 0, 1)), up = vcross(rt, d), e = vadd(vadd(m, vmul(d, l + 40.f)), vadd(vmul(rt, r1 * s), vmul(up, r2 * s)));
        uint32_t w[8] = { 0 }; MT(void*, 0x73B430, int, uint32_t)(w, 38, 5000); MT(void, 0x73CBA0, V3, V3, void*, void*)(w, m0, e, b->veh, ped); MT(void, 0x506F40, int, int, void*)((void*)0xB6BC90, 149, 31, b->veh);
        PM fl = pmI(m.x, m.y, m.z); fl.u[0] = -d.x * .55f; fl.u[1] = -d.y * .55f; fl.u[2] = -d.z * .55f; fl.r[0] = rt.x * .55f; fl.r[1] = rt.y * .55f; fl.r[2] = rt.z * .55f; fl.a[0] = up.x * .55f; fl.a[1] = up.y * .55f; fl.a[2] = up.z * .55f; addJet(&fl, .10f + .2f * (rand() & 1), 1.f, 0, rand() & 7); if (rand() % 3 == 0) puff(m, vmul(d, 1.5f), .12f, .25f, .25f);
    }
    if (rmb && lmb && b->arm > .9f && t - wp.rocket > 420) {
        wp.rocket = t; wp.side ^= 1; PM lw = pmMul(&b->world, &b->pose[I_LAUN + wp.side]); float o[3] = { wp.side ? .25f : -.25f, .62f, .35f }; V3 p; float *pp = &p.x; for (int i = 0; i < 3; i++) pp[i] = lw.r[i] * o[0] + lw.u[i] * o[1] + lw.a[i] * o[2] + lw.p[i];
        p = vadd(p, vmul(vel, *(float*)G_TIMESTEP)); V3 dir = vsub(wp.aim, p); float dl = vlen(dir); dir = vmul(dir, 1.f / (dl + 1e-3f)); V3 bf = v3(b->world.u[0], b->world.u[1], b->world.u[2]); if (wp.locked && vdot(dir, bf) < .3f) { dir = vadd(bf, v3(0, 0, .25f)); dir = vmul(dir, 1.f / vlen(dir)); }   /* leaves the rail forwards, then turns */
        FN(int, 0x737C80, void*, int, V3, float, const V3*, void*)(b->veh, 20, p, 0.f, &dir, wp.locked ? wp.t : NULL); for (int i = 0; i < 4; i++) puff(vsub(p, vmul(bf, .5f)), vadd(vmul(bf, -2.5f - i), v3(0, 0, .2f)), .35f, .5f, .4f);
    }
    static int n1, out; if (b->arm < .3f) out = 0; else if (b->arm > .5f && !out) { out = 1; tip(&n1, "Weapons. ~h~Left mouse~w~ gun. Hold ~h~right mouse~w~ to lock on, then ~h~left mouse~w~ for a homing missile."); }
}
/* ---- missile defence, on the bike and with the jetpack: a rocket coming at him sets off flares; it loses him and swerves after them */
static struct { V3 p, v; float life; } fl_[24]; static float flCool; static int defOn = 1;
static void defend(uint8_t *ped, Bike *rb) {
    float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f); uint32_t t = *(uint32_t*)G_TIMEMS; flCool -= dt; uint8_t *me = rb ? rb->veh : mine(ped) ? ped : NULL;
    if (me && defOn && !(rb && rb->f.mode == M_DIVE)) {
        V3 mp = posOf(me), mv = vmul(*(V3*)(me + 0x44), 50.f); int threat = 0;
        for (int i = 0; i < 32; i++) {
            uint8_t *in = (uint8_t*)0xC891A8 + i * 0x24, *o = PTR(0xC89110, i * 4); if (!U8(in, 0x10) || !o || !PTR(o, 0x14)) continue; int ty = I32(in, 0); if (ty != 19 && ty != 20) continue; void *cr = PTR(in, 4); if (cr == me || cr == ped) continue;
            V3 p = posOf(o), v = vmul(*(V3*)(o + 0x44), 50.f), d = vsub(mp, p); float l = vlen(d), sp = vlen(v); if (l > 85.f || sp < 1.f || l < .5f) continue; int aimed = PTR(in, 8) == (void*)me; float cl = vdot(v, d) / (sp * l); if (!aimed && cl < .86f) continue; if (cl < .1f) continue;
            threat = 1; if (l > 48.f) continue; PTR(in, 8) = NULL;                          /* decoyed */
            V3 dir = vmul(v, 1.f / sp), side = vcross(dir, v3(0, 0, 1)); float s = vlen(side); side = s > .05f ? vmul(side, (i & 1 ? 1.f : -1.f) / s) : v3(1, 0, 0); dir = vadd(dir, vmul(vadd(side, v3(0, 0, -.45f)), 4.2f * dt)); dir = vmul(dir, 1.f / vlen(dir));
            *(V3*)(o + 0x44) = vmul(dir, sp / 50.f); *(V3*)((uint8_t*)PTR(o, 0x14) + 0x10) = dir;
        }
        if (threat && flCool <= 0) {
            flCool = 1.1f; uint8_t *m = PTR(me, 0x14); V3 r = *(V3*)m, f = *(V3*)(m + 0x10); int k = 0; for (int i = 0; i < 24 && k < 8; i++) if (fl_[i].life <= 0) { float a = (k - 3.5f) / 3.5f; fl_[i].p = vadd(mp, vadd(vmul(r, a * .5f), vmul(f, -.9f))); fl_[i].v = vadd(mv, vadd(vadd(vmul(r, a * 13.f), vmul(f, -9.f)), v3(0, 0, 5.f - fabsf(a) * 3.f))); fl_[i].life = 2.4f + .1f * (k & 3); k++; }
            shot(S_WING, .8f); shot(S_LOCK, .35f); static int n; tip(&n, "Missile! Flares away.");
        }
    }
    for (int i = 0; i < 24; i++) if (fl_[i].life > 0) {
        fl_[i].life -= dt; fl_[i].v = vmul(fl_[i].v, expf(-1.1f * dt)); fl_[i].v.z -= 7.f * dt; fl_[i].p = vadd(fl_[i].p, vmul(fl_[i].v, dt)); float k = clampf(fl_[i].life / .6f, 0, 1) * (.85f + .15f * sinf(t * .06f + i * 2.f));
        FN(void, 0x6FC580, uint32_t, void*, int, int, int, int, V3*, float, float, int, int, int, int, int, float, int, float, int, float, int, int)(0x47583000u + i, NULL, (int)(255 * k), (int)(225 * k), (int)(170 * k), 255, &fl_[i].p, .75f, 300.f, 1, 0, 0, 0, 0, 0.f, 0, 0.25f, 0, 30.f, 0, 0);
        if ((t / 30 + i) % 3 == 0) puff(fl_[i].p, v3(0, 0, .6f), .28f, .8f, .4f);
    }
}
/* the sight: always the same size on screen, over everything */
static void drawSight(void) {
    if (!wp.show || !texHud) return; uint8_t *eng = PTR(G_ENGINE, 0), *cm = PTR(G_CAMERA, 0x14); if (!eng || !cm) return; int (__cdecl *set)(int, void*) = PTR(eng, 0x20); int (__cdecl *get)(int, void*) = PTR(eng, 0x24); if (!set || !get) return;
    static const int st[] = { 1, 6, 8, 10, 11, 12, 14, 20 }; void *sv[8] = { 0 }; for (int i = 0; i < 8; i++) if (!get(st[i], &sv[i])) return;
    V3 c = *(V3*)(cm + 0x30), r = *(V3*)cm, f = *(V3*)(cm + 0x10), u = *(V3*)(cm + 0x20); uint32_t t = *(uint32_t*)G_TIMEMS; nh = 0;
    PM w; memcpy(w.r, &r, 12); memcpy(w.a, &u, 12);
    for (int k = 0; k < 2; k++) {
        V3 at; float sz, roll = 0; uint32_t col; if (k == 0) { at = vadd(c, vmul(f, 10.f)); sz = .085f; col = wp.out && wp.show == 1 ? argb(90, 200, 200, 200) : argb(170, 120, 255, 160); } else { if (!wp.t) break; V3 d = vsub(wp.tp, c); float l = vlen(d); at = vadd(c, vmul(d, 10.f / (l + .01f))); float q = clampf(wp.lock, 0, 1); if (wp.show == 1) { sz = .22f; col = argb(150, 255, 230, 120); } else { sz = lerpf(1.25f, .52f, q * q * (3 - 2 * q)); roll = (1 - q) * 2.5f; col = wp.locked ? argb(((t / 90) & 1) ? 255 : 190, 255, 60, 45) : argb(220, 235, 255, 240); } }
        w.p[0] = at.x; w.p[1] = at.y; w.p[2] = at.z; w.u[0] = w.u[1] = w.u[2] = 0; hudQuad(&w, 0, 0, sz, sz, 0, 0, .5f, 1, col, roll);
    }
    set(1, PTR(texHud, 0)); set(6, (void*)0); set(8, (void*)0); set(10, (void*)5); set(11, (void*)2); set(12, (void*)1); set(14, (void*)0); set(20, (void*)1);
    if (nh && FN(void*, 0x7EF450, Vtx*, uint32_t, void*, uint32_t)(hv, nh * 4, NULL, 1)) { FN(int, 0x7EF550, int, uint16_t*, int)(3, hi, nh * 6); FN(int, 0x7EF520, void)(); }
    for (int i = 7; i >= 0; i--) set(st[i], sv[i]);
}

 typedef void (__cdecl *tPads)(void); static tPads origPads; static int padsHooked;
static int walkUp;
static void __cdecl hkPads(void) {
    origPads();
    if (broken) return; armsInput(player()); packSwitch(player()); { uint8_t *pd = FN(uint8_t*, 0x53FB70, int)(0); if (exitPulse > 0) { exitPulse--; *(int16_t*)(pd + 0x1E) = exitPulse ? 255 : 0; *(int16_t*)(pd + 0x4E) = 0; } static int was, eat; int f = *(int16_t*)(pd + 0x1E) != 0 && !*(uint16_t*)(pd + 0x10E); offKey = 0; if (packOn) { if (f && !was) offKey = 1; if (!packWalk || !carNear(player())) { *(int16_t*)(pd + 0x1E) = 0; if (f) eat = 1; } } if (!f) eat = 0; if (eat && exitPulse <= 0) { *(int16_t*)(pd + 0x1E) = 0; *(int16_t*)(pd + 0x4E) = 0; } was = f; }      /* the press that takes the pack off must not also put him on the bike */ walkUp = 0; uint8_t *pad = FN(uint8_t*, 0x53FB70, int)(0);
    if (!packWalk) return; if (*(uint16_t*)(pad + 0x10E)) return;
    walkUp = *(int16_t*)(pad + 0x20) != 0 || (gameHasFocus() && down(keyUp)); static int wW, full; static uint32_t tW; uint32_t t = *(uint32_t*)G_TIMEMS; int w = *(int16_t*)(pad + 2) < -60; if (w && !wW) { full = t - tW < 320; tW = t; } if (!w) full = 0; wW = w;
    *(int16_t*)(pad + 0x20) = full ? 255 : 0;
}        /* right after the game has read keyboard and mouse */

/* ------------------------------------------------------------------ chase view under water, when the normal camera stays above the surface */
static struct { int on; float t; V3 rel, f, off; } cb;      /* the picture glides from one form's camera to the next one's */
static void camKeep(uint8_t *anchor) { uint8_t *cm = PTR(G_CAMERA, 0x14); cb.on = 0; if (!cm || !PTR(anchor, 0x14)) return; cb.rel = vsub(*(V3*)(cm + 0x30), entPos(anchor)); cb.f = *(V3*)(cm + 0x10); cb.off = entPos(anchor); cb.t = 0; cb.on = vlen(cb.rel) < 30.f; }
static void camMoved(uint8_t *to) { cb.off = vsub(entPos(to), cb.off); }
static void glideCamera(uint8_t *ped) {
    if (!cb.on || !ped || *(uint8_t*)0xB5F851) { cb.on = 0; return; } uint8_t *cm = PTR(G_CAMERA, 0x14), *a = U8(ped, 0x46D) & 1 ? PTR(ped, 0x58C) : ped; if (!cm || !a || !PTR(a, 0x14)) { cb.on = 0; return; }
    cb.t += *(float*)G_TIMESTEP / 50.f; float k = s5(cb.t / .85f); if (k >= .999f) { cb.on = 0; return; }
    V3 *cr = (V3*)cm, *cf = (V3*)(cm + 0x10), *cu = (V3*)(cm + 0x20), *cp = (V3*)(cm + 0x30), old = vadd(vsub(entPos(a), cb.off), cb.rel), p = vadd(vmul(old, 1.f - k), vmul(*cp, k)), f = vadd(vmul(cb.f, 1.f - k), vmul(*cf, k));
    float l = vlen(f); if (l < .2f || !finite3(p) || vlen(vsub(p, *cp)) > 30.f) { cb.on = 0; return; } f = vmul(f, 1.f / l);
    float hand = vdot(vcross(*cf, *cu), *cr) >= 0 ? 1.f : -1.f; V3 r = vcross(f, v3(0, 0, 1)); l = vlen(r); if (l < .02f) return; r = vmul(r, 1.f / l); V3 u = vcross(r, f);
    *cr = vmul(r, hand); *cf = f; *cu = u; *cp = p; MT(void, 0x50AFA0, int)((void*)G_CAMERA, 1); MT(void, 0x5150E0, int, int)((void*)G_CAMERA, 0, 1);
}
/* speed you can feel: the view widens with speed and leans a little into the turns */
static void feelCamera(uint8_t *ped) {
    static float wide, lean, base, wrote; float dt = clampf(*(float*)G_TIMESTEP / 50.f, 0, .1f), sp = 0, bk = 0; uint8_t *cm = PTR(G_CAMERA, 0x14); if (!cm || !ped) return;
    if (packOn && pk.gliding) { sp = pk.V; bk = pk.bank; } else if (U8(ped, 0x46D) & 1) { Bike *b = find(PTR(ped, 0x58C)); if (b && b->f.mode == M_LAND && PTR(b->veh, 0x14)) { V3 *m = PTR(b->veh, 0x14); sp = vlen(*(V3*)(b->veh + 0x44)) * 50.f; if (b->f.engaged && b->f.spin == 0 && !U8(b->veh, 0x804)) bk = atan2f(-m[0].z, *(float*)((uint8_t*)m + 0x28)); } }
    if (*(uint8_t*)0xB5F851 || !feelOn) sp = bk = 0;
    wide += (smooth(sp, 28.f, 88.f) * 17.f - wide) * (1.f - expf(-3.f * dt)); lean += (clampf(bk, -1.2f, 1.2f) * .20f - lean) * (1.f - expf(-5.f * dt));
    float *fov = (float*)0x8D5038; if (fabsf(*fov - wrote) > 1e-3f || wrote == 0) base = *fov; if (wide > .05f && base > 30.f && base < 110.f) { wrote = base + wide; *fov = wrote; } else if (wrote != 0) { if (fabsf(*fov - wrote) < 1e-3f) *fov = base; wrote = 0; }
    if (fabsf(lean) > .004f) {
        V3 *cr = (V3*)cm, *cf = (V3*)(cm + 0x10), *cu = (V3*)(cm + 0x20), r = *cr, u = *cu; float hand = vdot(vcross(*cf, u), r) >= 0 ? 1.f : -1.f, c = cosf(lean), n = sinf(lean) * hand;      /* + = right wing down */
        *cr = vsub(vmul(r, c), vmul(u, n)); *cu = vadd(vmul(u, c), vmul(r, n)); MT(void, 0x50AFA0, int)((void*)G_CAMERA, 1); MT(void, 0x5150E0, int, int)((void*)G_CAMERA, 0, 1);
    }
}
static void diveCamera(void) {
    static float k; Bike *b = NULL; uint8_t *ped = player();
    for (int i = 0; ped && i < MAXBIKES; i++) if (bikes[i].veh && bikes[i].piloted && PTR(bikes[i].veh, 0x460) == ped) b = &bikes[i];
    uint8_t *cm = PTR(G_CAMERA, 0x14); if (!cm || !b || !PTR(b->veh, 0x14)) { k = 0; return; }
    V3 *cr = (V3*)cm, *cf = (V3*)(cm + 0x10), *cu = (V3*)(cm + 0x20), *cp = (V3*)(cm + 0x30);
    int want = b->f.mode == M_DIVE && b->sub > 1.3f && cp->z > b->water - 0.25f; float dt = *(float*)G_TIMESTEP / 50.f;
    k += clampf((want ? 1.f : 0.f) - k, -2.5f * dt, 1.8f * dt); if (k < 0.01f || b->f.mode != M_DIVE) { if (b->f.mode != M_DIVE) k = 0; return; }
    uint8_t *m = PTR(b->veh, 0x14); V3 pos = *(V3*)(m + 0x30), F = *(V3*)(m + 0x10), look = v3(cf->x, cf->y, 0); float l = vlen(look); if (l < 0.05f) { look = v3(F.x, F.y, 0); l = vlen(look); } if (l < 0.05f) return;
    look = vmul(look, 1.f / l); look.z = clampf(F.z * 0.8f, -0.9f, 0.9f) - 0.16f; look = vmul(look, 1.f / vlen(look));
    V3 aim = vadd(pos, v3(0, 0, 0.55f)), p = vsub(aim, vmul(look, 4.8f)); if (p.z > b->water - 0.45f) p.z = b->water - 0.45f;
    uint8_t hit = 0; float g = FN(float, 0x5696C0, float, float, float, uint8_t*, void**)(p.x, p.y, pos.z + 0.6f, &hit, NULL); if (hit && p.z < g + 0.35f) p.z = g + 0.35f;
    float e = k * k * (3.f - 2.f * k); p = vadd(vmul(*cp, 1.f - e), vmul(p, e)); V3 f = vsub(aim, p); l = vlen(f); if (l < 0.2f || !finite3(p)) return; f = vmul(f, 1.f / l);
    float hand = vdot(vcross(*cf, *cu), *cr) >= 0 ? 1.f : -1.f; V3 r = vcross(f, v3(0, 0, 1)); l = vlen(r); if (l < 0.02f) return; r = vmul(r, 1.f / l); V3 u = vcross(r, f);
    *cr = vmul(r, hand); *cf = f; *cu = u; *cp = p; MT(void, 0x50AFA0, int)((void*)G_CAMERA, 1); MT(void, 0x5150E0, int, int)((void*)G_CAMERA, 0, 1);
}

static void installVtable(void) {
    void **vt = (void**)VT_BIKE; DWORD old, ig; static int done; if (done) return; done = 1;
    if (!VirtualProtect(vt, 42 * 4, PAGE_EXECUTE_READWRITE, &old)) { broken = 1; logf_("could not hook the bike class"); return; }
    origDtor = (tDtor)vt[0]; origPC = (tVoidM)vt[10]; origPR = (tVoidM)vt[17]; origBlow = (tBlow)vt[41]; vt[41] = (void*)hkBlow;
    vt[0] = (void*)hkDtor; vt[10] = (void*)hkProcessControl; vt[17] = (void*)hkPreRender;
    VirtualProtect(vt, 42 * 4, old, &ig); logf_("hooks in place (dtor %p, control %p, prerender %p)", (void*)origDtor, (void*)origPC, (void*)origPR);
}

/* the game smears the picture with a vehicle's speed: full strength from 180 km/h, which this bike passes all the time, so nothing could be seen. Off while he rides it, back as it was afterwards. */
/* the name that appears when he gets on */
typedef void (__cdecl *tName)(char*); static tName origName;
static void __cdecl hkName(char *n) { static char ours[] = "GX-07"; uint8_t *p = player(), *v = p && (U8(p, 0x46D) & 1) ? PTR(p, 0x58C) : NULL; origName(v && !broken && find(v) ? ours : n); }
static void clearView(uint8_t *ped) {
    /* when a bike stands still its rider sits up and puts a foot down, through the hull of a submarine or into thin air. Only with the wheels on the ground */
    { static int ready; static const float was = .02f; float *slow = (float*)0x871334; DWORD old; if (!ready) ready = !memcmp(slow, &was, 4) && VirtualProtect(slow, 4, PAGE_READWRITE, &old) ? 1 : -1;
      if (ready == 1) { uint8_t *v = ped && (U8(ped, 0x46D) & 1) ? PTR(ped, 0x58C) : NULL; Bike *b = v ? find(v) : NULL; *slow = b && (b->f.engaged || b->f.mode != M_LAND || b->f.canopy > .02f || b->fold > .01f) && !(b->f.mode == M_LAND && U8(v, 0x804) && b->f.canopy < .02f && b->fold < .01f) ? -1.f : was; } }
    if (riseOk && !(packOn && pk.up)) *(float*)0x5E91D1 = .25f;
    static int off; static uint8_t was; uint8_t *fx = (uint8_t*)0x8D5100; int on = !blurOn && ped && (U8(ped, 0x46D) & 1) && PTR(ped, 0x58C) && find(PTR(ped, 0x58C));
    if (on && !off) { was = *fx; off = 1; } if (on) *fx = 0; else if (off) { *fx = was; off = 0; }
}
static void __cdecl hkProcess(void) {
    installVtable(); lastFrame = GetTickCount(); nJets = 0; packGlow = 0; if (!broken && !padsHooked) armsInput(player()); origProcess(); if (broken) return; diveCamera(); glideCamera(player()); feelCamera(player()); clearView(player()); scope(player()); if (bl.on && (bl.t += *(float*)G_TIMESTEP / 50.f) >= bl.T) bl.on = 0;
    /* one key. Tap: fly <-> ride, wings in and out. Hold: bike <-> jetpack, or call it when on foot */
    static uint32_t since; static int held, fired, packWas; int paused = *(uint8_t*)G_USERPAUSE || *(uint8_t*)G_CODEPAUSE || *(uint8_t*)G_MENUACTIVE;
    uint8_t *ped = player(); int focus = ped && !paused && gameHasFocus() && !*(uint8_t*)0xB5F851; uint32_t now = GetTickCount(); if (ped && *(uint16_t*)(FN(uint8_t*, 0x53FB70, int)(0) + 0x10E)) focus = 0;
    int k = focus && down(keyMain) && !down(VK_MENU) && !down(VK_CONTROL), tap = 0, hold = 0, pj = focus && keyPack && down(keyPack);
    if (k && !held) { held = 1; fired = 0; since = now; } if (held && k && !fired && now - since > 320) { fired = 1; hold = 1; } if (held && !k) { held = 0; if (!fired && focus) tap = 1; } if (pj && !packWas) hold = 1; packWas = pj;
    int inCar = ped && (U8(ped, 0x46D) & 1); uint8_t *cv = inCar ? PTR(ped, 0x58C) : NULL; Bike *rb = cv ? find(cv) : NULL; if (rb && PTR(cv, 0x460) != ped) rb = NULL; int outside = ped && *(int*)G_AREA == 0 && U8(ped, 0x2F) == 0, alive = ped && F32(ped, 0x540) >= 1.f;
    if (!paused && ped && alive) {
        if (rb) {
            if (tap && rb->fold < .02f) swingPressed = 1;
            if (hold && packOk && !rb->foldTo && rb->fold < .02f) { if (rb->f.mode == M_DIVE) { swingPressed = 1; static int n; tip(&n, "Up to the surface first."); } else if (F32(cv, 0x4C0) < 250.f) help("Too badly damaged to fold."); else if (outside) { rb->foldTo = 1; { V3 ve = vmul(*(V3*)(cv + 0x44), 50.f); rb->foldWing = rb->f.engaged && !U8(cv, 0x804) && sqrtf(ve.x * ve.x + ve.y * ve.y) > 16.f; } rb->foldSweep = rb->foldTilt = 0; shot(S_FOLD, 1.f); } }
            if (rb->foldTo && rb->fold >= 1.f) { finishFold(ped, cv); rb = NULL; }
        } else if (packOn && ped == packPed) {
            packT += *(float*)G_TIMESTEP / 50.f; void *t = packTask(ped); float dtp = *(float*)G_TIMESTEP / 50.f; { float want = packWalk || !pk.up ? 0.f : 7.f + 10.f * clampf(pk.load, 0, 1); packFanV += (want - packFanV) * (1.f - expf(-(want > packFanV ? 4.f : .9f) * dtp)); packFan += fminf(packFanV * dtp, .30f); if (packFan > 6.2831853f) packFan -= 6.2831853f; }
            static float still; if (t && (U8(ped, 0x46C) & 1) && !pk.up && !pk.gliding && !packWant && packIn < .4f && packKick <= 0 && packT > .5f && !(focus && down(keyUp))) { if ((still += dtp) > .12f) { still = 0; packWalkOn(ped, t); if (packWalk) t = NULL; } } else still = 0;
            static float gone; static int tries; int air = !(U8(ped, 0x46C) & 1), n = air && t ? packClear(ped) : 0; if (n) { static int said; if (said++ < 20) logf_("kept the jetpack on through a hit or a bump"); }
            if (t) { gone = 0; if (packT > 5.f) tries = 0; } else gone += *(float*)G_TIMESTEP / 50.f;
            if (packWalk) {
                float e = 1.f - expf(-7.f * dtp), w, vz = *(float*)(ped + 0x4C) * 50.f; V3 p = posOf(ped); pk.load -= pk.load * e; pk.lean -= pk.lean * e; pk.side -= pk.side * e; pk.prone -= pk.prone * e; pk.bank -= pk.bank * e; pk.tilt -= pk.tilt * e; pk.sweep -= pk.sweep * e; pk.wing = clampf(pk.wing - 1.35f * dtp, 0, 1); pk.aimK = 0; gone = 0;
                if (inCar) { V3 was = posOf(ped); (void)was; packOff(); }
                else if (!outside) packOff();
                else if (packLand || (offKey && !carNear(ped))) { packLand = 0; if (!putDown(ped, 0)) help("Not enough room here."); }
                else if (hold || (waterAt(p, &w) && p.z < w + .75f)) { packWalk = 0; unfold(ped); }
                else if (walkUp || tap) packFly(ped, tap ? .75f : .12f);
                else if (!(U8(ped, 0x46C) & 1) && vz < -7.5f) packFly(ped, 0);                          /* stepped off a roof: it holds him */
            }
            else if (!t && (air || gone > .6f) && packT > .1f) {
                Pack keep = pk; logf_("the game took the jetpack off (%s, health %.0f)", air ? "in the air" : "standing", F32(ped, 0x540));
                if (inCar || !outside || !focus) packOff(); else if (tries++ < 3 && packGive(ped)) { pk = keep; packT = 0; gone = 0; } else { tries = 0; if (air) unfold(ped); else { packOff(); callBike(ped); } }
            }
            else if (t) {
                V3 p = posOf(ped); float w; if ((I32(ped, 0x40) & 0x100) || (waterAt(p, &w) && p.z < w + 0.75f && !(down(keyUp) && focus))) packWant = 1;     /* he touches water: it becomes the bike, on its skis */
                if (hold) packWant = 1;
                if (offKey) { packLand = 1; static int n; tip(&n, "Landing to take the jetpack off."); }
                if (tap) { if (pk.wings) { pk.wings = 0; shot(S_WING, .7f); } else if (packIn > 2.0f) { pk.wings = 1; shot(S_WING, .9f); } else packKick = 0.75f; }
                if (packWant && packT > .3f) { packWant = 0; if (outside) unfold(ped); }
            }
        } else if (!inCar && outside) { if (hold && ((U8(ped, 0x46C) & 1) || *(float*)(ped + 0x4C) * 50.f > -7.f)) callBike(ped); if (focus) safetyNet(ped, k && ped != NULL); }
        if ((rb && rb->f.engaged) || packOn) recentT = 45.f; else if (inCar && !rb) recentT = 0;
        if (outside && !*(uint8_t*)0xB5F851) homeTick(ped);
    } else if (packOn && ped && !alive) packOff();
    if (!rb) swingPressed = 0;
    if (!paused) damage(ped);
    rb = ped && (U8(ped, 0x46D) & 1) && rb ? rb : NULL;
    if (!paused && ped && alive && packOn && ped == packPed && !rb && !packWalk && armsOn) packWeapons(ped); else { pa.arm = pa.want = 0; pa.have = 0; if (!paused && ped) weapons(ped, alive ? rb : NULL); } if (!paused && ped) { defend(ped, alive ? rb : NULL); }
    /* sound: follow the loudest bike */
    float best = 0, pit = 1, pan = 0; for (int i = 0; i < MAXBIKES; i++) if (bikes[i].veh && PTR(bikes[i].veh, 0x14)) bikes[i].dist = vlen(vsub(*(V3*)((uint8_t*)PTR(bikes[i].veh, 0x14) + 0x30), camPos()));      /* also while it is out of view */
    if (!paused && (focus || !ped)) for (int i = 0; i < MAXBIKES; i++) {
        Bike *b = &bikes[i]; float tb = b->f.engaged && b->f.mode != M_SURF ? 0 : b->f.turbo, spl = fmaxf(b->f.spool, tb); if (!b->veh || spl < 0.01f) continue;
        float d = b->dist, L = fmaxf(b->f.load, tb), vl = spl * (0.30f + 0.70f * L) * clampf(9.f / (d + 4.f), 0, 1);
        int dv = b->f.mode == M_DIVE; if (dv) vl *= 0.55f;
        if (b->fold > 0.02f) vl *= 1.f - .6f * sinf(3.14159f * clampf(b->fold, 0, 1));
        if (vl > best) { { uint8_t *cm = PTR(G_CAMERA, 0x14); if (cm && d > .5f) { V3 to = vmul(vsub(*(V3*)((uint8_t*)PTR(b->veh, 0x14) + 0x30), camPos()), 1.f / d), f = *(V3*)(cm + 0x10), rt = vcross(f, v3(0, 0, 1)); float l = vlen(rt); pan = l > .1f ? clampf(vdot(to, rt) / l, -1, 1) * clampf((d - 4.f) / 12.f, 0, .9f) : 0; } } best = vl; pit = (0.55f + 0.45f * spl + 0.22f * L) * (dv ? 0.55f : 1.f); }
    }
    if (packOn && !paused) { float V = pk.V / 60.f, w = pk.gliding ? clampf(V * V, 0, 1) * 0.55f : 0, vl = clampf(pk.load * 0.62f, 0, 0.62f); if (vl + w > best) { best = vl + w; pit = pk.gliding && pk.load < .3f ? 0.42f + 0.3f * V : 0.80f + 0.35f * pk.load; } }
    static float sv, sp = 1; sv += (best - sv) * 0.15f; sp += (pit - sp) * 0.10f; if (paused) sv = 0;
    sound(sv * sfx() * 0.8f, sp, pan);
}

/* ------------------------------------------------------------------ start-up */
static int hookCall(uint32_t at, void *to, void **orig) {
    uint8_t *c = (uint8_t*)at; int32_t rel; DWORD old, ig; if (c[0] != 0xE8) return 0;
    memcpy(&rel, c + 1, 4); *orig = c + 5 + rel; if (!VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    rel = (int32_t)((uint8_t*)to - (c + 5)); memcpy(c + 1, &rel, 4); VirtualProtect(c, 5, old, &ig); FlushInstructionCache(GetCurrentProcess(), c, 5); return 1;
}
static int rightGame(void) {
    uint8_t *base = (uint8_t*)GetModuleHandleA(NULL); if (base != (uint8_t*)0x400000) return 0;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE && nt->OptionalHeader.AddressOfEntryPoint == 0x424570;
}
static void ini(void) {
    char p[MAX_PATH], b[64]; snprintf(p, sizeof p, "%sGX-07.ini", dir);
#define FL(k, v) if (GetPrivateProfileStringA("GX-07", k, "", b, sizeof b, p)) v = (float)atof(b)
#define IN_(k, v) v = GetPrivateProfileIntA("GX-07", k, v, p)
    FL("TopSpeedKmh", cfg.topSpeed); if (cfg.topSpeed > 100.f || GetPrivateProfileStringA("GX-07", "TopSpeedKmh", "", b, sizeof b, p)) cfg.topSpeed /= 3.6f;
    FL("ClimbSpeed", cfg.climb); FL("NozzleSpeed", cfg.nozzleRate); FL("Agility", cfg.agility); FL("Volume", volume);
    IN_("MainKey", keyMain); IN_("UpKey", keyUp); IN_("DownKey", keyDown); IN_("TurboKey", keyTurbo); IN_("RollLeftKey", keyRollL); IN_("RollRightKey", keyRollR); IN_("JetpackKey", keyPack); IN_("ParkOnRoof", homeOn); IN_("Weapons", armsOn); IN_("Flares", defOn); IN_("SpeedBlur", blurOn); FL("AimHelp", assist); IN_("CatchFalls", cfg.autoCatch); catchOn = cfg.autoCatch; IN_("Eject", ejectOn); IN_("SpeedView", feelOn); IN_("Debug", debugOn); IN_("HelpText", showHelp); IN_("Dust", dustOn); IN_("Light", lightOn);
    if (GetPrivateProfileIntA("GX-07", "InvertPitch", 0, p)) invert = -1.f;
    cfg.topSpeed = clampf(cfg.topSpeed, 40.f, 140.f); cfg.climb = clampf(cfg.climb, 3.f, 30.f); cfg.nozzleRate = clampf(cfg.nozzleRate, 20.f, 200.f); cfg.agility = clampf(cfg.agility, 0.4f, 2.f); volume = clampf(volume, 0.f, 2.f);
}
/* only with Debug=1: where a crash happened, in whichever mod */
static LONG CALLBACK onCrash(EXCEPTION_POINTERS *e) {
    static volatile LONG n; EXCEPTION_RECORD *r = e->ExceptionRecord; if (r->ExceptionCode != 0xC0000005 && r->ExceptionCode != 0xC0000409 && r->ExceptionCode != 0xC00000FD && r->ExceptionCode != 0xC000001D && r->ExceptionCode != 0xC0000094) return EXCEPTION_CONTINUE_SEARCH; if (InterlockedIncrement(&n) > 60) return EXCEPTION_CONTINUE_SEARCH;
    char b[900]; int k = 0; HMODULE m; char nm[MAX_PATH]; uint32_t *sp = (uint32_t*)e->ContextRecord->Esp, top = ((uint32_t*)NtCurrentTeb())[1];
    k += snprintf(b, sizeof b, "CRASH? %lx at %p (%s %lx) thread %lu:", r->ExceptionCode, r->ExceptionAddress, r->NumberParameters > 1 && r->ExceptionInformation[0] ? "write" : "read", r->NumberParameters > 1 ? (unsigned long)r->ExceptionInformation[1] : 0, GetCurrentThreadId());
    uint32_t a = (uint32_t)r->ExceptionAddress; int shown = 0; for (int i = -1; i < 400 && shown < 14 && k < 820; i++) {
        if (i >= 0) { if ((uint32_t)(sp + i) >= top) break; a = sp[i]; } if (a < 0x10000) continue; if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m)) { if (i < 0) { k += snprintf(b + k, sizeof b - k, " ?+%x", a); shown++; } continue; }
        if (i >= 0) { MEMORY_BASIC_INFORMATION q; if (!VirtualQuery((void*)a, &q, sizeof q) || !(q.Protect & 0xF0)) continue; uint8_t *c = (uint8_t*)a; if (!(c[-5] == 0xE8 || (c[-2] == 0xFF) || c[-3] == 0xFF || c[-6] == 0xFF)) continue; }
        if (!GetModuleFileNameA(m, nm, sizeof nm)) continue; char *s = strrchr(nm, '\\'); k += snprintf(b + k, sizeof b - k, " %s+%x", s ? s + 1 : nm, (unsigned)(a - (uint32_t)m)); shown++; }
    logf_("%s", b); return EXCEPTION_CONTINUE_SEARCH;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    (void)r; if (why != DLL_PROCESS_ATTACH) return TRUE;
    self = h; DisableThreadLibraryCalls(h); GetModuleFileNameA(h, dir, MAX_PATH); char *s = NULL; for (char *c = dir; *c; c++) if (*c == '\\') s = c; if (s) s[1] = 0; else dir[0] = 0;
    if (!rightGame()) { logf_("not San Andreas 1.0 US: doing nothing"); return TRUE; }
    HMODULE pin; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)hkProcess, &pin);
    ini();
    if (debugOn) AddVectoredExceptionHandler(1, onCrash);
    if (*(uint8_t*)CALL_PROCESS != 0xE8 || *(uint8_t*)CALL_EFFECTS != 0xE8 || *(uint8_t*)0x6B9DEA != 0xE8) { logf_("another mod has replaced the hook points: doing nothing"); return TRUE; }
    { static const uint32_t at[] = { CALL_RENDERPACK, CALL_ROLL, CALL_THRUST, CALL_HIDEGUN, CALL_GUNINFO, CALL_DROP1, CALL_DROP2 }; packOk = 1; for (int i = 0; i < 7; i++) if (*(uint8_t*)at[i] != 0xE8) { packOk = 0; logf_("jetpack form off: another mod has changed %x", at[i]); } }
    if (*(uint8_t*)0x572085 == 0xE8) hookCall(0x572085, hkName, (void**)&origName);
    if (*(uint8_t*)0x601B91 == 0xE8) hookCall(0x601B91, hkHands, (void**)&origHands);
    if (packOk) { hookCall(CALL_RENDERPACK, hkRenderPack, (void**)&origRenderPack); hookCall(CALL_ROLL, hkRoll, (void**)&origRoll); hookCall(CALL_THRUST, hkThrust, (void**)&origThrust); { static const uint8_t was[7] = { 0xC7, 0x46, 0x4C, 0, 0, 0x80, 0x3E }; DWORD old; riseOk = !memcmp((void*)0x5E91CE, was, 7) && VirtualProtect((void*)0x5E91D1, 4, PAGE_EXECUTE_READWRITE, &old); if (!riseOk) logf_("another mod changed the climbing limit, climbing stays slow"); } if (*(uint8_t*)0x5E6664 == 0xE8) hookCall(0x5E6664, hkAnim, (void**)&origAnim); hookCall(CALL_HIDEGUN, hkHideGun, (void**)&origHideGun); hookCall(CALL_GUNINFO, hkGunInfo, (void**)&origGunInfo); if (*(uint8_t*)0x61ECCD == 0xE8) hookCall(0x61ECCD, hkFire, (void**)&origFire); hookCall(CALL_DROP1, hkDrop, (void**)&origDrop); hookCall(CALL_DROP2, hkDrop, (void**)&origDrop2); }
    padsHooked = hookCall(0x53BEE6, hkPads, (void**)&origPads);
    hookCall(0x6B9DEA, hkBuoyancy, (void**)&origBuoy); hookCall(CALL_EFFECTS, hkEffects, (void**)&origEffects); hookCall(CALL_PROCESS, hkProcess, (void**)&origProcess);
    logf_("GX-07 3.8.2 started. Top speed %.0f km/h", cfg.topSpeed * 3.6f); return TRUE;
}
