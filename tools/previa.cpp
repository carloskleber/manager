// Desenha a janela com dados simulados num BMP, para conferir o leiaute sem sensores.
// Uso: previa saida.bmp [chip|dedicada] [largura altura dpi]
#include "win/renderer.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const bool chip = argc < 3 || !std::strcmp(argv[2], "chip");
    const int w = argc > 3 ? atoi(argv[3]) : 744, h = argc > 4 ? atoi(argv[4]) : 580, dpi = argc > 5 ? atoi(argv[5]) : 96;
    Settings s;
    s.average = chip ? 1 : 3;
    s.criterion = chip ? core::Criterion::Cpu : core::Criterion::Memory;
    core::History hist;
    for (int i = 0; i <= 420; ++i) {
        const float t = float(i), load = i > 200 && i < 320 ? 45.0f : 8.0f;
        const float cpu = load + 6 * std::sin(t * 1.7f) + 4 * std::sin(t * 0.37f), gpu = 18 + 12 * std::sin(t / 40);
        const float heat = 50 + (i > 200 ? 18 * (1 - std::exp(-(t - 200) / 30)) : 0) - (i > 320 ? 14 * (1 - std::exp(-(t - 320) / 30)) : 0);
        hist.push({i * 1000, {std::fmax(0.0f, cpu), 36 + t / 60, gpu, chip ? heat : core::kNoValue, chip ? heat : 44 + gpu / 2}});
    }
    View v;
    v.history = &hist;
    v.now = 420'000;
    v.memTotal = 33'390'000'000;
    v.memUsed = 14'350'000'000;
    v.cpuTempName = chip ? L"Temperatura do chip" : L"CPU";
    v.showGpuTemp = !chip;
    v.top = {{L"simulacao.exe", 23892, 55.3, 687.2 * 1048576, 0}, {L"navegador.exe", 11848, 3.2, 4322.6 * 1048576, 1.4 * 1048576},
             {L"System", 4, 1.2, 0, 0.12 * 1048576}, {L"um_nome_de_processo_bem_comprido_para_testar_o_corte.exe", 10416, 0.4, 35.1 * 1048576, 0},
             {L"explorer.exe", 19556, 0.1, 301.9 * 1048576, 0}};

    BITMAPINFOHEADER bi{sizeof bi, w, h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bmp = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) return 1;
    SelectObject(dc, bmp);
    Renderer r;
    r.setDpi(UINT(dpi));
    r.draw(dc, {0, 0, w, h}, v, s);
    GdiFlush();
    const DWORD size = DWORD(w * h * 4);
    BITMAPFILEHEADER fh{0x4D42, DWORD(sizeof fh + sizeof bi + size), 0, 0, DWORD(sizeof fh + sizeof bi)};
    FILE* f = nullptr;
    if (fopen_s(&f, argv[1], "wb")) return 1;
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bi, sizeof bi, 1, f);
    fwrite(bits, size, 1, f);
    fclose(f);
}
