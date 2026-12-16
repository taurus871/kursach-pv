// Интерпретация кластеров и формирование HTML-отчёта.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "features.hpp"
#include "kmeans.hpp"

namespace cr {

struct Regime {
    std::string name;
    std::string color;
    std::vector<double> center;  // центроид в исходных единицах признаков
    std::size_t count = 0;
};

// Возвращает описание режима для каждого кластера по его центроиду.
std::vector<Regime> name_regimes(const KMeansResult& km, const FeatureSet& fs);

struct TimingRow {
    std::string mode;  // seq или omp
    int threads;
    double t_features, t_std, t_kmeans, t_total;
};

struct ElbowRow {
    int k;
    double inertia, silhouette;
};

struct ReportData {
    std::string title;
    const FeatureSet* fs = nullptr;
    const KMeansResult* km = nullptr;
    std::vector<Regime> regimes;
    std::vector<TimingRow> timings;
    std::vector<ElbowRow> elbow;
    double silhouette = 0;
    std::string params;
};

std::string date_of(std::int64_t ms);
void write_html(const std::string& path, const ReportData& rd);
void write_labels_csv(const std::string& path, const FeatureSet& fs, const KMeansResult& km,
                      const std::vector<Regime>& rg);

}  // namespace cr
