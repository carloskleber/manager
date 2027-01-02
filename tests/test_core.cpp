#include "core/format.hpp"
#include "core/history.hpp"
#include "core/processes.hpp"
#include "core/zones.hpp"
#include <cstdio>

using namespace core;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FALHA %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-4 * (1 + std::fabs(b)); }

static Row row(int64_t ms, float cpu) { return {ms, {cpu, kNoValue, kNoValue, kNoValue, kNoValue}}; }

static void movingAverage() {
    History h;
    CHECK(std::isnan(h.last(Cpu, 1)));
    const float v[] = {10, 20, 30, 40};
    for (int i = 0; i < 4; ++i) h.push(row(i * 1000, v[i]));
    CHECK(near(h.last(Cpu, 1), 40));
    CHECK(near(h.last(Cpu, 2), 35));
    CHECK(near(h.last(Cpu, 5), 25));         // só há 4 valores
    CHECK(near(h.value(0, Cpu, 3), 10));
    CHECK(std::isnan(h.last(GpuUse, 3)));
    CHECK(near(h.mean(Cpu, 1000), 30));
    h.push(row(4000, kNoValue));
    CHECK(std::isnan(h.last(Cpu, 3)));       // sem leitura agora: não inventa valor
    h.push(row(5000, 60));
    CHECK(near(h.last(Cpu, 3), 50));         // 40 e 60; a falha não entra
    h.push(row(5000 + kGapMs + 1, 80));
    CHECK(near(h.last(Cpu, 5), 80));         // não mistura valores de antes da suspensão
}

static void plotting() {
    History h;
    for (int i = 0; i < 100; ++i) h.push(row(i * 100, i == 37 ? 90.0f : 10.0f));
    auto p = h.plot(Cpu, 1, 0, 10000, 10);   // 10 amostras por coluna
    CHECK(p.size() == 1);
    float top = 0;
    for (const auto& q : p[0]) top = q.y > top ? q.y : top;
    CHECK(near(top, 90));                    // o pico sobrevive à redução
    CHECK(p[0].size() == 11);                // 10 colunas, uma delas com mínimo e máximo
    for (size_t i = 1; i < p[0].size(); ++i) CHECK(p[0][i].x >= p[0][i - 1].x);
    h.push(row(10000, kNoValue));
    h.push(row(10100, 20));
    CHECK(h.plot(Cpu, 1, 0, 20000, 100).size() == 2);  // a falha interrompe a linha
    CHECK(h.plot(GpuUse, 1, 0, 20000, 100).empty());
}

static void retention() {
    History h;
    for (int64_t t = 0; t < 3 * kKeepMs; t += 10000) h.push(row(t, 1));
    const auto& r = h.rows();
    CHECK(r.back().ms - r.front().ms >= kKeepMs);
    CHECK(r.size() < size_t(kKeepMs / 10000) * 5 / 4);
}

static ProcessCounters pc(uint32_t pid, int64_t created, uint64_t cpu, uint64_t io, uint64_t mem) {
    return {L"p" + std::to_wstring(pid), pid, created, cpu, io, mem};
}

static void processRates() {
    ProcessRates r;
    r.push(0, {pc(1, 1, 0, 0, 100), pc(2, 1, 0, 0, 900), pc(3, 1, 5'000'000, 0, 10)});
    CHECK(near(r.top(Criterion::Memory, 1, 1, 4)[0].memory, 900));  // já na primeira leitura
    r.push(1, {pc(1, 1, 20'000'000, 0, 200), pc(2, 1, 0, 3000, 900), pc(3, 2, 6'000'000, 0, 10)});
    auto t = r.top(Criterion::Cpu, 5, 1, 4);
    CHECK(t.size() == 3);
    CHECK(t[0].pid == 1 && near(t[0].cpu, 50));   // 2 s de CPU em 1 s, 4 núcleos
    for (const auto& p : t) if (p.pid == 3) CHECK(p.cpu == 0);  // PID reaproveitado: outro processo
    CHECK(r.top(Criterion::Io, 1, 1, 4)[0].pid == 2);
    r.push(3, {pc(1, 1, 20'000'000, 0, 300), pc(2, 1, 0, 3000, 900)});
    t = r.top(Criterion::Cpu, 5, 1, 4);
    CHECK(t.size() == 2 && near(t[0].cpu, 0));
    t = r.top(Criterion::Cpu, 1, 2, 4);
    CHECK(t[0].pid == 1 && near(t[0].cpu, 100.0 * 2 / 3 / 4) && near(t[0].memory, 250));
}

static void zones() {
    ZoneFilter z;
    z.add(L"a", 27.85); z.add(L"b", 40);
    CHECK(std::isnan(z.take()));
    z.add(L"a", 27.85); z.add(L"b", 42);
    CHECK(near(z.take(), 42));               // "a" é fixa e fica de fora
    z.add(L"a", 27.85); z.add(L"b", 40);
    CHECK(near(z.take(), 40));               // voltar ao valor inicial não invalida
}

static void text() {
    CHECK(number(12.345, 1, L" %") == L"12,3 %");
    CHECK(number(kNoValue, 1, L" %") == L"indispon\u00edvel");
    CHECK(duration(30000) == L"30 s" && duration(60000) == L"1 min" && duration(3600000) == L"60 min" && duration(86400000) == L"24 h");
    CHECK(timeStep(60000) == 10000 && timeStep(300000) == 60000 && timeStep(3600000) == 600000 && timeStep(86400000) == 14400000);
    CHECK(tempTop(80) == 100 && tempTop(103) == 110);
}

int main() {
    movingAverage(); plotting(); retention(); processRates(); zones(); text();
    std::printf(g_fail ? "%d falhas\n" : "Tudo certo\n", g_fail);
    return g_fail != 0;
}
