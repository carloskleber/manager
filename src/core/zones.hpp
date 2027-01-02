// Zonas térmicas: só valem as que já mudaram de valor. Há máquinas em que a zona é um
// número fixo, sem sensor (https://github.com/runcat-dev/RunCat365/pull/323).
#pragma once
#include <cmath>
#include <limits>
#include <map>
#include <string>

namespace core {

class ZoneFilter {
public:
    void add(const std::wstring& name, double celsius) {
        if (std::isnan(celsius)) return;
        auto [it, isNew] = zones_.try_emplace(name, Zone{celsius, false});
        if (!isNew && celsius != it->second.first) it->second.moved = true;
        if (it->second.moved) sum_ += celsius, ++count_;
    }
    // Média das zonas válidas somadas desde a última chamada; NaN se nenhuma.
    double take() {
        const double m = count_ ? sum_ / count_ : std::numeric_limits<double>::quiet_NaN();
        sum_ = 0; count_ = 0;
        return m;
    }

private:
    struct Zone { double first; bool moved; };
    std::map<std::wstring, Zone> zones_;
    double sum_ = 0;
    int count_ = 0;
};

}  // namespace core
