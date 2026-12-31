// Sonda: mostra o que um usuário comum consegue medir nesta máquina.
#include "win/sampler.hpp"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

static FILE* g_file = nullptr;

static void out(const char* fmt, ...) {
    char b[2048];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    fputs(b, stdout);
    if (g_file) fputs(b, g_file);
}

static std::string utf8(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}

static std::string num(double v, const char* unit) {
    if (std::isnan(v)) return "indisponível";
    char b[48];
    snprintf(b, sizeof b, "%.1f %s", v, unit);
    return b;
}

static bool elevated() {
    HANDLE t;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
    TOKEN_ELEVATION e{};
    DWORD n;
    const BOOL ok = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n);
    CloseHandle(t);
    return ok && e.TokenIsElevated;
}

template <class F>
static void top5(const char* title, std::vector<Process>& v, F key) {
    const size_t n = std::min<size_t>(5, v.size());
    std::partial_sort(v.begin(), v.begin() + n, v.end(), [&](const Process& a, const Process& b) { return key(a) > key(b); });
    out("\n5 processos mais intensos por %s\n     PID    CPU %%  Memória MB   E/S MB/s  Nome\n", title);
    for (size_t i = 0; i < n; ++i)
        out("%8u %8.1f %11.1f %10.2f  %s\n", v[i].pid, v[i].cpu, v[i].privateBytes / 1048576.0, v[i].io / 1048576.0, utf8(v[i].name).c_str());
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    const int count = std::max(1, argc > 1 ? atoi(argv[1]) : 10);
    const DWORD interval = DWORD(std::max(100, argc > 2 ? atoi(argv[2]) : 1000));
    if (fopen_s(&g_file, "sonda.txt", "wb")) g_file = nullptr;

    Sampler sampler;
    out("Executando como administrador: %s\n", elevated() ? "sim" : "não");
    out("Contador de GPU (PDH): 0x%08lX\nContador de zona térmica (PDH): 0x%08lX\n",
        (unsigned long)sampler.gpuCounterStatus(), (unsigned long)sampler.zoneCounterStatus());
    out("\nAdaptadores de vídeo (* = escolhido)\n");
    for (size_t i = 0; i < sampler.gpus().size(); ++i) {
        const Gpu& g = sampler.gpus()[i];
        out(" %c %s, %.0f MB dedicados%s\n", int(i) == sampler.selectedGpu() ? '*' : ' ', utf8(g.name).c_str(),
            g.dedicatedBytes / 1048576.0, g.software ? " (software ou só vídeo)" : "");
    }
    if (sampler.gpus().empty()) out("   nenhum\n");

    out("\n%d amostras a cada %lu ms\n", count, (unsigned long)interval);
    sampler.sample();  // referência para as taxas
    Sample s;
    for (int i = 1; i <= count; ++i) {
        Sleep(interval);
        s = sampler.sample();
        out("%3d  Memória %.2f de %.2f GB | CPU %s | coleta %.1f ms\n", i, s.memUsed / 1073741824.0,
            s.memTotal / 1073741824.0, num(s.cpu, "%").c_str(), s.msSystem + s.msPdh + s.msGpuTemp + s.msProcesses);
        for (size_t g = 0; g < s.gpus.size(); ++g)
            if (!sampler.gpus()[g].software)
                out("     %s: %s, %s (0x%08lX)\n", utf8(sampler.gpus()[g].name).c_str(), num(s.gpus[g].usage, "%").c_str(),
                    num(s.gpus[g].celsius, "°C").c_str(), (unsigned long)s.gpus[g].status);
        for (const Zone& z : s.zones) out("     Zona térmica %s: %s\n", utf8(z.name).c_str(), num(z.celsius, "°C").c_str());
        if (s.zones.empty())
            out("     Zona térmica: indisponível (leitura 0x%08lX, %lu instâncias)\n", (unsigned long)s.zoneStatus, (unsigned long)s.zoneInstances);
    }
    out("\nCusto da última coleta: sistema %.2f ms, PDH %.2f ms, temp. GPU %.2f ms, processos %.2f ms\n",
        s.msSystem, s.msPdh, s.msGpuTemp, s.msProcesses);
    out("Processos visíveis: %zu\n", s.processes.size());
    top5("CPU", s.processes, [](const Process& p) { return p.cpu; });
    top5("memória", s.processes, [](const Process& p) { return double(p.privateBytes); });
    top5("E/S", s.processes, [](const Process& p) { return p.io; });
    if (g_file) fclose(g_file);

    DWORD ids[2];
    if (argc == 1 && GetConsoleProcessList(ids, 2) == 1) {  // aberto com duplo clique: segura a janela
        printf("\nResultado salvo em sonda.txt. Enter para sair.");
        (void)getchar();
    }
}
