#include "report.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <string>
#include <sstream>

namespace cr {

std::vector<Regime> name_regimes(const KMeansResult& km, const FeatureSet& fs) {
    const int k = km.k, d = km.d;
    std::vector<Regime> rg(k);
    for (int c = 0; c < k; ++c) {
        rg[c].count = km.counts[c];
        rg[c].center.resize(d);
        for (int j = 0; j < d; ++j)  // обратное преобразование z-оценки
            rg[c].center[j] = km.centroids[c * d + j] * fs.sd[j] + fs.mean[j];
    }
    // 1. Направление: доходность за окно, делённая на ожидаемый разброс за окно
    //    (волатильность * sqrt(W)). |score| > 0,5 – выраженный тренд.
    const double sw = std::sqrt(static_cast<double>(fs.window));
    std::vector<int> rest;
    for (int c = 0; c < k; ++c) {
        const double score = rg[c].center[0] / (rg[c].center[1] * sw);
        if (score > 0.5) { rg[c].name = "Восходящий тренд"; rg[c].color = "#2e7d32"; }
        else if (score < -0.5) { rg[c].name = "Нисходящий тренд"; rg[c].color = "#c62828"; }
        else rest.push_back(c);
    }
    // 2. Среди кластеров без тренда: заметно более высокая волатильность –
    //    (в 1,6 раза выше средней) – режим высокой волатильности; пониженный объём – затишье; иначе боковик.
    if (!rest.empty()) {
        // fs.mean[1] – средняя волатильность по всем точкам набора.
        for (int c : rest) {
            if (rest.size() > 1 && rg[c].center[1] > 1.6 * fs.mean[1]) {
                rg[c].name = "Высокая волатильность"; rg[c].color = "#ef6c00";
            }
        }
        std::vector<int> calm;
        for (int c : rest)
            if (rg[c].name.empty()) calm.push_back(c);
        std::sort(calm.begin(), calm.end(),
                  [&](int a, int b) { return rg[a].center[3] < rg[b].center[3]; });
        for (std::size_t i = 0; i < calm.size(); ++i) {
            Regime& r = rg[calm[i]];
            if (calm.size() > 1 && i == 0 && r.center[3] < 0) { r.name = "Затишье"; r.color = "#5c6bc0"; }
            else { r.name = "Боковик"; r.color = "#757575"; }
        }
    }
    // 3. Повторяющиеся названия нумеруются.
    std::vector<std::string> base(k);
    for (int c = 0; c < k; ++c) base[c] = rg[c].name;
    for (int c = 0; c < k; ++c) {
        int same = 0, idx = 0;
        for (int e = 0; e < k; ++e)
            if (base[e] == base[c]) { ++same; if (e < c) ++idx; }
        if (same > 1) rg[c].name += " " + std::to_string(idx + 1);
    }
    return rg;
}

static std::string fmt(double v, int prec = 3) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(prec) << v;
    return o.str();
}

std::string date_of(std::int64_t ms) {
    std::time_t t = ms / 1000;
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

// График цены первого ряда; каждая точка окрашена цветом своего режима.
static void svg_price(std::ostream& o, const FeatureSet& fs, const KMeansResult& km,
                      const std::vector<Regime>& rg) {
    std::size_t n0 = 0;
    while (n0 < fs.size() && fs.series[n0] == 0) ++n0;
    const double W = 1100, H = 380, L = 70, R = 20, T = 40, B = 40;
    double lo = 1e300, hi = -1e300;
    for (std::size_t i = 0; i < n0; ++i) {
        lo = std::min(lo, std::log(fs.close[i]));
        hi = std::max(hi, std::log(fs.close[i]));
    }
    const std::size_t step = std::max<std::size_t>(1, n0 / 3000);
    auto X = [&](std::size_t i) { return L + (W - L - R) * double(i) / double(n0 - 1); };
    auto Y = [&](double p) { return T + (H - T - B) * (hi - std::log(p)) / (hi - lo); };
    o << "<svg viewBox='0 0 " << W << ' ' << H << "' class='chart'>\n";
    o << "<rect x='" << L << "' y='" << T << "' width='" << W - L - R << "' height='" << H - T - B
      << "' fill='#fafafa' stroke='#ccc'/>\n";
    double lx = L;  // легенда над графиком
    for (const auto& r : rg) {
        o << "<rect x='" << lx << "' y='10' width='12' height='12' fill='" << r.color << "'/>"
          << "<text x='" << lx + 17 << "' y='21' font-size='14'>" << r.name << "</text>";
        lx += 40 + 8.5 * r.name.size() / 2;
    }
    o << "\n";
    for (int g = 0; g <= 4; ++g) {  // логарифмическая шкала цены
        const double p = std::exp(lo + (hi - lo) * g / 4.0);
        o << "<text x='" << L - 6 << "' y='" << Y(p) + 4 << "' text-anchor='end'>" << fmt(p, 0)
          << "</text><line x1='" << L << "' x2='" << W - R << "' y1='" << Y(p) << "' y2='" << Y(p)
          << "' stroke='#e0e0e0'/>\n";
    }
    for (int g = 0; g <= 5; ++g) {
        const std::size_t i = (n0 - 1) * g / 5;
        o << "<text x='" << X(i) << "' y='" << H - 15 << "' text-anchor='"
          << (g == 0 ? "start" : g == 5 ? "end" : "middle") << "'>"
          << date_of(fs.ts[i]) << "</text>\n";
    }
    for (std::size_t i = 0; i < n0; i += step)
        o << "<circle cx='" << fmt(X(i), 1) << "' cy='" << fmt(Y(fs.close[i]), 1)
          << "' r='1.6' fill='" << rg[km.labels[i]].color << "'/>";
    o << "\n</svg>\n";
}

// Диаграмма рассеяния: доходность за окно и волатильность.
static void svg_scatter(std::ostream& o, const FeatureSet& fs, const KMeansResult& km,
                        const std::vector<Regime>& rg) {
    const double W = 540, H = 400, L = 60, R = 15, T = 15, B = 45;
    const std::size_t n = fs.size(), m = std::min<std::size_t>(n, 4000);
    auto q = [&](int f, double p) {  // квантили для отсечения выбросов
        std::vector<double> v(m);
        for (std::size_t i = 0; i < m; ++i) v[i] = fs.x[(i * n / m) * kFeatures + f];
        std::nth_element(v.begin(), v.begin() + std::size_t(p * (m - 1)), v.end());
        return v[std::size_t(p * (m - 1))];
    };
    const double x0 = q(0, 0.005), x1 = q(0, 0.995), y0 = q(1, 0.0), y1 = q(1, 0.995);
    auto X = [&](double v) { return L + (W - L - R) * (v - x0) / (x1 - x0); };
    auto Y = [&](double v) { return T + (H - T - B) * (y1 - v) / (y1 - y0); };
    o << "<svg viewBox='0 0 " << W << ' ' << H << "' class='chart half'>\n";
    o << "<rect x='" << L << "' y='" << T << "' width='" << W - L - R << "' height='" << H - T - B
      << "' fill='#fafafa' stroke='#ccc'/>\n";
    o << "<text x='" << (W + L) / 2 << "' y='" << H - 8
      << "' text-anchor='middle'>доходность за окно (z)</text>";
    o << "<text x='14' y='" << (H - B) / 2 << "' transform='rotate(-90 14 " << (H - B) / 2
      << ")' text-anchor='middle'>волатильность (z)</text>\n";
    for (std::size_t s = 0; s < m; ++s) {
        const std::size_t i = s * n / m;
        const double a = fs.x[i * kFeatures], b = fs.x[i * kFeatures + 1];
        if (a < x0 || a > x1 || b < y0 || b > y1) continue;
        o << "<circle cx='" << fmt(X(a), 1) << "' cy='" << fmt(Y(b), 1) << "' r='2' fill='"
          << rg[km.labels[i]].color << "' fill-opacity='0.55'/>";
    }
    o << "\n</svg>\n";
}

// Столбчатая диаграмма; values – высоты, labels – подписи.
static void svg_bars(std::ostream& o, const std::vector<std::string>& labels,
                     const std::vector<double>& values, const std::vector<std::string>& colors,
                     const std::string& ylabel, int prec) {
    const double W = 540, H = 400, L = 60, R = 15, T = 25, B = 60;
    const double vmax = *std::max_element(values.begin(), values.end()) * 1.15;
    const double bw = (W - L - R) / values.size();
    o << "<svg viewBox='0 0 " << W << ' ' << H << "' class='chart half'>\n";
    o << "<line x1='" << L << "' y1='" << H - B << "' x2='" << W - R << "' y2='" << H - B
      << "' stroke='#999'/>";
    o << "<text x='14' y='" << (H - B) / 2 << "' transform='rotate(-90 14 " << (H - B) / 2
      << ")' text-anchor='middle'>" << ylabel << "</text>\n";
    for (std::size_t i = 0; i < values.size(); ++i) {
        const double h = (H - T - B) * values[i] / vmax, x = L + bw * i + bw * 0.15;
        o << "<rect x='" << x << "' y='" << H - B - h << "' width='" << bw * 0.7 << "' height='"
          << h << "' fill='" << colors[i % colors.size()] << "'/>";
        o << "<text x='" << x + bw * 0.35 << "' y='" << H - B - h - 5
          << "' text-anchor='middle'>" << fmt(values[i], prec) << "</text>";
        o << "<text x='" << x + bw * 0.35 << "' y='" << H - B + 18
          << "' text-anchor='middle' class='small'>" << labels[i] << "</text>\n";
    }
    o << "</svg>\n";
}

void write_html(const std::string& path, const ReportData& rd) {
    const FeatureSet& fs = *rd.fs;
    const KMeansResult& km = *rd.km;
    std::ofstream o(path);
    o << "<!DOCTYPE html>\n<html lang='ru'><head><meta charset='utf-8'><title>" << rd.title
      << "</title>\n<style>body{font-family:-apple-system,Helvetica,Arial,sans-serif;margin:24px;"
         "color:#222;max-width:1160px}h1{font-size:22px}h2{font-size:17px;margin-top:28px}"
         "table{border-collapse:collapse;font-size:13px}td,th{border:1px solid #bbb;padding:4px 8px;"
         "text-align:right}th{background:#eee}td:first-child,th:first-child{text-align:left}.chart{width:100%;"
         "font-size:12px}.half{width:49%;display:inline-block}.small{font-size:11px}"
         ".lg span{display:inline-block;width:12px;height:12px;margin:0 4px 0 14px;vertical-align:-1px}"
         ".meta{color:#555;font-size:13px}</style></head><body>\n";
    o << "<h1>" << rd.title << "</h1>\n<p class='meta'>" << rd.params << "</p>\n";
    o << "<div class='lg'>";
    for (const auto& r : rd.regimes) o << "<span style='background:" << r.color << "'></span>" << r.name;
    o << "</div>\n<h2>Цена " << fs.names[0] << " и рыночные режимы</h2>\n";
    svg_price(o, fs, km, rd.regimes);

    o << "<h2>Признаки и доли режимов</h2>\n";
    svg_scatter(o, fs, km, rd.regimes);
    std::vector<std::string> nm, col;
    std::vector<double> share;
    for (const auto& r : rd.regimes) {
        nm.push_back(r.name);
        col.push_back(r.color);
        share.push_back(100.0 * r.count / fs.size());
    }
    svg_bars(o, nm, share, col, "доля точек, %", 1);

    o << "<h2>Центроиды кластеров (исходные единицы)</h2>\n<table><tr><th>Режим</th><th>Точек</th>"
         "<th>Доходность за окно, %</th><th>Волатильность, %</th><th>Размах, %</th>"
         "<th>Объём W/4W</th><th>Эффективность</th></tr>\n";
    for (const auto& r : rd.regimes)
        o << "<tr><td>" << r.name << "</td><td>" << r.count << "</td><td>"
          << fmt(100 * (std::exp(r.center[0]) - 1), 2) << "</td><td>" << fmt(100 * r.center[1], 3)
          << "</td><td>" << fmt(100 * r.center[2], 3) << "</td><td>" << fmt(std::exp(r.center[3]), 2)
          << "</td><td>" << fmt(r.center[4], 2) << "</td></tr>\n";
    o << "</table>\n<p class='meta'>Итераций: " << km.iterations
      << ", инерция: " << fmt(km.inertia, 1) << ", силуэт (выборка): " << fmt(rd.silhouette, 3)
      << "</p>\n";

    if (!rd.elbow.empty()) {
        o << "<h2>Подбор числа кластеров</h2>\n";
        std::vector<std::string> ks;
        std::vector<double> in, sil;
        for (const auto& e : rd.elbow) {
            ks.push_back("k=" + std::to_string(e.k));
            in.push_back(e.inertia / 1000.0);
            sil.push_back(e.silhouette);
        }
        svg_bars(o, ks, in, {"#5c6bc0"}, "инерция, тыс.", 0);
        svg_bars(o, ks, sil, {"#26a69a"}, "силуэт", 3);
    }

    if (!rd.timings.empty()) {
        o << "<h2>Время выполнения</h2>\n<table><tr><th>Версия</th><th>Потоков</th>"
             "<th>Признаки, мс</th><th>Стандартизация, мс</th><th>k-means, мс</th>"
             "<th>Всего, мс</th><th>Ускорение</th></tr>\n";
        const double base = rd.timings.front().t_total;
        for (const auto& t : rd.timings)
            o << "<tr><td>" << (t.mode == "seq" ? "последовательная" : "OpenMP") << "</td><td>"
              << t.threads << "</td><td>" << fmt(t.t_features * 1e3, 1) << "</td><td>"
              << fmt(t.t_std * 1e3, 1) << "</td><td>" << fmt(t.t_kmeans * 1e3, 1) << "</td><td>"
              << fmt(t.t_total * 1e3, 1) << "</td><td>" << fmt(base / t.t_total, 2) << "</td></tr>\n";
        o << "</table>\n";
        std::vector<std::string> lb;
        std::vector<double> ms;
        for (const auto& t : rd.timings) {
            lb.push_back(t.mode == "seq" ? "посл." : std::to_string(t.threads) + " п.");
            ms.push_back(t.t_total * 1e3);
        }
        svg_bars(o, lb, ms, {"#78909c", "#42a5f5"}, "время, мс", 0);
    }
    o << "</body></html>\n";
}

void write_labels_csv(const std::string& path, const FeatureSet& fs, const KMeansResult& km,
                      const std::vector<Regime>& rg) {
    std::ofstream o(path);
    o << "series,time,close";
    for (const char* f : kFeatureNames) o << ',' << f << "_z";
    o << ",cluster,regime\n";
    o << std::setprecision(10);
    for (std::size_t i = 0; i < fs.size(); ++i) {
        o << fs.names[fs.series[i]] << ',' << fs.ts[i] << ',' << fs.close[i];
        for (int f = 0; f < kFeatures; ++f) o << ',' << fs.x[i * kFeatures + f];
        o << ',' << km.labels[i] << ',' << rg[km.labels[i]].name << '\n';
    }
}

}  // namespace cr
