// Taxas por processo e seleção dos mais intensos.
#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace core {

inline constexpr int kMaxAverage = 5;

struct ProcessCounters {       // valores acumulados, lidos do sistema
    std::wstring name;
    uint32_t pid = 0;
    int64_t created = 0;       // com o PID, identifica o processo: o Windows reaproveita PIDs
    uint64_t cpu100ns = 0;     // kernel + usuário
    uint64_t ioBytes = 0;      // leitura + escrita, todo tipo de E/S
    uint64_t privateBytes = 0; // memória privada residente
};

struct ProcessRow {
    std::wstring name;
    uint32_t pid = 0;
    double cpu = 0;            // % da máquina inteira
    double memory = 0;         // bytes
    double io = 0;             // bytes/s
};

enum class Criterion { Cpu, Memory, Io };

class ProcessRates {
public:
    void push(double seconds, std::vector<ProcessCounters> list);
    // Os count mais intensos, com as taxas dos últimos n intervalos (n = 1: instantâneo).
    std::vector<ProcessRow> top(Criterion c, size_t count, int n, double cores) const;
    size_t processCount() const { return current_.size(); }

private:
    struct Counters { uint64_t cpu, io, memory; };
    struct Snapshot { double t; std::map<std::pair<uint32_t, int64_t>, Counters> p; };
    std::deque<Snapshot> snaps_;  // da mais antiga para a mais nova
    std::vector<ProcessCounters> current_;
};

}  // namespace core
