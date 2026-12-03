// ============================================================
//  External ESP - read-only, sans driver, sans injection
//  Offsets : build 43.11 (2026-11-27)
//  Lancement : jeu (lobby) d'abord, exe ensuite (se relance en admin).
//  Touches : menu + quitter, configurables dans le panneau.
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
#include <string>
#include <vector>
#include <mutex>
#include <cmath>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")

// ------------------------------------------------------------
//  OFFSETS - build 43.11 (2026-11-27)
// ------------------------------------------------------------
static const char* kExpectedBuild = "43.11";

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

// Prefixe commun : "fortniteclient-win64-shipping"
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
static int             g_fail  = 0;
static DWORD           g_modErr = 0;

static HWND            g_hwnd  = nullptr;
static HDC             g_memdc = nullptr;
static HBITMAP         g_bmp   = nullptr;
static HGDIOBJ         g_old   = nullptr;
static void*           g_bits  = nullptr;
static int             g_w = 0, g_h = 0;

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
static bool          g_hud      = false;
static bool          g_hidden   = false;
static bool          g_force    = false;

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

static bool          g_panel = false;
static int           g_panelX = 20, g_panelY = 90;
static bool          g_drag = false;
static int           g_dragDX = 0, g_dragDY = 0;

#define PAN_W    176
#define PAN_HDR  22
#define PAN_ROW  18
#define ACCENT   RGB(0, 220, 170)

struct Hit { RECT r; bool* v; int* key; };
static Hit  g_hits[16];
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
} ;
static Diag g_diag;

// ------------------------------------------------------------
//  Config raccourcis
// ------------------------------------------------------------
static void CfgPath(wchar_t* out, size_t n) {
    wchar_t* la = nullptr;
    size_t lsz = 0;
    _wdupenv_s(&la, &lsz, L"LOCALAPPDATA");
    if (!la) { wcscpy_s(out, n, L"esp.cfg"); return; }
    swprintf_s(out, n, L"%s\\esp.cfg", la);
    free(la);
}

static void CfgSave() {
    wchar_t p[MAX_PATH] = {};
    CfgPath(p, MAX_PATH);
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
    CfgPath(p, MAX_PATH);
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

static inline bool Valid(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull; }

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
    if (!base) g_modErr = 0;   // modules lus, pas de correspondance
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

// Dernier recours : ImageBaseAddress dans le PEB (l'image principale EST le shipping exe)
static uintptr_t ModuleBasePeb(HANDLE hp) {
    if (!g_ntqip || !g_ntrvm) { g_modErr = 0; return 0; }
    PROCESS_BASIC_INFORMATION pbi{};
    LONG st = g_ntqip(hp, 0 /*ProcessBasicInformation*/, &pbi, sizeof(pbi), nullptr);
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
//  Detection de build - 3 sources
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

static VerState CheckBuild(HANDLE hp) {
    g_found[0] = 0;
    g_src[0] = 0;

    if (BuildFromLauncher(g_found, sizeof(g_found))) {
        strncpy_s(g_src, "epic", _TRUNCATE);
    } else {
        wchar_t path[MAX_PATH * 2] = {};
        DWORD sz = (DWORD)(sizeof(path) / sizeof(wchar_t));
        if (!QueryFullProcessImageNameW(hp, 0, path, &sz)) return V_UNKNOWN;
        if (BuildFromFile(path, g_found, sizeof(g_found)))
            strncpy_s(g_src, "exe", _TRUNCATE);
        else if (BuildFromNeighbours(path, g_found, sizeof(g_found)))
            strncpy_s(g_src, "voisin", _TRUNCATE);
    }

    if (!g_found[0]) return V_UNKNOWN;

    const size_t el = strlen(kExpectedBuild);
    if (strncmp(g_found, kExpectedBuild, el) == 0 &&
        (g_found[el] == 0 || g_found[el] == '.'))
        return V_OK;
    return V_MISMATCH;
}

static void Detach() {
    if (g_proc) { CloseHandle(g_proc); g_proc = nullptr; }
    g_pid = 0; g_base = 0;
    g_ver = V_WAIT;
    g_rt = RT_UNKNOWN;
    g_rtOk = g_rtKo = 0;
    g_diag.srcMod[0] = 0;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_items.clear();
}

static bool Attach() {
    static const std::wstring NAME = ProcName();

    Detach();
    g_err[0] = 0;

    std::vector<DWORD> pids;
    FindPids(pids);
    if (pids.empty()) {
        strncpy_s(g_err, "process introuvable", _TRUNCATE);
        return false;
    }

    const ACCESS_MASK rights = PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION;
    LONG lastStatus = 0;
    DWORD lastModErr = 0;

    for (DWORD pid : pids) {
        // 1) handle d'abord : c'est ici qu'on voit le manque de droits
        HANDLE h = OpenMinimal(pid, rights);
        if (!h) { lastStatus = g_ntStatus; continue; }

        // 2) modules ensuite
        uintptr_t b = ModuleBase(h, pid, NAME);
        if (!b) {
            lastModErr = g_modErr;
            CloseHandle(h);
            continue;
        }

        g_ver = CheckBuild(h);
        g_proc = h; g_pid = pid; g_base = b; g_fail = 0;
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
    if (!g_proc || !g_base || g_fail > 15) {
        static DWORD last = 0;
        DWORD now = GetTickCount();
        if (now - last < 1000) return g_proc && g_base;
        last = now;
        if (!Attach()) return false;
    }
    return true;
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

static void GetName(uintptr_t pstate, char* out, size_t cap) {
    out[0] = 0;
    uintptr_t p = Read<uintptr_t>(pstate + O::PlayerName);
    if (!Valid(p)) return;
    wchar_t wbuf[32] = {};
    if (!ReadMem(p, wbuf, sizeof(wbuf) - 2)) return;
    wbuf[31] = 0;
    WideCharToMultiByte(CP_ACP, 0, wbuf, -1, out, (int)cap, nullptr, nullptr);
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

    uint64_t enc = Read<uint64_t>(g_base + O::GWorldEnc);
    uintptr_t world = (uintptr_t)(O::GWORLD_MUL * (_rotl64(enc ^ O::GWORLD_X1, 16) ^ O::GWORLD_X2));
    d.world = world;
    if (!Valid(world)) { flush(); return; }
    d.worldOk = true;

    uintptr_t gi = Read<uintptr_t>(world + O::OwningGameInst);
    if (!Valid(gi)) { flush(); return; }

    uintptr_t lpArr = Read<uintptr_t>(gi + O::LocalPlayers);
    if (!Valid(lpArr)) { flush(); return; }

    uintptr_t pc = Read<uintptr_t>(lpArr + O::PlayerController);
    if (!Valid(pc)) { flush(); return; }

    uintptr_t localPawn = Read<uintptr_t>(pc + O::AckPawn);
    uintptr_t camMgr    = Read<uintptr_t>(pc + O::CamManager);
    uintptr_t localPS   = Read<uintptr_t>(pc + O::PC_PlayerState);

    if (!Valid(localPawn)) { Detach(); return; }
    if (!Valid(camMgr))    { flush(); return; }

    int localTeam = localPS ? (int)Read<uint8_t>(localPS + O::TeamIndex) : -1;
    d.localTeam = localTeam;

    uint8_t povBuf[0x40]{};
    if (!ReadMem(camMgr + O::CamCache + O::CamPOV, povBuf, sizeof(povBuf))) { flush(); return; }

    V3 cam{}, rot{};
    memcpy(&cam, povBuf, sizeof(V3));
    memcpy(&rot, povBuf + 0x18, sizeof(V3));
    float fov = 0.f;
    memcpy(&fov, povBuf + O::CamPOV_FOV, sizeof(float));
    if (!(fov > 30.0f && fov < 170.0f)) fov = 80.0f;
    if (!Finite(cam) || !Finite(rot)) { flush(); return; }
    d.camOk = true;
    d.fov = fov;

    uintptr_t gs = Read<uintptr_t>(world + O::GameState);
    d.gs = gs;
    if (!Valid(gs)) { flush(); return; }
    d.gsOk = true;

    uintptr_t arrData = Read<uintptr_t>(gs + O::PlayerArray);
    int arrNum = Read<int>(gs + O::PlayerArray + 8);
    d.arrNum = arrNum;
    if (!Valid(arrData) || arrNum <= 0 || arrNum > 200) { flush(); return; }

    for (int i = 0; i < arrNum; i++) {
        uintptr_t ps = Read<uintptr_t>(arrData + (size_t)i * 8);
        if (!Valid(ps) || ps == localPS) continue;

        uintptr_t pawn = Read<uintptr_t>(ps + O::PawnPrivate);
        if (!Valid(pawn) || pawn == localPawn) continue;
        d.cand++;

        float hpf = Read<float>(ps + O::Health);
        bool hpOk = std::isfinite(hpf) && hpf > 0.5f && hpf <= 250.0f;
        if (!hpOk) {
            double hpd = Read<double>(ps + O::Health);
            if (std::isfinite(hpd) && hpd > 0.5 && hpd <= 250.0) { hpf = (float)hpd; hpOk = true; }
        }
        if (!hpOk) continue;

        int team = (int)Read<uint8_t>(ps + O::TeamIndex);
        d.lastHp = (int)hpf;
        d.lastTeam = team;
        if (g_team && localTeam >= 0 && team == localTeam) continue;

        uintptr_t mesh = Read<uintptr_t>(pawn + O::Mesh);
        if (!Valid(mesh)) continue;

        uintptr_t bones = Read<uintptr_t>(mesh + O::BoneArray);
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
        it.hpOk = hpOk;
        it.hp = hpOk ? (int)hpf : 0;
        float shf = Read<float>(ps + O::Shield);
        it.shOk = std::isfinite(shf) && shf >= 0.0f && shf <= 250.0f;
        it.sh = it.shOk ? (int)shf : 0;
        it.dbno = Read<uint8_t>(pawn + O::bIsDBNO) != 0;
        if (g_names) GetName(ps, it.name, sizeof(it.name));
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

static bool Blocked() {
    if (g_force) return false;
    return g_ver == V_MISMATCH || g_rt == RT_KO;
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
        msg = (g_ver == V_MISMATCH) ? "build different des offsets - ESP bloque (Forcer dans le panneau)"
                                    : "offsets probablement obsoletes - ESP bloque (Forcer)";
        bgc = RGB(110, 30, 30); fgc = RGB(255, 235, 230);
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
    struct Row { const char* label; bool* v; int* key; };
    Row rows[] = {
        { "ESP",        &g_esp,      nullptr   },
        { "Team",       &g_team,     nullptr   },
        { "Noms",       &g_names,    nullptr   },
        { "DBNO",       &g_dbnomark, nullptr   },
        { "Barres",     &g_bars,     nullptr   },
        { "Distance",   &g_dist,     nullptr   },
        { "Point",      &g_dot,      nullptr   },
        { "Ligne",      &g_snap,     nullptr   },
        { "Debug",      &g_debug,    nullptr   },
        { "Forcer",     &g_force,    nullptr   },
        { "Touche menu",   nullptr,  &g_keyMenu },
        { "Touche quitter",nullptr,  &g_keyQuit },
    };
    const int nb = (int)(sizeof(rows) / sizeof(rows[0]));
    const int h = PAN_HDR + nb * PAN_ROW + 34;
    const int x = g_panelX, y = g_panelY;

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
    else if (g_ver == V_MISMATCH) { _snprintf_s(badge, sizeof(badge), _TRUNCATE, "%s", g_found);          bc = RGB(150, 40, 40); }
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
        } else {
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
        }

        if (g_hitCount < 16) {
            g_hits[g_hitCount].r = rowR;
            g_hits[g_hitCount].v = rows[i].v;
            g_hits[g_hitCount].key = rows[i].key;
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
    int y = g_panel ? g_panelY + PAN_HDR + 12 * PAN_ROW + 46 : 80;
    if (y > g_h - 250) y = g_h - 250;
    if (y < 20) y = 20;

    Panel(dc, x - 6, y - 6, 340, 232, RGB(12, 12, 14), RGB(46, 46, 56), 8);
    SelectObject(dc, g_fontM);
    char b[180];
    COLORREF ok = RGB(0, 220, 120), ko = RGB(255, 90, 90), dim = RGB(190, 190, 190);

    TextL(dc, x, y, ACCENT, "DEBUG"); y += 16;

    char bl[96];
    if (g_ver == V_OK)            _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build OK (%s)", kExpectedBuild);
    else if (g_ver == V_MISMATCH) _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build MISMATCH %s", g_found);
    else if (g_ver == V_UNKNOWN)  _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build illisible");
    else                          _snprintf_s(bl, sizeof(bl), _TRUNCATE, "build hors jeu");
    TextL(dc, x, y, g_ver == V_OK ? ok : ko, bl); y += 16;

    _snprintf_s(b, sizeof(b), _TRUNCATE, "source %s", g_src[0] ? g_src : "-");
    TextL(dc, x, y, dim, b); y += 16;

    TextL(dc, x, y, g_rt == RT_OK ? ok : (g_rt == RT_KO ? ko : dim),
          g_rt == RT_OK ? "runtime OK" : (g_rt == RT_KO ? "runtime KO" : "runtime ?")); y += 16;

    TextL(dc, x, y, g_elevated ? ok : ko, g_elevated ? "admin OK" : "PAS admin"); y += 16;

    TextL(dc, x, y, g_diag.attached ? ok : ko, g_diag.attached ? "process OK" : (g_err[0] ? g_err : "process ?")); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "pid %lu base %p", (unsigned long)g_pid, (void*)g_base);
    TextL(dc, x, y, g_base ? ok : ko, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "base via %s", g_diag.srcMod[0] ? g_diag.srcMod : "-");
    TextL(dc, x, y, dim, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "world %p", (void*)g_diag.world);
    TextL(dc, x, y, g_diag.worldOk ? ok : ko, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "gs %p", (void*)g_diag.gs);
    TextL(dc, x, y, g_diag.gsOk ? ok : ko, b); y += 16;
    TextL(dc, x, y, g_diag.camOk ? ok : ko, g_diag.camOk ? "camera OK" : "camera KO"); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "fov %.0f  array %d", g_diag.fov, g_diag.arrNum);
    TextL(dc, x, y, dim, b); y += 16;
    _snprintf_s(b, sizeof(b), _TRUNCATE, "cand %d proj %d draw %d", g_diag.cand, g_diag.proj, g_diag.drawn);
    TextL(dc, x, y, g_diag.drawn > 0 ? ok : RGB(220, 200, 120), b); y += 16;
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

    SetLayeredWindowAttributes(g_hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);

    Backbuffer();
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
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                         GetSystemMetrics(SM_CYSCREEN), SWP_NOACTIVATE);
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
    // une seule instance : message explicite au lieu d'une sortie muette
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

    // relance en admin AVANT de creer l'overlay
    if (!g_elevated) {
        if (RelaunchElevated()) return 0;
    }

    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    CfgLoad();

    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_ntrvm  = (pNtRVM)GetProcAddress(nt, "NtReadVirtualMemory");
    g_ntopen = (pNtOpenProc)GetProcAddress(nt, "NtOpenProcess");
    g_ntqip  = (pNtQIP)GetProcAddress(nt, "NtQueryInformationProcess");

    HANDLE t = CreateThread(nullptr, 0, Overlay, nullptr, 0, nullptr);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    Detach();
    return 0;
}