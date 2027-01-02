// Séries do gráfico: amostras com horário, média móvel e redução para a tela.
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace core {

inline constexpr float kNoValue = std::numeric_limits<float>::quiet_NaN();
inline constexpr int64_t kGapMs = 25'000;               // acima disso (suspensão), a linha se interrompe
inline constexpr int64_t kKeepMs = 24LL * 3600 * 1000;  // maior janela oferecida

enum Series { Cpu, Memory, GpuUse, CpuTemp, GpuTemp, kSeriesCount };

struct Row { int64_t ms; float v[kSeriesCount]; };
struct Point { int x; float y; };
using Polyline = std::vector<Point>;

class History {
public:
    void push(const Row& r);
    const std::vector<Row>& rows() const { return rows_; }

    // Média dos últimos n valores até a linha i (n = 1: instantâneo).
    float value(size_t i, Series s, int n) const;
    float last(Series s, int n) const { return rows_.empty() ? kNoValue : value(rows_.size() - 1, s, n); }
    // Média de todos os valores a partir de t0.
    float mean(Series s, int64_t t0) const;
    // Linhas do gráfico em [t0, t1] sobre width pixels. Quando várias amostras caem na mesma
    // coluna, ficam o mínimo e o máximo, para um pico curto não sumir na janela longa.
    std::vector<Polyline> plot(Series s, int n, int64_t t0, int64_t t1, int width) const;

private:
    size_t firstAt(int64_t t) const;
    std::vector<Row> rows_;
};

// Passo das marcas do eixo do tempo.
int64_t timeStep(int64_t windowMs);
// Topo do eixo de temperatura: 100 °C ou a dezena acima do maior valor.
float tempTop(float maxValue);

}  // namespace core
