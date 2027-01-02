#include "core/processes.hpp"
#include <algorithm>

namespace core {

void ProcessRates::push(double seconds, std::vector<ProcessCounters> list) {
    current_ = std::move(list);
    Snapshot s{seconds, {}};
    for (const auto& p : current_) s.p[{p.pid, p.created}] = {p.cpu100ns, p.ioBytes, p.privateBytes};
    snaps_.push_back(std::move(s));
    if (snaps_.size() > size_t(kMaxAverage) + 1) snaps_.pop_front();
}

std::vector<ProcessRow> ProcessRates::top(Criterion c, size_t count, int n, double cores) const {
    std::vector<ProcessRow> rows;
    if (snaps_.empty()) return rows;
    const size_t last = snaps_.size() - 1;
    const size_t first = last > size_t(n) ? last - size_t(n) : 0;
    rows.reserve(current_.size());
    for (const auto& p : current_) {
        ProcessRow r{p.name, p.pid, 0, 0, 0};
        const std::pair key{p.pid, p.created};
        // Taxa entre a foto mais antiga do intervalo em que o processo já existia e a atual.
        // A memória é a média das mesmas n fotos mais recentes.
        double mem = 0;
        int nm = 0;
        bool rate = false;
        for (size_t i = first; i <= last; ++i) {
            const auto it = snaps_[i].p.find(key);
            if (it == snaps_[i].p.end()) continue;
            const double dt = snaps_[last].t - snaps_[i].t;
            if (!rate && dt > 0) {
                r.cpu = double(p.cpu100ns - it->second.cpu) / 1e7 / dt / cores * 100;
                r.io = double(p.ioBytes - it->second.io) / dt;
                rate = true;
            }
            if (last - i < size_t(n)) mem += double(it->second.memory), ++nm;
        }
        r.memory = nm ? mem / nm : double(p.privateBytes);
        rows.push_back(std::move(r));
    }
    const auto key = [c](const ProcessRow& r) { return c == Criterion::Cpu ? r.cpu : c == Criterion::Memory ? r.memory : r.io; };
    count = std::min(count, rows.size());
    // Empates se resolvem pela memória e pelo PID, para as linhas não trocarem de lugar à toa.
    std::partial_sort(rows.begin(), rows.begin() + std::ptrdiff_t(count), rows.end(), [&](const ProcessRow& a, const ProcessRow& b) {
        if (key(a) != key(b)) return key(a) > key(b);
        return a.memory != b.memory ? a.memory > b.memory : a.pid < b.pid;
    });
    rows.resize(count);
    return rows;
}

}  // namespace core
