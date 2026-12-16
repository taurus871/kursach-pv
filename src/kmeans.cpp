#include "kmeans.hpp"

#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>

#include "common.hpp"

namespace cr {

static inline double dist2(const double* a, const double* b, int d) {
    double s = 0;
    for (int j = 0; j < d; ++j) {
        const double t = a[j] - b[j];
        s += t * t;
    }
    return s;
}

// k-means++: первый центр выбирается случайно, каждый следующий – с вероятностью,
// пропорциональной квадрату расстояния до ближайшего уже выбранного центра.
template <bool PAR>
static void init_plus_plus(const double* x, std::size_t n, int d, int k, std::mt19937_64& rng,
                           std::vector<double>& cent, std::vector<double>& dmin) {
    std::vector<double> bsum(kBlocks);
    std::size_t idx = rng() % n;
    cent.assign(x + idx * d, x + idx * d + d);
    dmin.assign(n, std::numeric_limits<double>::infinity());
    for (int c = 1; c <= k; ++c) {
        const double* last = &cent[(c - 1) * d];
        run_blocks<PAR>(kBlocks, [&](std::size_t b) {
            double s = 0;
            for (std::size_t i = block_begin(n, b); i < block_begin(n, b + 1); ++i) {
                const double dd = dist2(x + i * d, last, d);
                if (dd < dmin[i]) dmin[i] = dd;
                s += dmin[i];
            }
            bsum[b] = s;
        });
        if (c == k) break;
        double total = 0;
        for (double s : bsum) total += s;
        double u = std::uniform_real_distribution<double>(0.0, total)(rng);
        std::size_t b = 0;
        while (b + 1 < kBlocks && u >= bsum[b]) u -= bsum[b++];
        idx = block_begin(n, b + 1) - 1;
        for (std::size_t i = block_begin(n, b); i < block_begin(n, b + 1); ++i) {
            if (u < dmin[i]) { idx = i; break; }
            u -= dmin[i];
        }
        cent.insert(cent.end(), x + idx * d, x + idx * d + d);
    }
}

template <bool PAR>
KMeansResult kmeans(const double* x, std::size_t n, int d, const KMeansParams& p) {
    const int k = p.k;
    if (k < 1 || n < static_cast<std::size_t>(k)) throw std::invalid_argument("некорректное k");
    std::mt19937_64 rng(p.seed);
    KMeansResult r;
    r.k = k;
    r.d = d;
    r.labels.assign(n, 0);
    std::vector<double> dmin;
    init_plus_plus<PAR>(x, n, d, k, rng, r.centroids, dmin);

    // Буферы частичных результатов: у каждого блока свои суммы координат,
    // счётчики и инерция. Потоки пишут только в строки своих блоков,
    // поэтому мьютексы и атомарные операции не нужны.
    std::vector<double> bsum(kBlocks * k * d), binert(kBlocks);
    std::vector<std::size_t> bcnt(kBlocks * k);
    std::vector<double> sum(k * d);
    r.counts.assign(k, 0);

    for (int it = 1; it <= p.max_iter; ++it) {
        const double* cent = r.centroids.data();
        // Шаг 1 (параллельный): отнесение точек к ближайшему центроиду
        // и накопление частичных сумм для пересчёта центроидов.
        run_blocks<PAR>(kBlocks, [&](std::size_t b) {
            double* s = &bsum[b * k * d];
            std::size_t* cnt = &bcnt[b * k];
            for (int j = 0; j < k * d; ++j) s[j] = 0;
            for (int c = 0; c < k; ++c) cnt[c] = 0;
            double inert = 0;
            for (std::size_t i = block_begin(n, b); i < block_begin(n, b + 1); ++i) {
                const double* xi = x + i * d;
                int best = 0;
                double bd = dist2(xi, cent, d);
                for (int c = 1; c < k; ++c) {
                    const double dd = dist2(xi, cent + c * d, d);
                    if (dd < bd) { bd = dd; best = c; }
                }
                r.labels[i] = best;
                dmin[i] = bd;
                inert += bd;
                ++cnt[best];
                for (int j = 0; j < d; ++j) s[best * d + j] += xi[j];
            }
            binert[b] = inert;
        });

        // Шаг 2 (последовательный, O(блоков * k * d)): редукция частичных сумм
        // в фиксированном порядке и вычисление новых центроидов.
        std::fill(sum.begin(), sum.end(), 0.0);
        std::fill(r.counts.begin(), r.counts.end(), 0);
        r.inertia = 0;
        for (std::size_t b = 0; b < kBlocks; ++b) {
            for (int j = 0; j < k * d; ++j) sum[j] += bsum[b * k * d + j];
            for (int c = 0; c < k; ++c) r.counts[c] += bcnt[b * k + c];
            r.inertia += binert[b];
        }
        double shift = 0;
        for (int c = 0; c < k; ++c) {
            double* cc = &r.centroids[c * d];
            if (r.counts[c] == 0) {
                // Пустой кластер: переносим центр в самую удалённую точку.
                std::size_t far = 0;
                for (std::size_t i = 1; i < n; ++i)
                    if (dmin[i] > dmin[far]) far = i;
                dmin[far] = 0;
                for (int j = 0; j < d; ++j) cc[j] = x[far * d + j];
                shift = std::numeric_limits<double>::infinity();
                continue;
            }
            for (int j = 0; j < d; ++j) {
                const double v = sum[c * d + j] / static_cast<double>(r.counts[c]);
                shift += (v - cc[j]) * (v - cc[j]);
                cc[j] = v;
            }
        }
        r.iterations = it;
        if (shift <= p.tol) { r.converged = true; break; }
    }
    return r;
}

template <bool PAR>
double silhouette(const double* x, std::size_t n, int d, const std::vector<int>& labels, int k,
                  std::size_t m) {
    if (m > n) m = n;
    std::vector<std::size_t> idx(m);
    for (std::size_t i = 0; i < m; ++i) idx[i] = i * n / m;
    std::vector<double> s(m, 0.0);
    // Для каждой точки выборки: a – среднее расстояние до своего кластера,
    // b – минимальное среднее расстояние до чужого кластера. Сложность O(m^2 d).
    run_blocks<PAR>(kBlocks, [&](std::size_t b) {
        std::vector<double> acc(k);
        std::vector<std::size_t> cnt(k);
        for (std::size_t q = block_begin(m, b); q < block_begin(m, b + 1); ++q) {
            std::fill(acc.begin(), acc.end(), 0.0);
            std::fill(cnt.begin(), cnt.end(), 0);
            const double* xi = x + idx[q] * d;
            for (std::size_t r = 0; r < m; ++r) {
                if (r == q) continue;
                const int c = labels[idx[r]];
                acc[c] += std::sqrt(dist2(xi, x + idx[r] * d, d));
                ++cnt[c];
            }
            const int own = labels[idx[q]];
            if (cnt[own] == 0) { s[q] = 0; continue; }
            const double a = acc[own] / cnt[own];
            double bb = std::numeric_limits<double>::infinity();
            for (int c = 0; c < k; ++c)
                if (c != own && cnt[c] > 0) bb = std::fmin(bb, acc[c] / cnt[c]);
            s[q] = std::isinf(bb) ? 0 : (bb - a) / std::fmax(a, bb);
        }
    });
    double total = 0;
    for (double v : s) total += v;
    return total / m;
}

std::uint64_t labels_hash(const std::vector<int>& labels) {
    std::uint64_t h = 1469598103934665603ULL;
    for (int v : labels) {
        h ^= static_cast<std::uint64_t>(v);
        h *= 1099511628211ULL;
    }
    return h;
}

template KMeansResult kmeans<false>(const double*, std::size_t, int, const KMeansParams&);
template KMeansResult kmeans<true>(const double*, std::size_t, int, const KMeansParams&);
template double silhouette<false>(const double*, std::size_t, int, const std::vector<int>&, int,
                                  std::size_t);
template double silhouette<true>(const double*, std::size_t, int, const std::vector<int>&, int,
                                 std::size_t);

}  // namespace cr
