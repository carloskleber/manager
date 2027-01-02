#pragma once
#include <cmath>
#include <cwchar>
#include <string>

namespace core {

// Número com vírgula decimal; NaN vira "indisponível".
inline std::wstring number(double v, int decimals, const wchar_t* unit = L"") {
    if (std::isnan(v)) return L"indispon\u00edvel";
    wchar_t b[64];
    std::swprintf(b, 64, L"%.*f", decimals, v);
    std::wstring s = b;
    if (const size_t p = s.find(L'.'); p != std::wstring::npos) s[p] = L',';
    return s + unit;
}

// "30 s", "5 min", "24 h"
inline std::wstring duration(long long ms) {
    const long long s = ms / 1000;
    if (s >= 7200 && s % 3600 == 0) return std::to_wstring(s / 3600) + L" h";
    if (s >= 60 && s % 60 == 0) return std::to_wstring(s / 60) + L" min";
    return std::to_wstring(s) + L" s";
}

}  // namespace core
