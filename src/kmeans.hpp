// Алгоритм k-means (инициализация k-means++, итерации Ллойда).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cr {

struct KMeansParams {
    int k = 4;
    int max_iter = 300;
    double tol = 1e-6;       // порог суммарного квадрата сдвига центроидов
    std::uint64_t seed = 42;
};

struct KMeansResult {
    int k = 0, d = 0;
    std::vector<double> centroids;  // k * d
    std::vector<int> labels;        // n
    std::vector<std::size_t> counts;
    int iterations = 0;
    bool converged = false;
    double inertia = 0;  // сумма квадратов расстояний до центроидов
};

template <bool PAR>
KMeansResult kmeans(const double* x, std::size_t n, int d, const KMeansParams& p);

// Средний коэффициент силуэта по равномерной выборке из m точек.
template <bool PAR>
double silhouette(const double* x, std::size_t n, int d, const std::vector<int>& labels, int k,
                  std::size_t m);

// Контрольная сумма меток (FNV-1a) для сравнения результатов разных версий.
std::uint64_t labels_hash(const std::vector<int>& labels);

}  // namespace cr
