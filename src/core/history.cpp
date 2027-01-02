#include "core/history.hpp"
#include <algorithm>
#include <cmath>

namespace core {

void History::push(const Row& r) {
    rows_.push_back(r);
    // Descarta em blocos: o custo por amostra fica constante.
    const size_t old = firstAt(r.ms - kKeepMs);
    if (old > 1024 && old > rows_.size() / 8) rows_.erase(rows_.begin(), rows_.begin() + std::ptrdiff_t(old));
}

size_t History::firstAt(int64_t t) const {
    return size_t(std::lower_bound(rows_.begin(), rows_.end(), t, [](const Row& r, int64_t v) { return r.ms < v; }) - rows_.begin());
}

float History::value(size_t i, Series s, int n) const {
    if (std::isnan(rows_[i].v[s])) return kNoValue;
    double sum = 0;
    int count = 0;
    for (size_t k = i;; --k) {
        if (!std::isnan(rows_[k].v[s])) sum += rows_[k].v[s], ++count;
        if (k == 0 || i - k + 1 >= size_t(n) || rows_[k].ms - rows_[k - 1].ms > kGapMs) break;
    }
    return float(sum / count);
}

float History::mean(Series s, int64_t t0) const {
    double sum = 0;
    size_t count = 0;
    for (size_t i = firstAt(t0); i < rows_.size(); ++i)
        if (!std::isnan(rows_[i].v[s])) sum += rows_[i].v[s], ++count;
    return count ? float(sum / double(count)) : kNoValue;
}

std::vector<Polyline> History::plot(Series s, int n, int64_t t0, int64_t t1, int width) const {
    std::vector<Polyline> out;
    Polyline line;
    Point lo{}, hi{};
    bool open = false, loFirst = true;  // coluna em formação
    const auto closeColumn = [&] {
        if (!open) return;
        line.push_back(loFirst ? lo : hi);
        if (lo.y != hi.y) line.push_back(loFirst ? hi : lo);
        open = false;
    };
    const auto closeLine = [&] {
        closeColumn();
        if (!line.empty()) out.push_back(std::move(line));
        line.clear();
    };
    size_t i = firstAt(t0);
    if (i > 0) --i;  // um ponto antes, para a linha chegar à borda
    for (; i < rows_.size() && rows_[i].ms <= t1; ++i) {
        const float y = value(i, s, n);
        if (std::isnan(y) || (i > 0 && rows_[i].ms - rows_[i - 1].ms > kGapMs)) closeLine();
        if (std::isnan(y)) continue;
        const int x = int(std::floor(double(rows_[i].ms - t0) * width / double(t1 - t0)));
        if (open && x != lo.x) closeColumn();
        if (!open) { lo = hi = {x, y}; open = true; loFirst = true; }
        else if (y < lo.y) { lo.y = y; loFirst = false; }
        else if (y > hi.y) { hi.y = y; loFirst = true; }
    }
    closeLine();
    return out;
}

int64_t timeStep(int64_t w) {
    for (const int64_t s : {10, 60, 180, 600, 3600, 4 * 3600})
        if (w <= s * 1000 * 6) return s * 1000;
    return w / 6;
}

float tempTop(float m) { return m > 100 ? std::ceil(m / 10) * 10 : 100.0f; }

}  // namespace core
