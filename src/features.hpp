// Признаки рыночного режима, вычисляемые по скользящему окну из W свечей.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "candles.hpp"

namespace cr {

constexpr int kFeatures = 5;
extern const std::array<const char*, kFeatures> kFeatureNames;

struct FeatureSet {
    int window = 0;
    std::vector<double> x;           // n * kFeatures, по строкам
    std::vector<std::int64_t> ts;    // время точки
    std::vector<double> close;       // цена закрытия
    std::vector<int> series;         // номер ряда (монеты)
    std::vector<std::string> names;  // названия рядов
    std::array<double, kFeatures> mean{}, sd{};  // параметры стандартизации
    std::size_t size() const { return ts.size(); }
};

// Добавляет в fs признаки для ряда s.
template <bool PAR>
void append_features(const Series& s, int window, FeatureSet& fs);

// Приводит каждый признак к нулевому среднему и единичному СКО (z-оценка).
template <bool PAR>
void standardize(FeatureSet& fs);

int default_window(const std::string& interval);

}  // namespace cr
