#include "core/zones.hpp"
#include "res/resource.h"
#include "win/renderer.hpp"
#include "win/sampler.hpp"
#include <windowsx.h>
#include <algorithm>
#include <iterator>
#include <memory>

namespace {

constexpr int kIntervals[] = {500, 1000, 2000, 5000, 10000};
constexpr int kWindows[] = {60'000, 300'000, 900'000, 3'600'000, 86'400'000};
constexpr int kAverages[] = {1, 2, 3, 4, 5};
constexpr UINT_PTR kTimer = 1;

struct App {
    HWND wnd = nullptr;
    Settings cfg;
    Sampler sampler;
    core::History history;
    core::ProcessRates rates;
    core::ZoneFilter zones;
    Renderer renderer;
    View view;
    std::wstring ini;
    App() { view.history = &history; }
};
std::unique_ptr<App> g;

int64_t nowMs() { return int64_t(GetTickCount64()); }

// ---- Preferências em %APPDATA%\Manager\config.ini

template <size_t N>
int pick(const int (&list)[N], int v, int def) { return std::find(list, list + N, v) != list + N ? v : def; }

int getInt(const wchar_t* key, int def) { return int(GetPrivateProfileIntW(L"exibicao", key, def, g->ini.c_str())); }
void putInt(const wchar_t* key, int v) { WritePrivateProfileStringW(L"exibicao", key, std::to_wstring(v).c_str(), g->ini.c_str()); }

void loadConfig(RECT& pos) {
    wchar_t dir[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    g->ini = std::wstring(dir) + L"\\Manager\\config.ini";
    Settings& c = g->cfg;
    c.intervalMs = pick(kIntervals, getInt(L"intervalo_ms", 0), c.intervalMs);
    c.windowMs = pick(kWindows, getInt(L"janela_ms", 0), c.windowMs);
    c.average = pick(kAverages, getInt(L"media", 0), c.average);
    c.criterion = core::Criterion(std::clamp(getInt(L"criterio", 0), 0, 2));
    const int w = getInt(L"largura", 0), h = getInt(L"altura", 0);
    if (w > 0 && h > 0) {
        const RECT r{getInt(L"x", 0), getInt(L"y", 0), getInt(L"x", 0) + w, getInt(L"y", 0) + h};
        if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) pos = r;  // ignora posição em monitor retirado
    }
}

void saveConfig() {
    if (g->ini.empty()) return;
    CreateDirectoryW(g->ini.substr(0, g->ini.rfind(L'\\')).c_str(), nullptr);
    putInt(L"intervalo_ms", g->cfg.intervalMs);
    putInt(L"janela_ms", g->cfg.windowMs);
    putInt(L"media", g->cfg.average);
    putInt(L"criterio", int(g->cfg.criterion));
    WINDOWPLACEMENT p{};
    p.length = sizeof p;
    if (GetWindowPlacement(g->wnd, &p)) {
        const RECT& r = p.rcNormalPosition;
        putInt(L"x", r.left); putInt(L"y", r.top);
        putInt(L"largura", r.right - r.left); putInt(L"altura", r.bottom - r.top);
    }
}

// ---- Coleta

void refreshTop() { g->view.top = g->rates.top(g->cfg.criterion, 5, g->cfg.average, logicalCores()); }

void collect(bool first) {
    Sample s = g->sampler.sample();
    g->view.now = nowMs();
    g->view.memUsed = s.memUsed;
    g->view.memTotal = s.memTotal;
    g->rates.push(s.seconds, std::move(s.processes));
    refreshTop();

    for (const Zone& z : s.zones) g->zones.add(z.name, z.celsius);
    double cpuTemp = g->zones.take();
    const auto& gpus = g->sampler.gpus();
    const int sel = g->sampler.selectedGpu();
    bool chipIsSelected = false;
    if (cpuTemp == cpuTemp) {
        g->view.cpuTempName = L"Zona térmica";
    } else {
        // Sem zona térmica, a GPU integrada serve de aproximação: fica no mesmo chip da CPU.
        g->view.cpuTempName = L"CPU";
        for (size_t i = 0; i < gpus.size(); ++i)
            if (gpus[i].integrated() && s.gpus[i].celsius == s.gpus[i].celsius) {
                cpuTemp = s.gpus[i].celsius;
                chipIsSelected = int(i) == sel;
                g->view.cpuTempName = L"Temperatura do chip";
                break;
            }
    }
    g->view.showGpuTemp = !chipIsSelected;
    if (first) return;  // o uso da CPU precisa de duas leituras

    core::Row r{g->view.now, {}};
    r.v[core::Cpu] = float(s.cpu);
    r.v[core::Memory] = s.memTotal ? float(100.0 * double(s.memUsed) / double(s.memTotal)) : core::kNoValue;
    r.v[core::GpuUse] = sel >= 0 ? float(s.gpus[size_t(sel)].usage) : core::kNoValue;
    r.v[core::CpuTemp] = float(cpuTemp);
    r.v[core::GpuTemp] = sel >= 0 ? float(s.gpus[size_t(sel)].celsius) : core::kNoValue;
    g->history.push(r);
}

// ---- Janela

template <size_t N>
void checkRadio(HMENU m, UINT base, const int (&list)[N], int v) {
    const auto i = UINT(std::find(list, list + N, v) - list);
    CheckMenuRadioItem(m, base, base + UINT(N) - 1, base + i, MF_BYCOMMAND);
}

void updateMenu() {
    const HMENU m = GetMenu(g->wnd);
    checkRadio(m, ID_INTERVAL, kIntervals, g->cfg.intervalMs);
    checkRadio(m, ID_WINDOW, kWindows, g->cfg.windowMs);
    checkRadio(m, ID_AVERAGE, kAverages, g->cfg.average);
    CheckMenuRadioItem(m, ID_CRITERION, ID_CRITERION + 2, ID_CRITERION + UINT(g->cfg.criterion), MF_BYCOMMAND);
}

void apply() {
    updateMenu();
    refreshTop();
    InvalidateRect(g->wnd, nullptr, FALSE);
}

void command(UINT id) {
    if (id == ID_EXIT) { SendMessageW(g->wnd, WM_CLOSE, 0, 0); return; }
    if (id >= ID_INTERVAL && id < ID_INTERVAL + std::size(kIntervals)) {
        g->cfg.intervalMs = kIntervals[id - ID_INTERVAL];
        SetTimer(g->wnd, kTimer, UINT(g->cfg.intervalMs), nullptr);
    } else if (id >= ID_WINDOW && id < ID_WINDOW + std::size(kWindows)) {
        g->cfg.windowMs = kWindows[id - ID_WINDOW];
    } else if (id >= ID_AVERAGE && id < ID_AVERAGE + std::size(kAverages)) {
        g->cfg.average = kAverages[id - ID_AVERAGE];
    } else if (id >= ID_CRITERION && id < ID_CRITERION + 3) {
        g->cfg.criterion = core::Criterion(id - ID_CRITERION);
    } else {
        return;
    }
    apply();
}

void paint() {
    PAINTSTRUCT ps;
    const HDC dc = BeginPaint(g->wnd, &ps);
    RECT rc;
    GetClientRect(g->wnd, &rc);
    if (rc.right > 0 && rc.bottom > 0) {
        const HDC mem = CreateCompatibleDC(dc);
        const HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        const HGDIOBJ old = SelectObject(mem, bmp);
        g->renderer.draw(mem, rc, g->view, g->cfg);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
    }
    EndPaint(g->wnd, &ps);
}

LRESULT CALLBACK wndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g || !g->wnd) {
        if (g && msg == WM_NCCREATE) g->wnd = w;
        return DefWindowProcW(w, msg, wp, lp);
    }
    switch (msg) {
    case WM_TIMER:
        collect(false);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_PAINT:
        paint();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_COMMAND:
        command(LOWORD(wp));
        return 0;
    case WM_LBUTTONDOWN: {
        core::Criterion c;
        if (g->renderer.hitCriterion({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, c)) command(ID_CRITERION + UINT(c));
        return 0;
    }
    case WM_SETCURSOR: {
        POINT p;
        core::Criterion c;
        if (LOWORD(lp) == HTCLIENT && GetCursorPos(&p) && ScreenToClient(w, &p) && g->renderer.hitCriterion(p, c)) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_GETMINMAXINFO: {
        auto* m = reinterpret_cast<MINMAXINFO*>(lp);
        const int dpi = int(GetDpiForWindow(w));
        m->ptMinTrackSize = {MulDiv(600, dpi, 96), MulDiv(480, dpi, 96)};
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT& r = *reinterpret_cast<const RECT*>(lp);
        g->renderer.setDpi(HIWORD(wp));
        SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ENDSESSION:
        if (wp) saveConfig();
        return 0;
    case WM_DESTROY:
        saveConfig();
        KillTimer(w, kTimer);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    g = std::make_unique<App>();
    RECT pos{};
    loadConfig(pos);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hIcon = wc.hIconSm = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszMenuName = MAKEINTRESOURCEW(IDM_MAIN);
    wc.lpszClassName = L"Manager";
    RegisterClassExW(&wc);
    const HWND w = CreateWindowExW(0, wc.lpszClassName, L"Manager", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, 0, 0, 0,
                                   nullptr, nullptr, inst, nullptr);
    if (!w) return 1;
    const UINT dpi = GetDpiForWindow(w);
    g->renderer.setDpi(dpi);
    WINDOWPLACEMENT p{};
    p.length = sizeof p;
    GetWindowPlacement(w, &p);
    if (IsRectEmpty(&pos)) {
        const POINT o{p.rcNormalPosition.left, p.rcNormalPosition.top};
        pos = {o.x, o.y, o.x + MulDiv(760, int(dpi), 96), o.y + MulDiv(640, int(dpi), 96)};
    }
    p.rcNormalPosition = pos;
    p.showCmd = SW_HIDE;

    collect(true);
    updateMenu();
    SetTimer(w, kTimer, UINT(g->cfg.intervalMs), nullptr);
    SetWindowPlacement(w, &p);
    ShowWindow(w, show);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g.reset();
    return int(m.wParam);
}
