// Coleta das medidas do sistema, só com APIs disponíveis a um usuário comum.
#pragma once
#include <windows.h>
#include <pdh.h>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

inline constexpr double kNone = std::numeric_limits<double>::quiet_NaN();  // sem leitura

struct Gpu {
    std::wstring name;
    LUID luid{};
    UINT handle = 0;              // D3DKMT_HANDLE
    uint64_t dedicatedBytes = 0;
    bool software = false;
};

struct GpuReading {
    double usage = kNone;         // %, motor mais ocupado
    double celsius = kNone;
    LONG status = 0;              // NTSTATUS da leitura de temperatura
};

struct Zone { std::wstring name; double celsius = kNone; };

struct Process {
    std::wstring name;
    uint32_t pid = 0;
    uint64_t privateBytes = 0;    // memória privada residente
    double cpu = 0;               // % da máquina inteira
    double io = 0;                // bytes/s, leitura + escrita, todo tipo de E/S
};

struct Sample {
    uint64_t memUsed = 0, memTotal = 0;
    double cpu = kNone;                  // %
    std::vector<GpuReading> gpus;        // mesma ordem de Sampler::gpus()
    std::vector<Zone> zones;             // zonas térmicas ACPI
    PDH_STATUS zoneStatus = 0;           // resultado da leitura do contador
    DWORD zoneInstances = 0;             // instâncias devolvidas, válidas ou não
    std::vector<Process> processes;
    double msSystem = 0, msPdh = 0, msGpuTemp = 0, msProcesses = 0;  // custo da coleta
};

class Sampler {
public:
    Sampler();
    ~Sampler();
    Sampler(const Sampler&) = delete;
    Sampler& operator=(const Sampler&) = delete;

    Sample sample();  // na primeira chamada, as taxas ainda não existem

    const std::vector<Gpu>& gpus() const { return gpus_; }
    int selectedGpu() const { return gpu_; }            // -1 = nenhuma
    PDH_STATUS gpuCounterStatus() const { return stGpu_; }
    PDH_STATUS zoneCounterStatus() const { return stZone_; }

private:
    struct Prev { uint64_t cpu, io; };
    using Key = std::pair<uint32_t, int64_t>;           // PID + hora de criação

    void findGpus();
    void readSystem(Sample&);
    void readPdh(Sample&);
    void readGpuTemp(Sample&);
    void readProcesses(Sample&);

    std::vector<Gpu> gpus_;
    int gpu_ = -1;
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER cGpu_ = nullptr, cZone_ = nullptr;
    PDH_STATUS stGpu_ = 0, stZone_ = 0;
    uint64_t idle_ = 0, total_ = 0;
    bool haveTimes_ = false;
    std::map<Key, Prev> prev_;
    int64_t prevQpc_ = 0;
    std::vector<uint64_t> buf_;                          // uint64_t: alinhamento de 8 bytes
};
