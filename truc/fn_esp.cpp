// ============================================================
//  External ESP - read-only, sans driver, sans injection
//  Offsets : build 43.11 (2026-11-27) + resolution automatique
//  Fallback : scan tas (slot et cle optionnels)
//  Build : cl OU g++ (shim MinGW inclus)
//  Lancement : jeu (FENETRE PLEIN ECRAN) d'abord, exe ensuite.
// ============================================================
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <winternl.h>
#include <winver.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <mutex>
#include <cmath>
#include <algorithm>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")

// ------------------------------------------------------------
//  Compat MinGW : equivalents des fonctions _s de MSVC
//  Inactif sous cl.
// ------------------------------------------------------------
#if defined(__MINGW32__) || defined(__MINGW64__)
#include <cstdarg>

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
template <size_t N>
static inline int mingw_strncpy_s(char (&d)[N], const char* s, size_t n) {
    return mingw_strncpy_s(d, N, s, n);
}

static inline int mingw_wcscpy_s(wchar_t* d, size_t dn, const wchar_t* s) {
    if (!d || !dn) return 1;
    size_t i = 0;
    for (; i + 1 < dn && s[i]; i++) d[i] = s[i];
    d[i] = 0;
    return 0;
}
template <size_t N>
static inline int mingw_wcscpy_s(wchar_t (&d)[N], const wchar_t* s) {
    return mingw_wcscpy_s(d, N, s);
}

static inline int mingw_swprintf_s(wchar_t* d, size_t dn, const wchar_t* f, ...) {
    va_list ap; va_start(ap, f);
    int n = vswprintf(d, dn, f, ap);
    va_end(ap);
    if (n < 0 && dn) d[dn - 1] = 0;
    return n;
}
template <size_t N>
static inline int mingw_swprintf_s(wchar_t (&d)[N], const wchar_t* f, ...) {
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

// ------------------------------------------------------------
//  OFFSETS - valeurs de reference, build 43.11 (2026-11-27)
// ------------------------------------------------------------
static const char* kAcceptedBuilds[] = { "43.11" };
static const char* kExpectedBuild  = "43.11";

namespace O {
    constexpr uintptr_t GWorldEnc       = 0x1C14D610;
    constexpr uint64_t  GWORLD_MUL      = 0x4F207DBE8FB1498Dull;
    constexpr uint64_t  GWORLD_X1       = 0xC2A8FFull;
    constexpr uint64_t  GWORLD_X2       = 0xF5136F13ull;

    constexpr uintptr_t OwningGameInst  = 0x248;
    constexpr uintptr_t GameState       = 0x1D0;
    constexpr uintptr_t LocalPlayers    = 0x38;
    constexpr uintptr_t PlayerController= 0x30;
    constexpr uintptr_t AckPawn         = 0x320;
    constexpr uintptr_t CamManager      = 0x330;
    constexpr uintptr_t CamCache        = 0x15A0;
    constexpr uintptr_t CamPOV          = 0x10;
    constexpr uintptr_t CamPOV_FOV      = 0x30;

    constexpr uintptr_t PlayerArray     = 0x290;
    constexpr uintptr_t PawnPrivate     = 0x2F0;
    constexpr uintptr_t PlayerName      = 0x310;
    constexpr uintptr_t TeamIndex       = 0xF81;
    constexpr uintptr_t bIsDBNO         = 0x8CA;
    constexpr uintptr_t Health          = 0xD1C;
    constexpr uintptr_t Shield          = 0xD24;

    constexpr uintptr_t Mesh            = 0x2F8;
    constexpr uintptr_t BoneArray       = 0x660;
    constexpr uintptr_t PC_PlayerState  = 0x280;

    constexpr int HEAD_BONE = 110;
    constexpr int ROOT_BONE = 0;
    constexpr size_t FTRANSFORM_SZ = 0x50;
    constexpr size_t FTRANSFORM_TRANSLATION = 0x20;
}

struct Offsets {
    uintptr_t gWorldEnc = O::GWorldEnc;
    uintptr_t owningGameInst = O::OwningGameInst;
    uintptr_t gameState = O::GameState;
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
static Offsets g_off;
static Offsets g_use;
static std::mutex g_offMtx;

struct V3 { double x, y, z; };

struct Item {
    float  x1, y1, x2, y2;
    float  hx, hy;
    int    hp, sh;
    bool   hpOk, shOk;
    bool   dbno;
    double dist;
    char   name[32];
};

enum VerState  { V_WAIT = 0, V_UNKNOWN = 1, V_OK = 2, V_MISMATCH = 3 };
enum RtState   { RT_UNKNOWN = 0, RT_OK = 1, RT_KO = 2 };
enum AutoState { AS_OFF = 0, AS_IDLE = 1, AS_CACHE = 2, AS_SCAN = 3,
                 AS_CHAIN = 4, AS_OK = 5, AS_FAIL = 6 };

// ------------------------------------------------------------
//  Nom de process obfusque (XOR 0x5B)
// ------------------------------------------------------------
static const unsigned char kNameX[] = {
    0x1D,0x34,0x29,0x2F,0x35,0x32,0x2F,0x3E,0x18,0x37,0x32,0x3E,
    0x35,0x2F,0x76,0x0C,0x32,0x35,0x6D,0x6F,0x76,0x08,0x33,0x32,
    0x2B,0x2B,0x32,0x35,0x3C,0x75,0x3E,0x23,0x3E
};

static std::wstring ProcName() {
    std::wstring w;
    w.reserve(sizeof(kNameX));
    for (unsigned char c : kNameX) w.push_back((wchar_t)(c ^ 0x5B));
    return w;
}

static std::wstring ProcPrefix() {
    std::wstring w = ProcName();
    size_t dot = w.find(L'.');
    if (dot != std::wstring::npos) w.resize(dot);
    return w;
}

// ------------------------------------------------------------
//  Globals
// ------------------------------------------------------------
typedef LONG (NTAPI *pNtRVM)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef LONG (NTAPI *pNtOpenProc)(PHANDLE, ACCESS_MASK, PVOID, PVOID);
typedef LONG (NTAPI *pNtQIP)(HANDLE, ULONG, PVOID, ULONG, PULONG);

static pNtRVM      g_ntrvm  = nullptr;
static pNtOpenProc g_ntopen = nullptr;
static pNtQIP      g_ntqip  = nullptr;

static HANDLE          g_proc  = nullptr;
static DWORD           g_pid   = 0;
static uintptr_t       g_base  = 0;
static uintptr_t       g_imgLo = 0, g_imgHi = 0;
static int             g_fail  = 0;
static DWORD           g_modErr = 0;

static HWND            g_hwnd  = nullptr;
static HDC             g_memdc = nullptr;
static HBITMAP         g_bmp   = nullptr;
static HGDIOBJ         g_old   = nullptr;
static void*           g_bits  = nullptr;
static int             g_w = 0, g_h = 0;
static unsigned        g_frame = 0;

static HFONT           g_font  = nullptr;
static HFONT           g_fontS = nullptr;
static HFONT           g_fontM = nullptr;
static HBRUSH          g_bg    = nullptr;

static std::vector<Item> g_items;
static std::mutex        g_mtx;

static volatile bool g_run      = true;
static bool          g_esp      = true;
static bool          g_team     = true;
static bool          g_names    = true;
static bool          g_dbnomark = true;
static bool          g_bars     = true;
static bool          g_dist     = true;
static bool          g_dot      = true;
static bool          g_snap     = true;
static bool          g_debug    = false;
static bool          g_hidden   = false;
static bool          g_force    = false;
static bool          g_auto     = true;

static int           g_keyMenu  = VK_INSERT;
static int           g_keyQuit  = VK_DELETE;
static int           g_capture  = 0;
static bool          g_keyNow[256] = {};
static bool          g_keyPrev[256] = {};

static VerState      g_ver      = V_WAIT;
static RtState       g_rt       = RT_UNKNOWN;
static char          g_found[64] = {};
static char          g_src[64]   = {};
static char          g_err[64]   = {};
static LONG          g_ntStatus  = 0;
static int           g_rtOk = 0, g_rtKo = 0;
static bool          g_elevated = false;
static bool          g_triedElev = false;
static HANDLE        g_onceMutex = nullptr;

static AutoState     g_autoState = AS_IDLE;
static int           g_scanCand = 0, g_chainCand = 0;
static int           g_worldFail = 0;
static DWORD         g_lastScan = 0;
static bool          g_offFromCache = false;

static HANDLE        g_resolveEvt = nullptr;
static volatile bool g_resolveForced = false;

// world trouve par scan du tas : le slot et la cle deviennent optionnels
static uintptr_t     g_worldFix = 0;
static int           g_heapMb = 0;
static int           g_heapBest = 0;
static volatile bool g_scanning = false;
static uintptr_t     g_pawnOff = 0;    // PS -> Pawn, derive si l'offset par defaut casse

static bool          g_panel = false;
static int           g_panelX = 20, g_panelY = 90;
static int           g_panelH = 0;
static bool          g_drag = false;
static int           g_dragDX = 0, g_dragDY = 0;

#define PAN_W    176
#define PAN_HDR  22
#define PAN_ROW  18
#define ACCENT   RGB(0, 220, 170)

struct Hit { RECT r; bool* v; int* key; void (*act)(); };
static Hit  g_hits[20];
static int  g_hitCount = 0;
static RECT g_closeR{};

struct Diag {
    bool attached = false, worldOk = false, gsOk = false, camOk = false;
    uintptr_t world = 0, gs = 0;
    int arrNum = 0, cand = 0, proj = 0, drawn = 0;
    float fov = 0.f;
    int localTeam = -1;
    int lastHp = -1, lastTeam = -1;
    bool lastBones = false;
    char lastName[32] = {};
    char srcMod[16] = {};
};
static Diag g_diag;

// ------------------------------------------------------------
//  Chemins de config
// ------------------------------------------------------------
static void CfgPath(wchar_t* out, size_t n, const wchar_t* name) {
    wchar_t* la = nullptr;
    size_t lsz = 0;
    _wdupenv_s(&la, &lsz, L"LOCALAPPDATA");
    if (!la) { wcscpy_s(out, n, name); return; }
    swprintf_s(out, n, L"%s\\%s", la, name);
    free(la);
}

static void CfgSave() {
    wchar_t p[MAX_PATH] = {};
    CfgPath(p, MAX_PATH, L"esp.cfg");
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char b[64];
    int n = _snprintf_s(b, sizeof(b), _TRUNCATE, "menu=%d\nquit=%d\n", g_keyMenu, g_keyQuit);
    DWORD wr = 0;
    if (n > 0) WriteFile(f, b, (DWORD)n, &wr, nullptr);
    CloseHandle(f);
}

static void CfgLoad() {
    wchar_t p[MAX_PATH] = {};
    CfgPath(p, MAX_PATH, L"esp.cfg");
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char b[96] = {};
    DWORD rd = 0;
    ReadFile(f, b, sizeof(b) - 1, &rd, nullptr);
    CloseHandle(f);
    const char* m = strstr(b, "menu=");
    const char* q = strstr(b, "quit=");
    int vm = m ? atoi(m + 5) : 0;
    int vq = q ? atoi(q + 5) : 0;
    if (vm > 0 && vm < 255) g_keyMenu = vm;
    if (vq > 0 && vq < 255) g_keyQuit = vq;
}

static void KeyName(int vk, char* out, size_t cap) {
    out[0] = 0;
    if (vk <= 0) { strncpy_s(out, cap, "-", _TRUNCATE); return; }
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    wchar_t wb[64] = {};
    if (sc && GetKeyNameTextW((LONG)(sc << 16), wb, 64) && wb[0])
        WideCharToMultiByte(CP_ACP, 0, wb, -1, out, (int)cap, nullptr, nullptr);
    else
        _snprintf_s(out, cap, _TRUNCATE, "0x%02X", vk);
}

// ------------------------------------------------------------
//  Lecture memoire
// ------------------------------------------------------------
template <typename T>
static inline T Read(uintptr_t a) {
    T v{};
    if (!g_proc || !a) return v;
    SIZE_T n = 0;
    LONG st = g_ntrvm
        ? g_ntrvm(g_proc, (PVOID)a, &v, sizeof(T), &n)
        : (ReadProcessMemory(g_proc, (LPCVOID)a, &v, sizeof(T), &n) ? 0 : -1);
    if (st != 0) { g_fail++; return T{}; }
    return v;
}

static inline bool ReadMem(uintptr_t a, void* dst, size_t sz) {
    SIZE_T n = 0;
    if (!g_proc || !a) return false;
    LONG st = g_ntrvm
        ? g_ntrvm(g_proc, (PVOID)a, dst, sz, &n)
        : (ReadProcessMemory(g_proc, (LPCVOID)a, dst, sz, &n) ? 0 : -1);
    if (st != 0) { g_fail++; return false; }
    return true;
}

template <typename T>
static inline T ReadRaw(uintptr_t a) {
    T v{};
    if (!g_proc || !a) return v;
    SIZE_T n = 0;
    LONG st = g_ntrvm
        ? g_ntrvm(g_proc, (PVOID)a, &v, sizeof(T), &n)
        : (ReadProcessMemory(g_proc, (LPCVOID)a, &v, sizeof(T), &n) ? 0 : -1);
    if (st != 0) return T{};
    return v;
}

static inline bool ReadMemRaw(uintptr_t a, void* dst, size_t sz) {
    SIZE_T n = 0;
    if (!g_proc || !a) return false;
    LONG st = g_ntrvm
        ? g_ntrvm(g_proc, (PVOID)a, dst, sz, &n)
        : (ReadProcessMemory(g_proc, (LPCVOID)a, dst, sz, &n) ? 0 : -1);
    return st == 0;
}

static inline bool Valid(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull; }
static inline bool IsVt(uintptr_t p)  { return p >= g_imgLo && p < g_imgHi && !(p & 7); }
static inline bool SlotInImage(uintptr_t off) {
    return g_imgHi > g_imgLo && g_base + off < g_imgHi;
}

static inline bool Finite(const V3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)
        && fabs(v.x) < 1e7 && fabs(v.y) < 1e7 && fabs(v.z) < 1e7;
}

static void JitterSleep() { Sleep(14 + (GetTickCount() % 9)); }

// ------------------------------------------------------------
//  Process / module
// ------------------------------------------------------------
static void FindPids(std::vector<DWORD>& out) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return;
    const std::wstring prefix = ProcPrefix();
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (Process32FirstW(s, &pe)) {
        do {
            std::wstring nm = pe.szExeFile;
            if (_wcsnicmp(nm.c_str(), prefix.c_str(), prefix.size()) == 0)
                out.push_back(pe.th32ProcessID);
        } while (Process32NextW(s, &pe));
    }
    CloseHandle(s);
}

static bool IsMz(HANDLE hp, uintptr_t base) {
    if (!g_ntrvm || !Valid(base)) return false;
    WORD mz = 0; SIZE_T n = 0;
    if (g_ntrvm(hp, (PVOID)base, &mz, sizeof(mz), &n) != 0) return false;
    return mz == 0x5A4D;
}

static uintptr_t ModuleBasePsapi(HANDLE hp, const std::wstring& mod) {
    HMODULE hMods[1024]; DWORD need = 0;
    if (!EnumProcessModulesEx(hp, hMods, sizeof(hMods), &need, LIST_MODULES_ALL)) {
        g_modErr = GetLastError();
        return 0;
    }
    uintptr_t base = 0;
    DWORD n = need / sizeof(HMODULE);
    for (DWORD i = 0; i < n && i < 1024; i++) {
        wchar_t nm[MAX_PATH] = {};
        if (!GetModuleBaseNameW(hp, hMods[i], nm, MAX_PATH)) continue;
        if (!_wcsicmp(nm, mod.c_str())) { base = (uintptr_t)hMods[i]; break; }
    }
    if (!base) g_modErr = 0;
    return base;
}

static uintptr_t ModuleBaseToolhelp(DWORD pid, const std::wstring& mod) {
    for (int t = 0; t < 3; t++) {
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (s != INVALID_HANDLE_VALUE) {
            MODULEENTRY32W me{}; me.dwSize = sizeof(me);
            uintptr_t base = 0;
            if (Module32FirstW(s, &me))
                do { if (!_wcsicmp(me.szModule, mod.c_str())) { base = (uintptr_t)me.modBaseAddr; break; } }
                while (Module32NextW(s, &me));
            else g_modErr = GetLastError();
            CloseHandle(s);
            if (base) return base;
        } else {
            g_modErr = GetLastError();
        }
        Sleep(40);
    }
    return 0;
}

static uintptr_t ModuleBasePeb(HANDLE hp) {
    if (!g_ntqip || !g_ntrvm) { g_modErr = 0; return 0; }
    PROCESS_BASIC_INFORMATION pbi{};
    LONG st = g_ntqip(hp, 0, &pbi, sizeof(pbi), nullptr);
    if (st != 0 || !pbi.PebBaseAddress) { g_modErr = (DWORD)st; return 0; }
    uintptr_t base = 0; SIZE_T n = 0;
    if (g_ntrvm(hp, (PVOID)((uintptr_t)pbi.PebBaseAddress + 0x10), &base, sizeof(base), &n) != 0) {
        g_modErr = -1; return 0;
    }
    if (!IsMz(hp, base)) { g_modErr = 0; return 0; }
    return base;
}

static uintptr_t ModuleBase(HANDLE hp, DWORD pid, const std::wstring& mod) {
    g_modErr = 0;
    uintptr_t b = ModuleBasePsapi(hp, mod);
    if (b) { strncpy_s(g_diag.srcMod, "psapi", _TRUNCATE); return b; }
    b = ModuleBaseToolhelp(pid, mod);
    if (b) { strncpy_s(g_diag.srcMod, "toolhelp", _TRUNCATE); return b; }
    b = ModuleBasePeb(hp);
    if (b) { strncpy_s(g_diag.srcMod, "peb", _TRUNCATE); return b; }
    return 0;
}

static HANDLE OpenMinimal(DWORD pid, ACCESS_MASK rights) {
    g_ntStatus = 0;
    if (g_ntopen) {
        OBJECT_ATTRIBUTES oa{};
        oa.Length = sizeof(oa);
        CLIENT_ID cid{ (HANDLE)(uintptr_t)pid, nullptr };
        HANDLE h = nullptr;
        LONG st = g_ntopen(&h, rights, &oa, &cid);
        if (st == 0) return h;
        g_ntStatus = st;
        if (st != (LONG)0xC0000022L) return nullptr;
    }
    HANDLE h = OpenProcess(rights, FALSE, pid);
    if (!h && !g_ntStatus) g_ntStatus = (LONG)GetLastError();
    return h;
}

// ------------------------------------------------------------
//  Detection de build
// ------------------------------------------------------------
static bool ReadWholeFileW(const wchar_t* path, std::string& out) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 0x40000) {
        CloseHandle(f);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    DWORD rd = 0;
    BOOL ok = ReadFile(f, &out[0], (DWORD)out.size(), &rd, nullptr);
    CloseHandle(f);
    if (!ok) return false;
    out.resize(rd);
    return true;
}

static void ParseReleaseA(const char* s, char* out, size_t cap) {
    out[0] = 0;
    const char* k = strstr(s, "Release-");
    if (!k) {
        size_t i = 0;
        while (s[i] && (s[i] == '+' || s[i] == ' ')) i++;
        size_t k2 = 0;
        while (s[i] && k2 + 1 < cap && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.'))
            out[k2++] = s[i++];
        out[k2] = 0;
        return;
    }
    k += 8;
    size_t n = 0;
    while (*k && n + 1 < cap && ((*k >= '0' && *k <= '9') || *k == '.'))
        out[n++] = *k++;
    out[n] = 0;
}

static bool BuildFromLauncher(char* out, size_t cap) {
    std::string d;
    if (!ReadWholeFileW(L"C:\\ProgramData\\Epic\\UnrealEngineLauncher\\LauncherInstalled.dat", d))
        return false;
    size_t p = d.find("\"Fortnite\"");
    if (p == std::string::npos) return false;
    size_t a = d.find("\"AppVersion\"", p);
    if (a == std::string::npos) return false;
    size_t q1 = d.find('"', a + 12);
    if (q1 == std::string::npos) return false;
    size_t q2 = d.find('"', q1 + 1);
    if (q2 == std::string::npos || q2 <= q1 + 1) return false;
    size_t n = q2 - q1 - 1;
    if (n + 1 > cap) n = cap - 1;
    memcpy(out, d.c_str() + q1 + 1, n);
    out[n] = 0;
    return true;
}

static void ParseRelease(const wchar_t* s, size_t n, char* out, size_t cap) {
    out[0] = 0;
    static const wchar_t key[] = L"Release-";
    const size_t kl = 8;
    for (size_t i = 0; i + kl < n; i++) {
        if (wcsncmp(s + i, key, kl) != 0) continue;
        size_t j = i + kl, k = 0;
        while (j < n && k + 1 < cap && ((s[j] >= L'0' && s[j] <= L'9') || s[j] == L'.'))
            out[k++] = (char)s[j++];
        out[k] = 0;
        return;
    }
}

static bool BuildFromFile(const wchar_t* path, char* out, size_t cap) {
    DWORD dummy = 0;
    DWORD vsz = GetFileVersionInfoSizeW(path, &dummy);
    if (!vsz || vsz > 0x20000) return false;

    std::vector<uint8_t> buf(vsz + sizeof(wchar_t), 0);
    if (!GetFileVersionInfoW(path, 0, vsz, buf.data())) return false;

    ParseRelease((const wchar_t*)buf.data(), vsz / sizeof(wchar_t), out, cap);
    if (out[0]) return true;

    struct L { WORD lang, cp; } *tr = nullptr;
    UINT tsz = 0;
    if (!VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", (LPVOID*)&tr, &tsz) || !tr) return false;

    for (UINT i = 0; i < tsz / sizeof(L); i++) {
        wchar_t sub[96];
        swprintf_s(sub, L"\\StringFileInfo\\%04x%04x\\FileVersion", tr[i].lang, tr[i].cp);
        wchar_t* v = nullptr;
        UINT vs = 0;
        if (!VerQueryValueW(buf.data(), sub, (LPVOID*)&v, &vs) || !v) continue;
        size_t k = 0;
        while (v[k] && k + 1 < cap && ((v[k] >= L'0' && v[k] <= L'9') || v[k] == L'.'))
            out[k] = (char)v[k], k++;
        out[k] = 0;
        if (out[0]) return true;
    }
    return false;
}

static bool BuildFromNeighbours(const wchar_t* exePath, char* out, size_t cap) {
    wchar_t dir[MAX_PATH * 2] = {};
    wcscpy_s(dir, exePath);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (!slash) return false;
    *(slash + 1) = 0;

    wchar_t pat[MAX_PATH * 2] = {};
    swprintf_s(pat, L"%s*.exe", dir);

    WIN32_FIND_DATAW fd{};
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return false;

    int seen = 0;
    bool hit = false;
    do {
        if (seen++ > 14) break;
        wchar_t full[MAX_PATH * 2] = {};
        swprintf_s(full, L"%s%s", dir, fd.cFileName);
        if (BuildFromFile(full, out, cap)) { hit = true; break; }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    return hit;
}

static bool BuildMatches(const char* found) {
    if (!found || !found[0]) return false;
    for (const char* want : kAcceptedBuilds) {
        const char* p = strstr(found, want);
        if (!p) continue;
        char c = p[strlen(want)];
        if (c == 0 || c == '.' || c == '-' || c == '+' || c == ' ') return true;
    }
    return false;
}

static VerState CheckBuild(HANDLE hp) {
    g_found[0] = 0;
    g_src[0] = 0;

    char raw[96] = {};

    if (BuildFromLauncher(raw, sizeof(raw))) {
        strncpy_s(g_src, "epic", _TRUNCATE);
    } else {
        wchar_t path[MAX_PATH * 2] = {};
        DWORD sz = (DWORD)(sizeof(path) / sizeof(wchar_t));
        if (!QueryFullProcessImageNameW(hp, 0, path, &sz)) return V_UNKNOWN;
        if (BuildFromFile(path, raw, sizeof(raw)))
            strncpy_s(g_src, "exe", _TRUNCATE);
        else if (BuildFromNeighbours(path, raw, sizeof(raw)))
            strncpy_s(g_src, "voisin", _TRUNCATE);
    }

    if (!raw[0]) return V_UNKNOWN;

    ParseReleaseA(raw, g_found, sizeof(g_found));
    if (!g_found[0]) strncpy_s(g_found, raw, _TRUNCATE);

    return BuildMatches(g_found) ? V_OK : V_MISMATCH;
}

// ------------------------------------------------------------
//  Cache d'offsets resolus (cle par build)
// ------------------------------------------------------------
static void CachePath(wchar_t* out, size_t n) { CfgPath(out, n, L"esp_off.ini"); }

static void CacheSave(const Offsets& o) {
    if (g_autoState == AS_FAIL) return;
    wchar_t p[MAX_PATH] = {};
    CachePath(p, MAX_PATH);
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;

    char b[512];
    int n = _snprintf_s(b, sizeof(b), _TRUNCATE,
        "build=%s\nworld=%llX\ngi=%llX\ngs=%llX\nlp=%llX\npc=%llX\npawn=%llX\ncam=%llX\ncache=%llX\npov=%llX\nfov=%llX\narr=%llX\n",
        g_found,
        (unsigned long long)o.gWorldEnc, (unsigned long long)o.owningGameInst,
        (unsigned long long)o.gameState, (unsigned long long)o.localPlayers,
        (unsigned long long)o.playerController, (unsigned long long)o.ackPawn,
        (unsigned long long)o.camManager, (unsigned long long)o.camCache,
        (unsigned long long)o.camPov, (unsigned long long)o.camPovFov,
        (unsigned long long)o.playerArray);
    DWORD wr = 0;
    if (n > 0) WriteFile(f, b, (DWORD)n, &wr, nullptr);
    CloseHandle(f);
}

static uintptr_t HexKey(const char* b, const char* key) {
    const char* p = strstr(b, key);
    if (!p) return 0;
    p += strlen(key);
    return (uintptr_t)strtoull(p, nullptr, 16);
}

static bool CacheLoad(Offsets& o) {
    wchar_t p[MAX_PATH] = {};
    CachePath(p, MAX_PATH);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char b[1024] = {};
    DWORD rd = 0;
    ReadFile(f, b, sizeof(b) - 1, &rd, nullptr);
    CloseHandle(f);

    const char* bk = strstr(b, "build=");
    if (!bk) return false;
    bk += 6;
    char cachedBuild[64] = {};
    size_t i = 0;
    while (bk[i] && bk[i] != '\n' && bk[i] != '\r' && i + 1 < sizeof(cachedBuild))
        cachedBuild[i] = bk[i], i++;
    cachedBuild[i] = 0;
    if (!g_found[0] || strcmp(cachedBuild, g_found) != 0) return false;

    o.gWorldEnc        = HexKey(b, "world=");
    o.owningGameInst   = HexKey(b, "gi=");
    o.gameState        = HexKey(b, "gs=");
    o.localPlayers     = HexKey(b, "lp=");
    o.playerController = HexKey(b, "pc=");
    o.ackPawn          = HexKey(b, "pawn=");
    o.camManager       = HexKey(b, "cam=");
    o.camCache         = HexKey(b, "cache=");
    o.camPov           = HexKey(b, "pov=");
    o.camPovFov        = HexKey(b, "fov=");
    o.playerArray      = HexKey(b, "arr=");
    return o.gWorldEnc && o.owningGameInst && o.gameState && o.playerArray;
}

// ------------------------------------------------------------
//  Resolution automatique (thread dedie)
// ------------------------------------------------------------
struct Sec { uintptr_t va; size_t sz; };
static std::vector<Sec> g_secs;

static bool LoadImageRange() {
    IMAGE_DOS_HEADER dos{};
    if (!ReadMemRaw(g_base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS nt{};
    if (!ReadMemRaw(g_base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    g_imgLo = g_base;
    g_imgHi = g_base + nt.OptionalHeader.SizeOfImage;
    return true;
}

static bool BuildSecList() {
    g_secs.clear();
    if (!g_imgLo || !g_imgHi) return false;
    IMAGE_DOS_HEADER dos{};
    if (!ReadMemRaw(g_base, &dos, sizeof(dos))) return false;
    IMAGE_NT_HEADERS nt{};
    if (!ReadMemRaw(g_base + dos.e_lfanew, &nt, sizeof(nt))) return false;

    PIMAGE_SECTION_HEADER sc = IMAGE_FIRST_SECTION(&nt);
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        if (!(sc[i].Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        if (!sc[i].Misc.VirtualSize || sc[i].Misc.VirtualSize > 0x8000000) continue;
        g_secs.push_back({ g_base + sc[i].VirtualAddress, sc[i].Misc.VirtualSize });
    }
    return !g_secs.empty();
}

static inline uintptr_t DecryptWorld(uint64_t enc) {
    return (uintptr_t)(O::GWORLD_MUL * (_rotl64(enc ^ O::GWORLD_X1, 16) ^ O::GWORLD_X2));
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
        if (Valid(ad) && n > 0 && n < 200) s += 2;
    }
    return s;
}

// Verifie la chaine complete de bout en bout avec des offsets donnes.
static bool ChainOk(uintptr_t world, const Offsets& o) {
    uintptr_t gi = ReadRaw<uintptr_t>(world + o.owningGameInst);
    if (!Valid(gi) || !IsVt(ReadRaw<uintptr_t>(gi))) return false;
    uintptr_t lp = ReadRaw<uintptr_t>(gi + o.localPlayers);
    if (!Valid(lp)) return false;
    uintptr_t pc = ReadRaw<uintptr_t>(lp + o.playerController);
    if (!Valid(pc) || !IsVt(ReadRaw<uintptr_t>(pc))) return false;
    if (!Valid(ReadRaw<uintptr_t>(pc + o.ackPawn))) return false;
    uintptr_t gs = ReadRaw<uintptr_t>(world + o.gameState);
    if (!Valid(gs)) return false;
    uintptr_t ad = ReadRaw<uintptr_t>(gs + o.playerArray);
    int n = ReadRaw<int>(gs + o.playerArray + 8);
    if (!Valid(ad) || n <= 0 || n >= 200) return false;
    return true;
}

static uintptr_t ScanWorldSlot(const Offsets& o, int* cand) {
    *cand = 0;
    if (!BuildSecList()) return 0;

    uintptr_t best = 0;
    int bestScore = 0;
    std::vector<uint8_t> buf(0x10000);

    for (const Sec& s : g_secs) {
        for (size_t off = 0; off + 8 <= s.sz; off += buf.size()) {
            size_t n = (std::min)(buf.size(), s.sz - off);
            if (!ReadMemRaw(s.va + off, buf.data(), n)) continue;

            for (size_t i = 0; i + 8 <= n; i += 8) {
                uint64_t enc;
                memcpy(&enc, buf.data() + i, 8);
                if (!enc) continue;
                uintptr_t w = DecryptWorld(enc);
                if (w < 0x10000 || w > 0x7FFFFFFFFFFF || (w & 7)) continue;
                int sc = ScoreWorld(w, o);
                if (sc < 5) continue;
                (*cand)++;
                if (sc > bestScore) { bestScore = sc; best = s.va + off + i; }
            }
        }
    }
    return best;
}

static bool ResolveChain(uintptr_t world, Offsets& o);

// Un objet "interessant" : sa vtable pointe dans l'image et il contient
// plusieurs pointeurs d'objets. Filtre large, utilise par le scan de tas.
static bool HeapHit(uintptr_t w) {
    uint8_t b[0x200];
    if (!ReadMemRaw(w, b, sizeof(b))) return false;
    int vt = 0;
    for (size_t i = 0; i + 8 <= sizeof(b); i += 8) {
        uintptr_t p;
        memcpy(&p, b + i, 8);
        if (IsVt(p) && ++vt >= 3) return true;
    }
    return false;
}

// Trouve UWorld en balayant le tas prive, sans decryptage : le slot et la
// cle peuvent etre morts, le world reste trouvable par sa structure.
static uintptr_t ScanHeapWorld(Offsets& o) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t lo = (uintptr_t)si.lpMinimumApplicationAddress;
    const uintptr_t hi = (uintptr_t)si.lpMaximumApplicationAddress;

    std::vector<uint8_t> buf(0x100000);
    size_t budget = 0x100000000ull;   // 4 Go max
    int tries = 0;
    g_heapMb = 0;
    g_heapBest = 0;
    g_scanning = true;
    const DWORD t0 = GetTickCount();

    uintptr_t p = lo;
    while (p < hi && budget && g_run) {
        if (GetTickCount() - t0 > 25000) break;      // 25 s max, jamais de blocage

        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQueryEx(g_proc, (LPCVOID)p, &mbi, sizeof(mbi)) != sizeof(mbi)) {
            p += 0x10000;
            continue;
        }
        const uintptr_t base = (uintptr_t)mbi.BaseAddress;
        const size_t sz = mbi.RegionSize;
        p = base + sz;
        if (p <= base) p = base + 0x10000;

        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE) continue;
        if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) continue;
        if (sz < 0x10000) continue;
        const DWORD pr = mbi.Protect & 0xFF;
        if (pr != PAGE_READONLY && pr != PAGE_READWRITE && pr != PAGE_WRITECOPY &&
            pr != PAGE_EXECUTE_READ && pr != PAGE_EXECUTE_READWRITE) continue;

        for (size_t off = 0; off < sz && budget && g_run; off += buf.size()) {
            size_t n = (std::min)(buf.size(), sz - off);
            if (n > budget) n = budget;
            budget -= n;                              // toujours, meme si la lecture rate
            g_heapMb = (int)((0x100000000ull - budget) / 0x100000);
            if (!ReadMemRaw(base + off, buf.data(), n)) continue;

            for (size_t i = 0; i + 8 <= n; i += 8) {
                uintptr_t w;
                memcpy(&w, buf.data() + i, 8);
                if (!Valid(w) || (w & 7)) continue;
                if (!HeapHit(w)) continue;

                int sc = ScoreWorld(w, o);
                if (sc > g_heapBest) g_heapBest = sc;
                if (sc >= 10 && ChainOk(w, o)) { g_scanning = false; return w; }

                if (sc >= 5 && tries < 250) {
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

static bool ResolveChain(uintptr_t world, Offsets& o) {
    g_autoState = AS_CHAIN;
    g_chainCand = 0;

    std::vector<uint8_t> wb(0x1000);
    if (!ReadMemRaw(world, wb.data(), wb.size())) return false;

    uintptr_t gi = 0, giOff = 0, lpOff = 0, pcOff = 0, pawnOff = 0;

    for (size_t a0 = 0; a0 + 8 <= wb.size() && !gi; a0 += 8) {
        uintptr_t p;
        memcpy(&p, wb.data() + a0, 8);
        if (!IsVt(p)) continue;
        g_chainCand++;

        std::vector<uint8_t> ib(0x400);
        if (!ReadMemRaw(p, ib.data(), ib.size())) continue;
        for (size_t a = 0; a + 8 <= ib.size() && !gi; a += 8) {
            uintptr_t lp;
            memcpy(&lp, ib.data() + a, 8);
            if (!Valid(lp) || (lp & 7)) continue;

            std::vector<uint8_t> lb(0x400);
            if (!ReadMemRaw(lp, lb.data(), lb.size())) continue;
            for (size_t b = 0; b + 8 <= lb.size() && !gi; b += 8) {
                uintptr_t pc;
                memcpy(&pc, lb.data() + b, 8);
                if (!IsVt(pc)) continue;

                int hits = 0;
                size_t bestC = 0;
                int bestD = 0x7FFFFFFF;
                for (size_t c = 0x2C0; c < 0x380; c += 8) {
                    uintptr_t pv = ReadRaw<uintptr_t>(pc + c);
                    if (!IsVt(pv)) continue;
                    hits++;
                    int d = (int)c - (int)O::AckPawn;
                    if (d < 0) d = -d;
                    if (d < bestD) { bestD = d; bestC = c; }
                }
                if (hits < 2) continue;
                pawnOff = bestC;

                gi = p; giOff = a0; lpOff = a; pcOff = b;
            }
        }
    }
    if (!gi) return false;

    o.owningGameInst   = giOff;
    o.localPlayers     = lpOff;
    o.playerController = pcOff;
    o.ackPawn          = pawnOff;

    uintptr_t pc = ReadRaw<uintptr_t>(ReadRaw<uintptr_t>(gi + lpOff) + pcOff);

    // GameState + offset du tableau de joueurs, derives ensemble
    bool gsFound = false;
    for (size_t a0 = 0; a0 + 8 <= wb.size() && !gsFound; a0 += 8) {
        uintptr_t gs;
        memcpy(&gs, wb.data() + a0, 8);
        if (!IsVt(gs)) continue;

        for (size_t arr = 0x200; arr <= 0x300; arr += 8) {
            uintptr_t ad = ReadRaw<uintptr_t>(gs + arr);
            if (!Valid(ad) || (ad & 7)) continue;
            int n = ReadRaw<int>(gs + arr + 8);
            if (n <= 0 || n >= 200) continue;
            uintptr_t first = ReadRaw<uintptr_t>(ad);
            if (!Valid(first) || !IsVt(ReadRaw<uintptr_t>(first))) continue;

            o.gameState = a0;
            o.playerArray = arr;
            gsFound = true;
            break;
        }
    }
    if (!gsFound) return false;

    // Camera : plusieurs hypotheses de CamPov / Fov au lieu d'une seule
    static const size_t kPov[] = { 0x10, 0x18, 0x08, 0x20 };
    static const size_t kFov[] = { 0x30, 0x2C, 0x34 };

    for (size_t a0 = 0x280; a0 + 8 <= 0x400; a0 += 8) {
        uintptr_t cm = ReadRaw<uintptr_t>(pc + a0);
        if (!IsVt(cm)) continue;
        for (size_t q = 0; q < 0x4000; q += 8) {
            uintptr_t cc = ReadRaw<uintptr_t>(cm + q);
            if (!Valid(cc) || (cc & 7)) continue;
            uint8_t pov[0x80] = {};
            if (!ReadMemRaw(cc, pov, sizeof(pov))) continue;

            for (size_t pi = 0; pi < 4; pi++) {
                const size_t po = kPov[pi];
                if (po + 0x38 > sizeof(pov)) continue;
                V3 cam, rot;
                memcpy(&cam, pov + po, sizeof(V3));
                memcpy(&rot, pov + po + 0x18, sizeof(V3));
                if (!Finite(cam) || !Finite(rot)) continue;
                if (fabs(cam.x) + fabs(cam.y) + fabs(cam.z) < 100.0) continue;

                for (size_t fi = 0; fi < 3; fi++) {
                    float fov;
                    memcpy(&fov, pov + po + kFov[fi], sizeof(float));
                    if (!(fov > 30.f && fov < 170.f)) continue;
                    o.camManager = a0;
                    o.camCache = q;
                    o.camPov = po;
                    o.camPovFov = kFov[fi];
                    g_autoState = AS_OK;
                    return true;
                }
            }
        }
    }

    g_autoState = AS_OK;
    return true;
}

static void AutoResolve(bool forced) {
    if (!g_auto || !g_proc || !g_base) { g_autoState = AS_OFF; return; }
    DWORD now = GetTickCount();
    if (g_lastScan && now - g_lastScan < (forced ? 1500u : 3000u)) return;
    g_lastScan = now;

    if (!LoadImageRange()) { g_imgLo = g_imgHi = 0; g_autoState = AS_FAIL; return; }

    if (!forced && g_ver == V_OK) {
        Offsets st;
        if (SlotInImage(st.gWorldEnc)) {
            uintptr_t w = DecryptWorld(ReadRaw<uint64_t>(g_base + st.gWorldEnc));
            if (Valid(w) && ChainOk(w, st)) {
                { std::lock_guard<std::mutex> lk(g_offMtx); g_off = st; }
                g_autoState = AS_OK;
                g_offFromCache = false;
                g_worldFix = 0;
                return;
            }
        }
    }

    Offsets o = g_off;

    if (!forced) {
        if (CacheLoad(o) && SlotInImage(o.gWorldEnc)) {
            uintptr_t w = DecryptWorld(ReadRaw<uint64_t>(g_base + o.gWorldEnc));
            if (ScoreWorld(w, o) >= 6 && ChainOk(w, o)) {
                { std::lock_guard<std::mutex> lk(g_offMtx); g_off = o; }
                g_autoState = AS_CACHE;
                g_offFromCache = true;
                g_worldFix = 0;
                return;
            }
            o = g_off;
        }
    }

    g_autoState = AS_SCAN;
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
        g_autoState = AS_SCAN;
        world = ScanHeapWorld(o);
        if (world) g_worldFix = world;
    }

    if (!world) { g_worldFix = 0; g_autoState = AS_FAIL; return; }

    if (!ResolveChain(world, o)) { g_worldFix = 0; g_autoState = AS_FAIL; return; }

    if (!ChainOk(world, o)) {
        Offsets back = g_off;
        if (slot) back.gWorldEnc = slot - g_base;
        { std::lock_guard<std::mutex> lk(g_offMtx); g_off = back; }
        g_autoState = AS_FAIL;
        return;
    }

    g_autoState = AS_OK;
    g_offFromCache = false;
    g_fail = 0;
    { std::lock_guard<std::mutex> lk(g_offMtx); g_off = o; }
    if (!g_worldFix) CacheSave(o);
}

static void RequestResolve(bool forced) {
    if (forced) g_resolveForced = true;
    if (g_resolveEvt) SetEvent(g_resolveEvt);
}

static void ReqRescan() { RequestResolve(true); }

static DWORD WINAPI Resolver(LPVOID) {
    while (g_run) {
        if (WaitForSingleObject(g_resolveEvt, 500) != WAIT_OBJECT_0) continue;
        bool f = g_resolveForced;
        g_resolveForced = false;
        if (g_proc && g_base) AutoResolve(f);
    }
    return 0;
}

// ------------------------------------------------------------
//  Detach / attach
// ------------------------------------------------------------
static void Detach() {
    if (g_proc) { CloseHandle(g_proc); g_proc = nullptr; }
    g_pid = 0; g_base = 0;
    g_imgLo = g_imgHi = 0;
    g_worldFix = 0;
    g_heapMb = 0;
    g_ver = V_WAIT;
    g_rt = RT_UNKNOWN;
    g_rtOk = g_rtKo = 0;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_items.clear();
}

static bool Attach() {
    static const std::wstring NAME = ProcName();

    Detach();
    g_err[0] = 0;
    g_diag.srcMod[0] = 0;

    std::vector<DWORD> pids;
    FindPids(pids);
    if (pids.empty()) {
        strncpy_s(g_err, "process introuvable", _TRUNCATE);
        return false;
    }

    const ACCESS_MASK rightsFull = PROCESS_VM_READ | PROCESS_QUERY_INFORMATION |
                                   PROCESS_QUERY_LIMITED_INFORMATION;
    const ACCESS_MASK rightsMin  = PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION;
    LONG lastStatus = 0;
    DWORD lastModErr = 0;

    for (DWORD pid : pids) {
        HANDLE h = OpenMinimal(pid, rightsFull);
        if (!h) h = OpenMinimal(pid, rightsMin);
        if (!h) { lastStatus = g_ntStatus; continue; }

        uintptr_t b = ModuleBase(h, pid, NAME);
        if (!b) {
            lastModErr = g_modErr;
            CloseHandle(h);
            continue;
        }

        g_ver = CheckBuild(h);
        g_proc = h; g_pid = pid; g_base = b; g_fail = 0;
        LoadImageRange();

        g_autoState = AS_IDLE;
        g_lastScan = 0;
        if (g_auto) RequestResolve(false);
        return true;
    }

    if (lastStatus == (LONG)0xC0000022L)
        strncpy_s(g_err, "acces refuse", _TRUNCATE);
    else if (lastStatus)
        _snprintf_s(g_err, sizeof(g_err), _TRUNCATE, "ouverture 0x%08X", (unsigned)lastStatus);
    else
        _snprintf_s(g_err, sizeof(g_err), _TRUNCATE, "module introuvable (err %lu)%s",
                    (unsigned long)lastModErr,
                    lastModErr == 299 ? " - archi" : (lastModErr == 5 ? " - EAC" : ""));
    return false;
}

static bool EnsureProcess() {
    const bool dead  = (!g_proc || !g_base);
    // tant qu'un world est tenu, les echecs de lecture ne doivent pas
    // provoquer un Detach qui jetterait le world
    const bool stuck = (g_fail > 15 && !g_worldFix);
    if (!dead && !stuck) return true;

    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if (now - last < (dead ? 1000u : 5000u)) return !dead;
    last = now;
    return Attach();
}

// ------------------------------------------------------------
//  Projection / bones
// ------------------------------------------------------------
static bool W2S(const V3& w, const V3& cam, const V3& rot, double fov,
                float& ox, float& oy) {
    const double PI = 3.14159265358979323846;
    double rp = rot.x * PI / 180.0, ry = rot.y * PI / 180.0, rr = rot.z * PI / 180.0;
    double sp = sin(rp), cp = cos(rp), sy = sin(ry), cy = cos(ry), sr = sin(rr), cr = cos(rr);

    double m[3][3];
    m[0][0] = cp * cy;                   m[0][1] = cp * sy;                   m[0][2] = sp;
    m[1][0] = sr * sp * cy - cr * sy;    m[1][1] = sr * sp * sy + cr * cy;    m[1][2] = -sr * cp;
    m[2][0] = -(cr * sp * cy + sr * sy); m[2][1] = cy * sr - cr * sp * sy;   m[2][2] = cr * cp;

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
    if (ox < -400.0f || ox > g_w + 400.0f) return false;
    return true;
}

static inline V3 ReadBone(uintptr_t data, int idx) {
    V3 v{};
    if (!Valid(data)) return v;
    ReadMem(data + (size_t)idx * O::FTRANSFORM_SZ + O::FTRANSFORM_TRANSLATION, &v, sizeof(V3));
    return v;
}

static void GetName(uintptr_t pstate, uintptr_t nameOff, char* out, size_t cap) {
    out[0] = 0;
    uintptr_t p = Read<uintptr_t>(pstate + nameOff);
    if (!Valid(p)) return;
    wchar_t wbuf[32] = {};
    if (!ReadMem(p, wbuf, sizeof(wbuf) - 2)) return;
    wbuf[31] = 0;
    WideCharToMultiByte(CP_ACP, 0, wbuf, -1, out, (int)cap, nullptr, nullptr);
}

// Pawn du PlayerState : offset par defaut, sinon offset derive une fois.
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

// ------------------------------------------------------------
//  Logique
// ------------------------------------------------------------
static void Tick() {
    std::vector<Item> out;
    Diag d{};
    d.srcMod[0] = 0;
    if (g_diag.srcMod[0]) strncpy_s(d.srcMod, g_diag.srcMod, _TRUNCATE);

    auto flush = [&]() {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_items.swap(out);
        g_diag = d;
    };

    if (!g_esp) { flush(); return; }
    if (!EnsureProcess()) { flush(); return; }
    d.attached = true;

    if (g_auto && g_autoState == AS_IDLE && !g_offFromCache) RequestResolve(false);

    { std::lock_guard<std::mutex> lk(g_offMtx); g_use = g_off; }
    const Offsets& o = g_use;

    uintptr_t world = 0;
    if (g_worldFix) {
        world = g_worldFix;
    } else if (SlotInImage(o.gWorldEnc)) {
        uint64_t enc = Read<uint64_t>(g_base + o.gWorldEnc);
        world = DecryptWorld(enc);
    }
    d.world = world;

    if (!Valid(world)) {
        if (g_worldFix) g_worldFix = 0;
        g_worldFail++;
        if (g_auto && g_worldFail > 25) { g_worldFail = 0; RequestResolve(true); }
        flush();
        return;
    }

    // world invalide (mauvais candidat, changement de map) : on le jette
    uintptr_t gi = Read<uintptr_t>(world + o.owningGameInst);
    if (!Valid(gi)) {
        if (g_worldFix) { g_worldFix = 0; RequestResolve(true); }
        else {
            g_worldFail++;
            if (g_auto && g_worldFail > 25) { g_worldFail = 0; RequestResolve(true); }
        }
        flush();
        return;
    }
    g_worldFail = 0;
    d.worldOk = true;

    uintptr_t lpArr = Read<uintptr_t>(gi + o.localPlayers);
    if (!Valid(lpArr)) { flush(); return; }

    uintptr_t pc = Read<uintptr_t>(lpArr + o.playerController);
    if (!Valid(pc)) { flush(); return; }

    uintptr_t localPawn = Read<uintptr_t>(pc + o.ackPawn);
    uintptr_t camMgr    = Read<uintptr_t>(pc + o.camManager);
    uintptr_t localPS   = Read<uintptr_t>(pc + o.pcPlayerState);

    // pas de Detach ici : sinon le world trouve est jete a chaque frame
    if (!Valid(localPawn)) { flush(); RequestResolve(true); return; }
    if (!Valid(camMgr))    { flush(); return; }

    int localTeam = localPS ? (int)Read<uint8_t>(localPS + o.teamIndex) : -1;
    d.localTeam = localTeam;

    uint8_t povBuf[0x40]{};
    if (!ReadMem(camMgr + o.camCache + o.camPov, povBuf, sizeof(povBuf))) { flush(); return; }

    V3 cam{}, rot{};
    memcpy(&cam, povBuf, sizeof(V3));
    memcpy(&rot, povBuf + 0x18, sizeof(V3));
    float fov = 0.f;
    memcpy(&fov, povBuf + o.camPovFov, sizeof(float));
    if (!(fov > 30.0f && fov < 170.0f)) fov = 80.0f;
    if (!Finite(cam) || !Finite(rot)) { flush(); return; }
    d.camOk = true;
    d.fov = fov;

    uintptr_t gs = Read<uintptr_t>(world + o.gameState);
    d.gs = gs;
    if (!Valid(gs)) { flush(); return; }
    d.gsOk = true;

    uintptr_t arrData = Read<uintptr_t>(gs + o.playerArray);
    int arrNum = Read<int>(gs + o.playerArray + 8);
    d.arrNum = arrNum;
    if (!Valid(arrData) || arrNum <= 0 || arrNum > 200) { flush(); return; }

    for (int i = 0; i < arrNum; i++) {
        uintptr_t ps = Read<uintptr_t>(arrData + (size_t)i * 8);
        if (!Valid(ps) || ps == localPS) continue;

        uintptr_t pawn = PawnOf(ps, o);
        if (!Valid(pawn) || pawn == localPawn) continue;
        d.cand++;

        float hpf = Read<float>(ps + o.health);
        bool hpOk = std::isfinite(hpf) && hpf > 0.5f && hpf <= 250.0f;
        if (!hpOk) {
            double hpd = Read<double>(ps + o.health);
            if (std::isfinite(hpd) && hpd > 0.5 && hpd <= 250.0) { hpf = (float)hpd; hpOk = true; }
        }
        if (!hpOk) continue;

        int team = (int)Read<uint8_t>(ps + o.teamIndex);
        d.lastHp = (int)hpf;
        d.lastTeam = team;
        if (g_team && localTeam >= 0 && team == localTeam) continue;

        uintptr_t mesh = Read<uintptr_t>(pawn + o.mesh);
        if (!Valid(mesh)) continue;

        uintptr_t bones = Read<uintptr_t>(mesh + o.boneArray);
        if (!Valid(bones)) continue;

        V3 head = ReadBone(bones, O::HEAD_BONE);
        V3 feet = ReadBone(bones, O::ROOT_BONE);
        if (!Finite(head) || !Finite(feet)) continue;
        if (fabs(head.x) + fabs(head.y) + fabs(head.z) < 1.0) continue;
        d.lastBones = true;
        feet.z -= 8.0;

        V3 delta{ head.x - cam.x, head.y - cam.y, head.z - cam.z };
        double dist = sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z) / 100.0;
        if (dist > 500.0) continue;

        float hx, hy, fx, fy;
        if (!W2S(head, cam, rot, fov, hx, hy)) continue;
        if (!W2S(feet, cam, rot, fov, fx, fy)) continue;

        float hgt = fy - hy;
        if (hgt < 4.0f || hgt > g_h) continue;
        d.proj++;

        float wid = hgt * 0.55f;

        Item it{};
        it.x1 = hx - wid * 0.5f; it.x2 = hx + wid * 0.5f;
        it.y1 = hy;              it.y2 = fy;
        it.hx = hx;              it.hy = hy;
        it.dist = dist;
        it.hpOk = true;
        it.hp = (int)hpf;
        float shf = Read<float>(ps + o.shield);
        it.shOk = std::isfinite(shf) && shf >= 0.0f && shf <= 250.0f;
        it.sh = it.shOk ? (int)shf : 0;
        it.dbno = Read<uint8_t>(pawn + o.bIsDBNO) != 0;
        if (g_names) GetName(ps, o.playerName, it.name, sizeof(it.name));
        if (it.name[0]) strncpy_s(d.lastName, it.name, _TRUNCATE);
        out.push_back(it);
    }

    d.drawn = (int)out.size();

    if (d.cand > 0) {
        if (d.drawn > 0) {
            if (g_rtOk < 1000) g_rtOk++;
            g_rtKo = 0;
        } else {
            if (g_rtKo < 1000) g_rtKo++;
            if (g_rtOk > 0) g_rtOk--;
        }
        if (g_rtOk >= 20)      g_rt = RT_OK;
        else if (g_rtKo >= 90) g_rt = RT_KO;
    }

    flush();
}

// ------------------------------------------------------------
//  Rendu
// ------------------------------------------------------------
static void Corners(HDC dc, int x1, int y1, int x2, int y2, COLORREF c) {
    int len = (x2 - x1) / 3;
    if (len < 4) len = 4;
    if (len > (y2 - y1) / 2) len = (y2 - y1) / 2;
    if (len < 3) len = 3;
    HPEN pen = CreatePen(PS_SOLID, 2, c);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x1 + len, y1);
    MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x1, y1 + len);
    MoveToEx(dc, x2, y1, nullptr); LineTo(dc, x2 - len, y1);
    MoveToEx(dc, x2, y1, nullptr); LineTo(dc, x2, y1 + len);
    MoveToEx(dc, x1, y2, nullptr); LineTo(dc, x1 + len, y2);
    MoveToEx(dc, x1, y2, nullptr); LineTo(dc, x1, y2 - len);
    MoveToEx(dc, x2, y2, nullptr); LineTo(dc, x2 - len, y2);
    MoveToEx(dc, x2, y2, nullptr); LineTo(dc, x2, y2 - len);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void Dot(HDC dc, int cx, int cy, int r, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
}

static void Bar(HDC dc, int x, int yb, int h, float f, COLORREF c) {
    if (h < 3) return;
    if (f < 0.f) f = 0.f;
    if (f > 1.f) f = 1.f;
    RECT b{ x, yb - h, x + 3, yb };
    HBRUSH bb = CreateSolidBrush(RGB(32, 32, 36));
    FillRect(dc, &b, bb);
    DeleteObject(bb);
    RECT g{ x, yb - (int)(h * f), x + 3, yb };
    HBRUSH gb = CreateSolidBrush(c);
    FillRect(dc, &g, gb);
    DeleteObject(gb);
}

static void TextC(HDC dc, int cx, int y, COLORREF c, const char* s) {
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    RECT r{ cx - 130, y, cx + 130, y + 15 };
    DrawTextA(dc, s, -1, &r, DT_SINGLELINE | DT_CENTER | DT_NOCLIP);
}

static void TextL(HDC dc, int x, int y, COLORREF c, const char* s) {
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    RECT r{ x, y, x + 660, y + 15 };
    DrawTextA(dc, s, -1, &r, DT_SINGLELINE | DT_LEFT | DT_NOCLIP);
}

static void Panel(HDC dc, int x, int y, int w, int h, COLORREF bgc, COLORREF brc, int rad) {
    HBRUSH bg = CreateSolidBrush(bgc);
    HPEN   br = CreatePen(PS_SOLID, 1, brc);
    HGDIOBJ ob = SelectObject(dc, bg);
    HGDIOBJ op = SelectObject(dc, br);
    RoundRect(dc, x, y, x + w, y + h, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(bg);
    DeleteObject(br);
}

static const char* AutoName() {
    switch (g_autoState) {
    case AS_OFF:   return "off";
    case AS_CACHE: return "cache";
    case AS_SCAN:  return "scan";
    case AS_CHAIN: return "chaine";
    case AS_OK:    return "OK";
    case AS_FAIL:  return "echec";
    default:       return "idle";
    }
}

static bool AutoOk() { return !g_auto || g_autoState == AS_OK || g_autoState == AS_CACHE; }

static bool Blocked() {
    if (g_force) return false;
    if (g_autoState == AS_FAIL) return true;
    if ((g_autoState == AS_SCAN || g_autoState == AS_CHAIN) && !g_worldFix && !g_diag.worldOk)
        return true;
    if (g_rt == RT_KO) return true;
    if (g_ver == V_MISMATCH && !AutoOk()) return true;
    return false;
}

static void DrawChip(HDC dc) {
    if (g_diag.attached && !Blocked() && g_ver != V_UNKNOWN) return;

    const char* msg;
    COLORREF bgc, fgc;
    if (!g_diag.attached) {
        if (!strcmp(g_err, "acces refuse")) msg = "acces refuse - relance en administrateur";
        else if (g_err[0])                  msg = g_err;
        else                                msg = "en attente du jeu...";
        bgc = RGB(26, 26, 32); fgc = RGB(200, 200, 210);
    } else if (Blocked()) {
        if (g_scanning)                     msg = "recherche du world en cours...";
        else if (g_ver == V_MISMATCH)       msg = "build different - offsets non resolus (Forcer)";
        else                                msg = "offsets morts - ESP bloque (Forcer)";
        bgc = RGB(110, 30, 30); fgc = RGB(255, 235, 230);
    } else if (g_ver == V_MISMATCH) {
        msg = "build different - offsets reajustes automatiquement";
        bgc = RGB(100, 78, 20); fgc = RGB(255, 240, 210);
    } else {
        msg = "version illisible - verification a l'execution";
        bgc = RGB(100, 78, 20); fgc = RGB(255, 235, 200);
    }

    int w = 20 + 6 * (int)strlen(msg);
    int x = (g_w - w) / 2, y = 14;
    Panel(dc, x, y, w, 22, bgc, bgc, 8);
    SelectObject(dc, g_fontS);
    TextC(dc, g_w / 2, y + 4, fgc, msg);
    SelectObject(dc, g_font);
}

static void DrawPanel(HDC dc) {
    struct Row { const char* label; bool* v; int* key; void (*act)(); };
    Row rows[] = {
        { "ESP",        &g_esp,      nullptr, nullptr   },
        { "Team",       &g_team,     nullptr, nullptr   },
        { "Noms",       &g_names,    nullptr, nullptr   },
        { "DBNO",       &g_dbnomark, nullptr, nullptr   },
        { "Barres",     &g_bars,     nullptr, nullptr   },
        { "Distance",   &g_dist,     nullptr, nullptr   },
        { "Point",      &g_dot,      nullptr, nullptr   },
        { "Ligne",      &g_snap,     nullptr, nullptr   },
        { "Debug",      &g_debug,    nullptr, nullptr   },
        { "Auto",       &g_auto,     nullptr, nullptr   },
        { "Rescan",     nullptr,     nullptr, &ReqRescan },
        { "Forcer",     &g_force,    nullptr, nullptr   },
        { "Touche menu",   nullptr,  &g_keyMenu, nullptr },
        { "Touche quitter",nullptr,  &g_keyQuit, nullptr },
    };
    const int nb = (int)(sizeof(rows) / sizeof(rows[0]));
    const int h = PAN_HDR + nb * PAN_ROW + 34;
    const int x = g_panelX, y = g_panelY;
    g_panelH = h;

    Panel(dc, x, y, PAN_W, h, RGB(16, 16, 20), RGB(52, 52, 62), 8);

    RECT hdr{ x, y, x + PAN_W, y + PAN_HDR };
    HBRUSH hb = CreateSolidBrush(RGB(24, 24, 30));
    FillRect(dc, &hdr, hb);
    DeleteObject(hb);

    SelectObject(dc, g_fontS);
    TextL(dc, x + 9, y + 4, ACCENT, "ESP");

    char badge[40];
    COLORREF bc;
    if (g_ver == V_OK)            { _snprintf_s(badge, sizeof(badge), _TRUNCATE, "%s", kExpectedBuild); bc = RGB(0, 150, 100); }
    else if (g_ver == V_MISMATCH) { _snprintf_s(badge, sizeof(badge), _TRUNCATE, "%s", g_found[0] ? g_found : "?"); bc = RGB(150, 40, 40); }
    else if (g_ver == V_UNKNOWN)  { _snprintf_s(badge, sizeof(badge), _TRUNCATE, "?");                    bc = RGB(130, 100, 25); }
    else                          { _snprintf_s(badge, sizeof(badge), _TRUNCATE, "-");                    bc = RGB(60, 60, 70); }

    RECT bd{ x + 34, y + 5, x + 34 + 7 * (int)strlen(badge) + 10, y + 17 };
    Panel(dc, bd.left, bd.top, bd.right - bd.left, 12, bc, bc, 5);
    TextL(dc, bd.left + 5, y + 4, RGB(255, 255, 255), badge);

    g_closeR = { x + PAN_W - 19, y + 4, x + PAN_W - 5, y + PAN_HDR - 3 };
    HBRUSH cb = CreateSolidBrush(RGB(52, 52, 62));
    FillRect(dc, &g_closeR, cb);
    DeleteObject(cb);
    TextC(dc, x + PAN_W - 12, y + 4, RGB(230, 230, 230), "x");

    g_hitCount = 0;
    int ry = y + PAN_HDR + 3;
    for (int i = 0; i < nb; i++, ry += PAN_ROW) {
        RECT rowR{ x + 6, ry, x + PAN_W - 6, ry + PAN_ROW - 1 };

        if (rows[i].v) {
            RECT box{ x + 10, ry + 4, x + 18, ry + 12 };
            Panel(dc, box.left, box.top, 8, 8,
                  *rows[i].v ? ACCENT : RGB(34, 34, 40),
                  *rows[i].v ? ACCENT : RGB(70, 70, 80), 2);
            TextL(dc, x + 25, ry + 2,
                  *rows[i].v ? RGB(235, 235, 235) : RGB(140, 140, 148), rows[i].label);
        } else if (rows[i].key) {
            const bool cap = (rows[i].key == &g_keyMenu) ? (g_capture == 1) : (g_capture == 2);
            TextL(dc, x + 10, ry + 2, RGB(195, 195, 205), rows[i].label);

            char kn[40];
            KeyName(*rows[i].key, kn, sizeof(kn));
            if (cap) strncpy_s(kn, "...", _TRUNCATE);
            int kw = 8 + 6 * (int)strlen(kn);
            RECT kr{ x + PAN_W - 16 - kw, ry + 2, x + PAN_W - 12, ry + PAN_ROW - 3 };
            Panel(dc, kr.left, kr.top, kr.right - kr.left, kr.bottom - kr.top,
                  cap ? ACCENT : RGB(36, 36, 44), cap ? ACCENT : RGB(64, 64, 76), 3);
            TextL(dc, kr.left + 4, ry + 2, cap ? RGB(10, 10, 10) : RGB(210, 210, 220), kn);
        } else {
            TextL(dc, x + 10, ry + 2, RGB(195, 195, 205), rows[i].label);
            RECT br2{ x + PAN_W - 52, ry + 2, x + PAN_W - 12, ry + PAN_ROW - 3 };
            Panel(dc, br2.left, br2.top, br2.right - br2.left, br2.bottom - br2.top,
                  RGB(30, 60, 50), RGB(0, 140, 110), 3);
            TextL(dc, br2.left + 5, ry + 2, ACCENT, ">");
        }

        if (g_hitCount < 20) {
            g_hits[g_hitCount].r = rowR;
            g_hits[g_hitCount].v = rows[i].v;
            g_hits[g_hitCount].key = rows[i].key;
            g_hits[g_hitCount].act = rows[i].act;
            g_hitCount++;
        }
    }

    SelectObject(dc, g_fontS);
    if (g_capture) {
        TextL(dc, x + 9, y + h - 24, ACCENT, "appuie sur une touche...");
        TextL(dc, x + 9, y + h - 14, RGB(130, 130, 140), "ECHAP annule");
    } else {
        TextL(dc, x + 9, y + h - 14, RGB(110, 110, 120), "glisser le titre - ECHAP ferme");
    }
    SelectObject(dc, g_font);
}

static void DrawDebug(HDC dc) {
    int x = 20;
    int y = g_panel ? g_panelY + g_panelH + 12 : 80;
    if (y > g_h - 400) y = g_h - 400;
    if (y < 20) y = 20;

    Panel(dc, x - 6, y - 6, 360, 382, RGB(12, 12, 14), RGB(46, 46, 56), 8);
    SelectObject(dc, g_fontM);
    char b[200];
    COLORREF ok = RGB(0, 220, 120), ko = RGB(255, 90, 90), dim = RGB(190, 190, 190),
             warn = RGB(220, 200, 120);

    TextL(dc, x, y, ACCENT, "DEBUG"); y += 16;

    char bl[96];
    if (g_ver == V_OK)            _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build OK (%s)", kExpectedBuild);
    else if (g_ver == V_MISMATCH) _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build MISMATCH %s", g_found);
    else if (g_ver == V_UNKNOWN)  _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build illisible");
    else                          _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build hors jeu");
    TextL(dc, x, y, g_ver == V_OK ? ok : ko, bl); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "source %s", g_src[0] ? g_src : "-");
    TextL(dc, x, y, dim, b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "auto %s%s", AutoName(), g_offFromCache ? " (cache)" : "");
    TextL(dc, x, y, g_autoState == AS_OK || g_autoState == AS_CACHE ? ok
                  : (g_autoState == AS_FAIL ? ko : dim), b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "scan %d chaine %d", g_scanCand, g_chainCand);
    TextL(dc, x, y, dim, b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "off world %llX", (unsigned long long)g_use.gWorldEnc);
    TextL(dc, x, y, SlotInImage(g_use.gWorldEnc) ? dim : ko, b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "gi %llX gs %llX arr %llX",
                (unsigned long long)g_use.owningGameInst,
                (unsigned long long)g_use.gameState,
                (unsigned long long)g_use.playerArray);
    TextL(dc, x, y, dim, b); y += 16;

    TextL(dc, x, y, g_rt == RT_OK ? ok : (g_rt == RT_KO ? ko : dim),
          g_rt == RT_OK ? "runtime OK" : (g_rt == RT_KO ? "runtime KO" : "runtime ?")); y += 16;

    TextL(dc, x, y, g_elevated ? ok : ko, g_elevated ? "admin OK" : "PAS admin"); y += 16;

    TextL(dc, x, y, g_diag.attached ? ok : ko, g_diag.attached ? "process OK" : (g_err[0] ? g_err : "process ?")); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "pid %lu base %p", (unsigned long)g_pid, (void*)g_base);
    TextL(dc, x, y, g_base ? ok : ko, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "base via %s", g_diag.srcMod[0] ? g_diag.srcMod : "-");
    TextL(dc, x, y, dim, b); y += 16;

    uint16_t mz = ReadRaw<uint16_t>(g_base);
    _snprintf_s(b, sizeof(b), _TRUNCATE, "MZ %04X img %llX-%llX", mz,
                (unsigned long long)g_imgLo, (unsigned long long)g_imgHi);
    TextL(dc, x, y, mz == 0x5A4D ? ok : ko, b); y += 16;

    uint64_t slot = ReadRaw<uint64_t>(g_base + O::GWorldEnc);
    _snprintf_s(b, sizeof(b), _TRUNCATE, "slot %llX fails %d", (unsigned long long)slot, g_fail);
    TextL(dc, x, y, slot ? ok : ko, b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "world via %s %d Mo best %d%s",
                g_worldFix ? "TAS" : "slot", g_heapMb, g_heapBest,
                g_scanning ? " (scan)" : "");
    TextL(dc, x, y, g_worldFix ? ok : dim, b); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "world %p", (void*)g_diag.world);
    TextL(dc, x, y, g_diag.worldOk ? ok : ko, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "gs %p", (void*)g_diag.gs);
    TextL(dc, x, y, g_diag.gsOk ? ok : ko, b); y += 16;
    TextL(dc, x, y, g_diag.camOk ? ok : ko, g_diag.camOk ? "camera OK" : "camera KO"); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "fov %.0f  array %d", g_diag.fov, g_diag.arrNum);
    TextL(dc, x, y, dim, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "cand %d proj %d draw %d", g_diag.cand, g_diag.proj, g_diag.drawn);
    TextL(dc, x, y, g_diag.drawn > 0 ? ok : warn, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "hp %d team %d bones %s", g_diag.lastHp, g_diag.lastTeam,
                g_diag.lastBones ? "ok" : "KO");
    TextL(dc, x, y, dim, b);
    SelectObject(dc, g_font);
}

static void Draw() {
    if (!g_memdc) return;

    RECT full{ 0, 0, g_w, g_h };
    FillRect(g_memdc, &full, g_bg);

    const bool vis = !g_hidden || g_panel;
    SelectObject(g_memdc, g_font);

    if (vis && g_esp && !Blocked()) {
        std::vector<Item> items;
        { std::lock_guard<std::mutex> lk(g_mtx); items = g_items; }

        for (const Item& it : items) {
            COLORREF c;
            if (it.dbno && g_dbnomark)      c = RGB(255, 205, 0);
            else if (it.dist < 100.0)       c = RGB(255, 80, 80);
            else if (it.dist < 250.0)       c = RGB(255, 165, 70);
            else                            c = RGB(215, 215, 220);

            int x1 = (int)it.x1, y1 = (int)it.y1, x2 = (int)it.x2, y2 = (int)it.y2;

            if (g_snap) {
                HPEN sp = CreatePen(PS_SOLID, 1, c);
                HGDIOBJ sop = SelectObject(g_memdc, sp);
                MoveToEx(g_memdc, g_w / 2, g_h - 1, nullptr);
                LineTo(g_memdc, (int)it.hx, y2);
                SelectObject(g_memdc, sop);
                DeleteObject(sp);
            }

            Corners(g_memdc, x1, y1, x2, y2, c);

            int bh = y2 - y1;
            if (g_bars) {
                if (it.hpOk) {
                    COLORREF hc = it.hp > 60 ? RGB(80, 230, 90) : it.hp > 30 ? RGB(255, 180, 50) : RGB(255, 70, 70);
                    Bar(g_memdc, x1 - 6, y2, bh, it.hp / 100.0f, hc);
                }
                if (it.shOk && it.sh > 0)
                    Bar(g_memdc, x1 - 12, y2, bh, it.sh / 100.0f, RGB(70, 190, 255));
            }

            if (g_dot) Dot(g_memdc, (int)it.hx, (int)it.hy, 4, c);

            char buf[96];
            if (g_names && it.name[0])
                TextC(g_memdc, (int)((it.x1 + it.x2) * 0.5f), y1 - 15, c, it.name);

            if (g_dist) {
                _snprintf_s(buf, sizeof(buf), _TRUNCATE, "[%.0fm]", it.dist);
                TextC(g_memdc, (int)((it.x1 + it.x2) * 0.5f), y2 + 1, c, buf);
            }
        }
    }

    if (vis) {
        DrawChip(g_memdc);
        if (g_debug) DrawDebug(g_memdc);
    }
    if (g_panel) DrawPanel(g_memdc);

    {
        char hb[64];
        _snprintf_s(hb, sizeof(hb), _TRUNCATE, "OVERLAY %u  %dx%d", ++g_frame, g_w, g_h);
        TextL(g_memdc, 12, 12, RGB(0, 255, 120), hb);

        HPEN rp = CreatePen(PS_SOLID, 3, RGB(255, 0, 0));
        HGDIOBJ ro = SelectObject(g_memdc, rp);
        HGDIOBJ rb = SelectObject(g_memdc, GetStockObject(NULL_BRUSH));
        Rectangle(g_memdc, 2, 2, g_w - 2, g_h - 2);
        SelectObject(g_memdc, rb);
        SelectObject(g_memdc, ro);
        DeleteObject(rp);
    }

    HDC wdc = GetDC(g_hwnd);
    BitBlt(wdc, 0, 0, g_w, g_h, g_memdc, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, wdc);
}

// ------------------------------------------------------------
//  Overlay
// ------------------------------------------------------------
static void Backbuffer() {
    if (g_memdc) { SelectObject(g_memdc, g_old); DeleteObject(g_bmp); DeleteDC(g_memdc); }

    g_w = GetSystemMetrics(SM_CXSCREEN);
    g_h = GetSystemMetrics(SM_CYSCREEN);

    HDC screen = GetDC(nullptr);
    g_memdc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);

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
    if (!g_hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    if (on) ex |= WS_EX_TRANSPARENT;
    else    ex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SetLayeredWindowAttributes(g_hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
}

static void TogglePanel(bool on) {
    g_panel = on;
    ClickThrough(!on);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_LBUTTONDOWN: {
        if (!g_panel || g_capture) return 0;
        POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        if (PtInRect(&g_closeR, pt)) { TogglePanel(false); return 0; }
        RECT hdr{ g_panelX, g_panelY, g_panelX + PAN_W, g_panelY + PAN_HDR };
        if (PtInRect(&hdr, pt)) {
            g_drag = true;
            g_dragDX = pt.x - g_panelX;
            g_dragDY = pt.y - g_panelY;
            return 0;
        }
        for (int i = 0; i < g_hitCount; i++) {
            if (!PtInRect(&g_hits[i].r, pt)) continue;
            if (g_hits[i].v)        *g_hits[i].v = !*g_hits[i].v;
            else if (g_hits[i].key) g_capture = (g_hits[i].key == &g_keyMenu) ? 1 : 2;
            else if (g_hits[i].act) g_hits[i].act();
            return 0;
        }
        return 0;
    }

    case WM_MOUSEMOVE:
        if (g_drag) {
            POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            g_panelX = pt.x - g_dragDX;
            g_panelY = pt.y - g_dragDY;
            if (g_panelX < 0) g_panelX = 0;
            if (g_panelY < 0) g_panelY = 0;
            if (g_panelX > g_w - PAN_W) g_panelX = g_w - PAN_W;
            if (g_panelY > g_h - 60)    g_panelY = g_h - 60;
            return 0;
        }
        break;

    case WM_LBUTTONUP:
        g_drag = false;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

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

static DWORD WINAPI Overlay(LPVOID) {
    wchar_t cls[16];
    swprintf_s(cls, L"W%08X", (unsigned)(GetTickCount() ^ (uintptr_t)&cls));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        cls, L"", WS_POPUP,
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!g_hwnd) {
        wchar_t m[128];
        swprintf_s(m, L"CreateWindowEx a echoue : %lu", GetLastError());
        MessageBoxW(nullptr, m, L"ESP", MB_ICONERROR | MB_TOPMOST);
        return 0;
    }

    SetLayeredWindowAttributes(g_hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);

    Backbuffer();
    if (!g_memdc || !g_bmp) {
        MessageBoxW(nullptr, L"CreateDIBSection a echoue", L"ESP", MB_ICONERROR | MB_TOPMOST);
    }

    g_font  = CreateFontA(13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, "Verdana");
    g_fontS = CreateFontA(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, "Verdana");
    g_fontM = CreateFontA(12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                          DEFAULT_PITCH | FF_MODERN, "Consolas");
    g_bg = CreateSolidBrush(RGB(0, 0, 0));

    DWORD lastPos = 0, lastTrim = GetTickCount();

    while (g_run) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_run = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        memcpy(g_keyPrev, g_keyNow, sizeof(g_keyNow));
        for (int vk = 1; vk < 256; vk++)
            g_keyNow[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        auto hit = [](int vk) { return g_keyNow[vk] && !g_keyPrev[vk]; };

        if (g_capture) {
            for (int vk = 1; vk < 256; vk++) {
                if (!hit(vk)) continue;
                if (vk == VK_ESCAPE) { g_capture = 0; break; }
                if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) continue;
                if (g_capture == 1) g_keyMenu = vk; else g_keyQuit = vk;
                g_capture = 0;
                CfgSave();
                break;
            }
        } else {
            if (hit(g_keyMenu)) TogglePanel(!g_panel);
            if (g_panel && hit(VK_ESCAPE)) TogglePanel(false);
            if (hit(g_keyQuit)) { g_run = false; break; }
        }

        if (!g_diag.attached && !g_elevated && !g_triedElev &&
            g_ntStatus == (LONG)0xC0000022L) {
            g_triedElev = true;
            RelaunchElevated();
        }

        const DWORD now = GetTickCount();
        if (GetSystemMetrics(SM_CXSCREEN) != g_w || GetSystemMetrics(SM_CYSCREEN) != g_h) {
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0,
                         GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                         SWP_NOACTIVATE);
            Backbuffer();
        }
        if (now - lastPos > 1000) {
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            lastPos = now;
        }
        if (now - lastTrim > 20000) {
            SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            lastTrim = now;
        }

        Tick();
        Draw();
        JitterSleep();
    }

    if (g_font)  DeleteObject(g_font);
    if (g_fontS) DeleteObject(g_fontS);
    if (g_fontM) DeleteObject(g_fontM);
    if (g_bg)    DeleteObject(g_bg);
    if (g_memdc) { SelectObject(g_memdc, g_old); DeleteObject(g_bmp); DeleteDC(g_memdc); }
    DestroyWindow(g_hwnd);
    return 0;
}

int main() {
    g_onceMutex = CreateMutexW(nullptr, TRUE, L"Local\\d3f1a7c2");
    if (g_onceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr,
                    L"Une instance tourne deja.\nFerme-la (touche Suppr) puis relance.",
                    L"ESP", MB_ICONINFORMATION | MB_TOPMOST);
        return 0;
    }

    HANDLE tk = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tk)) {
        TOKEN_ELEVATION te{};
        DWORD rl = 0;
        if (GetTokenInformation(tk, TokenElevation, &te, sizeof(te), &rl))
            g_elevated = te.TokenIsElevated != 0;
        CloseHandle(tk);
    }

    SetProcessDPIAware();

    if (!g_elevated) {
        if (RelaunchElevated()) return 0;
    }

    if (HWND cw = GetConsoleWindow()) ShowWindow(cw, SW_HIDE);

    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    CfgLoad();

    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_ntrvm  = (pNtRVM)GetProcAddress(nt, "NtReadVirtualMemory");
    g_ntopen = (pNtOpenProc)GetProcAddress(nt, "NtOpenProcess");
    g_ntqip  = (pNtQIP)GetProcAddress(nt, "NtQueryInformationProcess");

    g_resolveEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    HANDLE r = CreateThread(nullptr, 0, Resolver, nullptr, 0, nullptr);
    HANDLE t = CreateThread(nullptr, 0, Overlay, nullptr, 0, nullptr);
    if (!t) return 1;

    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    if (r) { CloseHandle(r); }
    if (g_resolveEvt) CloseHandle(g_resolveEvt);
    Detach();
    return 0;
}