// Загрузка исторических свечей Binance (OHLCV) из CSV-файлов.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cr {

struct Candle {
    std::int64_t ts;  // время открытия свечи, мс UTC
    double open, high, low, close, volume;
};

struct Series {
    std::string symbol;    // например BTCUSDT
    std::string interval;  // 1m, 1h
    std::vector<Candle> c;
    std::size_t files = 0;    // прочитано файлов
    std::size_t skipped = 0;  // отброшено некорректных строк
    std::size_t gaps = 0;     // пропусков во временном ряду
};

// Читает все файлы вида SYMBOL-INTERVAL-ГГГГ-ММ.csv из каталога dir.
Series load_series(const std::string& dir, const std::string& symbol, const std::string& interval);

// Список доступных пар «символ, интервал» в каталоге.
std::vector<std::pair<std::string, std::string>> list_datasets(const std::string& dir);

std::int64_t interval_ms(const std::string& interval);

}  // namespace cr
