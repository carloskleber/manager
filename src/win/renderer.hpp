// Desenho da janela num HDC, sem depender da coleta.
#pragma once
#include "core/history.hpp"
#include "core/processes.hpp"
#include <windows.h>
#include <string>
#include <vector>

struct Settings {
    int intervalMs = 1000;
    int windowMs = 300'000;
    int average = 1;                       // 1 = instantâneo; 2 a 5 = média móvel
    core::Criterion criterion = core::Criterion::Cpu;
};

struct View {
    const core::History* history = nullptr;
    int64_t now = 0;                       // ms, mesma escala do histórico
    uint64_t memUsed = 0, memTotal = 0;
    std::wstring cpuTempName = L"CPU";     // muda conforme a origem da leitura
    bool showGpuTemp = true;               // falso quando a GPU integrada já é a "Temperatura do chip"
    std::vector<core::ProcessRow> top;
};

class Renderer {
public:
    ~Renderer() { freeFonts(); }
    void setDpi(UINT dpi);
    void draw(HDC dc, const RECT& client, const View& v, const Settings& s);
    // Cabeçalho da tabela sob o ponto; falso se não houver.
    bool hitCriterion(POINT p, core::Criterion& c) const;
    int px(int v) const { return MulDiv(v, int(dpi_), 96); }

private:
    struct Item { core::Series series; std::wstring name, text; };
    void chart(HDC dc, RECT r, const View& v, const Settings& s, const wchar_t* title, const std::vector<Item>& items,
               float lo, float hi, float step, const wchar_t* unit);
    void table(HDC dc, RECT r, const View& v, const Settings& s);
    void freeFonts();

    UINT dpi_ = 0;
    HFONT font_ = nullptr, bold_ = nullptr;
    int line_ = 0;                         // altura de uma linha de texto
    RECT headers_[3]{};
};
