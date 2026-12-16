#include "features.hpp"

#include <cmath>
#include <stdexcept>

#include "common.hpp"

namespace cr {

const std::array<const char*, kFeatures> kFeatureNames = {
    "ret",    // логарифмическая доходность за окно
    "vol",    // волатильность: СКО одношаговых лог-доходностей
    "range",  // средний относительный размах (high - low) / close
    "vratio", // логарифм отношения среднего объёма за W к среднему за 4W
    "eff",    // коэффициент эффективности движения (Кауфман)
};

int default_window(const std::string& interval) {
    if (interval == "1m") return 60;  // один час
    if (interval == "1h") return 24;  // одни сутки
    return 24;
}

template <bool PAR>
void append_features(const Series& s, int W, FeatureSet& fs) {
    const auto& c = s.c;
    const std::size_t first = 4 * static_cast<std::size_t>(W);  // нужна история 4W свечей
    if (c.size() <= first) throw std::runtime_error("слишком короткий ряд " + s.symbol);
    const std::size_t m = c.size() - first;
    const std::size_t off = fs.size();
    const int sid = static_cast<int>(fs.names.size());
    fs.window = W;
    fs.names.push_back(s.symbol);
    fs.x.resize((off + m) * kFeatures);
    fs.ts.resize(off + m);
    fs.close.resize(off + m);
    fs.series.resize(off + m, sid);

    // Каждая точка t вычисляется только по свечам t-4W..t и пишет в свою строку,
    // поэтому точки независимы и блоки можно обрабатывать в любом порядке.
    run_blocks<PAR>(kBlocks, [&](std::size_t b) {
        const std::size_t lo = block_begin(m, b), hi = block_begin(m, b + 1);
        for (std::size_t j = lo; j < hi; ++j) {
            const std::size_t t = first + j;
            double sr = 0, sr2 = 0, srange = 0, path = 0, vw = 0, v4 = 0;
            for (std::size_t i = t + 1 - W; i <= t; ++i) {
                const double r = std::log(c[i].close / c[i - 1].close);
                sr += r;
                sr2 += r * r;
                srange += (c[i].high - c[i].low) / c[i].close;
                path += std::fabs(c[i].close - c[i - 1].close);
                vw += c[i].volume;
            }
            for (std::size_t i = t + 1 - 4 * W; i <= t; ++i) v4 += c[i].volume;
            const double mr = sr / W;
            double* row = &fs.x[(off + j) * kFeatures];
            row[0] = std::log(c[t].close / c[t - W].close);
            row[1] = std::sqrt(std::fmax(sr2 / W - mr * mr, 0.0));
            row[2] = srange / W;
            row[3] = std::log((vw / W + 1e-12) / (v4 / (4.0 * W) + 1e-12));
            row[4] = path > 0 ? std::fabs(c[t].close - c[t - W].close) / path : 0.0;
            fs.ts[off + j] = c[t].ts;
            fs.close[off + j] = c[t].close;
        }
    });
}

template <bool PAR>
void standardize(FeatureSet& fs) {
    const std::size_t n = fs.size();
    // Частичные суммы по блокам: [блок][признак][сумма, сумма квадратов].
    std::vector<double> part(kBlocks * kFeatures * 2, 0.0);
    run_blocks<PAR>(kBlocks, [&](std::size_t b) {
        double* p = &part[b * kFeatures * 2];
        for (std::size_t i = block_begin(n, b); i < block_begin(n, b + 1); ++i)
            for (int f = 0; f < kFeatures; ++f) {
                const double v = fs.x[i * kFeatures + f];
                p[2 * f] += v;
                p[2 * f + 1] += v * v;
            }
    });
    for (int f = 0; f < kFeatures; ++f) {
        double s = 0, s2 = 0;
        for (std::size_t b = 0; b < kBlocks; ++b) {  // сложение в фиксированном порядке
            s += part[b * kFeatures * 2 + 2 * f];
            s2 += part[b * kFeatures * 2 + 2 * f + 1];
        }
        fs.mean[f] = s / n;
        fs.sd[f] = std::sqrt(std::fmax(s2 / n - fs.mean[f] * fs.mean[f], 1e-300));
    }
    run_blocks<PAR>(kBlocks, [&](std::size_t b) {
        for (std::size_t i = block_begin(n, b); i < block_begin(n, b + 1); ++i)
            for (int f = 0; f < kFeatures; ++f) {
                double& v = fs.x[i * kFeatures + f];
                v = (v - fs.mean[f]) / fs.sd[f];
            }
    });
}

template void append_features<false>(const Series&, int, FeatureSet&);
template void append_features<true>(const Series&, int, FeatureSet&);
template void standardize<false>(FeatureSet&);
template void standardize<true>(FeatureSet&);

}  // namespace cr
