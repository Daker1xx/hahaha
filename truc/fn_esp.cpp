// ============================================================
//  DAKER ESP v2.5 - external, read-only, sans driver, sans injection
//  Build : g++ (MinGW-w64)
//  Ordre  : jeu en FENETRE SANS BORDURE d'abord, exe ensuite.
// ============================================================
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <winternl.h>
#include <winver.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <psapi.h>
typedef unsigned long PROPID;          // MinGW : propidl.h absent du chemin GDI+
#include <gdiplus.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#include <wctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include <utility>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <cstdarg>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

// ------------------------------------------------------------
//  Compat MinGW
// ------------------------------------------------------------
#if defined(__MINGW32__) || defined(__MINGW64__)
#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif
static inline int mingw_snprintf_s(char* b, size_t bn, size_t, const char* f, ...) {
    va_list ap; va_start(ap, f);
    int n = vsnprintf(b, bn, f, ap);
    va_end(ap);
    if (n < 0 && bn) b[bn - 1] = 0;
    return n;
}
static inline int mingw_strncpy_s(char* d, size_t dn, const char* s, size_t n) {
    if (!d || !dn) return 1;
    if (!s) { d[0] = 0; return 0; }
    size_t i = 0;
    for (; i + 1 < dn && s[i] && i < n; i++) d[i] = s[i];
    d[i] = 0;
    return 0;
}
template <size_t N> static inline int mingw_strncpy_s(char (&d)[N], const char* s, size_t n) {
    return mingw_strncpy_s(d, N, s, n);
}
static inline int mingw_wcscpy_s(wchar_t* d, size_t dn, const wchar_t* s) {
    if (!d || !dn) return 1;
    size_t i = 0;
    for (; i + 1 < dn && s[i]; i++) d[i] = s[i];
    d[i] = 0;
    return 0;
}
template <size_t N> static inline int mingw_wcscpy_s(wchar_t (&d)[N], const wchar_t* s) {
    return mingw_wcscpy_s(d, N, s);
}
static inline int mingw_swprintf_s(wchar_t* d, size_t dn, const wchar_t* f, ...) {
    va_list ap; va_start(ap, f);
    int n = vswprintf(d, dn, f, ap);
    va_end(ap);
    if (n < 0 && dn) d[dn - 1] = 0;
    return n;
}
template <size_t N> static inline int mingw_swprintf_s(wchar_t (&d)[N], const wchar_t* f, ...) {
    va_list ap; va_start(ap, f);
    int n = vswprintf(d, N, f, ap);
    va_end(ap);
    if (n < 0 && N) d[N - 1] = 0;
    return n;
}
static inline int mingw_wdupenv_s(wchar_t** out, size_t* len, const wchar_t* name) {
    *out = nullptr; if (len) *len = 0;
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (!n) return 1;
    wchar_t* b = (wchar_t*)malloc(n * sizeof(wchar_t));
    if (!b) return 1;
    if (!GetEnvironmentVariableW(name, b, n)) { free(b); return 1; }
    *out = b; if (len) *len = n;
    return 0;
}
static inline uint64_t mingw_rotl64(uint64_t v, int s) {
    s &= 63;
    return s ? ((v << s) | (v >> (64 - s))) : v;
}
#ifdef _snprintf_s
#undef _snprintf_s
#endif
#ifdef strncpy_s
#undef strncpy_s
#endif
#ifdef wcscpy_s
#undef wcscpy_s
#endif
#ifdef swprintf_s
#undef swprintf_s
#endif
#ifdef _wdupenv_s
#undef _wdupenv_s
#endif
#ifdef _rotl64
#undef _rotl64
#endif
#define _snprintf_s mingw_snprintf_s
#define strncpy_s   mingw_strncpy_s
#define wcscpy_s    mingw_wcscpy_s
#define swprintf_s  mingw_swprintf_s
#define _wdupenv_s  mingw_wdupenv_s
#define _rotl64     mingw_rotl64
#endif

// ============================================================
//  OFFSETS - build 43.11 (Fortnite+Release-43.11-CL-60803671)
//  Seule section a mettre a jour apres un patch.
// ============================================================
namespace O {
    constexpr uintptr_t GWorldEnc      = 0x1C14D610;
    constexpr uintptr_t GEngine        = 0x1C14F058;
    constexpr uint64_t  GWORLD_MUL     = 0x4F207DBE8FB1498Dull;
    constexpr uint64_t  GWORLD_X1      = 0xC2A8FFull;
    constexpr uint64_t  GWORLD_X2      = 0xF5136F13ull;

    constexpr uintptr_t GameViewport   = 0xB70;
    constexpr uintptr_t ViewportWorld  = 0x78;
    constexpr uintptr_t OwningGameInst = 0x248;
    constexpr uintptr_t GameState      = 0x1D0;
    constexpr uintptr_t WorldSeconds   = 0x190;

    constexpr uintptr_t LocalPlayers   = 0x38;
    constexpr uintptr_t PlayerController = 0x30;
    constexpr uintptr_t AckPawn        = 0x320;
    constexpr uintptr_t CamManager     = 0x330;
    constexpr uintptr_t CamCache       = 0x15A0;
    constexpr uintptr_t CamPOV         = 0x10;
    constexpr uintptr_t CamPOV_FOV     = 0x30;
    constexpr uintptr_t PC_FovScalar   = 0x37C;

    constexpr uintptr_t PlayerArray    = 0x290;
    constexpr uintptr_t PawnPrivate    = 0x2F0;
    constexpr uintptr_t PlayerName     = 0x310;
    constexpr uintptr_t TeamIndex      = 0xF81;
    constexpr uintptr_t bIsABot        = 0x282;
    constexpr uintptr_t bIsDBNO        = 0x8CA;
    constexpr uintptr_t Health         = 0xD1C;
    constexpr uintptr_t Shield         = 0xD24;

    constexpr uintptr_t Mesh           = 0x2F8;
    constexpr uintptr_t BoneArray      = 0x660;
    constexpr uintptr_t LastRender     = 0x290;
    constexpr uintptr_t PC_PlayerState = 0x280;

    constexpr size_t FTRANSFORM_SZ     = 0x50;
    constexpr size_t FTRANSFORM_POS    = 0x20;
}

static const char* kBuild = "43.11";
static char g_found[64] = {};
static bool g_worldOk = false;
static bool g_lobby = false;

struct Offsets {
    uintptr_t gWorldEnc = O::GWorldEnc;
    uintptr_t gameState = O::GameState;
    uintptr_t owningGameInst = O::OwningGameInst;
    uintptr_t localPlayers = O::LocalPlayers;
    uintptr_t playerController = O::PlayerController;
    uintptr_t ackPawn = O::AckPawn;
    uintptr_t camManager = O::CamManager;
    uintptr_t camCache = O::CamCache;
    uintptr_t camPov = O::CamPOV;
    uintptr_t camPovFov = O::CamPOV_FOV;
    uintptr_t playerArray = O::PlayerArray;
    uintptr_t pawnPrivate = O::PawnPrivate;
    uintptr_t playerName = O::PlayerName;
    uintptr_t teamIndex = O::TeamIndex;
    uintptr_t bIsDBNO = O::bIsDBNO;
    uintptr_t health = O::Health;
    uintptr_t shield = O::Shield;
    uintptr_t mesh = O::Mesh;
    uintptr_t boneArray = O::BoneArray;
    uintptr_t pcPlayerState = O::PC_PlayerState;
};
static Offsets g_off, g_use;
static std::mutex g_offMtx;

struct V3 { double x, y, z; };

struct Item {
    float x1, y1, x2, y2;
    float hx, hy, nx, ny, cx, cy;
    int hp, sh;
    bool hpOk, shOk, dbno, bot, vis;
    double dist;
    char name[32];
};

enum VerState { V_WAIT = 0, V_UNKNOWN = 1, V_OK = 2, V_MISMATCH = 3 };
enum RtState  { RT_UNKNOWN = 0, RT_OK = 1, RT_KO = 2 };

// ============================================================
//  Utilitaires
// ============================================================
static inline float Clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float Anim(float& cur, float target, float dt, float k) {
    cur += (target - cur) * (1.0f - expf(-k * dt));
    return cur;
}
static double NowSec() {
    static LARGE_INTEGER f = {};
    static double t0 = 0;
    if (!f.QuadPart) {
        QueryPerformanceFrequency(&f);
        LARGE_INTEGER c; QueryPerformanceCounter(&c);
        t0 = (double)c.QuadPart / (double)f.QuadPart;
    }
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart - t0;
}
static inline Color Col(int a, int r, int g, int b) {
    return Color((BYTE)Clampf((float)a, 0, 255), (BYTE)Clampf((float)r, 0, 255),
                 (BYTE)Clampf((float)g, 0, 255), (BYTE)Clampf((float)b, 0, 255));
}
static inline Color Fade(Color c, float a) {
    return Color((BYTE)Clampf((float)c.GetA() * a, 0, 255), c.GetR(), c.GetG(), c.GetB());
}
static Color Hsv(float h, float s, float v, int a) {
    h = fmodf(h, 360.f); if (h < 0.f) h += 360.f;
    float c = v * s;
    float x = c * (1.f - fabsf(fmodf(h / 60.f, 2.f) - 1.f));
    float m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60.f)       { r = c; g = x; }
    else if (h < 120.f) { r = x; g = c; }
    else if (h < 180.f) { g = c; b = x; }
    else if (h < 240.f) { g = x; b = c; }
    else if (h < 300.f) { r = x; b = c; }
    else                { r = c; b = x; }
    return Color((BYTE)Clampf((float)a, 0, 255),
                 (BYTE)((r + m) * 255.f), (BYTE)((g + m) * 255.f), (BYTE)((b + m) * 255.f));
}

static const Color C_ACCENT = Color(255, 0, 220, 170);
static const Color C_TXT    = Color(255, 226, 230, 236);
static const Color C_DIM    = Color(255, 130, 138, 150);
static const Color C_LINE   = Color(255, 42, 46, 56);
static const Color C_RED    = Color(255, 255, 92, 92);
static const Color C_GREEN  = Color(255, 70, 225, 130);
static const Color C_AMBER  = Color(255, 255, 190, 80);

// ============================================================
//  SHA-256 / HMAC / Base32
// ============================================================
static inline uint32_t ROTR32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct Sha256 {
    uint32_t s[8];
    uint8_t  buf[64];
    uint64_t total;
    size_t   blen;
    void init() {
        static const uint32_t iv[8] = {
            0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
            0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
        memcpy(s, iv, sizeof(s));
        total = 0; blen = 0;
    }
    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
                   ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROTR32(w[i - 15], 7) ^ ROTR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = ROTR32(w[i - 2], 17) ^ ROTR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = s[0], b = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ROTR32(e, 6) ^ ROTR32(e, 11) ^ ROTR32(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = ROTR32(a, 2) ^ ROTR32(a, 13) ^ ROTR32(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        s[0] += a; s[1] += b; s[2] += c; s[3] += d;
        s[4] += e; s[5] += f; s[6] += g; s[7] += h;
    }
    void update(const void* data, size_t len) {
        const uint8_t* p = (const uint8_t*)data;
        total += len;
        while (len) {
            size_t n = 64 - blen;
            if (n > len) n = len;
            memcpy(buf + blen, p, n);
            blen += n; p += n; len -= n;
            if (blen == 64) { block(buf); blen = 0; }
        }
    }
    void final(uint8_t out[32]) {
        uint64_t bits = total * 8;
        uint8_t one = 0x80, z = 0;
        update(&one, 1);
        while (blen != 56) update(&z, 1);
        uint8_t lb[8];
        for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - i * 8));
        update(lb, 8);
        for (int i = 0; i < 8; i++) {
            out[i * 4]     = (uint8_t)(s[i] >> 24);
            out[i * 4 + 1] = (uint8_t)(s[i] >> 16);
            out[i * 4 + 2] = (uint8_t)(s[i] >> 8);
            out[i * 4 + 3] = (uint8_t)(s[i]);
        }
    }
};

static void Hmac(const void* key, size_t kl, const void* data, size_t dl, uint8_t out[32]) {
    uint8_t k[64] = {};
    if (kl > 64) { Sha256 t; t.init(); t.update(key, kl); t.final(k); }
    else memcpy(k, key, kl);
    uint8_t ip[64], op[64];
    for (int i = 0; i < 64; i++) { ip[i] = k[i] ^ 0x36; op[i] = k[i] ^ 0x5c; }
    Sha256 s1; s1.init(); s1.update(ip, 64); s1.update(data, dl);
    uint8_t h1[32]; s1.final(h1);
    Sha256 s2; s2.init(); s2.update(op, 64); s2.update(h1, 32); s2.final(out);
}

static const char* kB32 = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

static bool B32Dec(const char* s, int n, uint8_t* out, int outLen) {
    int bits = 0, o = 0;
    uint32_t acc = 0;
    for (int i = 0; i < n; i++) {
        const char* p = strchr(kB32, s[i]);
        if (!p || !*p) return false;
        acc = (acc << 5) | (uint32_t)(p - kB32);
        bits += 5;
        if (bits >= 8) { bits -= 8; if (o < outLen) out[o++] = (uint8_t)(acc >> bits); }
    }
    return o == outLen;
}

static void B32Enc(const uint8_t* in, int n, char* out) {
    int bits = 0, o = 0;
    uint32_t acc = 0;
    for (int i = 0; i < n; i++) {
        acc = (acc << 8) | in[i];
        bits += 8;
        while (bits >= 5) { bits -= 5; out[o++] = kB32[(acc >> bits) & 31]; }
    }
    if (bits) out[o++] = kB32[(acc << (5 - bits)) & 31];
    out[o] = 0;
}

// ============================================================
//  HWID
// ============================================================
static uint32_t g_hwid = 0;
static char     g_hwidStr[16] = "00000000";

static uint32_t Fnv32(const void* d, size_t n) {
    const uint8_t* p = (const uint8_t*)d;
    uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x01000193u; }
    return h;
}

static void BuildHwid() {
    char src[512] = {};
    size_t n = 0;
    wchar_t guid[128] = {};
    DWORD sz = sizeof(guid) - 2;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography",
                     L"MachineGuid", RRF_RT_REG_SZ, nullptr, guid, &sz) == ERROR_SUCCESS) {
        char a[128] = {};
        WideCharToMultiByte(CP_ACP, 0, guid, -1, a, sizeof(a) - 1, nullptr, nullptr);
        size_t l = strlen(a);
        memcpy(src + n, a, l); n += l;
    }
    DWORD vsn = 0;
    if (GetVolumeInformationW(L"C:\\", nullptr, 0, &vsn, nullptr, nullptr, nullptr, 0)) {
        memcpy(src + n, &vsn, 4); n += 4;
    }
    char host[64] = {};
    DWORD hl = sizeof(host) - 1;
    if (GetComputerNameA(host, &hl)) { memcpy(src + n, host, hl); n += hl; }
    if (!n) { strncpy_s(src, "fallback", _TRUNCATE); n = 8; }
    g_hwid = Fnv32(src, n);
    _snprintf_s(g_hwidStr, sizeof(g_hwidStr), _TRUNCATE, "%08X", g_hwid);
}

// ============================================================
//  Licence
// ============================================================
static const char* kSecret = "v3n1c3-3sp-2026-k3y-s3cr3t-42!";

struct KeyInfo {
    bool ok = false;
    int tier = 0;
    uint32_t days = 0;
    const char* err = "";
};

static void NormalizeKey(const char* raw, char* out, size_t cap) {
    size_t n = 0;
    for (const char* p = raw; *p && n + 1 < cap; p++) {
        char c = *p;
        if (c == '-' || c == ' ' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        out[n++] = c;
    }
    out[n] = 0;
}

// Corps utile : 20 caracteres base32. Prefixe de 3 lettres (VEN / DKR)
// tolere et ignore, pour rester compatible avec les anciennes cles.
static bool VerifyKey(const char* raw, KeyInfo& out) {
    out.err = "cle invalide";
    char body[48] = {};
    NormalizeKey(raw, body, sizeof(body));
    const char* p = body;
    if (strlen(p) == 23) p += 3;
    if (strlen(p) != 20) { out.err = "format XXXXX-XXXXX-XXXXX-XXXXX attendu"; return false; }

    uint8_t bin[12] = {};
    if (!B32Dec(p, 20, bin, 12)) { out.err = "caractere hors alphabet"; return false; }
    if (bin[0] != 1) { out.err = "version de cle inconnue"; return false; }

    uint8_t mac[32];
    Hmac(kSecret, strlen(kSecret), bin, 8, mac);
    if (memcmp(mac, bin + 8, 4) != 0) { out.err = "signature invalide"; return false; }

    uint32_t hw = 0; memcpy(&hw, bin + 4, 4);
    if (hw && hw != g_hwid) { out.err = "cle liee a une autre machine"; return false; }

    uint16_t d = 0; memcpy(&d, bin + 2, 2);
    out.tier = bin[1];
    out.days = d;
    out.ok = true;
    out.err = "";
    return true;
}

static void MakeKey(uint16_t days, uint8_t tier, uint32_t hw, char* out) {
    uint8_t bin[12] = {};
    bin[0] = 1; bin[1] = tier;
    uint16_t d = days ? days : 0xFFFF;   // 0 = illimite, comme keygen
    memcpy(bin + 2, &d, 2);
    memcpy(bin + 4, &hw, 4);
    uint8_t mac[32];
    Hmac(kSecret, strlen(kSecret), bin, 8, mac);
    memcpy(bin + 8, mac, 4);
    char b[32];
    B32Enc(bin, 12, b);
    _snprintf_s(out, 40, _TRUNCATE, "VEN-%.5s-%.5s-%.5s-%.5s", b, b + 5, b + 10, b + 15);
}

// ============================================================
//  Config
// ============================================================
struct Cfg {
    std::string key;
    uint64_t firstUse = 0;
    bool trialUsed = false;

    bool esp = true, team = true, names = true, dbno = true, bars = true;
    bool dist = true, dot = true, snap = false, skeleton = true, colorDist = true;
    bool rainbowEsp = false;
    int  boxStyle = 0;
    bool bots = false;
    float maxDist = 400.f;

    bool aim = false;
    int  aimKey = VK_XBUTTON2;
    int  aimBone = 0;
    float aimFov = 90.f;
    float aimSmooth = 3.5f;
    float aimMaxDist = 250.f;
    bool visCheck = false;
    bool humanize = true;

    int  keyMenu = VK_INSERT;
    int  keyPanic = VK_DELETE;
    float fpsCap = 0.f;
    bool debug = false;
    bool autoResolve = true;
    bool rainbowUi = true;
};
static Cfg g_cfg;

static void DataDir(wchar_t* out, size_t n) {
    wchar_t* la = nullptr; size_t ls = 0;
    _wdupenv_s(&la, &ls, L"LOCALAPPDATA");
    if (!la) { wcscpy_s(out, n, L"DakerESP"); return; }
    swprintf_s(out, n, L"%s\\DakerESP", la);
    free(la);
    CreateDirectoryW(out, nullptr);
}

static std::string XorStr(const std::string& in) {
    std::string o = in;
    for (size_t i = 0; i < o.size(); i++) o[i] ^= (char)(0x5B + (int)(i * 7 % 13));
    return o;
}

static void CfgSave() {
    std::string s;
    char b[160];
    _snprintf_s(b, sizeof(b), _TRUNCATE, "key=%s\n", g_cfg.key.c_str()); s += b;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "first=%llu\n", (unsigned long long)g_cfg.firstUse); s += b;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "trial=%d\n", g_cfg.trialUsed ? 1 : 0); s += b;

    int* iv[] = { &g_cfg.keyMenu, &g_cfg.keyPanic, &g_cfg.aimKey, &g_cfg.boxStyle, &g_cfg.aimBone };
    const char* in[] = { "kmenu", "kpanic", "kaim", "box", "bone" };
    for (int i = 0; i < 5; i++) { _snprintf_s(b, sizeof(b), _TRUNCATE, "%s=%d\n", in[i], *iv[i]); s += b; }
    _snprintf_s(b, sizeof(b), _TRUNCATE, "fps=%d\n", (int)g_cfg.fpsCap); s += b;

    bool* bv[] = { &g_cfg.esp, &g_cfg.team, &g_cfg.names, &g_cfg.dbno, &g_cfg.bars,
                   &g_cfg.dist, &g_cfg.dot, &g_cfg.snap, &g_cfg.skeleton, &g_cfg.colorDist,
                   &g_cfg.bots, &g_cfg.aim, &g_cfg.visCheck, &g_cfg.humanize,
                   &g_cfg.debug, &g_cfg.autoResolve, &g_cfg.rainbowEsp, &g_cfg.rainbowUi };
    const char* bn[] = { "esp", "team", "names", "dbno", "bars", "dist", "dot", "snap",
                         "skel", "cdist", "bots", "aim", "vis", "hum", "dbg", "auto", "resp", "rui" };
    for (int i = 0; i < 18; i++) { _snprintf_s(b, sizeof(b), _TRUNCATE, "%s=%d\n", bn[i], *bv[i] ? 1 : 0); s += b; }

    _snprintf_s(b, sizeof(b), _TRUNCATE, "mdist=%d\nafov=%d\nasmo=%d\nadist=%d\n",
                (int)g_cfg.maxDist, (int)g_cfg.aimFov, (int)(g_cfg.aimSmooth * 10), (int)g_cfg.aimMaxDist);
    s += b;

    wchar_t d[MAX_PATH] = {}, p[MAX_PATH] = {};
    DataDir(d, MAX_PATH);
    swprintf_s(p, L"%s\\settings.dat", d);
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string x = XorStr(s);
    DWORD wr = 0;
    WriteFile(f, x.data(), (DWORD)x.size(), &wr, nullptr);
    CloseHandle(f);
}

static void CfgLoad() {
    wchar_t d[MAX_PATH] = {}, p[MAX_PATH] = {};
    DataDir(d, MAX_PATH);
    swprintf_s(p, L"%s\\settings.dat", d);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char raw[2048] = {};
    DWORD rd = 0;
    ReadFile(f, raw, sizeof(raw) - 1, &rd, nullptr);
    CloseHandle(f);
    std::string s = XorStr(std::string(raw, rd));

    auto num = [&](const char* k, int def) -> int {
        std::string pat = std::string(k) + "=";
        size_t i = s.find(pat);
        return i == std::string::npos ? def : atoi(s.c_str() + i + pat.size());
    };
    auto txt = [&](const char* k) -> std::string {
        std::string pat = std::string(k) + "=";
        size_t i = s.find(pat);
        if (i == std::string::npos) return "";
        i += pat.size();
        size_t e = s.find('\n', i);
        return s.substr(i, e == std::string::npos ? std::string::npos : e - i);
    };

    g_cfg.key = txt("key");
    g_cfg.firstUse = strtoull(txt("first").c_str(), nullptr, 10);
    g_cfg.trialUsed = num("trial", 0) != 0;

    g_cfg.keyMenu = num("kmenu", VK_INSERT);
    g_cfg.keyPanic = num("kpanic", VK_DELETE);
    g_cfg.aimKey = num("kaim", VK_XBUTTON2);
    g_cfg.boxStyle = num("box", 0) % 3;
    g_cfg.aimBone = num("bone", 0) % 3;
    g_cfg.fpsCap = (float)num("fps", 0);

    bool* bv[] = { &g_cfg.esp, &g_cfg.team, &g_cfg.names, &g_cfg.dbno, &g_cfg.bars,
                   &g_cfg.dist, &g_cfg.dot, &g_cfg.snap, &g_cfg.skeleton, &g_cfg.colorDist,
                   &g_cfg.bots, &g_cfg.aim, &g_cfg.visCheck, &g_cfg.humanize,
                   &g_cfg.debug, &g_cfg.autoResolve, &g_cfg.rainbowEsp, &g_cfg.rainbowUi };
    const char* bn[] = { "esp", "team", "names", "dbno", "bars", "dist", "dot", "snap",
                         "skel", "cdist", "bots", "aim", "vis", "hum", "dbg", "auto", "resp", "rui" };
    for (int i = 0; i < 18; i++) *bv[i] = num(bn[i], *bv[i] ? 1 : 0) != 0;

    g_cfg.maxDist = Clampf((float)num("mdist", 400), 50.f, 900.f);
    g_cfg.aimFov = Clampf((float)num("afov", 90), 10.f, 400.f);
    g_cfg.aimSmooth = Clampf((float)num("asmo", 35) / 10.f, 1.f, 20.f);
    g_cfg.aimMaxDist = Clampf((float)num("adist", 250), 20.f, 600.f);
}

// ============================================================
//  Etat global
// ============================================================
typedef LONG(NTAPI* pNtRVM)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef LONG(NTAPI* pNtOpenProc)(PHANDLE, ACCESS_MASK, PVOID, PVOID);
typedef LONG(NTAPI* pNtQIP)(HANDLE, ULONG, PVOID, ULONG, PULONG);
typedef LONG(NTAPI* pNtQSI)(ULONG, PVOID, ULONG, PULONG);

static pNtRVM      g_ntrvm = nullptr;
static pNtOpenProc g_ntopen = nullptr;
static pNtQIP      g_ntqip = nullptr;
static pNtQSI      g_ntqsi = nullptr;

static HANDLE    g_proc = nullptr;
static DWORD     g_pid = 0;
static uintptr_t g_base = 0, g_imgLo = 0, g_imgHi = 0;
static int       g_fail = 0;
static DWORD     g_modErr = 0;

static int g_w = 0, g_h = 0;
static std::vector<Item> g_items;
static std::mutex        g_mtx;
static volatile bool     g_run = true;
static volatile bool     g_attached = false;
static bool              g_elevated = false;
static HANDLE            g_onceMutex = nullptr;
static HWND              g_gameHwnd = nullptr;

static VerState g_ver = V_WAIT;
static RtState  g_rt = RT_UNKNOWN;
static char     g_err[80] = {};
static char     g_srcMod[16] = {};
static int      g_rtOk = 0, g_rtKo = 0;
static bool     g_force = false;

static uintptr_t g_worldFix = 0;
static uintptr_t g_worldDbg = 0;
static uintptr_t g_pawnOff = 0;
static DWORD     g_lastScan = 0;
static volatile bool g_scanning = false;
static int       g_scanCand = 0, g_chainCand = 0, g_worldFail = 0;
static bool      g_offFromCache = false;
static HANDLE    g_resolveEvt = nullptr;
static volatile bool g_resolveForced = false;
static int       g_autoState = 1;

// diagnostics d'attache
static int      g_seenProc = 0;
static DWORD    g_snapErr = 0, g_enumErr = 0, g_qsiErr = 0;
static bool     g_forceAttach = false;
static int      g_tries = 0;
static LONG     g_readSt = -1;
static bool     g_seDebug = false;
static LONG     g_protSt = 0;
static unsigned char g_prot[4] = {};

// etat UI declare tot (utilise par l'aimbot et le tick)
static bool  g_panel = false;
static int   g_dragSlider = -1;
static bool  g_capture = false;
static float g_pulse = 0.f;

static Color AccAt(float sec) {
    if (!g_cfg.rainbowUi) return C_ACCENT;
    return Hsv(sec * 46.f, 0.78f, 0.92f, 255);
}
static Color Acc() { return AccAt(g_pulse); }

static std::wstring ProcName() {
    static const unsigned char x[] = {
        0x1D,0x34,0x29,0x2F,0x35,0x32,0x2F,0x3E,0x18,0x37,0x32,0x3E,0x35,0x2F,0x76,0x0C,
        0x32,0x35,0x6D,0x6F,0x76,0x08,0x33,0x32,0x2B,0x2B,0x32,0x35,0x3C,0x75,0x3E,0x23,0x3E };
    std::wstring w;
    for (unsigned char c : x) w.push_back((wchar_t)(c ^ 0x5B));
    return w;
}

static inline std::wstring Low(const std::wstring& s) {
    std::wstring o = s;
    for (auto& c : o) c = (wchar_t)towlower(c);
    return o;
}

// ============================================================
//  Lecture memoire
// ============================================================
template <typename T> static inline T Read(uintptr_t a) {
    T v{};
    if (!g_proc || !a) return v;
    SIZE_T n = 0;
    LONG st = g_ntrvm ? g_ntrvm(g_proc, (PVOID)a, &v, sizeof(T), &n)
                      : (ReadProcessMemory(g_proc, (LPCVOID)a, &v, sizeof(T), &n) ? 0 : -1);
    if (st != 0) { g_fail++; return T{}; }
    return v;
}
template <typename T> static inline T ReadRaw(uintptr_t a) {
    T v{};
    if (!g_proc || !a) return v;
    SIZE_T n = 0;
    LONG st = g_ntrvm ? g_ntrvm(g_proc, (PVOID)a, &v, sizeof(T), &n)
                      : (ReadProcessMemory(g_proc, (LPCVOID)a, &v, sizeof(T), &n) ? 0 : -1);
    if (st != 0) return T{};
    return v;
}
static inline bool ReadMem(uintptr_t a, void* d, size_t s) {
    SIZE_T n = 0;
    if (!g_proc || !a) return false;
    LONG st = g_ntrvm ? g_ntrvm(g_proc, (PVOID)a, d, s, &n)
                      : (ReadProcessMemory(g_proc, (LPCVOID)a, d, s, &n) ? 0 : -1);
    if (st != 0) { g_fail++; return false; }
    return true;
}
static inline bool ReadRawMem(uintptr_t a, void* d, size_t s) {
    SIZE_T n = 0;
    if (!g_proc || !a) return false;
    LONG st = g_ntrvm ? g_ntrvm(g_proc, (PVOID)a, d, s, &n)
                      : (ReadProcessMemory(g_proc, (LPCVOID)a, d, s, &n) ? 0 : -1);
    return st == 0;
}

static inline bool Valid(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull; }
static inline bool IsVt(uintptr_t p) { return p >= g_imgLo && p < g_imgHi && !(p & 7); }
static inline bool SlotInImage(uintptr_t off) { return g_imgHi > g_imgLo && g_base + off < g_imgHi; }
static inline bool Finite(const V3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           fabs(v.x) < 1e7 && fabs(v.y) < 1e7 && fabs(v.z) < 1e7;
}

// ============================================================
//  Process
// ============================================================
static void FindPidsToolhelp(std::vector<DWORD>& out) {
    g_snapErr = 0;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) { g_snapErr = GetLastError(); return; }

    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    std::vector<std::pair<DWORD, std::wstring>> all;
    if (Process32FirstW(s, &pe)) do {
        g_seenProc++;
        all.push_back(std::make_pair(pe.th32ProcessID, std::wstring(pe.szExeFile)));
    } while (Process32NextW(s, &pe));
    CloseHandle(s);

    std::wstring nm = ProcName();
    for (auto& e : all)
        if (!_wcsicmp(e.second.c_str(), nm.c_str())) out.push_back(e.first);
    if (!out.empty()) return;

    for (auto& e : all) {
        std::wstring low = Low(e.second);
        if (low.find(L"fortniteclient-win64-shipping") == std::wstring::npos) continue;
        if (low.find(L"_eac") != std::wstring::npos) continue;
        out.push_back(e.first);
    }
}

// Repli 1 : EnumProcesses + chemin complet. Ne depend d'aucun snapshot.
static void FindPidsEnum(std::vector<DWORD>& out) {
    g_enumErr = 0;
    DWORD pids[2048]; DWORD need = 0;
    if (!EnumProcesses(pids, sizeof(pids), &need)) { g_enumErr = GetLastError(); return; }
    DWORD n = need / sizeof(DWORD);
    for (DWORD i = 0; i < n && i < 2048; i++) {
        if (!pids[i]) continue;
        g_seenProc++;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i]);
        if (!h) continue;
        wchar_t p[MAX_PATH * 2] = {};
        DWORD sz = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(h, 0, p, &sz)) {
            std::wstring low = Low(p);
            if (low.find(L"fortniteclient-win64-shipping") != std::wstring::npos &&
                low.find(L"_eac") == std::wstring::npos)
                out.push_back(pids[i]);
        }
        CloseHandle(h);
    }
}

// Repli 2 : NtQuerySystemInformation. Passee sous le radar des hooks
// user32/psapi, c'est celle qui marche quand tout le reste est filtre.
struct SPI {
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount;
    ULONG NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId;
    HANDLE InheritedFromUniqueProcessId;
    ULONG HandleCount;
    ULONG SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize;
    SIZE_T VirtualSize;
};

static void FindPidsQsi(std::vector<DWORD>& out) {
    g_qsiErr = 0;
    if (!g_ntqsi) { g_qsiErr = ERROR_CALL_NOT_IMPLEMENTED; return; }
    std::vector<uint8_t> buf(0x40000);
    ULONG len = 0;
    LONG st = 0;
    for (int i = 0; i < 6; i++) {
        st = g_ntqsi(5 /*SystemProcessInformation*/, buf.data(), (ULONG)buf.size(), &len);
        if (st == 0) break;
        if ((ULONG)st != 0xC0000004u /*INFO_LENGTH_MISMATCH*/) { g_qsiErr = (DWORD)st; return; }
        buf.resize(buf.size() * 2);
    }
    if (st != 0) { g_qsiErr = (DWORD)st; return; }

    uint8_t* p = buf.data();
    for (int guard = 0; guard < 4096; guard++) {
        SPI* e = (SPI*)p;
        if (e->ImageName.Buffer && e->ImageName.Length) {
            std::wstring nm(e->ImageName.Buffer, e->ImageName.Length / sizeof(wchar_t));
            std::wstring low = Low(nm);
            if (low.find(L"fortniteclient-win64-shipping") != std::wstring::npos &&
                low.find(L"_eac") == std::wstring::npos)
                out.push_back((DWORD)(uintptr_t)e->UniqueProcessId);
        }
        if (!e->NextEntryOffset) break;
        p += e->NextEntryOffset;
    }
}

static void FindPids(std::vector<DWORD>& out) {
    g_seenProc = 0;
    FindPidsToolhelp(out);
    if (out.empty()) FindPidsEnum(out);
    if (out.empty()) FindPidsQsi(out);
    std::vector<DWORD> uniq;
    for (DWORD p : out) {
        bool dup = false;
        for (DWORD q : uniq) if (q == p) { dup = true; break; }
        if (!dup) uniq.push_back(p);
    }
    out.swap(uniq);
}

static uintptr_t ModuleBasePsapi(HANDLE hp, const std::wstring& mod) {
    HMODULE hm[1024]; DWORD need = 0;
    if (!EnumProcessModulesEx(hp, hm, sizeof(hm), &need, LIST_MODULES_ALL)) { g_modErr = GetLastError(); return 0; }
    DWORD n = need / sizeof(HMODULE);
    for (DWORD i = 0; i < n && i < 1024; i++) {
        wchar_t nm[MAX_PATH] = {};
        if (!GetModuleBaseNameW(hp, hm[i], nm, MAX_PATH)) continue;
        if (!_wcsicmp(nm, mod.c_str())) return (uintptr_t)hm[i];
    }
    return 0;
}

static uintptr_t ModuleBaseToolhelp(DWORD pid, const std::wstring& mod) {
    for (int t = 0; t < 2; t++) {
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (s != INVALID_HANDLE_VALUE) {
            MODULEENTRY32W me{}; me.dwSize = sizeof(me);
            uintptr_t b = 0;
            if (Module32FirstW(s, &me)) do {
                if (!_wcsicmp(me.szModule, mod.c_str())) { b = (uintptr_t)me.modBaseAddr; break; }
            } while (Module32NextW(s, &me));
            CloseHandle(s);
            if (b) return b;
        } else g_modErr = GetLastError();
        Sleep(20);
    }
    return 0;
}

static uintptr_t ModuleBasePeb(HANDLE hp) {
    if (!g_ntqip || !g_ntrvm) return 0;
    PROCESS_BASIC_INFORMATION pbi{};
    if (g_ntqip(hp, 0, &pbi, sizeof(pbi), nullptr) != 0 || !pbi.PebBaseAddress) return 0;
    uintptr_t b = 0; SIZE_T n = 0;
    if (g_ntrvm(hp, (PVOID)((uintptr_t)pbi.PebBaseAddress + 0x10), &b, sizeof(b), &n) != 0) return 0;
    WORD mz = 0;
    if (g_ntrvm(hp, (PVOID)b, &mz, 2, &n) != 0 || mz != 0x5A4D) return 0;
    return b;
}

static HANDLE OpenMinimal(DWORD pid, ACCESS_MASK rights) {
    if (g_ntopen) {
        OBJECT_ATTRIBUTES oa{}; oa.Length = sizeof(oa);
        CLIENT_ID cid{ (HANDLE)(uintptr_t)pid, nullptr };
        HANDLE h = nullptr;
        if (g_ntopen(&h, rights, &oa, &cid) == 0) return h;
    }
    return OpenProcess(rights, FALSE, pid);
}

// Masques essayes du plus large au plus etroit.
static HANDLE OpenAny(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (h) return h;
    h = OpenMinimal(pid, PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION);
    if (h) return h;
    h = OpenMinimal(pid, PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION);
    if (h) return h;
    h = OpenProcess(PROCESS_VM_READ, FALSE, pid);
    if (h) return h;
    return OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
}

// EAC laisse volontiers ouvrir puis refuse NtReadVirtualMemory : on teste
// la lecture tout de suite, avec une seconde tentative apres une pause.
static LONG ReadSelfTest(HANDLE hp) {
    if (!g_ntqip || !g_ntrvm) return -1;
    PROCESS_BASIC_INFORMATION pbi{};
    if (g_ntqip(hp, 0, &pbi, sizeof(pbi), nullptr) != 0) return -1;
    if (!pbi.PebBaseAddress) return -1;
    uintptr_t b = 0; SIZE_T n = 0;
    LONG st = g_ntrvm(hp, (PVOID)((uintptr_t)pbi.PebBaseAddress + 0x10), &b, sizeof(b), &n);
    if (st != 0) {
        Sleep(60);
        st = g_ntrvm(hp, (PVOID)((uintptr_t)pbi.PebBaseAddress + 0x10), &b, sizeof(b), &n);
    }
    return st;
}

// ProcessProtectionInformation (classe 33). Lecture brute, sans structure :
// seul le fait que ce soit non nul compte.
static void ReadProtection(HANDLE hp) {
    memset(g_prot, 0, sizeof(g_prot));
    g_protSt = 0;
    if (!g_ntqip) return;
    uint8_t pb[16] = {};
    ULONG rl = 0;
    g_protSt = g_ntqip(hp, 33, pb, sizeof(pb), &rl);
    memcpy(g_prot, pb, sizeof(g_prot));
}

static bool LoadImageRange() {
    g_imgLo = g_imgHi = 0;
    IMAGE_DOS_HEADER dos{};
    if (!ReadRawMem(g_base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS nt{};
    if (!ReadRawMem(g_base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    if (!nt.OptionalHeader.SizeOfImage) return false;
    g_imgLo = g_base;
    g_imgHi = g_base + nt.OptionalHeader.SizeOfImage;
    return true;
}

static VerState CheckBuild(HANDLE hp) {
    wchar_t path[MAX_PATH * 2] = {};
    DWORD sz = (DWORD)(sizeof(path) / sizeof(wchar_t));
    if (!QueryFullProcessImageNameW(hp, 0, path, &sz)) return V_UNKNOWN;

    DWORD dummy = 0;
    DWORD vsz = GetFileVersionInfoSizeW(path, &dummy);
    if (!vsz || vsz > 0x20000) return V_UNKNOWN;
    std::vector<uint8_t> buf(vsz + 4);
    if (!GetFileVersionInfoW(path, 0, vsz, buf.data())) return V_UNKNOWN;

    const wchar_t* s = (const wchar_t*)buf.data();
    size_t n = vsz / sizeof(wchar_t);
    static const wchar_t key[] = L"Release-";
    g_found[0] = 0;
    for (size_t i = 0; i + 8 < n; i++) {
        if (wcsncmp(s + i, key, 8) != 0) continue;
        size_t j = i + 8, k = 0;
        while (j < n && k + 1 < sizeof(g_found) &&
               ((s[j] >= L'0' && s[j] <= L'9') || s[j] == L'.'))
            g_found[k++] = (char)s[j++];
        g_found[k] = 0;
        break;
    }
    if (!g_found[0]) return V_UNKNOWN;
    return strstr(g_found, kBuild) == g_found ? V_OK : V_MISMATCH;
}

// Verifie que SeDebug est REELLEMENT actif dans notre jeton.
static bool DebugPrivOn() {
    HANDLE tk = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tk)) return false;
    DWORD sz = 0;
    GetTokenInformation(tk, TokenPrivileges, nullptr, 0, &sz);
    std::vector<uint8_t> b(sz ? sz : 4096);
    bool on = false;
    if (GetTokenInformation(tk, TokenPrivileges, b.data(), (DWORD)b.size(), &sz)) {
        TOKEN_PRIVILEGES* tp = (TOKEN_PRIVILEGES*)b.data();
        for (DWORD i = 0; i < tp->PrivilegeCount; i++) {
            wchar_t nm[64] = {};
            DWORD nl = 63;
            if (!LookupPrivilegeNameW(nullptr, &tp->Privileges[i].Luid, nm, &nl)) continue;
            if (!_wcsicmp(nm, L"SeDebugPrivilege")) {
                on = (tp->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) != 0;
                break;
            }
        }
    }
    CloseHandle(tk);
    return on;
}

static bool EnableDebugPrivilege() {
    HANDLE tk = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tk)) return false;
    LUID luid{};
    bool ok = false;
    if (LookupPrivilegeValueW(nullptr, L"SeDebugPrivilege", &luid)) {
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        SetLastError(0);
        AdjustTokenPrivileges(tk, FALSE, &tp, sizeof(tp), nullptr, nullptr);
        ok = (GetLastError() != ERROR_NOT_ALL_ASSIGNED);
    }
    CloseHandle(tk);
    return ok && DebugPrivOn();
}

// Scan sans liste de modules : regions MEM_IMAGE, en-tete PE valide,
// nom reel rendu par le noyau. Lecture directe sur hp.
static uintptr_t ModuleBaseScan(HANDLE hp, const std::wstring& mod) {
    if (!hp) return 0;
    SYSTEM_INFO si{}; GetSystemInfo(&si);
    uintptr_t p = (uintptr_t)si.lpMinimumApplicationAddress;
    const uintptr_t hi = (uintptr_t)si.lpMaximumApplicationAddress;
    uintptr_t best = 0, bestSize = 0;
    int seen = 0;

    auto rd = [&](uintptr_t a, void* d, size_t s) -> bool {
        SIZE_T n = 0;
        if (g_ntrvm) return g_ntrvm(hp, (PVOID)a, d, s, &n) == 0;
        return ReadProcessMemory(hp, (LPCVOID)a, d, s, &n) != 0;
    };

    while (p < hi && seen < 5000) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQueryEx(hp, (LPCVOID)p, &mbi, sizeof(mbi)) != sizeof(mbi)) { p += 0x10000; continue; }
        uintptr_t base = (uintptr_t)mbi.BaseAddress;
        size_t sz = mbi.RegionSize;
        p = base + sz;
        if (p <= base) p = base + 0x10000;
        seen++;
        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE) continue;

        IMAGE_DOS_HEADER dos{};
        if (!rd(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) continue;
        IMAGE_NT_HEADERS nt{};
        if (!rd(base + dos.e_lfanew, &nt, sizeof(nt))) continue;
        if (nt.Signature != IMAGE_NT_SIGNATURE) continue;
        if (nt.OptionalHeader.SizeOfImage < 0x800000) continue;

        wchar_t nm[MAX_PATH] = {};
        if (GetMappedFileNameW(hp, (LPVOID)base, nm, MAX_PATH)) {
            if (std::wstring(nm).find(mod) != std::wstring::npos) return base;
        }
        if (nt.OptionalHeader.SizeOfImage >= 0x1000000 &&
            nt.OptionalHeader.SizeOfImage > bestSize) {
            bestSize = nt.OptionalHeader.SizeOfImage;
            best = base;
        }
    }
    return best;
}

static void Detach() {
    if (g_proc) { CloseHandle(g_proc); g_proc = nullptr; }
    g_pid = 0; g_base = 0; g_imgLo = g_imgHi = 0;
    g_worldFix = 0; g_worldDbg = 0; g_pawnOff = 0;
    g_ver = V_WAIT; g_rt = RT_UNKNOWN;
    g_scanCand = 0; g_chainCand = 0; g_worldFail = 0;
    g_offFromCache = false;
    g_attached = false; g_worldOk = false; g_lobby = false;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_items.clear();
}

static void RequestResolve(bool forced);

static bool Attach() {
    static const std::wstring NAME = ProcName();
    Detach();
    g_err[0] = 0;
    g_srcMod[0] = 0;
    g_tries++;

    std::vector<DWORD> pids;
    FindPids(pids);
    if (pids.empty()) {
        _snprintf_s(g_err, sizeof(g_err), _TRUNCATE,
                    "jeu introuvable (th %lu en %lu qsi %lu)",
                    (unsigned long)g_snapErr, (unsigned long)g_enumErr, (unsigned long)g_qsiErr);
        return false;
    }

    for (DWORD pid : pids) {
        HANDLE h = OpenAny(pid);
        if (!h) {
            _snprintf_s(g_err, sizeof(g_err), _TRUNCATE,
                        "acces refuse (%lu) pid %lu", (unsigned long)GetLastError(), (unsigned long)pid);
            continue;
        }

        g_srcMod[0] = 0;

        if (!g_seDebug) g_seDebug = EnableDebugPrivilege();
        ReadProtection(h);

        g_readSt = ReadSelfTest(h);
        if (g_readSt != 0 && g_readSt != -1) {
            _snprintf_s(g_err, sizeof(g_err), _TRUNCATE,
                        "lecture refusee (0x%08lX) prot %02X%02X pid %lu",
                        (unsigned long)g_readSt, g_prot[1], g_prot[0], (unsigned long)pid);
            CloseHandle(h);
            continue;
        }

        uintptr_t b = ModuleBasePsapi(h, NAME);
        if (b) strncpy_s(g_srcMod, "psapi", _TRUNCATE);
        if (!b) { b = ModuleBaseToolhelp(pid, NAME); if (b) strncpy_s(g_srcMod, "toolhelp", _TRUNCATE); }
        if (!b) { b = ModuleBasePeb(h); if (b) strncpy_s(g_srcMod, "peb", _TRUNCATE); }
        if (!b) { b = ModuleBaseScan(h, NAME); if (b) strncpy_s(g_srcMod, "scan", _TRUNCATE); }

        if (!b) {
            DWORD e = GetLastError();
            if (!e) e = g_modErr ? g_modErr : ERROR_MOD_NOT_FOUND;
            CloseHandle(h);
            _snprintf_s(g_err, sizeof(g_err), _TRUNCATE,
                        "module introuvable (%lu) pid %lu", (unsigned long)e, (unsigned long)pid);
            continue;
        }

        g_proc = h; g_pid = pid; g_base = b; g_fail = 0;
        if (!LoadImageRange()) {
            CloseHandle(h);
            g_proc = nullptr; g_pid = 0; g_base = 0;
            strncpy_s(g_err, "image illisible", _TRUNCATE);
            continue;
        }
        g_ver = CheckBuild(h);
        g_autoState = 1;
        g_lastScan = 0;
        g_attached = true;
        g_tries = 0;
        if (g_cfg.autoResolve) RequestResolve(false);
        return true;
    }
    return false;
}

static bool EnsureProcess() {
    if (g_forceAttach) { g_forceAttach = false; return Attach(); }
    const bool dead = (!g_proc || !g_base);
    const bool stuck = (g_fail > 60 && !g_worldFix);
    if (!dead && !stuck) return true;
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < (dead ? 900u : 5000u)) return !dead;
    last = now;
    return Attach();
}

// ============================================================
//  Diagnostic d'attache
// ============================================================
struct DiagRow {
    DWORD pid;
    wchar_t name[36];
    wchar_t path[56];
    DWORD eFull, eMin, eAll;
    LONG  eRead;
    int   mods;
    uintptr_t psapi, toolhelp, scan;
    bool done;
};
static DiagRow g_diag[4];
static int     g_diagN = 0;
static bool    g_diagDone = false;
static volatile bool g_diagBusy = false;

static void DiagProbe(DiagRow& d) {
    std::wstring nm = ProcName();
    HANDLE h = OpenMinimal(d.pid, PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION);
    d.eFull = h ? 0 : GetLastError();
    if (!h) { h = OpenMinimal(d.pid, PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION); d.eMin = h ? 0 : GetLastError(); }
    if (!h) { h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, d.pid); d.eAll = h ? 0 : GetLastError(); }
    if (!h) { d.done = true; return; }

    DWORD sz = 56;
    QueryFullProcessImageNameW(h, 0, d.path, &sz);

    PROCESS_BASIC_INFORMATION pbi{};
    if (g_ntqip && g_ntqip(h, 0, &pbi, sizeof(pbi), nullptr) == 0 && pbi.PebBaseAddress) {
        SIZE_T n = 0; uintptr_t b = 0;
        d.eRead = g_ntrvm ? g_ntrvm(h, (PVOID)((uintptr_t)pbi.PebBaseAddress + 0x10), &b, sizeof(b), &n) : -1;
    }
    HMODULE hm[4]; DWORD need = 0;
    if (EnumProcessModulesEx(h, hm, sizeof(hm), &need, LIST_MODULES_ALL)) d.mods = (int)(need / sizeof(HMODULE));
    d.psapi = ModuleBasePsapi(h, nm);
    d.toolhelp = ModuleBaseToolhelp(d.pid, nm);
    d.scan = ModuleBaseScan(h, nm);
    CloseHandle(h);
    d.done = true;
}

static DWORD WINAPI DiagThread(LPVOID) {
    std::vector<DWORD> pids;
    g_diagN = 0;
    g_diagDone = false;
    FindPids(pids);
    for (DWORD pid : pids) {
        if (g_diagN >= 4) break;
        DiagRow& d = g_diag[g_diagN++];
        memset(&d, 0, sizeof(d));
        d.pid = pid;
        std::wstring nm = ProcName();
        wcscpy_s(d.name, nm.c_str());
        DiagProbe(d);
    }
    g_diagDone = true;
    g_diagBusy = false;
    return 0;
}

// ============================================================
//  Resolver
// ============================================================
static void RequestResolve(bool forced) {
    if (forced) g_resolveForced = true;
    if (g_resolveEvt) SetEvent(g_resolveEvt);
}

static inline uintptr_t DecryptWorld(uint64_t enc) {
    return (uintptr_t)(O::GWORLD_MUL * (_rotl64(enc ^ O::GWORLD_X1, 16) ^ O::GWORLD_X2));
}

static uintptr_t WorldViaEngine() {
    uintptr_t eng = ReadRaw<uintptr_t>(g_base + O::GEngine);
    if (!Valid(eng)) return 0;
    uintptr_t vp = ReadRaw<uintptr_t>(eng + O::GameViewport);
    if (!Valid(vp)) return 0;
    uintptr_t w = ReadRaw<uintptr_t>(vp + O::ViewportWorld);
    if (!Valid(w)) return 0;
    if (!IsVt(ReadRaw<uintptr_t>(w))) return 0;
    return w;
}

static int ScoreWorld(uintptr_t w, const Offsets& o) {
    if (!Valid(w) || (w & 7)) return 0;
    if (!IsVt(ReadRaw<uintptr_t>(w))) return 0;
    int s = 3;
    uintptr_t gi = ReadRaw<uintptr_t>(w + o.owningGameInst);
    if (Valid(gi) && IsVt(ReadRaw<uintptr_t>(gi))) {
        s += 2;
        uintptr_t lp = ReadRaw<uintptr_t>(gi + o.localPlayers);
        if (Valid(lp)) {
            s += 1;
            uintptr_t pc = ReadRaw<uintptr_t>(lp + o.playerController);
            if (Valid(pc) && IsVt(ReadRaw<uintptr_t>(pc))) {
                s += 2;
                if (Valid(ReadRaw<uintptr_t>(pc + o.ackPawn))) s += 1;
            }
        }
    }
    uintptr_t gs = ReadRaw<uintptr_t>(w + o.gameState);
    if (Valid(gs) && IsVt(ReadRaw<uintptr_t>(gs))) {
        s += 2;
        uintptr_t ad = ReadRaw<uintptr_t>(gs + o.playerArray);
        int n = ReadRaw<int>(gs + o.playerArray + 8);
        if (Valid(ad) && n > 0 && n < 220) s += 2;
    }
    return s;
}

static bool ChainOk(uintptr_t world, const Offsets& o) {
    uintptr_t gi = ReadRaw<uintptr_t>(world + o.owningGameInst);
    if (!Valid(gi) || !IsVt(ReadRaw<uintptr_t>(gi))) return false;
    uintptr_t lp = ReadRaw<uintptr_t>(gi + o.localPlayers);
    if (!Valid(lp)) return false;
    uintptr_t pc = ReadRaw<uintptr_t>(lp + o.playerController);
    if (!Valid(pc) || !IsVt(ReadRaw<uintptr_t>(pc))) return false;
    uintptr_t gs = ReadRaw<uintptr_t>(world + o.gameState);
    if (!Valid(gs)) return false;
    uintptr_t ad = ReadRaw<uintptr_t>(gs + o.playerArray);
    int n = ReadRaw<int>(gs + o.playerArray + 8);
    return Valid(ad) && n > 0 && n < 220;
}

static bool ResolveChain(uintptr_t world, Offsets& o) {
    g_autoState = 4;
    g_chainCand = 0;
    std::vector<uint8_t> wb(0x1000);
    if (!ReadRawMem(world, wb.data(), wb.size())) return false;

    uintptr_t gi = 0, giOff = 0, lpOff = 0, pcOff = 0, pawnOff = 0;
    for (size_t a0 = 0; a0 + 8 <= wb.size() && !gi; a0 += 8) {
        uintptr_t p; memcpy(&p, wb.data() + a0, 8);
        if (!IsVt(p)) continue;
        g_chainCand++;
        std::vector<uint8_t> ib(0x400);
        if (!ReadRawMem(p, ib.data(), ib.size())) continue;
        for (size_t a = 0; a + 8 <= ib.size() && !gi; a += 8) {
            uintptr_t lp; memcpy(&lp, ib.data() + a, 8);
            if (!Valid(lp) || (lp & 7)) continue;
            std::vector<uint8_t> lb(0x400);
            if (!ReadRawMem(lp, lb.data(), lb.size())) continue;
            for (size_t b = 0; b + 8 <= lb.size() && !gi; b += 8) {
                uintptr_t pc; memcpy(&pc, lb.data() + b, 8);
                if (!IsVt(pc)) continue;
                int hits = 0; size_t bestC = 0; int bestD = 0x7FFFFFFF;
                for (size_t c = 0x2C0; c < 0x380; c += 8) {
                    uintptr_t pv = ReadRaw<uintptr_t>(pc + c);
                    if (!IsVt(pv)) continue;
                    hits++;
                    int d = (int)c - (int)O::AckPawn; if (d < 0) d = -d;
                    if (d < bestD) { bestD = d; bestC = c; }
                }
                if (hits < 2) continue;
                pawnOff = bestC;
                gi = p; giOff = a0; lpOff = a; pcOff = b;
            }
        }
    }
    if (!gi) return false;

    o.owningGameInst = giOff; o.localPlayers = lpOff;
    o.playerController = pcOff; o.ackPawn = pawnOff;

    bool gsFound = false;
    for (size_t a0 = 0; a0 + 8 <= wb.size() && !gsFound; a0 += 8) {
        uintptr_t gs; memcpy(&gs, wb.data() + a0, 8);
        if (!IsVt(gs)) continue;
        for (size_t arr = 0x200; arr <= 0x300; arr += 8) {
            uintptr_t ad = ReadRaw<uintptr_t>(gs + arr);
            if (!Valid(ad) || (ad & 7)) continue;
            int n = ReadRaw<int>(gs + arr + 8);
            if (n <= 0 || n >= 220) continue;
            uintptr_t first = ReadRaw<uintptr_t>(ad);
            if (!Valid(first) || !IsVt(ReadRaw<uintptr_t>(first))) continue;
            o.gameState = a0; o.playerArray = arr; gsFound = true; break;
        }
    }
    if (!gsFound) return false;

    static const size_t kPov[] = { 0x10, 0x18, 0x08, 0x20 };
    static const size_t kFov[] = { 0x30, 0x2C, 0x34 };
    uintptr_t pc = ReadRaw<uintptr_t>(ReadRaw<uintptr_t>(gi + lpOff) + pcOff);
    for (size_t a0 = 0x280; a0 + 8 <= 0x400; a0 += 8) {
        uintptr_t cm = ReadRaw<uintptr_t>(pc + a0);
        if (!IsVt(cm)) continue;
        for (size_t q = 0; q < 0x4000; q += 8) {
            uintptr_t cc = ReadRaw<uintptr_t>(cm + q);
            if (!Valid(cc) || (cc & 7)) continue;
            uint8_t pov[0x80] = {};
            if (!ReadRawMem(cc, pov, sizeof(pov))) continue;
            for (size_t pi = 0; pi < 4; pi++) {
                size_t po = kPov[pi];
                if (po + 0x38 > sizeof(pov)) continue;
                V3 cam, rot;
                memcpy(&cam, pov + po, sizeof(V3));
                memcpy(&rot, pov + po + 0x18, sizeof(V3));
                if (!Finite(cam) || !Finite(rot)) continue;
                if (fabs(cam.x) + fabs(cam.y) + fabs(cam.z) < 100.0) continue;
                for (size_t fi = 0; fi < 3; fi++) {
                    float fov; memcpy(&fov, pov + po + kFov[fi], sizeof(float));
                    if (!(fov > 30.f && fov < 170.f)) continue;
                    o.camManager = a0; o.camCache = q; o.camPov = po; o.camPovFov = kFov[fi];
                    g_autoState = 5;
                    return true;
                }
            }
        }
    }
    g_autoState = 5;
    return true;
}

struct Sec { uintptr_t va; size_t sz; };
static std::vector<Sec> g_secs;

static bool BuildSecList() {
    g_secs.clear();
    IMAGE_DOS_HEADER dos{};
    if (!ReadRawMem(g_base, &dos, sizeof(dos))) return false;
    IMAGE_NT_HEADERS nt{};
    if (!ReadRawMem(g_base + dos.e_lfanew, &nt, sizeof(nt))) return false;
    PIMAGE_SECTION_HEADER sc = IMAGE_FIRST_SECTION(&nt);
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        if (!(sc[i].Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        if (!sc[i].Misc.VirtualSize || sc[i].Misc.VirtualSize > 0x8000000) continue;
        g_secs.push_back({ g_base + sc[i].VirtualAddress, sc[i].Misc.VirtualSize });
    }
    return !g_secs.empty();
}

static uintptr_t ScanWorldSlot(const Offsets& o, int* cand) {
    *cand = 0;
    if (!BuildSecList()) return 0;
    uintptr_t best = 0; int bestScore = 0;
    std::vector<uint8_t> buf(0x10000);
    for (const Sec& s : g_secs) {
        for (size_t off = 0; off + 8 <= s.sz; off += buf.size()) {
            size_t n = (std::min)(buf.size(), s.sz - off);
            if (!ReadRawMem(s.va + off, buf.data(), n)) continue;
            for (size_t i = 0; i + 8 <= n; i += 8) {
                uint64_t enc; memcpy(&enc, buf.data() + i, 8);
                if (!enc) continue;
                uintptr_t w = DecryptWorld(enc);
                if (!Valid(w) || (w & 7)) continue;
                int sc = ScoreWorld(w, o);
                if (sc < 5) continue;
                (*cand)++;
                if (sc > bestScore) { bestScore = sc; best = s.va + off + i; }
            }
        }
    }
    return best;
}

static bool HeapHit(uintptr_t w) {
    uint8_t b[0x200];
    if (!ReadRawMem(w, b, sizeof(b))) return false;
    int vt = 0;
    for (size_t i = 0; i + 8 <= sizeof(b); i += 8) {
        uintptr_t p; memcpy(&p, b + i, 8);
        if (IsVt(p) && ++vt >= 3) return true;
    }
    return false;
}

static uintptr_t ScanHeapWorld(Offsets& o) {
    SYSTEM_INFO si{}; GetSystemInfo(&si);
    uintptr_t p = (uintptr_t)si.lpMinimumApplicationAddress;
    const uintptr_t hi = (uintptr_t)si.lpMaximumApplicationAddress;
    std::vector<uint8_t> buf(0x100000);
    size_t budget = 0x100000000ull;
    int tries = 0;
    g_scanning = true;
    DWORD t0 = GetTickCount();

    while (p < hi && budget && g_run) {
        if (GetTickCount() - t0 > 20000) break;
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQueryEx(g_proc, (LPCVOID)p, &mbi, sizeof(mbi)) != sizeof(mbi)) { p += 0x10000; continue; }
        uintptr_t base = (uintptr_t)mbi.BaseAddress;
        size_t sz = mbi.RegionSize;
        p = base + sz;
        if (p <= base) p = base + 0x10000;
        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE) continue;
        if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) continue;
        if (sz < 0x10000) continue;

        for (size_t off = 0; off < sz && budget && g_run; off += buf.size()) {
            size_t n = (std::min)(buf.size(), sz - off);
            if (n > budget) n = budget;
            budget -= n;
            if (!ReadRawMem(base + off, buf.data(), n)) continue;
            for (size_t i = 0; i + 8 <= n; i += 8) {
                uintptr_t w; memcpy(&w, buf.data() + i, 8);
                if (!Valid(w) || (w & 7)) continue;
                if (!HeapHit(w)) continue;
                int sc = ScoreWorld(w, o);
                if (sc >= 10 && ChainOk(w, o)) { g_scanning = false; return w; }
                if (sc >= 5 && tries < 200) {
                    Offsets t = o;
                    if (ResolveChain(w, t) && ChainOk(w, t)) { o = t; g_scanning = false; return w; }
                    tries++;
                }
            }
        }
    }
    g_scanning = false;
    return 0;
}

static void AutoResolve(bool forced) {
    if (!g_cfg.autoResolve || !g_proc || !g_base) { g_autoState = 0; return; }
    DWORD now = GetTickCount();
    if (g_lastScan && now - g_lastScan < (forced ? 1500u : 3000u)) return;
    g_lastScan = now;
    if (!LoadImageRange()) { g_autoState = 6; return; }

    {
        uintptr_t w = WorldViaEngine();
        if (w && ScoreWorld(w, g_off) >= 8) {
            g_worldFix = 0; g_autoState = 5; g_offFromCache = false;
            if (!ChainOk(w, g_off)) {
                Offsets t = g_off;
                if (ResolveChain(w, t) && ChainOk(w, t)) {
                    std::lock_guard<std::mutex> lk(g_offMtx);
                    g_off = t;
                }
            }
            return;
        }
    }

    if (!forced && g_ver == V_OK) {
        Offsets st;
        if (SlotInImage(st.gWorldEnc)) {
            uintptr_t w = DecryptWorld(ReadRaw<uint64_t>(g_base + st.gWorldEnc));
            if (Valid(w) && ChainOk(w, st)) { g_autoState = 5; g_worldFix = 0; return; }
        }
    }

    Offsets o = g_off;
    g_autoState = 3;
    int cand = 0;
    uintptr_t slot = ScanWorldSlot(o, &cand);
    g_scanCand = cand;

    uintptr_t world = 0;
    if (slot && SlotInImage(slot - g_base)) {
        o.gWorldEnc = slot - g_base;
        world = DecryptWorld(ReadRaw<uint64_t>(slot));
        if (ScoreWorld(world, o) < 6) world = 0;
    }
    if (!world) {
        world = ScanHeapWorld(o);
        if (world) g_worldFix = world;
    }
    if (!world) { g_worldFix = 0; g_autoState = 6; return; }
    if (!ResolveChain(world, o) || !ChainOk(world, o)) { g_worldFix = 0; g_autoState = 6; return; }

    g_autoState = 5; g_fail = 0; g_offFromCache = false;
    { std::lock_guard<std::mutex> lk(g_offMtx); g_off = o; }
}

static DWORD WINAPI Resolver(LPVOID) {
    while (g_run) {
        if (!g_resolveEvt) { Sleep(200); continue; }
        if (WaitForSingleObject(g_resolveEvt, 400) != WAIT_OBJECT_0) continue;
        bool f = g_resolveForced;
        g_resolveForced = false;
        if (g_proc && g_base) AutoResolve(f);
    }
    return 0;
}

// ============================================================
//  Projection
// ============================================================
static bool W2S(const V3& w, const V3& cam, const V3& rot, double fov, float& ox, float& oy) {
    const double PI = 3.14159265358979323846;
    double rp = rot.x * PI / 180.0, ry = rot.y * PI / 180.0, rr = rot.z * PI / 180.0;
    double sp = sin(rp), cp = cos(rp), sy = sin(ry), cy = cos(ry), sr = sin(rr), cr = cos(rr);

    double m[3][3];
    m[0][0] = cp * cy;                   m[0][1] = cp * sy;                   m[0][2] = sp;
    m[1][0] = sr * sp * cy - cr * sy;    m[1][1] = sr * sp * sy + cr * cy;    m[1][2] = -sr * cp;
    m[2][0] = -(cr * sp * cy + sr * sy); m[2][1] = cy * sr - cr * sp * sy;    m[2][2] = cr * cp;

    V3 d{ w.x - cam.x, w.y - cam.y, w.z - cam.z };
    V3 t;
    t.x = d.x * m[0][0] + d.y * m[0][1] + d.z * m[0][2];
    t.y = d.x * m[1][0] + d.y * m[1][1] + d.z * m[1][2];
    t.z = d.x * m[2][0] + d.y * m[2][1] + d.z * m[2][2];
    if (!std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z)) return false;
    if (t.x < 0.5) return false;

    double halfW = g_w * 0.5;
    double k = halfW / (t.x * tan(fov * PI / 360.0));
    ox = (float)(halfW + t.y * k);
    oy = (float)(g_h * 0.5 - t.z * k);
    if (!std::isfinite(ox) || !std::isfinite(oy)) return false;
    if (ox < -500.0f || ox > g_w + 500.0f) return false;
    return true;
}

static inline V3 ReadBone(uintptr_t data, int idx) {
    V3 v{};
    if (!Valid(data)) return v;
    ReadMem(data + (size_t)idx * O::FTRANSFORM_SZ + O::FTRANSFORM_POS, &v, sizeof(V3));
    return v;
}

static uintptr_t PawnOf(uintptr_t ps, const Offsets& o) {
    uintptr_t pawn = ReadRaw<uintptr_t>(ps + o.pawnPrivate);
    if (Valid(pawn) && Valid(ReadRaw<uintptr_t>(pawn + o.mesh))) return pawn;
    if (g_pawnOff) {
        pawn = ReadRaw<uintptr_t>(ps + g_pawnOff);
        if (Valid(pawn)) return pawn;
    }
    for (size_t off = 0x280; off < 0x380; off += 8) {
        uintptr_t p = ReadRaw<uintptr_t>(ps + off);
        if (!Valid(p) || !IsVt(ReadRaw<uintptr_t>(p))) continue;
        if (!Valid(ReadRaw<uintptr_t>(p + o.mesh))) continue;
        g_pawnOff = off;
        return p;
    }
    return 0;
}

static void GetName(uintptr_t ps, uintptr_t off, char* out, size_t cap) {
    out[0] = 0;
    uintptr_t p = Read<uintptr_t>(ps + off);
    if (!Valid(p)) return;
    wchar_t wb[24] = {};
    if (!ReadMem(p, wb, sizeof(wb) - 2)) return;
    wb[23] = 0;
    WideCharToMultiByte(CP_ACP, 0, wb, -1, out, (int)cap, nullptr, nullptr);
    for (char* c = out; *c; c++) if ((unsigned char)*c < 32) *c = '?';
}

// ============================================================
//  Tick
// ============================================================
static void Tick() {
    std::vector<Item> out;
    auto flush = [&]() {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_items.swap(out);
    };

    if (!g_cfg.esp && !g_cfg.aim) { flush(); return; }
    if (!EnsureProcess()) { flush(); return; }

    if (g_cfg.autoResolve && g_autoState == 1 && !g_offFromCache) RequestResolve(false);

    { std::lock_guard<std::mutex> lk(g_offMtx); g_use = g_off; }
    const Offsets& o = g_use;

    uintptr_t world = g_worldFix ? g_worldFix : WorldViaEngine();
    if (!world && SlotInImage(o.gWorldEnc))
        world = DecryptWorld(Read<uint64_t>(g_base + o.gWorldEnc));
    g_worldDbg = world;

    if (!Valid(world)) {
        g_worldOk = false;
        g_lobby = false;
        if (g_worldFix) { g_worldFix = 0; RequestResolve(true); }
        else if (g_cfg.autoResolve && ++g_worldFail > 30) { g_worldFail = 0; RequestResolve(true); }
        flush(); return;
    }

    uintptr_t gi = Read<uintptr_t>(world + o.owningGameInst);
    if (!Valid(gi)) {
        g_worldOk = false;
        g_lobby = false;
        if (g_worldFix) { g_worldFix = 0; RequestResolve(true); }
        flush(); return;
    }
    g_worldFail = 0;
    g_worldOk = true;

    uintptr_t lpArr = Read<uintptr_t>(gi + o.localPlayers);
    if (!Valid(lpArr)) { flush(); return; }
    uintptr_t pc = Read<uintptr_t>(lpArr + o.playerController);
    if (!Valid(pc)) { flush(); return; }

    uintptr_t localPawn = Read<uintptr_t>(pc + o.ackPawn);
    uintptr_t camMgr = Read<uintptr_t>(pc + o.camManager);
    uintptr_t localPS = Read<uintptr_t>(pc + o.pcPlayerState);
    g_lobby = !Valid(localPawn);
    if (!Valid(camMgr)) { flush(); return; }

    int localTeam = localPS ? (int)Read<uint8_t>(localPS + o.teamIndex) : -1;

    uint8_t povBuf[0x48] = {};
    if (!ReadMem(camMgr + o.camCache + o.camPov, povBuf, sizeof(povBuf))) { flush(); return; }

    V3 cam{}, rot{};
    memcpy(&cam, povBuf, sizeof(V3));
    memcpy(&rot, povBuf + 0x18, sizeof(V3));
    float fov = 0.f;
    memcpy(&fov, povBuf + o.camPovFov, sizeof(float));
    if (!(fov > 30.f && fov < 170.f)) {
        float sc = Read<float>(pc + O::PC_FovScalar);
        fov = (std::isfinite(sc) && sc > 0.3f && sc < 2.f) ? sc * 90.f : 80.f;
    }
    if (!Finite(cam) || !Finite(rot)) { flush(); return; }

    uintptr_t gs = Read<uintptr_t>(world + o.gameState);
    if (!Valid(gs)) { flush(); return; }
    uintptr_t arrData = Read<uintptr_t>(gs + o.playerArray);
    int arrNum = Read<int>(gs + o.playerArray + 8);
    if (!Valid(arrData) || arrNum <= 0 || arrNum > 220) { flush(); return; }

    double worldSec = (double)Read<float>(world + O::WorldSeconds);

    for (int i = 0; i < arrNum; i++) {
        uintptr_t ps = Read<uintptr_t>(arrData + (size_t)i * 8);
        if (!Valid(ps) || ps == localPS) continue;

        uintptr_t pawn = PawnOf(ps, o);
        if (!Valid(pawn) || pawn == localPawn) continue;

        float hpf = Read<float>(ps + o.health);
        bool hpOk = std::isfinite(hpf) && hpf > 0.5f && hpf <= 250.f;
        if (!hpOk) {
            double hpd = Read<double>(ps + o.health);
            if (std::isfinite(hpd) && hpd > 0.5 && hpd <= 250.0) { hpf = (float)hpd; hpOk = true; }
        }
        if (!hpOk) continue;

        int team = (int)Read<uint8_t>(ps + o.teamIndex);
        if (g_cfg.team && localTeam >= 0 && team == localTeam) continue;

        bool bot = (Read<uint8_t>(ps + O::bIsABot) & 8) != 0;
        if (bot && !g_cfg.bots) continue;

        uintptr_t mesh = Read<uintptr_t>(pawn + o.mesh);
        if (!Valid(mesh)) continue;
        uintptr_t bones = Read<uintptr_t>(mesh + o.boneArray);
        if (!Valid(bones)) continue;

        V3 head = ReadBone(bones, 110);
        V3 feet = ReadBone(bones, 0);
        if (!Finite(head) || !Finite(feet)) continue;
        if (fabs(head.x) + fabs(head.y) + fabs(head.z) < 1.0) continue;
        feet.z -= 8.0;

        V3 d{ head.x - cam.x, head.y - cam.y, head.z - cam.z };
        double dist = sqrt(d.x * d.x + d.y * d.y + d.z * d.z) / 100.0;
        if (dist > g_cfg.maxDist) continue;

        float hx, hy, fx, fy, nx, ny, cx, cy;
        if (!W2S(head, cam, rot, fov, hx, hy)) continue;
        if (!W2S(feet, cam, rot, fov, fx, fy)) continue;
        float hgt = fy - hy;
        if (hgt < 4.f || hgt > g_h) continue;

        V3 neck = ReadBone(bones, 66);
        V3 chest = ReadBone(bones, 6);
        if (!Finite(neck) || !W2S(neck, cam, rot, fov, nx, ny)) { nx = hx; ny = hy + hgt * 0.15f; }
        if (!Finite(chest) || !W2S(chest, cam, rot, fov, cx, cy)) { cx = hx; cy = hy + hgt * 0.35f; }

        Item it{};
        float wid = hgt * 0.55f;
        it.x1 = hx - wid * 0.5f; it.x2 = hx + wid * 0.5f;
        it.y1 = hy; it.y2 = fy;
        it.hx = hx; it.hy = hy; it.nx = nx; it.ny = ny; it.cx = cx; it.cy = cy;
        it.dist = dist;
        it.hpOk = true; it.hp = (int)hpf;
        float shf = Read<float>(ps + o.shield);
        it.shOk = std::isfinite(shf) && shf >= 0.f && shf <= 250.f;
        it.sh = it.shOk ? (int)shf : 0;
        it.dbno = Read<uint8_t>(pawn + O::bIsDBNO) != 0;
        it.bot = bot;
        float lr = Read<float>(mesh + O::LastRender);
        it.vis = (worldSec > 0.0 && std::isfinite(lr) && (worldSec - lr) < 0.06f);
        if (g_cfg.names) GetName(ps, o.playerName, it.name, sizeof(it.name));
        out.push_back(it);
    }

    if (!out.empty()) { g_rtOk++; g_rtKo = 0; if (g_rtOk > 20) g_rt = RT_OK; }
    else if (g_rtOk > 0) { g_rtKo++; g_rtOk--; if (g_rtKo > 80) g_rt = RT_KO; }

    flush();
}

// ============================================================
//  Aimbot
// ============================================================
static bool GameFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg || !g_pid) return false;
    DWORD p = 0;
    GetWindowThreadProcessId(fg, &p);
    return p == g_pid;
}

static void AimStep() {
    if (!g_cfg.aim || !GameFocused() || g_panel) return;
    if (!(GetAsyncKeyState(g_cfg.aimKey) & 0x8000)) return;

    std::vector<Item> items;
    { std::lock_guard<std::mutex> lk(g_mtx); items = g_items; }
    if (items.empty()) return;

    const float cx = g_w * 0.5f, cy = g_h * 0.5f;
    const Item* best = nullptr;
    float bestD = g_cfg.aimFov;

    for (const Item& it : items) {
        if (it.dist > g_cfg.aimMaxDist) continue;
        if (g_cfg.visCheck && !it.vis) continue;
        float tx = it.hx, ty = it.hy;
        if (g_cfg.aimBone == 1) { tx = it.nx; ty = it.ny; }
        else if (g_cfg.aimBone == 2) { tx = it.cx; ty = it.cy; }
        float d = sqrtf((tx - cx) * (tx - cx) + (ty - cy) * (ty - cy));
        if (d < bestD) { bestD = d; best = &it; }
    }
    if (!best) return;

    float tx = best->hx, ty = best->hy;
    if (g_cfg.aimBone == 1) { tx = best->nx; ty = best->ny; }
    else if (g_cfg.aimBone == 2) { tx = best->cx; ty = best->cy; }

    float dx = Clampf((tx - cx) / g_cfg.aimSmooth, -90.f, 90.f);
    float dy = Clampf((ty - cy) / g_cfg.aimSmooth, -90.f, 90.f);
    if (g_cfg.humanize) {
        dx += ((rand() % 100) / 100.f - 0.5f) * 0.8f;
        dy += ((rand() % 100) / 100.f - 0.5f) * 0.8f;
    }
    if (fabs(dx) < 0.35f && fabs(dy) < 0.35f) return;

    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = (LONG)dx;
    in.mi.dy = (LONG)dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(INPUT));
}

// ============================================================
//  GDI+ helpers
// ============================================================
static HDC     g_memdc = nullptr;
static HBITMAP g_bmp = nullptr;
static HGDIOBJ g_old = nullptr;
static void*   g_bits = nullptr;
static HWND    g_ovl = nullptr;

static Font* g_fUi = nullptr;
static Font* g_fSm = nullptr;
static Font* g_fMono = nullptr;
static Font* g_fBig = nullptr;
static Font* g_fHuge = nullptr;

static Font* MkFont(float sz, int style, const wchar_t* fam) {
    Font* f = new Font(fam, sz, style, UnitPixel);
    if (f->GetLastStatus() != Ok) { delete f; f = new Font(L"Verdana", sz, style, UnitPixel); }
    return f;
}

static StringFormat* FmtFor(int align) {
    static StringFormat l, c, r;
    static bool init = false;
    if (!init) {
        c.SetAlignment(StringAlignmentCenter); c.SetLineAlignment(StringAlignmentCenter);
        r.SetAlignment(StringAlignmentFar);    r.SetLineAlignment(StringAlignmentCenter);
        l.SetAlignment(StringAlignmentNear);   l.SetLineAlignment(StringAlignmentCenter);
        init = true;
    }
    return align == 1 ? &c : (align == 2 ? &r : &l);
}

static void Txt(Graphics& g, const wchar_t* s, Font* f, RectF rc, Color c, int align = 0, bool sh = true) {
    if (sh) {
        SolidBrush b(Color(170, 0, 0, 0));
        RectF r2(rc.X + 1, rc.Y + 1, rc.Width, rc.Height);
        g.DrawString(s, -1, f, r2, FmtFor(align), &b);
    }
    SolidBrush b(c);
    g.DrawString(s, -1, f, rc, FmtFor(align), &b);
}

static void RoundPath(GraphicsPath& p, RectF r, float rad) {
    float d = rad * 2.f;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    if (d < 1.f) d = 1.f;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

static void FillRound(Graphics& g, RectF r, float rad, Color c) {
    if (c.GetA() == 0) return;
    GraphicsPath p; RoundPath(p, r, rad);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

static void StrokeRound(Graphics& g, RectF r, float rad, Color c, float w = 1.f) {
    if (c.GetA() == 0) return;
    GraphicsPath p; RoundPath(p, r, rad);
    Pen pen(c, w);
    g.DrawPath(&pen, &p);
}

static void Bubble(Graphics& g, float cx, float cy, float r, Color c) {
    SolidBrush b(c);
    g.FillEllipse(&b, cx - r, cy - r, r * 2.f, r * 2.f);
}

static void Glow(Graphics& g, RectF r, float rad, Color c, int layers) {
    for (int i = layers; i >= 1; i--) {
        RectF e(r.X - i * 2.f, r.Y - i * 2.f, r.Width + i * 4.f, r.Height + i * 4.f);
        StrokeRound(g, e, rad + i * 2.f, Color((BYTE)(26 / i), c.GetR(), c.GetG(), c.GetB()), 1.f);
    }
}

static void SetCursorVisible(bool on) {
    if (on) { while (ShowCursor(TRUE) < 0) {} }
    else    { while (ShowCursor(FALSE) >= 0) {} }
}

static void ClickThrough(bool on);

// ============================================================
//  Etat UI
// ============================================================
enum { TAB_VIS = 0, TAB_AIM, TAB_SYS, TAB_INF, TAB_COUNT };

static int   g_tab = 0;
static float g_open = 0.f;
static float g_tabSlide = 0.f;
static float g_panelX = 0, g_panelY = 0;
static bool  g_drag = false;
static float g_dragDX = 0, g_dragDY = 0;
static bool  g_keyNow[256] = {}, g_keyPrev[256] = {};
static float g_hover[64] = {};
static float g_tog[64] = {};
static int   g_hitIdx[64] = {};
static int   g_hitW[64] = {};
static RECT  g_hits[64];
static int   g_hitCount = 0;
static RECT  g_closeR{};
static int   g_fps = 0;
static float g_fpsAcc = 0.f;
static int   g_frames = 0;

struct Toast { wchar_t msg[96]; float t; };
static Toast g_toasts[4];
static int   g_toastN = 0;

static void Toast(const wchar_t* m) {
    if (g_toastN < 4) {
        wcscpy_s(g_toasts[g_toastN].msg, m);
        g_toasts[g_toastN].t = 0.f;
        g_toastN++;
    }
}

#define PAN_W 620.f
#define PAN_H 566.f
#define RAIL_W 148.f

enum { W_TOG, W_SLIDER, W_BTN, W_KEY, W_LBL, W_HDR, W_SEP, W_CYCLE };
struct W {
    int t; const wchar_t* label; bool* b; float* f; float mn, mx;
    int* key; void (*act)(); const wchar_t** cyc; int* cycIdx; int cycN;
};

static void ActRescan();
static void ActCopyHwid();
static void ActClose();
static void ActReattach();
static void ActDiag();

static const wchar_t* kBoxNames[]  = { L"Bulles", L"Pilule", L"Plein" };
static const wchar_t* kBoneNames[] = { L"Tete", L"Cou", L"Poitrine" };

static W g_vis[] = {
    { W_HDR, L"AFFICHAGE", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"ESP actif", &g_cfg.esp, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_CYCLE, L"Style de boite", nullptr, nullptr, 0, 0, nullptr, nullptr, kBoxNames, &g_cfg.boxStyle, 3 },
    { W_TOG, L"Noms", &g_cfg.names, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Distance", &g_cfg.dist, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Barres vie/bouclier", &g_cfg.bars, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Squelette", &g_cfg.skeleton, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Marqueur a terre", &g_cfg.dbno, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Ligne de visee", &g_cfg.snap, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Point tete", &g_cfg.dot, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Ignorer les coequipiers", &g_cfg.team, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Afficher les bots", &g_cfg.bots, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Couleur selon distance", &g_cfg.colorDist, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"ESP arc-en-ciel", &g_cfg.rainbowEsp, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SLIDER, L"Portee max", nullptr, &g_cfg.maxDist, 50.f, 900.f, nullptr, nullptr, nullptr, nullptr, 0 },
};

static W g_aim[] = {
    { W_HDR, L"AIMBOT", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Aimbot actif", &g_cfg.aim, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_KEY, L"Touche de visee", nullptr, nullptr, 0, 0, &g_cfg.aimKey, nullptr, nullptr, nullptr, 0 },
    { W_CYCLE, L"Os vise", nullptr, nullptr, 0, 0, nullptr, nullptr, kBoneNames, &g_cfg.aimBone, 3 },
    { W_SLIDER, L"Champ (FOV)", nullptr, &g_cfg.aimFov, 10.f, 400.f, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SLIDER, L"Lissage", nullptr, &g_cfg.aimSmooth, 1.f, 20.f, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SLIDER, L"Distance max", nullptr, &g_cfg.aimMaxDist, 20.f, 600.f, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Uniquement visibles", &g_cfg.visCheck, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Mouvement humain", &g_cfg.humanize, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
};

static W g_sys[] = {
    { W_HDR, L"SYSTEME", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_KEY, L"Touche du menu", nullptr, nullptr, 0, 0, &g_cfg.keyMenu, nullptr, nullptr, nullptr, 0 },
    { W_KEY, L"Touche panic", nullptr, nullptr, 0, 0, &g_cfg.keyPanic, nullptr, nullptr, nullptr, 0 },
    { W_SLIDER, L"Limite FPS (0 = libre)", nullptr, &g_cfg.fpsCap, 0.f, 240.f, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Interface arc-en-ciel", &g_cfg.rainbowUi, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Resolution auto des offsets", &g_cfg.autoResolve, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Forcer l'affichage", &g_force, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_TOG, L"Debug", &g_cfg.debug, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_BTN, L"Reattacher au jeu", nullptr, nullptr, 0, 0, nullptr, &ActReattach, nullptr, nullptr, 0 },
    { W_BTN, L"Diagnostic complet", nullptr, nullptr, 0, 0, nullptr, &ActDiag, nullptr, nullptr, 0 },
    { W_BTN, L"Relancer la resolution", nullptr, nullptr, 0, 0, nullptr, &ActRescan, nullptr, nullptr, 0 },
    { W_BTN, L"Fermer", nullptr, nullptr, 0, 0, nullptr, &ActClose, nullptr, nullptr, 0 },
};

static W g_inf[] = {
    { W_HDR, L"INFORMATIONS", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Daker ESP v2.5", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Externe, lecture seule, sans driver", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Build cible", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"43.11", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Identifiant machine", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_BTN, L"Copier l'identifiant", nullptr, nullptr, 0, 0, nullptr, &ActCopyHwid, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Joue en fenetre sans bordure pour", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"que l'overlay reste visible.", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_SEP, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"sedebug non : active le privilege", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
    { W_LBL, L"Déboguer des programmes (secpol.msc).", nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr, 0 },
};

static W* TabsOf(int i, int& n) {
    switch (i) {
    case TAB_VIS: n = (int)(sizeof(g_vis) / sizeof(W)); return g_vis;
    case TAB_AIM: n = (int)(sizeof(g_aim) / sizeof(W)); return g_aim;
    case TAB_SYS: n = (int)(sizeof(g_sys) / sizeof(W)); return g_sys;
    default:      n = (int)(sizeof(g_inf) / sizeof(W)); return g_inf;
    }
}

static void ActRescan() { RequestResolve(true); Toast(L"Resolution relancee"); }
static void ActReattach() { g_forceAttach = true; Toast(L"Reattachement immediat"); }
static void ActDiag() {
    if (g_diagBusy) return;
    g_diagBusy = true;
    g_diagDone = false;
    HANDLE t = CreateThread(nullptr, 0, DiagThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    Toast(L"Diagnostic en cours");
}

static void ActCopyHwid() {
    if (!OpenClipboard(g_ovl)) return;
    EmptyClipboard();
    size_t n = strlen(g_hwidStr) + 1;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (h) {
        void* p = GlobalLock(h);
        if (p) { memcpy(p, g_hwidStr, n); GlobalUnlock(h); SetClipboardData(CF_TEXT, h); }
    }
    CloseClipboard();
    Toast(L"Identifiant copie");
}

static void ActClose() { PostMessageW(g_ovl, WM_CLOSE, 0, 0); }

// ============================================================
//  Rendu ESP
// ============================================================
static void DrawESP(Graphics& g) {
    std::vector<Item> items;
    { std::lock_guard<std::mutex> lk(g_mtx); items = g_items; }

    int idx = 0;
    for (const Item& it : items) {
        Color c = Col(255, 226, 230, 236);
        if (it.dbno && g_cfg.dbno) c = Col(255, 255, 205, 0);
        else if (g_cfg.rainbowEsp) c = Hsv((float)(idx * 34) + g_pulse * 55.f, 0.82f, 1.f, 255);
        else if (g_cfg.colorDist) {
            if (it.dist < 100) c = Col(255, 255, 82, 82);
            else if (it.dist < 250) c = Col(255, 255, 168, 74);
            else c = Col(255, 214, 218, 224);
        }
        idx++;

        if (g_cfg.snap) {
            Pen p(Fade(c, 0.55f), 1.f);
            g.DrawLine(&p, (REAL)g_w / 2.f, (REAL)g_h - 2.f, it.hx, it.y2);
        }

        RectF box(it.x1, it.y1, it.x2 - it.x1, it.y2 - it.y1);
        if (box.Width < 2 || box.Height < 2) continue;

        if (g_cfg.boxStyle == 2) {
            FillRound(g, box, 8.f, Fade(c, 0.10f));
            StrokeRound(g, box, 8.f, Fade(c, 0.85f), 1.2f);
        } else if (g_cfg.boxStyle == 1) {
            StrokeRound(g, box, box.Width * 0.5f, c, 1.5f);
        } else {
            Bubble(g, box.X, box.Y, 2.6f, c);
            Bubble(g, box.X + box.Width, box.Y, 2.6f, c);
            Bubble(g, box.X, box.Y + box.Height, 2.6f, c);
            Bubble(g, box.X + box.Width, box.Y + box.Height, 2.6f, c);
            Pen p(Fade(c, 0.75f), 1.f);
            g.DrawLine(&p, box.X, box.Y + 6.f, box.X, box.Y + box.Height - 6.f);
            g.DrawLine(&p, box.X + box.Width, box.Y + 6.f, box.X + box.Width, box.Y + box.Height - 6.f);
        }

        if (g_cfg.bars) {
            auto bar = [&](float x, float frac, Color bc) {
                frac = Clampf(frac, 0.f, 1.f);
                FillRound(g, RectF(x, box.Y, 4.f, box.Height), 2.f, Col(140, 20, 20, 24));
                FillRound(g, RectF(x, box.Y + box.Height * (1.f - frac), 4.f, box.Height * frac), 2.f, bc);
            };
            if (it.hpOk)
                bar(box.X - 7.f, it.hp / 100.f,
                    it.hp > 60 ? Col(255, 80, 230, 90) : (it.hp > 30 ? Col(255, 255, 180, 50) : Col(255, 255, 70, 70)));
            if (it.shOk && it.sh > 0) bar(box.X - 13.f, it.sh / 100.f, Col(255, 70, 190, 255));
        }

        if (g_cfg.dot) Bubble(g, it.hx, it.hy, 2.8f, c);

        if (g_cfg.names && it.name[0]) {
            wchar_t tmp[32] = {};
            MultiByteToWideChar(CP_ACP, 0, it.name, -1, tmp, 31);
            Txt(g, tmp, g_fSm, RectF(it.hx - 120.f, box.Y - 18.f, 240.f, 15.f), c, 1);
        }
        if (g_cfg.dist) {
            wchar_t wb[24];
            swprintf_s(wb, L"[%.0fm]", it.dist);
            Txt(g, wb, g_fSm, RectF(it.hx - 60.f, box.Y + box.Height + 1.f, 120.f, 15.f), c, 1);
        }
    }
}

static void DrawSkeleton(Graphics& g) {
    static const int chain[][2] = {
        {110,66},{66,6},{6,2},{2,74},{74,75},{75,76},
        {2,81},{81,82},{82,83},{6,9},{9,10},{10,11},{6,38},{38,39},{39,40} };

    std::vector<Item> items;
    { std::lock_guard<std::mutex> lk(g_mtx); items = g_items; }

    int idx = 0;
    for (const Item& it : items) {
        Color c = g_cfg.rainbowEsp
                ? Hsv((float)(idx * 34) + g_pulse * 55.f, 0.7f, 1.f, 205)
                : Col(200, 90, 220, 200);
        idx++;
        Pen p(c, 1.1f);
        for (auto& ch : chain) {
            auto px = [&](int b, float& x, float& y) -> bool {
                if (b == 110) { x = it.hx; y = it.hy; return true; }
                if (b == 66)  { x = it.nx; y = it.ny; return true; }
                if (b == 6)   { x = it.cx; y = it.cy; return true; }
                x = it.cx; y = it.cy; return false;
            };
            float ax, ay, bx, by;
            px(ch[0], ax, ay);
            if (!px(ch[1], bx, by)) continue;
            g.DrawLine(&p, ax, ay, bx, by);
            Bubble(g, bx, by, 1.8f, c);
        }
    }
}

// ============================================================
//  Rendu menu
// ============================================================
static void DrawPanel(Graphics& g) {
    const float a = g_open;
    const float px = g_panelX - (1.f - a) * 46.f;
    const float py = g_panelY;
    RectF pan(px, py, PAN_W, PAN_H);
    const Color ac = Acc();

    FillRound(g, RectF(pan.X + 3, pan.Y + 6, pan.Width, pan.Height), 28.f, Col((int)(95 * a), 0, 0, 0));
    FillRound(g, pan, 26.f, Col((int)(247 * a), 13, 14, 18));
    StrokeRound(g, pan, 26.f, Fade(Col(255, ac.GetR(), ac.GetG(), ac.GetB()), 0.55f * a), 1.2f);
    Glow(g, pan, 26.f, Fade(ac, a * (0.22f + 0.10f * sinf(g_pulse))), 3);

    FillRound(g, RectF(pan.X + 10.f, pan.Y + 10.f, pan.Width - 20.f, 44.f), 20.f, Col((int)(255 * a), 20, 21, 27));

    Txt(g, L"DAKER", g_fBig, RectF(pan.X + 26.f, pan.Y + 18.f, 130.f, 28.f), Fade(C_TXT, a));
    Txt(g, L"ESP", g_fBig, RectF(pan.X + 108.f, pan.Y + 18.f, 60.f, 28.f), Fade(ac, a));

    Color stc = !g_attached ? C_RED : (g_worldOk ? (g_lobby ? C_AMBER : C_GREEN) : C_AMBER);
    Bubble(g, pan.X + 158.f, pan.Y + 29.f, 4.f, Fade(stc, a));

    wchar_t stt[96];
    if (!g_attached) {
        if (g_err[0]) MultiByteToWideChar(CP_ACP, 0, g_err, -1, stt, 90);
        else swprintf_s(stt, L"jeu non lu");
    }
    else if (!g_worldOk) swprintf_s(stt, L"lecture...");
    else if (g_lobby) swprintf_s(stt, L"lobby - coupe les coequipiers");
    else swprintf_s(stt, L"en partie - %d joueurs", (int)g_items.size());
    Txt(g, stt, g_fSm, RectF(pan.X + 168.f, pan.Y + 22.f, 250.f, 16.f), Fade(stc, a));

    wchar_t badge[24];
    Color bc = C_DIM;
    if (g_ver == V_OK) { swprintf_s(badge, L"%s", kBuild); bc = C_GREEN; }
    else if (g_ver == V_MISMATCH) { swprintf_s(badge, L"%hs", g_found[0] ? g_found : "?"); bc = C_RED; }
    else { swprintf_s(badge, L"?"); bc = C_AMBER; }
    FillRound(g, RectF(pan.X + PAN_W - 136.f, pan.Y + 21.f, 64.f, 18.f), 9.f,
              Fade(Col(60, bc.GetR(), bc.GetG(), bc.GetB()), a));
    Txt(g, badge, g_fSm, RectF(pan.X + PAN_W - 136.f, pan.Y + 21.f, 64.f, 18.f), Fade(bc, a), 1);

    g_closeR = { (LONG)(pan.X + PAN_W - 40), (LONG)(pan.Y + 20), (LONG)(pan.X + PAN_W - 18), (LONG)(pan.Y + 42) };
    Bubble(g, (g_closeR.left + g_closeR.right) * 0.5f, (g_closeR.top + g_closeR.bottom) * 0.5f, 11.f,
           Col((int)(160 * a), 32, 34, 42));
    Txt(g, L"x", g_fUi, RectF((REAL)g_closeR.left, (REAL)g_closeR.top, 22.f, 22.f), Fade(C_TXT, a), 1);

    const wchar_t* names[TAB_COUNT] = { L"VISUELS", L"AIMBOT", L"SYSTEME", L"INFOS" };
    g_tabSlide = Lerp(g_tabSlide, (float)g_tab, 0.28f);
    FillRound(g, RectF(pan.X + 14.f, pan.Y + 66.f, RAIL_W - 22.f, PAN_H - 104.f), 22.f, Col((int)(170 * a), 18, 19, 24));

    for (int i = 0; i < TAB_COUNT; i++) {
        RectF r(pan.X + 20.f, pan.Y + 74.f + i * 38.f, RAIL_W - 34.f, 32.f);
        float hv = g_hover[50 + i];
        if (i == g_tab) {
            FillRound(g, r, 16.f, Fade(Col(255, ac.GetR(), ac.GetG(), ac.GetB()), 0.20f * a));
            StrokeRound(g, r, 16.f, Fade(ac, 0.65f * a), 1.f);
        } else if (hv > 0.01f) {
            FillRound(g, r, 16.f, Col((int)(20 * hv * a), 255, 255, 255));
        }
        Txt(g, names[i], g_fSm, r, i == g_tab ? Fade(ac, a) : Fade(C_DIM, a), 1);
        if (g_hitCount < 64) {
            g_hits[g_hitCount] = { (LONG)r.X, (LONG)r.Y, (LONG)(r.X + r.Width), (LONG)(r.Y + r.Height) };
            g_hitW[g_hitCount] = 1000 + i;
            g_hitIdx[g_hitCount] = 50 + i;
            g_hitCount++;
        }
    }
    float cy = pan.Y + 74.f + g_tabSlide * 38.f + 6.f;
    Bubble(g, pan.X + 13.f, cy + 10.f, 3.f, Fade(ac, a));

    int n = 0;
    W* ws = TabsOf(g_tab, n);
    float cx0 = pan.X + RAIL_W + 8.f;
    float cy0 = pan.Y + 72.f;

    for (int i = 0; i < n; i++) {
        W& w = ws[i];
        RectF row(cx0, cy0, PAN_W - RAIL_W - 30.f, 24.f);
        float hv = g_hover[i];

        if (w.t == W_HDR) {
            Bubble(g, cx0 + 4.f, cy0 + 10.f, 3.f, Fade(ac, a));
            Txt(g, w.label, g_fSm, RectF(cx0 + 13.f, cy0, row.Width, 22.f), Fade(ac, a));
            cy0 += 22.f;
            continue;
        }
        if (w.t == W_SEP) {
            Pen p(Fade(C_LINE, a), 1.f);
            g.DrawLine(&p, cx0 + 6.f, cy0 + 4.f, cx0 + row.Width - 6.f, cy0 + 4.f);
            cy0 += 14.f;
            continue;
        }
        if (w.t == W_LBL) { Txt(g, w.label, g_fSm, RectF(cx0 + 6.f, cy0, row.Width, 22.f), Fade(C_DIM, a)); cy0 += 18.f; continue; }

        if (hv > 0.01f)
            FillRound(g, RectF(row.X, row.Y - 3.f, row.Width, 24.f), 12.f,
                      Col((int)(16 * hv * a), 255, 255, 255));

        Txt(g, w.label, g_fUi, RectF(cx0 + 10.f, cy0, row.Width - 110.f, 24.f), Fade(C_TXT, a));

        if (w.t == W_TOG) {
            float t = Anim(g_tog[i], *w.b ? 1.f : 0.f, 0.016f, 14.f);
            RectF tr(cx0 + row.Width - 48.f, row.Y + 1.f, 44.f, 22.f);
            FillRound(g, tr, 11.f, Fade(t > 0.02f
                ? Color(255, (BYTE)Lerp(44, ac.GetR(), t), (BYTE)Lerp(48, ac.GetG(), t), (BYTE)Lerp(56, ac.GetB(), t))
                : Col(255, 44, 48, 56), a));
            float kx = Lerp(tr.X + 3.f, tr.X + 25.f, t);
            Bubble(g, kx + 8.f, tr.Y + 11.f, 8.f, Fade(Col(255, 246, 249, 252), a));
        } else if (w.t == W_CYCLE) {
            RectF br(cx0 + row.Width - 100.f, row.Y + 1.f, 96.f, 22.f);
            FillRound(g, br, 11.f, Fade(Col(255, 28, 34, 30), a));
            StrokeRound(g, br, 11.f, Fade(Col(255, ac.GetR(), ac.GetG(), ac.GetB()), 0.45f * a), 1.f);
            Txt(g, w.cyc[*w.cycIdx % w.cycN], g_fSm, br, Fade(ac, a), 1);
        } else if (w.t == W_SLIDER) {
            RectF tr(cx0 + row.Width - 190.f, row.Y + 9.f, 130.f, 6.f);
            float f = (*w.f - w.mn) / (w.mx - w.mn);
            FillRound(g, tr, 3.f, Fade(Col(255, 34, 38, 46), a));
            FillRound(g, RectF(tr.X, tr.Y, tr.Width * f, tr.Height), 3.f, Fade(ac, a));
            Bubble(g, tr.X + tr.Width * f, tr.Y + 3.f, 7.f, Fade(Col(255, 246, 249, 252), a));
            Bubble(g, tr.X + tr.Width * f, tr.Y + 3.f, 3.f, Fade(ac, a));
            wchar_t vb[16];
            swprintf_s(vb, L"%d", (int)*w.f);
            Txt(g, vb, g_fSm, RectF(cx0 + row.Width - 52.f, row.Y, 48.f, 22.f), Fade(C_DIM, a), 2);
        } else if (w.t == W_KEY) {
            bool cap = (g_capture == 1 + i);
            RectF br(cx0 + row.Width - 104.f, row.Y + 1.f, 100.f, 22.f);
            FillRound(g, br, 11.f, cap ? Fade(ac, a) : Fade(Col(255, 30, 32, 40), a));
            wchar_t kn[40] = L"-";
            if (cap) swprintf_s(kn, L"appuie...");
            else {
                UINT sc = MapVirtualKeyW(*w.key, MAPVK_VK_TO_VSC);
                wchar_t tmp[40] = {};
                if (sc && GetKeyNameTextW((LONG)(sc << 16), tmp, 40) && tmp[0]) wcscpy_s(kn, tmp);
                else swprintf_s(kn, L"0x%02X", *w.key);
            }
            Txt(g, kn, g_fSm, br, cap ? Col(255, 10, 12, 14) : Fade(C_TXT, a), 1);
        } else if (w.t == W_BTN) {
            RectF br(cx0 + row.Width - 160.f, row.Y, 156.f, 23.f);
            FillRound(g, br, 12.f, Fade(Col(255, 26, 44, 40), a));
            StrokeRound(g, br, 12.f, Fade(Col(255, ac.GetR(), ac.GetG(), ac.GetB()), 0.6f * a), 1.f);
            Txt(g, w.label, g_fSm, br, Fade(ac, a), 1);
        }

        if (g_hitCount < 64) {
            g_hits[g_hitCount] = { (LONG)row.X, (LONG)row.Y, (LONG)(row.X + row.Width), (LONG)(row.Y + 24.f) };
            g_hitW[g_hitCount] = g_tab * 100 + i;
            g_hitIdx[g_hitCount] = i;
            g_hitCount++;
        }
        cy0 += 30.f;
    }

    RectF fp(pan.X + 16.f, pan.Y + PAN_H - 34.f, PAN_W - 32.f, 24.f);
    FillRound(g, fp, 12.f, Col((int)(120 * a), 18, 19, 24));

    wchar_t foot[160];
    swprintf_s(foot, L"%d FPS   |   %d joueurs   |   %s   |   %d/%d",
               g_fps, (int)g_items.size(), g_cfg.aim ? L"aim on" : L"aim off",
               g_scanCand, g_chainCand);
    Txt(g, foot, g_fSm, RectF(fp.X + 12.f, fp.Y, 420.f, 24.f), Fade(C_DIM, a));

    if (g_capture)
        Txt(g, L"ECHAP annule", g_fSm, RectF(fp.X + fp.Width - 120.f, fp.Y, 108.f, 24.f), Fade(ac, a), 2);
    else
        Txt(g, L"glisser", g_fSm, RectF(fp.X + fp.Width - 120.f, fp.Y, 108.f, 24.f), Fade(Col(255, 80, 84, 96), a), 2);
}

// ============================================================
//  HUD
// ============================================================
static bool Blocked() {
    if (g_force) return false;
    if (g_worldOk) return false;
    if (g_autoState == 6) return true;
    return false;
}

static void DrawChip(Graphics& g) {
    if (g_attached && g_worldOk) return;

    wchar_t buf[128];
    const wchar_t* msg = nullptr;
    Color bgc = Col(255, 26, 27, 33), fgc = C_DIM;

    if (!g_attached) {
        if (g_err[0]) {
            wchar_t e[96] = {};
            MultiByteToWideChar(CP_ACP, 0, g_err, -1, e, 90);
            if (g_elevated) swprintf_s(buf, L"%s", e);
            else swprintf_s(buf, L"%s - relance en admin", e);
            msg = buf;
        }
        else msg = L"en attente du jeu...";
    } else {
        msg = L"lecture memoire en cours...";
        bgc = Col(255, 110, 84, 22); fgc = Col(255, 255, 240, 210);
    }

    float w = 34.f + 7.4f * (float)wcslen(msg);
    RectF r((g_w - w) / 2.f, 14.f, w, 26.f);
    FillRound(g, r, 13.f, bgc);
    Bubble(g, r.X + 13.f, r.Y + 13.f, 3.5f, fgc);
    Txt(g, msg, g_fSm, RectF(r.X + 22.f, r.Y, r.Width - 30.f, 26.f), fgc, 0);
}

static void DrawDebug(Graphics& g) {
    float x = 18.f, y = 96.f;
    RectF r(x - 8, y - 8, 470, 450);
    FillRound(g, r, 18.f, Col(235, 10, 11, 14));
    StrokeRound(g, r, 18.f, C_LINE);

    wchar_t b[160];
    auto line = [&](Color c, const wchar_t* f, ...) {
        va_list ap; va_start(ap, f);
        vswprintf(b, 160, f, ap);
        va_end(ap);
        Txt(g, b, g_fMono, RectF(x, y, 460, 15), c);
        y += 15.f;
    };
    line(Acc(), L"DEBUG");
    line(g_attached ? C_GREEN : C_RED, L"attache %s", g_attached ? L"oui" : L"non");
    line(C_DIM, L"pid %lu   essais %d", (unsigned long)g_pid, g_tries);
    line(C_DIM, L"base %p", (void*)g_base);
    line(g_elevated ? C_GREEN : C_RED, L"admin %s", g_elevated ? L"oui" : L"non");
    line(g_seDebug ? C_GREEN : C_RED, L"sedebug %s", g_seDebug ? L"oui" : L"non");
    line(g_protSt == 0 && !g_prot[0] ? C_DIM : C_AMBER,
         L"prot %02X%02X  st 0x%lX", g_prot[1], g_prot[0], (unsigned long)g_protSt);
    {
        wchar_t src[24] = L"-";
        if (g_srcMod[0]) MultiByteToWideChar(CP_ACP, 0, g_srcMod, -1, src, 24);
        line(C_DIM, L"base via %s", src);
    }
    line(C_DIM, L"proc vus %d  th %lu  en %lu  qsi %lu",
         g_seenProc, (unsigned long)g_snapErr, (unsigned long)g_enumErr, (unsigned long)g_qsiErr);
    {
        wchar_t ew[96] = L"-";
        if (g_err[0]) MultiByteToWideChar(CP_ACP, 0, g_err, -1, ew, 90);
        line(C_AMBER, L"err %s", ew);
    }
    line(g_readSt == 0 ? C_GREEN : C_RED, L"lecture %s",
         g_readSt == 0 ? L"ok" : (g_readSt == -1 ? L"?" : L"refusee"));
    line(g_autoState == 5 ? C_GREEN : C_DIM, L"auto %d cand %d chaine %d", g_autoState, g_scanCand, g_chainCand);
    line(C_DIM, L"world %p", (void*)g_worldDbg);
    line(C_DIM, L"fails %d", g_fail);
    line(g_fps >= 55 ? C_GREEN : C_AMBER, L"fps %d", g_fps);
    line(C_DIM, L"items %d", (int)g_items.size());

    if (g_diagBusy && !g_diagDone) line(C_AMBER, L"diagnostic en cours...");
    if (g_diagDone) {
        line(Acc(), L"DIAGNOSTIC (f/m/a = ouverture)");
        for (int i = 0; i < g_diagN; i++) {
            DiagRow& d = g_diag[i];
            Color dc = (d.eFull == 0 || d.eMin == 0 || d.eAll == 0) ? C_GREEN : C_RED;
            line(dc, L"pid %lu  f%lu m%lu a%lu  mod %d  rd %ld",
                 (unsigned long)d.pid, (unsigned long)d.eFull, (unsigned long)d.eMin,
                 (unsigned long)d.eAll, d.mods, (long)d.eRead);
            line(C_DIM, L"  ps %p  th %p  sc %p", (void*)d.psapi, (void*)d.toolhelp, (void*)d.scan);
            wchar_t pp[56] = L"  (chemin vide)";
            if (d.path[0]) { wcscpy_s(pp, L"  "); wcsncat_s(pp, d.path, 50); }
            line(C_DIM, L"%s", pp);
        }
        if (!g_diagN) line(C_RED, L"aucun processus candidat");
    }
}

// ============================================================
//  Boucle
// ============================================================
static void Frame() {
    static double last = 0;
    double now = NowSec();
    float dt = (float)(now - last);
    if (dt <= 0 || dt > 0.25f) dt = 0.016f;
    last = now;

    g_pulse += dt * 2.2f;
    g_frames++;
    g_fpsAcc += dt;
    if (g_fpsAcc >= 0.5f) { g_fps = (int)(g_frames / g_fpsAcc); g_frames = 0; g_fpsAcc = 0.f; }

    memcpy(g_keyPrev, g_keyNow, sizeof(g_keyNow));
    for (int vk = 1; vk < 256; vk++) g_keyNow[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
    auto hit = [](int vk) { return g_keyNow[vk] && !g_keyPrev[vk]; };

    if (GameFocused()) g_gameHwnd = GetForegroundWindow();

    if (g_capture) {
        for (int vk = 1; vk < 256; vk++) {
            if (!hit(vk)) continue;
            if (vk == VK_ESCAPE) { g_capture = false; break; }
            if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) continue;
            int n = 0; W* ws = TabsOf(g_tab, n);
            for (int i = 0; i < n; i++)
                if (ws[i].t == W_KEY && g_capture == 1 + i && ws[i].key) *ws[i].key = vk;
            g_capture = false;
            CfgSave();
            break;
        }
    } else {
        if (hit(g_cfg.keyMenu)) {
            g_panel = !g_panel;
            if (g_panel) {
                g_panelX = Clampf(g_panelX, 0.f, (float)g_w - PAN_W);
                g_panelY = Clampf(g_panelY, 0.f, (float)g_h - PAN_H);
                ClickThrough(false);
                SetCursorVisible(true);
                SetForegroundWindow(g_ovl);
            } else {
                ClickThrough(true);
                SetCursorVisible(false);
                if (g_gameHwnd) SetForegroundWindow(g_gameHwnd);
            }
        }
        if (g_panel && hit(VK_ESCAPE)) {
            g_panel = false;
            ClickThrough(true);
            SetCursorVisible(false);
            if (g_gameHwnd) SetForegroundWindow(g_gameHwnd);
        }
        if (hit(g_cfg.keyPanic)) { g_run = false; PostQuitMessage(0); return; }
    }
    Anim(g_open, g_panel ? 1.f : 0.f, dt, 13.f);

    static double acc = 0;
    acc += dt;
    if (g_cfg.fpsCap > 0 && acc < 1.0 / g_cfg.fpsCap) return;
    acc = 0;

    Tick();
    AimStep();

    POINT mp{}; GetCursorPos(&mp);
    ScreenToClient(g_ovl, &mp);
    for (int i = 0; i < g_hitCount; i++) {
        bool in = mp.x >= g_hits[i].left && mp.x <= g_hits[i].right &&
                  mp.y >= g_hits[i].top && mp.y <= g_hits[i].bottom;
        Anim(g_hover[g_hitIdx[i]], in ? 1.f : 0.f, dt, 16.f);
    }

    if (g_dragSlider >= 0 && g_panel) {
        int n = 0; W* ws = TabsOf(g_tab, n);
        if (g_dragSlider < n && ws[g_dragSlider].t == W_SLIDER) {
            float cx0 = g_panelX + RAIL_W + 8.f;
            float tx = cx0 + (PAN_W - RAIL_W - 30.f) - 190.f;
            float f = Clampf((mp.x - tx) / 130.f, 0.f, 1.f);
            *ws[g_dragSlider].f = ws[g_dragSlider].mn + f * (ws[g_dragSlider].mx - ws[g_dragSlider].mn);
        }
    }
    if (g_dragSlider >= 0 && !g_keyNow[VK_LBUTTON]) { g_dragSlider = -1; CfgSave(); }
}

static void Draw() {
    if (!g_memdc) return;
    HDC wdc = GetDC(g_ovl);

    RECT full{ 0, 0, g_w, g_h };
    HBRUSH blk = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(g_memdc, &full, blk);
    DeleteObject(blk);

    {
        Graphics g(g_memdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g_hitCount = 0;

        if (g_cfg.esp && g_attached && !Blocked()) {
            DrawESP(g);
            if (g_cfg.skeleton) DrawSkeleton(g);
        }
        if (g_cfg.aim && !g_panel && GameFocused()) {
            Pen p(Fade(Acc(), 0.30f), 1.2f);
            g.DrawEllipse(&p, g_w / 2.f - g_cfg.aimFov, g_h / 2.f - g_cfg.aimFov,
                          g_cfg.aimFov * 2.f, g_cfg.aimFov * 2.f);
        }
        if (!g_panel) DrawChip(g);
        if (g_cfg.debug) DrawDebug(g);
        if (g_open > 0.01f) DrawPanel(g);

        for (int i = 0; i < g_toastN; i++) {
            g_toasts[i].t += 0.016f;
            float t = g_toasts[i].t;
            float al = t < 0.15f ? t / 0.15f : (t > 1.9f ? Clampf((2.3f - t) / 0.4f, 0, 1) : 1.f);
            RectF r(g_w / 2.f - 110.f, 54.f + i * 32.f - (1 - al) * 8.f, 220.f, 26.f);
            FillRound(g, r, 13.f, Col((int)(220 * al), 22, 24, 30));
            Txt(g, g_toasts[i].msg, g_fSm, r, Fade(C_TXT, al), 1);
        }
        for (int i = g_toastN - 1; i >= 0; i--) {
            if (g_toasts[i].t > 2.3f) {
                for (int j = i; j < g_toastN - 1; j++) g_toasts[j] = g_toasts[j + 1];
                g_toastN--;
            }
        }
    }

    BitBlt(wdc, 0, 0, g_w, g_h, g_memdc, 0, 0, SRCCOPY);
    ReleaseDC(g_ovl, wdc);
}

static void Backbuffer() {
    if (g_memdc) { SelectObject(g_memdc, g_old); DeleteObject(g_bmp); DeleteDC(g_memdc); g_memdc = nullptr; }
    g_w = GetSystemMetrics(SM_CXSCREEN);
    g_h = GetSystemMetrics(SM_CYSCREEN);
    HDC sc = GetDC(nullptr);
    g_memdc = CreateCompatibleDC(sc);
    ReleaseDC(nullptr, sc);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = g_w;
    bi.bmiHeader.biHeight = -g_h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_bmp = CreateDIBSection(g_memdc, &bi, DIB_RGB_COLORS, &g_bits, nullptr, 0);
    g_old = SelectObject(g_memdc, g_bmp);
}

static void ClickThrough(bool on) {
    LONG_PTR ex = GetWindowLongPtrW(g_ovl, GWL_EXSTYLE);
    if (on) ex |= WS_EX_TRANSPARENT; else ex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_ovl, GWL_EXSTYLE, ex);
    SetWindowPos(g_ovl, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SetLayeredWindowAttributes(g_ovl, RGB(0, 0, 0), 0, LWA_COLORKEY);
}

static LRESULT CALLBACK OvlProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TIMER:
        if (w == 1 && g_run) { Frame(); Draw(); }
        return 0;
    case WM_CLOSE:
        g_run = false;
        PostQuitMessage(0);
        return 0;
    case WM_LBUTTONDOWN: {
        if (!g_panel || g_capture) return 0;
        POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        if (PtInRect(&g_closeR, pt)) {
            g_panel = false;
            ClickThrough(true);
            SetCursorVisible(false);
            if (g_gameHwnd) SetForegroundWindow(g_gameHwnd);
            return 0;
        }
        RECT hdr{ (LONG)g_panelX, (LONG)g_panelY, (LONG)(g_panelX + PAN_W), (LONG)(g_panelY + 56) };
        if (PtInRect(&hdr, pt)) {
            g_drag = true;
            g_dragDX = pt.x - g_panelX;
            g_dragDY = pt.y - g_panelY;
            return 0;
        }
        for (int i = 0; i < g_hitCount; i++) {
            if (!PtInRect(&g_hits[i], pt)) continue;
            int id = g_hitW[i];
            if (id >= 1000) { g_tab = id - 1000; g_capture = false; return 0; }
            int n = 0; W* ws = TabsOf(g_tab, n);
            int wi = id % 100;
            if (wi >= n) return 0;
            W& wd = ws[wi];
            switch (wd.t) {
            case W_TOG: if (wd.b) { *wd.b = !*wd.b; CfgSave(); } break;
            case W_CYCLE: if (wd.cycIdx) { *wd.cycIdx = (*wd.cycIdx + 1) % wd.cycN; CfgSave(); } break;
            case W_KEY: g_capture = 1 + wi; break;
            case W_BTN: if (wd.act) wd.act(); break;
            case W_SLIDER: g_dragSlider = wi; break;
            }
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_drag) {
            POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            g_panelX = Clampf((float)(pt.x - g_dragDX), 0.f, (float)g_w - PAN_W);
            g_panelY = Clampf((float)(pt.y - g_dragDY), 0.f, (float)g_h - PAN_H);
        }
        return 0;
    case WM_LBUTTONUP:
        g_drag = false;
        return 0;
    case WM_KEYDOWN:
        if (g_capture) {
            if (w == VK_ESCAPE) { g_capture = false; return 0; }
            int n = 0; W* ws = TabsOf(g_tab, n);
            for (int i = 0; i < n; i++)
                if (ws[i].t == W_KEY && g_capture == 1 + i && ws[i].key) *ws[i].key = (int)w;
            g_capture = false;
            CfgSave();
        }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ============================================================
//  Launcher
// ============================================================
#define LC_W 780
#define LC_H 480

static HWND  g_lc = nullptr;
static bool  g_lcDrag = false;
static int   g_lcDX = 0, g_lcDY = 0;
static std::wstring g_input;
static int   g_lcState = 0;
static float g_lcAnim = 0.f, g_lcOk = 0.f, g_lcErr = 0.f;
static wchar_t g_lcMsg[160] = L"";
static bool  g_lcFocus = false;
static double g_lcT = 0, g_lcCheck = 0;

struct Part { float x, y, vx, vy, r, a; };
static Part  g_parts[70];
static HDC   g_lcDc = nullptr;
static HBITMAP g_lcBmp = nullptr;
static HGDIOBJ g_lcOld = nullptr;
static void* g_lcBits = nullptr;

static void StartSession();

static void LcBackbuffer() {
    if (g_lcDc) { SelectObject(g_lcDc, g_lcOld); DeleteObject(g_lcBmp); DeleteDC(g_lcDc); g_lcDc = nullptr; }
    HDC sc = GetDC(nullptr);
    g_lcDc = CreateCompatibleDC(sc);
    ReleaseDC(nullptr, sc);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = LC_W;
    bi.bmiHeader.biHeight = -LC_H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_lcBmp = CreateDIBSection(g_lcDc, &bi, DIB_RGB_COLORS, &g_lcBits, nullptr, 0);
    g_lcOld = SelectObject(g_lcDc, g_lcBmp);
}

static void LcInitParts() {
    for (auto& p : g_parts) {
        p.x = (float)(rand() % LC_W);
        p.y = (float)(rand() % LC_H);
        p.vx = ((rand() % 100) / 100.f - 0.5f) * 8.f;
        p.vy = -6.f - (rand() % 100) / 100.f * 14.f;
        p.r = 0.9f + (rand() % 100) / 100.f * 2.4f;
        p.a = 0.08f + (rand() % 100) / 100.f * 0.28f;
    }
}

static void LcDraw(HDC dc) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    const Color ac = AccAt((float)g_lcT * 1.6f);

    FillRound(g, RectF(0, 0, (REAL)LC_W, (REAL)LC_H), 30.f, Col(255, 11, 12, 15));

    float glowX = 120.f + sinf((float)g_lcT * 0.6f) * 46.f;
    for (int i = 0; i < 10; i++) {
        float rr = 210.f - i * 17.f;
        Bubble(g, glowX, 60.f, rr, Col(9, ac.GetR(), ac.GetG(), ac.GetB()));
    }
    for (int i = 0; i < 7; i++) {
        float rr = 170.f - i * 18.f;
        Bubble(g, LC_W - 80.f, LC_H - 40.f, rr, Col(8, 90, 140, 255));
    }

    for (auto& p : g_parts) Bubble(g, p.x, p.y, p.r, Col((int)(p.a * 255 * g_lcAnim), 200, 235, 225));

    StrokeRound(g, RectF(0.5f, 0.5f, LC_W - 1.f, LC_H - 1.f), 30.f, Fade(ac, 0.35f * g_lcAnim), 1.2f);

    Txt(g, L"DAKER", g_fHuge, RectF(48, 46, 400, 54), Fade(C_TXT, g_lcAnim));
    Txt(g, L"ESP", g_fHuge, RectF(300, 46, 120, 54), Fade(ac, g_lcAnim));
    Txt(g, L"externe  -  lecture seule  -  sans injection", g_fSm, RectF(50, 102, 460, 18), Fade(C_DIM, g_lcAnim));

    Pen ul(Fade(ac, g_lcAnim * 0.8f), 2.5f);
        g.DrawLine(&ul, 50.f, 126.f, 50.f + 62.f + 22.f * sinf((float)g_lcT * 2.f), 126.f);

    RectF field(48, 154, 470, 50);
    FillRound(g, field, 25.f, Col(255, 18, 20, 26));
    StrokeRound(g, field, 25.f, g_lcFocus ? Fade(ac, g_lcAnim) : Col(255, 40, 44, 54), 1.4f);
    Glow(g, field, 25.f, Fade(ac, g_lcAnim * (g_lcFocus ? 0.45f : 0.12f)), 4);

    if (g_input.empty()) {
        Txt(g, L"VEN-XXXXX-XXXXX-XXXXX-XXXXX", g_fUi, RectF(70, 154, 420, 50), Fade(Col(255, 80, 86, 98), g_lcAnim));
    } else {
        Txt(g, g_input.c_str(), g_fMono, RectF(70, 154, 420, 50), Fade(C_TXT, g_lcAnim));
    }
    if (g_lcFocus && fmod(g_lcT, 1.0) < 0.5) {
        float cw = 0.f;
        if (!g_input.empty()) {
            RectF mm;
            g.MeasureString(g_input.c_str(), -1, g_fMono, RectF(0, 0, 4000, 40), &mm);
            cw = mm.Width;
        }
        Bubble(g, 70.f + cw + 4.f, 179.f, 1.4f, Fade(ac, g_lcAnim));
    }

    bool ready = g_input.size() >= 20 && g_lcState != 1 && g_lcState != 2;
    RectF b1(48, 220, 310, 48);
    FillRound(g, b1, 24.f, ready ? Fade(ac, g_lcAnim) : Col(255, 28, 31, 38));
    Txt(g, g_lcState == 1 ? L"VERIFICATION..." : L"ACTIVER", g_fUi, b1,
        ready ? Col(255, 8, 10, 12) : Fade(C_DIM, g_lcAnim), 1);

    RectF b2(366, 220, 152, 48);
    FillRound(g, b2, 24.f, Col(255, 20, 22, 28));
    StrokeRound(g, b2, 24.f, Col(255, 42, 46, 56));
    Txt(g, L"Essai 2 h", g_fUi, b2, Fade(C_TXT, g_lcAnim), 1);

    if (g_lcState == 1) {
        Pen sp(Fade(ac, g_lcAnim), 2.8f);
        g.DrawArc(&sp, 396.f, 282.f, 26.f, 26.f, (float)g_lcT * 420.f, 240.f);
    }
    if (g_lcMsg[0]) {
        Color mc = g_lcState == 3 ? C_RED : (g_lcState == 2 ? C_GREEN : C_DIM);
        Txt(g, g_lcMsg, g_fUi, RectF(48, 282, 470, 20), Fade(mc, g_lcAnim));
    }

    wchar_t hw[80];
    swprintf_s(hw, L"Machine : %hs", g_hwidStr);
    Txt(g, hw, g_fSm, RectF(48, LC_H - 44, 320, 16), Fade(Col(255, 90, 96, 108), g_lcAnim));
    Txt(g, L"v2.5  -  build 43.11", g_fSm, RectF(LC_W - 240, LC_H - 44, 192, 16),
        Fade(Col(255, 70, 76, 88), g_lcAnim), 2);

    Bubble(g, LC_W - 32.f, 30.f, 14.f, Col((int)(150 * g_lcAnim), 30, 32, 40));
    Txt(g, L"x", g_fUi, RectF(LC_W - 46.f, 18.f, 28.f, 24.f), Fade(C_TXT, g_lcAnim), 1);

    if (g_lcOk > 0.01f) StrokeRound(g, RectF(1, 1, LC_W - 2, LC_H - 2), 30.f, Fade(C_GREEN, g_lcOk), 2.2f);
    if (g_lcErr > 0.01f) StrokeRound(g, RectF(1, 1, LC_W - 2, LC_H - 2), 30.f, Fade(C_RED, g_lcErr * 0.8f), 2.2f);
}

static void LcTry(const std::wstring& key) {
    KeyInfo ki;
    char a[64] = {};
    WideCharToMultiByte(CP_ACP, 0, key.c_str(), -1, a, sizeof(a) - 1, nullptr, nullptr);
    if (VerifyKey(a, ki)) {
        if (g_cfg.firstUse == 0) g_cfg.firstUse = (uint64_t)time(nullptr);
        g_cfg.key = a;
        CfgSave();
        g_lcState = 2;
        g_lcOk = 1.f;
        swprintf_s(g_lcMsg, L"Acces accorde - chargement...");
        StartSession();
    } else {
        g_lcState = 3;
        g_lcErr = 1.f;
        MultiByteToWideChar(CP_ACP, 0, ki.err, -1, g_lcMsg, 150);
    }
}

static void LcTrial() {
    if (g_cfg.trialUsed) {
        g_lcState = 3;
        g_lcErr = 1.f;
        swprintf_s(g_lcMsg, L"Essai deja utilise sur cette machine");
        return;
    }
    char k[48];
    MakeKey(1, 1, g_hwid, k);
    g_cfg.trialUsed = true;
    g_cfg.firstUse = (uint64_t)time(nullptr) - 22ULL * 3600ULL;
    g_cfg.key = k;
    MultiByteToWideChar(CP_ACP, 0, k, -1, g_lcMsg, 150);
    g_lcState = 2;
    g_lcOk = 1.f;
    CfgSave();
    StartSession();
}

static LRESULT CALLBACK LcProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TIMER:
        if (w == 2) {
            g_lcT += 0.016;
            Anim(g_lcAnim, 1.f, 0.016f, 9.f);
            if (g_lcOk > 0) g_lcOk -= 0.02f;
            if (g_lcErr > 0) g_lcErr -= 0.012f;
            for (auto& p : g_parts) {
                p.x += p.vx * 0.016f;
                p.y += p.vy * 0.016f;
                if (p.y < -6) { p.y = (float)LC_H + 6; p.x = (float)(rand() % LC_W); }
                if (p.x < -6) p.x = (float)LC_W + 6;
                if (p.x > LC_W + 6) p.x = -6;
            }
            if (g_lcState == 1 && g_lcT - g_lcCheck > 0.9) LcTry(g_input);
            if (g_lcDc) {
                LcDraw(g_lcDc);
                HDC wdc = GetDC(h);
                BitBlt(wdc, 0, 0, LC_W, LC_H, g_lcDc, 0, 0, SRCCOPY);
                ReleaseDC(h, wdc);
            }
        }
        return 0;
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        if (pt.x > LC_W - 52 && pt.x < LC_W - 14 && pt.y > 12 && pt.y < 48) { PostQuitMessage(0); return 0; }
        if (pt.y < 42) { g_lcDrag = true; g_lcDX = pt.x; g_lcDY = pt.y; return 0; }
        if (pt.x >= 48 && pt.x <= 518 && pt.y >= 154 && pt.y <= 204) { g_lcFocus = true; return 0; }
        bool busy = (g_lcState == 1 || g_lcState == 2);
        if (pt.x >= 48 && pt.x <= 358 && pt.y >= 220 && pt.y <= 268 && !busy) {
            if (g_input.size() >= 20) { g_lcState = 1; g_lcCheck = g_lcT; g_lcMsg[0] = 0; }
            else swprintf_s(g_lcMsg, L"Cle incomplete");
            return 0;
        }
        if (pt.x >= 366 && pt.x <= 518 && pt.y >= 220 && pt.y <= 268 && !busy) { LcTrial(); return 0; }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_lcDrag) {
            POINT p{}; GetCursorPos(&p);
            SetWindowPos(h, HWND_TOPMOST, p.x - g_lcDX, p.y - g_lcDY, 0, 0, SWP_NOSIZE);
        }
        return 0;
    case WM_LBUTTONUP:
        g_lcDrag = false;
        return 0;
    case WM_KEYDOWN:
        if (w == VK_RETURN) {
            if (g_input.size() >= 20 && g_lcState != 1 && g_lcState != 2) { g_lcState = 1; g_lcCheck = g_lcT; }
        } else if (w == VK_BACK) {
            if (!g_input.empty()) g_input.pop_back();
        } else if (w == VK_ESCAPE) {
            PostQuitMessage(0);
        } else if (w == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (OpenClipboard(h)) {
                HANDLE d = GetClipboardData(CF_TEXT);
                if (d) {
                    const char* s = (const char*)GlobalLock(d);
                    if (s) {
                        wchar_t wb[128] = {};
                        MultiByteToWideChar(CP_ACP, 0, s, -1, wb, 120);
                        g_input = wb;
                        if (g_input.size() > 32) g_input.resize(32);
                        GlobalUnlock(d);
                    }
                }
                CloseClipboard();
            }
        }
        return 0;
    case WM_CHAR:
        if (w >= 32 && w < 127) {
            wchar_t c = (wchar_t)towupper((wint_t)w);
            if (((c >= 'A' && c <= 'Z') || (c >= '2' && c <= '9') || c == '-') && g_input.size() < 32)
                g_input.push_back(c);
        }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ============================================================
//  Session / main
// ============================================================
static bool RelaunchElevated() {
    wchar_t p[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, p, MAX_PATH)) return false;
    if (g_onceMutex) { CloseHandle(g_onceMutex); g_onceMutex = nullptr; }
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = p;
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) return false;
    g_run = false;
    return true;
}

static DWORD WINAPI LogicThread(LPVOID) {
    Attach();
    return 0;
}

static void StartSession() {
    DestroyWindow(g_lc);
    g_lc = nullptr;

    wchar_t cls[24];
    swprintf_s(cls, L"W%08X", (unsigned)(GetTickCount() ^ (uintptr_t)&cls));
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OvlProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    g_w = GetSystemMetrics(SM_CXSCREEN);
    g_h = GetSystemMetrics(SM_CYSCREEN);
    g_ovl = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        cls, L"", WS_POPUP, 0, 0, g_w, g_h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_ovl) { MessageBoxW(nullptr, L"Overlay impossible", L"Daker ESP", MB_ICONERROR); return; }

    SetLayeredWindowAttributes(g_ovl, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(g_ovl, SW_SHOWNOACTIVATE);

    Backbuffer();
    g_fUi = MkFont(13.5f, FontStyleRegular, L"Segoe UI");
    g_fSm = MkFont(11.f, FontStyleRegular, L"Segoe UI");
    g_fMono = MkFont(12.f, FontStyleRegular, L"Consolas");
    g_fBig = MkFont(20.f, FontStyleBold, L"Segoe UI");
    g_fHuge = MkFont(40.f, FontStyleBold, L"Segoe UI");

    g_panelX = Clampf((g_w - PAN_W) / 2.f, 0.f, (float)g_w - PAN_W);
    g_panelY = Clampf((g_h - PAN_H) / 2.f, 0.f, (float)g_h - PAN_H);
    g_panel = true;
    ClickThrough(false);
    SetForegroundWindow(g_ovl);
    SetCursorVisible(true);

    SetTimer(g_ovl, 1, 8, nullptr);
    HANDLE t = CreateThread(nullptr, 0, LogicThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    HANDLE r = CreateThread(nullptr, 0, Resolver, nullptr, 0, nullptr);
    if (r) CloseHandle(r);
}

static void RunLoop() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_run = false;
    if (g_ovl) KillTimer(g_ovl, 1);
    if (g_lc) KillTimer(g_lc, 2);
}

int main() {
    srand((unsigned)GetTickCount());
    GdiplusStartupInput gi;
    ULONG_PTR tok = 0;
    GdiplusStartup(&tok, &gi, nullptr);

    g_onceMutex = CreateMutexW(nullptr, TRUE, L"Local\\d4k3r_esp");
    if (g_onceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"Une instance tourne deja.", L"Daker ESP", MB_ICONINFORMATION | MB_TOPMOST);
        GdiplusShutdown(tok);
        return 0;
    }

    HANDLE tk = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tk)) {
        TOKEN_ELEVATION te{}; DWORD rl = 0;
        if (GetTokenInformation(tk, TokenElevation, &te, sizeof(te), &rl)) g_elevated = te.TokenIsElevated != 0;
        CloseHandle(tk);
    }
    SetProcessDPIAware();
    if (!g_elevated) {
        if (RelaunchElevated()) { GdiplusShutdown(tok); return 0; }
    }

    g_seDebug = EnableDebugPrivilege();

    if (HWND cw = GetConsoleWindow()) ShowWindow(cw, SW_HIDE);
    SetPriorityClass(GetCurrentProcess(), BELOW_PRIORITY_CLASS);

    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_ntrvm = (pNtRVM)GetProcAddress(nt, "NtReadVirtualMemory");
    g_ntopen = (pNtOpenProc)GetProcAddress(nt, "NtOpenProcess");
    g_ntqip = (pNtQIP)GetProcAddress(nt, "NtQueryInformationProcess");
    g_ntqsi = (pNtQSI)GetProcAddress(nt, "NtQuerySystemInformation");
    g_resolveEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    BuildHwid();
    CfgLoad();

    if (!g_cfg.key.empty()) {
        KeyInfo ki;
        if (VerifyKey(g_cfg.key.c_str(), ki)) {
            uint64_t exp = g_cfg.firstUse + (uint64_t)ki.days * 86400ULL;
            if (ki.days == 0xFFFF || (uint64_t)time(nullptr) < exp) {
                StartSession();
                RunLoop();
                Detach();
                if (g_resolveEvt) CloseHandle(g_resolveEvt);
                GdiplusShutdown(tok);
                return 0;
            }
        }
    }

    wchar_t cls[24];
    swprintf_s(cls, L"L%08X", (unsigned)(GetTickCount() ^ (uintptr_t)&cls));
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = LcProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    int sx = (GetSystemMetrics(SM_CXSCREEN) - LC_W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - LC_H) / 2;
    g_lc = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW, cls, L"",
                           WS_POPUP, sx, sy, LC_W, LC_H, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_lc) { GdiplusShutdown(tok); return 1; }

    SetLayeredWindowAttributes(g_lc, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(g_lc, SW_SHOW);
    SetForegroundWindow(g_lc);

    g_fUi = MkFont(13.5f, FontStyleRegular, L"Segoe UI");
    g_fSm = MkFont(11.f, FontStyleRegular, L"Segoe UI");
    g_fMono = MkFont(14.f, FontStyleRegular, L"Consolas");
    g_fBig = MkFont(20.f, FontStyleBold, L"Segoe UI");
    g_fHuge = MkFont(40.f, FontStyleBold, L"Segoe UI");
    LcInitParts();
    LcBackbuffer();
    SetTimer(g_lc, 2, 16, nullptr);

    RunLoop();
    Detach();
    if (g_resolveEvt) CloseHandle(g_resolveEvt);
    GdiplusShutdown(tok);
    return 0;
}