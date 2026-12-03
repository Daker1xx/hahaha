// ============================================================
//  External ESP durci - read-only, sans driver, sans injection
//  Build : clang-cl (voir build.bat)
// ============================================================
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#include <math.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <mutex>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

// ------------------------------------------------------------
//  OFFSETS - build 43.11 (2026-11-27)
// ------------------------------------------------------------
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
    constexpr uintptr_t CamPOV_FOV      = 0x34;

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
    int    hp, sh;
    bool   dbno;
    double dist;
    char   name[32];
};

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

// ------------------------------------------------------------
//  Globals
// ------------------------------------------------------------
typedef LONG (NTAPI *pNtRVM)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef LONG (NTAPI *pNtOpenProc)(PHANDLE, ACCESS_MASK, PVOID, PVOID);
static pNtRVM      g_ntrvm  = nullptr;
static pNtOpenProc g_ntopen = nullptr;

static HANDLE          g_proc  = nullptr;
static DWORD           g_pid   = 0;
static uintptr_t       g_base  = 0;
static int             g_fail  = 0;

static HWND            g_hwnd  = nullptr;
static HDC             g_memdc = nullptr;
static HBITMAP         g_bmp   = nullptr;
static HGDIOBJ         g_old   = nullptr;
static void*           g_bits  = nullptr;
static int             g_w = 0, g_h = 0;

static HFONT           g_font  = nullptr;
static HBRUSH          g_bg    = nullptr;

static std::vector<Item> g_items;
static std::mutex        g_mtx;

static volatile bool g_run      = true;
static bool          g_esp      = true;
static bool          g_team     = true;
static bool          g_names    = true;
static bool          g_dbnomark = true;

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

static void JitterSleep() { Sleep(14 + (GetTickCount() % 9)); }

// ------------------------------------------------------------
//  Process / module
// ------------------------------------------------------------
static DWORD FindPid(const std::wstring& name) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(s, &pe))
        do { if (!_wcsicmp(pe.szExeFile, name.c_str())) { pid = pe.th32ProcessID; break; } }
        while (Process32NextW(s, &pe));
    CloseHandle(s);
    return pid;
}

static uintptr_t ModuleBase(DWORD pid, const std::wstring& mod) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (s == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{}; me.dwSize = sizeof(me);
    uintptr_t base = 0;
    if (Module32FirstW(s, &me))
        do { if (!_wcsicmp(me.szModule, mod.c_str())) { base = (uintptr_t)me.modBaseAddr; break; } }
        while (Module32NextW(s, &me));
    CloseHandle(s);
    return base;
}

static HANDLE OpenMinimal(DWORD pid, ACCESS_MASK rights) {
    if (!g_ntopen) return nullptr;
    OBJECT_ATTRIBUTES oa{};
    oa.Length = sizeof(oa);
    CLIENT_ID cid{ (HANDLE)(uintptr_t)pid, nullptr };
    HANDLE h = nullptr;
    if (g_ntopen(&h, rights, &oa, &cid) != 0) return nullptr;
    return h;
}

static void Detach() {
    if (g_proc) { CloseHandle(g_proc); g_proc = nullptr; }
    g_pid = 0; g_base = 0;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_items.clear();
}

static bool Attach() {
    static const std::wstring NAME = ProcName();

    Detach();
    DWORD pid = FindPid(NAME);
    if (!pid) return false;

    HANDLE h = OpenMinimal(pid, PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION);
    if (!h) return false;
    uintptr_t b = ModuleBase(pid, NAME);
    CloseHandle(h);
    if (!b) return false;

    h = OpenMinimal(pid, PROCESS_VM_READ);   // droits minimaux pour la duree de vie
    if (!h) return false;

    g_proc = h; g_pid = pid; g_base = b; g_fail = 0;
    return true;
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
    m[0][0] = cp * cy;                  m[0][1] = cp * sy;                  m[0][2] = sp;
    m[1][0] = sr * sp * cy - cr * sy;   m[1][1] = sr * sp * sy + cr * cy;   m[1][2] = -sr * cp;
    m[2][0] = -(cr * sp * cy + sr * sy); m[2][1] = cy * sr - cr * sp * sy;  m[2][2] = cr * cp;

    V3 d{ w.x - cam.x, w.y - cam.y, w.z - cam.z };
    V3 t;
    t.x = d.x * m[0][0] + d.y * m[0][1] + d.z * m[0][2];
    t.y = d.x * m[1][0] + d.y * m[1][1] + d.z * m[1][2];
    t.z = d.x * m[2][0] + d.y * m[2][1] + d.z * m[2][2];
    if (t.x < 0.5) return false;

    double halfW = g_w * 0.5;
    double k = halfW / (t.x * tan(fov * PI / 360.0));
    ox = (float)(halfW + t.y * k);
    oy = (float)(g_h * 0.5 - t.z * k);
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

    if (!g_esp || !EnsureProcess()) {
        std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return;
    }

    uint64_t enc = Read<uint64_t>(g_base + O::GWorldEnc);
    uintptr_t world = (uintptr_t)(O::GWORLD_MUL * (_rotl64(enc ^ O::GWORLD_X1, 16) ^ O::GWORLD_X2));
    if (!Valid(world)) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    uintptr_t gi = Read<uintptr_t>(world + O::OwningGameInst);
    if (!Valid(gi)) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    uintptr_t lpArr = Read<uintptr_t>(gi + O::LocalPlayers);
    if (!Valid(lpArr)) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    uintptr_t pc = Read<uintptr_t>(lpArr + O::PlayerController);
    if (!Valid(pc)) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    uintptr_t localPawn = Read<uintptr_t>(pc + O::AckPawn);
    uintptr_t camMgr    = Read<uintptr_t>(pc + O::CamManager);
    uintptr_t localPS   = Read<uintptr_t>(pc + O::PC_PlayerState);

    // pas en partie -> on lache le handle
    if (!Valid(localPawn)) { Detach(); return; }
    if (!Valid(camMgr))    { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    int localTeam = localPS ? (int)Read<uint8_t>(localPS + O::TeamIndex) : -1;

    uintptr_t pov = camMgr + O::CamCache + O::CamPOV;
    V3 cam{}, rot{};
    if (!ReadMem(pov, &cam, sizeof(V3))) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }
    if (!ReadMem(pov + 0x18, &rot, sizeof(V3))) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    float fov = Read<float>(pov + O::CamPOV_FOV);
    if (fov < 30.0f || fov > 170.0f) fov = 80.0f;

    uintptr_t gs = Read<uintptr_t>(world + O::GameState);
    if (!Valid(gs)) { std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return; }

    uintptr_t arrData = Read<uintptr_t>(gs + O::PlayerArray);
    int arrNum = Read<int>(gs + O::PlayerArray + 8);
    if (!Valid(arrData) || arrNum <= 0 || arrNum > 200) {
        std::lock_guard<std::mutex> lk(g_mtx); g_items.swap(out); return;
    }

    for (int i = 0; i < arrNum; i++) {
        uintptr_t ps = Read<uintptr_t>(arrData + (size_t)i * 8);
        if (!Valid(ps) || ps == localPS) continue;

        uintptr_t pawn = Read<uintptr_t>(ps + O::PawnPrivate);
        if (!Valid(pawn) || pawn == localPawn) continue;

        int hp = (int)Read<float>(ps + O::Health);
        if (hp <= 0) continue;

        int team = (int)Read<uint8_t>(ps + O::TeamIndex);
        if (g_team && team == localTeam) continue;

        uintptr_t mesh = Read<uintptr_t>(pawn + O::Mesh);
        if (!Valid(mesh)) continue;

        uintptr_t bones = Read<uintptr_t>(mesh + O::BoneArray);
        if (!Valid(bones)) continue;

        V3 head = ReadBone(bones, O::HEAD_BONE);
        V3 feet = ReadBone(bones, O::ROOT_BONE);
        feet.z -= 8.0;

        V3 delta{ head.x - cam.x, head.y - cam.y, head.z - cam.z };
        double dist = sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z) / 100.0;
        if (dist > 500.0) continue;

        float hx, hy, fx, fy;
        if (!W2S(head, cam, rot, fov, hx, hy)) continue;
        if (!W2S(feet, cam, rot, fov, fx, fy)) continue;

        float hgt = fy - hy;
        if (hgt < 4.0f || hgt > g_h) continue;
        float wid = hgt * 0.55f;

        Item it{};
        it.x1 = hx - wid * 0.5f; it.x2 = hx + wid * 0.5f;
        it.y1 = hy;              it.y2 = fy;
        it.dist = dist;
        it.hp = hp;
        it.sh = (int)Read<float>(ps + O::Shield);
        it.dbno = Read<uint8_t>(pawn + O::bIsDBNO) != 0;
        if (g_names) GetName(ps, it.name, sizeof(it.name));
        out.push_back(it);
    }

    std::lock_guard<std::mutex> lk(g_mtx);
    g_items.swap(out);
}

// ------------------------------------------------------------
//  Rendu
// ------------------------------------------------------------
static void DrawBox(HDC dc, int x, int y, int w, int h, COLORREF c) {
    HPEN pen = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBr  = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, x, y, x + w, y + h);
    SelectObject(dc, oldPen); SelectObject(dc, oldBr);
    DeleteObject(pen);
}

static void DrawTextAt(HDC dc, int x, int y, COLORREF c, const char* s, bool center) {
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    RECT r{ x - 90, y, x + 90, y + 16 };
    DrawTextA(dc, s, -1, &r, DT_SINGLELINE | (center ? DT_CENTER : DT_LEFT) | DT_NOCLIP);
}

static void Draw() {
    if (!g_memdc) return;

    RECT full{ 0, 0, g_w, g_h };
    FillRect(g_memdc, &full, g_bg);
    SelectObject(g_memdc, g_font);

    if (g_esp) {
        std::vector<Item> items;
        { std::lock_guard<std::mutex> lk(g_mtx); items = g_items; }

        for (const Item& it : items) {
            COLORREF c = (it.dbno && g_dbnomark) ? RGB(255, 210, 0) : RGB(255, 70, 70);
            DrawBox(g_memdc, (int)it.x1, (int)it.y1,
                    (int)(it.x2 - it.x1), (int)(it.y2 - it.y1), c);

            char buf[96];
            if (g_names && it.name[0]) {
                _snprintf_s(buf, sizeof(buf), _TRUNCATE, "%s", it.name);
                DrawTextAt(g_memdc, (int)((it.x1 + it.x2) * 0.5f), (int)it.y1 - 16, c, buf, true);
            }
            _snprintf_s(buf, sizeof(buf), _TRUNCATE, "[%.0fm] %d|%d", it.dist, it.hp, it.sh);
            DrawTextAt(g_memdc, (int)((it.x1 + it.x2) * 0.5f), (int)it.y2 + 2, c, buf, true);
        }
    }

    char status[128];
    _snprintf_s(status, sizeof(status), _TRUNCATE,
                "ESP %s | TEAM %s | NAMES %s  [INS][F1][F2][DEL]",
                g_esp ? "ON" : "OFF", g_team ? "ON" : "OFF", g_names ? "ON" : "OFF");
    DrawTextAt(g_memdc, 20, 12, RGB(0, 255, 140), status, false);

    HDC wdc = GetDC(g_hwnd);
    BitBlt(wdc, 0, 0, g_w, g_h, g_memdc, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, wdc);
}

// ------------------------------------------------------------
//  Overlay
// ------------------------------------------------------------
static void CreateBackbuffer() {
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

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

static DWORD WINAPI OverlayThread(LPVOID) {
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
    ShowWindow(g_hwnd, SW_SHOW);

    CreateBackbuffer();
    g_font = CreateFontA(13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                         DEFAULT_PITCH | FF_SWISS, "Verdana");
    g_bg = CreateSolidBrush(RGB(0, 0, 0));

    DWORD lastPos = 0, lastKey = 0;

    while (g_run) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_run = false; break; }
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }

        if (GetAsyncKeyState(VK_DELETE) & 0x8000) { g_run = false; break; }

        if ((GetAsyncKeyState(VK_INSERT) & 0x8000) && GetTickCount() - lastKey > 150) {
            g_esp = !g_esp; lastKey = GetTickCount();
            if (!g_esp) Detach();
        }
        if ((GetAsyncKeyState(VK_F1) & 0x8000) && GetTickCount() - lastKey > 150) {
            g_team = !g_team; lastKey = GetTickCount();
        }
        if ((GetAsyncKeyState(VK_F2) & 0x8000) && GetTickCount() - lastKey > 150) {
            g_names = !g_names; lastKey = GetTickCount();
        }

        if (GetSystemMetrics(SM_CXSCREEN) != g_w || GetSystemMetrics(SM_CYSCREEN) != g_h) {
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                         GetSystemMetrics(SM_CYSCREEN), SWP_NOACTIVATE);
            CreateBackbuffer();
        }
        if (GetTickCount() - lastPos > 1000) {
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            lastPos = GetTickCount();
        }

        Tick();
        Draw();
        JitterSleep();
    }

    if (g_font) DeleteObject(g_font);
    if (g_bg)   DeleteObject(g_bg);
    if (g_memdc) { SelectObject(g_memdc, g_old); DeleteObject(g_bmp); DeleteDC(g_memdc); }
    DestroyWindow(g_hwnd);
    return 0;
}

int main() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_ntrvm  = (pNtRVM)GetProcAddress(nt, "NtReadVirtualMemory");
    g_ntopen = (pNtOpenProc)GetProcAddress(nt, "NtOpenProcess");

    HANDLE t = CreateThread(nullptr, 0, OverlayThread, nullptr, 0, nullptr);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    Detach();
    return 0;
}