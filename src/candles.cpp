#include "candles.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace cr {

std::int64_t interval_ms(const std::string& iv) {
    if (iv.empty()) return 0;
    std::int64_t v = std::atoll(iv.c_str());
    switch (iv.back()) {
        case 'm': return v * 60'000LL;
        case 'h': return v * 3'600'000LL;
        case 'd': return v * 86'400'000LL;
        default: return 0;
    }
}

// Разбор одной строки формата Binance klines:
// open_time,open,high,low,close,volume,close_time,quote_volume,trades,...
static bool parse_line(const char* p, Candle& out) {
    char* end = nullptr;
    long long ts = std::strtoll(p, &end, 10);
    if (end == p || *end != ',') return false;
    double v[5];
    p = end + 1;
    for (double& x : v) {
        x = std::strtod(p, &end);
        if (end == p) return false;
        p = (*end == ',') ? end + 1 : end;
    }
    // С 2025 года Binance записывает время в микросекундах.
    if (ts > 100'000'000'000'000LL) ts /= 1000;
    out = {ts, v[0], v[1], v[2], v[3], v[4]};
    return out.close > 0 && out.low > 0 && out.high >= out.low && out.volume >= 0;
}

Series load_series(const std::string& dir, const std::string& symbol, const std::string& interval) {
    Series s;
    s.symbol = symbol;
    s.interval = interval;
    const std::string prefix = symbol + "-" + interval + "-";
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir)) {
        const std::string name = e.path().filename().string();
        if (name.rfind(prefix, 0) == 0 && e.path().extension() == ".csv") files.push_back(e.path());
    }
    if (files.empty()) throw std::runtime_error("нет файлов " + prefix + "*.csv в " + dir);
    std::sort(files.begin(), files.end());

    for (const auto& f : files) {
        std::ifstream in(f);
        std::string line;
        while (std::getline(in, line)) {
            Candle cd;
            if (parse_line(line.c_str(), cd)) s.c.push_back(cd);
            else ++s.skipped;  // заголовок или повреждённая строка
        }
        ++s.files;
    }
    std::sort(s.c.begin(), s.c.end(), [](const Candle& a, const Candle& b) { return a.ts < b.ts; });
    s.c.erase(std::unique(s.c.begin(), s.c.end(),
                          [](const Candle& a, const Candle& b) { return a.ts == b.ts; }),
              s.c.end());
    const std::int64_t step = interval_ms(interval);
    for (std::size_t i = 1; i < s.c.size(); ++i)
        if (step > 0 && s.c[i].ts - s.c[i - 1].ts > step) ++s.gaps;
    return s;
}

std::vector<std::pair<std::string, std::string>> list_datasets(const std::string& dir) {
    std::set<std::pair<std::string, std::string>> found;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().extension() != ".csv") continue;
        std::string name = e.path().stem().string();  // BTCUSDT-1h-2024-01
        auto a = name.find('-');
        auto b = name.find('-', a + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        found.insert({name.substr(0, a), name.substr(a + 1, b - a - 1)});
    }
    return {found.begin(), found.end()};
}

}  // namespace cr
