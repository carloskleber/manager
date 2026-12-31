#include "win/renderer.hpp"
#include "core/format.hpp"
#include <algorithm>
#include <cmath>

using namespace core;

namespace {

constexpr COLORREF kSurface = RGB(0xff, 0xff, 0xff), kText = RGB(0x19, 0x19, 0x19), kMuted = RGB(0x66, 0x66, 0x66),
                   kGrid = RGB(0xe6, 0xe6, 0xe6), kHeader = RGB(0xf5, 0xf5, 0xf5);
// Cor por componente, igual nos dois gráficos. As três se distinguem também com daltonismo.
constexpr COLORREF kCpu = RGB(0x25, 0x7d, 0xe0), kMemory = RGB(0xf4, 0x72, 0x30), kGpu = RGB(0x00, 0xb8, 0x94);

COLORREF color(Series s) { return s == Memory ? kMemory : s == GpuUse || s == GpuTemp ? kGpu : kCpu; }

void fill(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, HBRUSH(GetStockObject(DC_BRUSH)));
}

void text(HDC dc, const std::wstring& s, RECT r, UINT align, COLORREF c) {
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), int(s.size()), &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

int textWidth(HDC dc, const std::wstring& s) {
    SIZE z{};
    GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &z);
    return z.cx;
}

}  // namespace

void Renderer::freeFonts() {
    if (font_) DeleteObject(font_);
    if (bold_) DeleteObject(bold_);
    font_ = bold_ = nullptr;
}

void Renderer::setDpi(UINT dpi) {
    if (dpi == dpi_) return;
    dpi_ = dpi;
    freeFonts();
    LOGFONTW f{};
    f.lfHeight = -MulDiv(9, int(dpi), 72);
    f.lfQuality = CLEARTYPE_QUALITY;
    f.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(f.lfFaceName, L"Segoe UI");
    font_ = CreateFontIndirectW(&f);
    f.lfWeight = FW_SEMIBOLD;
    bold_ = CreateFontIndirectW(&f);
    line_ = px(20);
}

void Renderer::draw(HDC dc, const RECT& rc, const View& v, const Settings& s) {
    fill(dc, rc, kSurface);
    SetBkMode(dc, TRANSPARENT);
    const int m = px(12);
    const int tableH = line_ * 7 + px(6);
    const int chartsBottom = rc.bottom - m - tableH - m;
    const int usable = chartsBottom - (rc.top + m) - m;
    const RECT a{rc.left + m, rc.top + m, rc.right - m, rc.top + m + usable * 11 / 20};
    const RECT b{a.left, a.bottom + m, a.right, chartsBottom};

    const History& h = *v.history;
    const int64_t t0 = v.now - s.windowMs;
    const auto label = [&](Series x, const wchar_t* unit) {
        const float last = h.last(x, s.average), mean = h.mean(x, t0);
        std::wstring t = number(last, 1, unit);
        if (!std::isnan(mean)) t += L" (" + number(mean, 1) + L")";
        return t;
    };
    const double gb = 1073741824.0;
    std::vector<Item> use{
        {Cpu, L"CPU", label(Cpu, L" %")},
        {Memory, L"Memória", label(Memory, L" %") + L", " + number(double(v.memUsed) / gb, 1) + L" de " + number(double(v.memTotal) / gb, 1, L" GB")},
        {GpuUse, L"GPU", label(GpuUse, L" %")}};
    chart(dc, a, v, s, L"Uso", use, 0, 100, 25, L" %");

    std::vector<Item> temp{{CpuTemp, v.cpuTempName, label(CpuTemp, L" °C")}};
    if (v.showGpuTemp) temp.push_back({GpuTemp, L"GPU", label(GpuTemp, L" °C")});
    float top = 0;
    for (const Row& r : h.rows())
        if (r.ms >= t0) for (const Series x : {CpuTemp, GpuTemp}) if (r.v[x] > top) top = r.v[x];
    chart(dc, b, v, s, L"Temperatura", temp, 20, tempTop(top), 20, L" °C");

    table(dc, {a.left, rc.bottom - m - tableH, a.right, rc.bottom - m}, v, s);
}

void Renderer::chart(HDC dc, RECT r, const View& v, const Settings& s, const wchar_t* title, const std::vector<Item>& items,
                     float lo, float hi, float step, const wchar_t* unit) {
    const HGDIOBJ oldFont = SelectObject(dc, bold_);
    const RECT head{r.left, r.top, r.right, r.top + line_};
    text(dc, title, head, DT_LEFT, kText);
    const int tw = textWidth(dc, title) + px(8);
    SelectObject(dc, font_);
    std::wstring note = s.average > 1 ? L"média móvel de " + std::to_wstring(s.average) + L" valores" : L"valor instantâneo";
    text(dc, note + L" (entre parênteses, a média da janela de " + duration(s.windowMs) + L")", {r.left + tw, head.top, r.right, head.bottom}, DT_LEFT, kMuted);

    // Legenda
    int x = r.left;
    const int ly = r.top + line_, sw = px(10);
    for (const Item& it : items) {
        const int cy = ly + line_ / 2;
        fill(dc, {x, cy - px(1), x + sw, cy + px(2)}, color(it.series));
        x += sw + px(5);
        text(dc, it.name, {x, ly, r.right, ly + line_}, DT_LEFT, kMuted);
        x += textWidth(dc, it.name) + px(5);
        text(dc, it.text, {x, ly, r.right, ly + line_}, DT_LEFT, kText);
        x += textWidth(dc, it.text) + px(18);
    }

    const RECT p{r.left + px(48), ly + line_ + px(6), r.right - px(4), r.bottom - line_ - px(2)};
    const int w = p.right - p.left, hgt = p.bottom - p.top;
    if (w > px(40) && hgt > px(20)) {
        const auto yOf = [&](float y) { return p.bottom - int(std::lround((std::clamp(y, lo, hi) - lo) / (hi - lo) * float(hgt))); };
        // Pula marcas quando a janela é baixa demais para os rótulos.
        while (step * float(hgt) / (hi - lo) < float(line_) * 0.8f && step < hi - lo) step *= 2;
        for (float y = lo; y <= hi + 0.01f; y += step) {
            const int yy = yOf(y);
            fill(dc, {p.left, yy, p.right, yy + 1}, kGrid);
            text(dc, number(y, 0, unit), {r.left, yy - line_ / 2, p.left - px(6), yy + line_ / 2}, DT_RIGHT, kMuted);
        }
        const int64_t ts = timeStep(s.windowMs);
        for (int64_t t = 0; t <= s.windowMs; t += ts) {
            const int xx = p.right - int(t * w / s.windowMs);
            fill(dc, {xx, p.top, xx + 1, p.bottom}, kGrid);
            const std::wstring lab = t ? L"-" + duration(t) : L"agora";
            const int half = px(30);
            RECT lr{xx - half, p.bottom + px(5), xx + half, p.bottom + px(5) + line_};
            UINT al = DT_CENTER;
            if (lr.right > r.right) lr = {r.right - 2 * half, lr.top, r.right, lr.bottom}, al = DT_RIGHT;
            text(dc, lab, lr, al, kMuted);
        }
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, p.left, p.top - px(1), p.right + 1, p.bottom + px(1));
        const LOGBRUSH lb{BS_SOLID, 0, 0};
        std::vector<POINT> pts;
        // Da última para a primeira: a primeira da legenda fica por cima.
        for (auto it = items.rbegin(); it != items.rend(); ++it) {
            LOGBRUSH b = lb;
            b.lbColor = color(it->series);
            const HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, DWORD(px(2)), &b, 0, nullptr);
            const HGDIOBJ old = SelectObject(dc, pen);
            for (const core::Polyline& l : v.history->plot(it->series, s.average, v.now - s.windowMs, v.now, w)) {
                pts.clear();
                for (const Point& q : l) pts.push_back({p.left + q.x, yOf(q.y)});
                if (pts.size() == 1) pts.push_back({pts[0].x + 1, pts[0].y});
                ::Polyline(dc, pts.data(), int(pts.size()));
            }
            SelectObject(dc, old);
            DeleteObject(pen);
        }
        RestoreDC(dc, saved);
    }
    SelectObject(dc, oldFont);
}

void Renderer::table(HDC dc, RECT r, const View& v, const Settings& s) {
    const wchar_t* names[] = {L"CPU (%)", L"Memória (MB)", L"E/S (MB/s)"};
    const wchar_t* by[] = {L"CPU", L"memória", L"E/S"};
    const HGDIOBJ oldFont = SelectObject(dc, bold_);
    text(dc, std::wstring(L"5 processos mais intensos por ") + by[int(s.criterion)], {r.left, r.top, r.right, r.top + line_}, DT_LEFT, kText);

    const int cw = px(108), pw = px(70), pad = px(8);
    const int xs = r.right - 3 * cw, xp = xs - pw;
    int y = r.top + line_ + px(3);
    fill(dc, {r.left, y, r.right, y + line_}, kHeader);
    SelectObject(dc, font_);
    text(dc, L"Nome", {r.left + pad, y, xp, y + line_}, DT_LEFT, kMuted);
    text(dc, L"PID", {xp, y, xs - pad, y + line_}, DT_RIGHT, kMuted);
    for (int i = 0; i < 3; ++i) {
        const bool on = i == int(s.criterion);
        headers_[i] = {xs + i * cw, y, xs + (i + 1) * cw, y + line_};
        SelectObject(dc, on ? bold_ : font_);
        RECT c = headers_[i];
        c.right -= pad;
        text(dc, std::wstring(on ? L"▼ " : L"") + names[i], c, DT_RIGHT, on ? kText : kMuted);
    }
    SelectObject(dc, font_);
    const double mb = 1048576.0;
    for (const ProcessRow& p : v.top) {
        y += line_;
        text(dc, p.name, {r.left + pad, y, xp, y + line_}, DT_LEFT, kText);
        text(dc, std::to_wstring(p.pid), {xp, y, xs - pad, y + line_}, DT_RIGHT, kMuted);
        const std::wstring cells[] = {number(p.cpu, 1), number(p.memory / mb, 1), number(p.io / mb, 2)};
        for (int i = 0; i < 3; ++i) text(dc, cells[i], {xs + i * cw, y, xs + (i + 1) * cw - pad, y + line_}, DT_RIGHT, kText);
    }
    SelectObject(dc, oldFont);
}

bool Renderer::hitCriterion(POINT p, Criterion& c) const {
    for (int i = 0; i < 3; ++i)
        if (PtInRect(&headers_[i], p)) { c = Criterion(i); return true; }
    return false;
}
