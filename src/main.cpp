// CryptoRegimes: кластеризация рыночных режимов криптовалют методом k-means
// с параллельной обработкой (OpenMP).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include "candles.hpp"
#include "common.hpp"
#include "features.hpp"
#include "kmeans.hpp"
#include "report.hpp"

using namespace cr;
namespace fs = std::filesystem;

struct Config {
    std::string data = "data/binance/csv";
    std::vector<std::string> symbols = {"BTCUSDT"};
    std::string interval = "1h";
    int k = 4;
    int window = 0;  // 0 – выбрать по интервалу
    int threads = static_cast<int>(std::thread::hardware_concurrency());
    std::string schedule = "static";
    int chunk = 0;
    int repeat = 5;
    std::vector<int> tlist;
    int kmin = 2, kmax = 8;
    std::string out = "out";
    std::string csv;
};

struct Run {
    FeatureSet fs;
    KMeansResult km;
    double t_feat = 0, t_std = 0, t_km = 0;
    double total() const { return t_feat + t_std + t_km; }
};

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> v;
    std::stringstream ss(s);
    std::string x;
    while (std::getline(ss, x, sep))
        if (!x.empty()) v.push_back(x);
    return v;
}


// Дополняет строку пробелами до width символов (UTF-8: кириллица занимает 2 байта).
static std::string pad(const std::string& s, int width) {
    int chars = 0;
    for (unsigned char ch : s) chars += (ch & 0xC0) != 0x80;
    return s + std::string(std::max(0, width - chars), ' ');
}

static void set_threads(const Config& c) {
#ifdef _OPENMP
    omp_sched_t kind = omp_sched_static;
    if (c.schedule == "dynamic") kind = omp_sched_dynamic;
    else if (c.schedule == "guided") kind = omp_sched_guided;
    omp_set_schedule(kind, c.chunk);
    omp_set_num_threads(c.threads);
#endif
}

static std::vector<Series> load(const Config& c) {
    std::vector<Series> v;
    for (const auto& s : c.symbols) v.push_back(load_series(c.data, s, c.interval));
    return v;
}

// Полный вычислительный конвейер: признаки -> стандартизация -> k-means.
template <bool PAR>
static Run pipeline(const std::vector<Series>& data, const Config& c) {
    Run r;
    const int W = c.window > 0 ? c.window : default_window(c.interval);
    double t0 = now_sec();
    for (const auto& s : data) append_features<PAR>(s, W, r.fs);
    double t1 = now_sec();
    standardize<PAR>(r.fs);
    double t2 = now_sec();
    KMeansParams p;
    p.k = c.k;
    r.km = kmeans<PAR>(r.fs.x.data(), r.fs.size(), kFeatures, p);
    double t3 = now_sec();
    r.t_feat = t1 - t0;
    r.t_std = t2 - t1;
    r.t_km = t3 - t2;
    return r;
}

static Run run_mode(bool par, const std::vector<Series>& d, const Config& c) {
    if (par) {
        set_threads(c);
        return pipeline<true>(d, c);
    }
    return pipeline<false>(d, c);
}

static std::string dataset_name(const Config& c) {
    std::string s;
    for (const auto& x : c.symbols) s += (s.empty() ? "" : "+") + x;
    return s + " " + c.interval;
}

static void print_data_info(const std::vector<Series>& data) {
    for (const auto& s : data) {
        std::printf("  %-8s %-3s  файлов: %3zu  свечей: %8zu  пропусков: %zu  отброшено строк: %zu\n",
                    s.symbol.c_str(), s.interval.c_str(), s.files, s.c.size(), s.gaps, s.skipped);
    }
}

static void print_regimes(const std::vector<Regime>& rg, std::size_t n) {
    std::printf("  %s %s %s %s %s %s %s %s\n", pad("Режим", 24).c_str(), pad("    Точек", 9).c_str(),
                pad("   Доля", 7).c_str(), pad("  Доход.,%", 10).c_str(), pad(" Волат.,%", 9).c_str(),
                pad("Размах,%", 8).c_str(), pad("   Объём", 8).c_str(), pad("  Эфф.", 6).c_str());
    for (const auto& r : rg) {
        std::printf("  %s %9zu %6.1f%% %10.2f %9.3f %8.3f %8.2f %6.2f\n", pad(r.name, 24).c_str(),
                    r.count, 100.0 * r.count / n, 100 * (std::exp(r.center[0]) - 1),
                    100 * r.center[1], 100 * r.center[2], std::exp(r.center[3]), r.center[4]);
    }
}

static void print_timing(const char* name, const Run& r) {
    std::printf("  %s признаки %8.1f мс | z-оценка %6.1f мс | k-means %8.1f мс | всего %8.1f мс\n",
                pad(name, 26).c_str(), r.t_feat * 1e3, r.t_std * 1e3, r.t_km * 1e3, r.total() * 1e3);
}

struct State {
    Config cfg;
    std::vector<Series> data;
    Run seq, par;
    bool has_run = false;
    std::vector<Regime> regimes;
    double sil = 0;
    std::vector<ElbowRow> elbow;
    std::vector<TimingRow> timings;
};

// Кластеризация двумя версиями и сравнение результатов.
static void do_cluster(State& st) {
    const Config& c = st.cfg;
    std::printf("\nКластеризация %s, k = %d, окно W = %d, потоков = %d, расписание %s\n",
                dataset_name(c).c_str(), c.k,
                c.window > 0 ? c.window : default_window(c.interval), c.threads,
                c.schedule.c_str());
    st.seq = run_mode(false, st.data, c);
    st.par = run_mode(true, st.data, c);
    print_timing("Последовательная версия:", st.seq);
    char nm[64];
    std::snprintf(nm, sizeof nm, "OpenMP, %d потоков:", c.threads);
    print_timing(nm, st.par);
    std::printf("  Ускорение: %.2f\n", st.seq.total() / st.par.total());
    const bool same = st.seq.km.labels == st.par.km.labels &&
                      st.seq.km.centroids == st.par.km.centroids;
    std::printf("  Точек: %zu, итераций: %d, инерция: %.1f\n", st.par.fs.size(),
                st.par.km.iterations, st.par.km.inertia);
    std::printf("  Результаты версий совпадают: %s (хеш меток %016llx)\n", same ? "да" : "НЕТ",
                static_cast<unsigned long long>(labels_hash(st.par.km.labels)));
    st.regimes = name_regimes(st.par.km, st.par.fs);
    st.sil = silhouette<true>(st.par.fs.x.data(), st.par.fs.size(), kFeatures, st.par.km.labels,
                              c.k, 4000);
    std::printf("  Средний силуэт (выборка 4000 точек): %.3f\n\n", st.sil);
    print_regimes(st.regimes, st.par.fs.size());
    st.has_run = true;
    st.timings.clear();
}

static void do_elbow(State& st) {
    Config c = st.cfg;
    std::printf("\nПодбор k для %s (метод локтя и силуэт)\n", dataset_name(c).c_str());
    set_threads(c);
    Run base = pipeline<true>(st.data, c);  // признаки считаются один раз
    st.elbow.clear();
    std::printf("  %3s %s %s %s\n", "k", pad("       инерция", 14).c_str(), pad("   силуэт", 9).c_str(),
                pad("  итер.", 7).c_str());
    for (int k = c.kmin; k <= c.kmax; ++k) {
        KMeansParams p;
        p.k = k;
        auto km = kmeans<true>(base.fs.x.data(), base.fs.size(), kFeatures, p);
        double s = silhouette<true>(base.fs.x.data(), base.fs.size(), kFeatures, km.labels, k, 4000);
        st.elbow.push_back({k, km.inertia, s});
        std::printf("  %3d %14.1f %9.3f %7d\n", k, km.inertia, s, km.iterations);
    }
}

// Серия замеров: последовательная версия и OpenMP для списка чисел потоков.
// Конфигурации чередуются внутри каждого повтора, чтобы порядок запуска
// не давал систематического преимущества одной из них.
static void do_bench(State& st, std::ostream* csv) {
    Config c = st.cfg;
    std::vector<int> tl = c.tlist;
    if (tl.empty())
        for (int t = 1; t <= static_cast<int>(std::thread::hardware_concurrency()); ++t) tl.push_back(t);
    std::printf("\nЗамер времени %s, k = %d, повторов: %d, расписание %s\n",
                dataset_name(c).c_str(), c.k, c.repeat, c.schedule.c_str());
    run_mode(false, st.data, c);  // прогрев
    std::vector<std::vector<Run>> res(tl.size() + 1);
    std::uint64_t ref = 0;
    bool all_same = true;
    for (int r = 0; r < c.repeat; ++r) {
        for (std::size_t j = 0; j <= tl.size(); ++j) {
            Config cc = c;
            if (j > 0) cc.threads = tl[j - 1];
            Run x = run_mode(j > 0, st.data, cc);
            std::uint64_t h = labels_hash(x.km.labels);
            if (r == 0 && j == 0) ref = h;
            all_same = all_same && h == ref;
            if (csv)
                *csv << dataset_name(c) << ',' << x.fs.size() << ',' << c.k << ','
                     << (j ? "omp" : "seq") << ',' << (j ? tl[j - 1] : 1) << ',' << c.schedule
                     << ',' << r + 1 << ',' << std::setprecision(9) << x.t_feat << ',' << x.t_std
                     << ',' << x.t_km << ',' << x.total() << ',' << x.km.iterations << ','
                     << std::hex << h << std::dec << '\n';
            x.fs = FeatureSet();  // освобождаем память
            x.km.labels.clear();
            res[j].push_back(std::move(x));
        }
        std::fprintf(stderr, "  повтор %d/%d завершён\n", r + 1, c.repeat);
    }
    auto mean = [](const std::vector<Run>& v, double Run::*f) {
        double s = 0;
        for (const auto& x : v) s += x.*f;
        return s / v.size();
    };
    st.timings.clear();
    std::printf("  %s %s %s %s %s %8s %6s\n", pad("Версия", 18).c_str(), pad(" призн.,мс", 10).c_str(),
                pad("      z,мс", 10).c_str(), pad(" kmeans,мс", 10).c_str(), pad("  всего,мс", 10).c_str(), "S", "E");
    double base = 0;
    for (std::size_t j = 0; j <= tl.size(); ++j) {
        TimingRow t{j ? "omp" : "seq", j ? tl[j - 1] : 1, mean(res[j], &Run::t_feat),
                    mean(res[j], &Run::t_std), mean(res[j], &Run::t_km), 0};
        t.t_total = t.t_features + t.t_std + t.t_kmeans;
        if (j == 0) base = t.t_total;
        st.timings.push_back(t);
        char nm[64];
        std::snprintf(nm, sizeof nm, j ? "OpenMP, %d п." : "последовательная", t.threads);
        std::printf("  %s %10.1f %10.2f %10.1f %10.1f %8.2f %6.2f\n", pad(nm, 18).c_str(), t.t_features * 1e3,
                    t.t_std * 1e3, t.t_kmeans * 1e3, t.t_total * 1e3, base / t.t_total,
                    base / t.t_total / t.threads);
    }
    std::printf("  Метки во всех запусках совпадают: %s\n", all_same ? "да" : "НЕТ");
}

static void do_report(State& st) {
    if (!st.has_run) {
        std::printf("Сначала выполните кластеризацию (пункт 3).\n");
        return;
    }
    fs::create_directories(st.cfg.out);
    std::string base = st.cfg.out + "/" + split(dataset_name(st.cfg), ' ')[0] + "_" +
                       st.cfg.interval + "_k" + std::to_string(st.cfg.k);
    ReportData rd;
    rd.title = "Рыночные режимы " + dataset_name(st.cfg);
    rd.fs = &st.par.fs;
    rd.km = &st.par.km;
    rd.regimes = st.regimes;
    rd.timings = st.timings;
    rd.elbow = st.elbow;
    rd.silhouette = st.sil;
    std::ostringstream p;
    p << "Точек: " << st.par.fs.size() << ", k = " << st.cfg.k << ", окно W = " << st.par.fs.window
      << ", период: " << date_of(st.data[0].c.front().ts) << " – " << date_of(st.data[0].c.back().ts)
      << ", потоков OpenMP: " << st.cfg.threads;
    rd.params = p.str();
    write_html(base + ".html", rd);
    write_labels_csv(base + "_labels.csv", st.par.fs, st.par.km, st.regimes);
    std::printf("Отчёт сохранён: %s.html\nМетки точек:   %s_labels.csv\n", base.c_str(), base.c_str());
}

static std::string ask(const std::string& prompt, const std::string& def) {
    std::cout << prompt << " [" << def << "]: " << std::flush;
    std::string s;
    if (!std::getline(std::cin, s)) return def;
    if (!isatty(0)) std::cout << s << '\n';  // эхо ввода при чтении из файла (протокол сеанса)
    return s.empty() ? def : s;
}

static void choose_data(State& st) {
    auto ds = list_datasets(st.cfg.data);
    std::printf("\nДоступные наборы в %s:\n", st.cfg.data.c_str());
    for (std::size_t i = 0; i < ds.size(); ++i)
        std::printf("  %2zu. %s %s\n", i + 1, ds[i].first.c_str(), ds[i].second.c_str());
    std::string iv = ask("Интервал (1h или 1m)", st.cfg.interval);
    std::string sy = ask("Символы через запятую или ALL", "BTCUSDT");
    st.cfg.interval = iv;
    st.cfg.symbols.clear();
    if (sy == "ALL") {
        for (auto& d : ds)
            if (d.second == iv) st.cfg.symbols.push_back(d.first);
    } else st.cfg.symbols = split(sy, ',');
    st.data = load(st.cfg);
    print_data_info(st.data);
    st.has_run = false;
}

static void choose_params(State& st) {
    Config& c = st.cfg;
    c.k = std::stoi(ask("Число кластеров k", std::to_string(c.k)));
    c.window = std::stoi(ask("Окно W (0 – по интервалу)", std::to_string(c.window)));
    c.threads = std::stoi(ask("Число потоков OpenMP", std::to_string(c.threads)));
    c.schedule = ask("Расписание (static/dynamic/guided)", c.schedule);
}

static void menu(State& st) {
    std::printf("=== CryptoRegimes: кластеризация рыночных режимов (k-means + OpenMP) ===\n");
    std::printf("Логических процессоров: %u\n", std::thread::hardware_concurrency());
    st.data = load(st.cfg);
    print_data_info(st.data);
    for (;;) {
        std::printf("\nДанные: %s | k = %d | потоков: %d | расписание: %s\n",
                    dataset_name(st.cfg).c_str(), st.cfg.k, st.cfg.threads, st.cfg.schedule.c_str());
        std::printf(" 1. Выбрать данные\n 2. Параметры\n 3. Кластеризация (последовательно и OpenMP)\n"
                    " 4. Подбор k (метод локтя)\n 5. Сравнение времени по числу потоков\n"
                    " 6. Сформировать HTML-отчёт\n 0. Выход\n");
        std::string s = ask("Пункт", "3");
        try {
            if (s == "1") choose_data(st);
            else if (s == "2") choose_params(st);
            else if (s == "3") do_cluster(st);
            else if (s == "4") do_elbow(st);
            else if (s == "5") do_bench(st, nullptr);
            else if (s == "6") do_report(st);
            else if (s == "0") return;
        } catch (const std::exception& e) {
            std::printf("Ошибка: %s\n", e.what());
        }
        if (!std::cin) return;
    }
}

static Config parse_args(int argc, char** argv, int from) {
    Config c;
    for (int i = from; i + 1 < argc; i += 2) {
        std::string a = argv[i], v = argv[i + 1];
        if (a == "--data") c.data = v;
        else if (a == "--symbols") c.symbols = split(v, ',');
        else if (a == "--interval") c.interval = v;
        else if (a == "--k") c.k = std::stoi(v);
        else if (a == "--window") c.window = std::stoi(v);
        else if (a == "--threads") c.threads = std::stoi(v);
        else if (a == "--schedule") c.schedule = v;
        else if (a == "--chunk") c.chunk = std::stoi(v);
        else if (a == "--repeat") c.repeat = std::stoi(v);
        else if (a == "--tlist") for (auto& t : split(v, ',')) c.tlist.push_back(std::stoi(t));
        else if (a == "--kmin") c.kmin = std::stoi(v);
        else if (a == "--kmax") c.kmax = std::stoi(v);
        else if (a == "--out") c.out = v;
        else if (a == "--csv") c.csv = v;
        else throw std::invalid_argument("неизвестный параметр " + a);
    }
    if (c.k < 1 || c.k > 32) throw std::invalid_argument("k должно быть от 1 до 32");
    if (c.threads < 1 || c.threads > 256) throw std::invalid_argument("число потоков 1..256");
    if (c.schedule != "static" && c.schedule != "dynamic" && c.schedule != "guided")
        throw std::invalid_argument("расписание: static, dynamic или guided");
    return c;
}

int main(int argc, char** argv) {
    try {
        State st;
        if (argc < 2) {
            menu(st);
            return 0;
        }
        std::string cmd = argv[1];
        st.cfg = parse_args(argc, argv, 2);
        st.data = load(st.cfg);
        print_data_info(st.data);
        if (cmd == "run") {
            do_cluster(st);
            do_report(st);
        } else if (cmd == "elbow") {
            do_elbow(st);
        } else if (cmd == "bench") {
            std::ofstream f;
            if (!st.cfg.csv.empty()) {
                bool fresh = !fs::exists(st.cfg.csv);
                f.open(st.cfg.csv, std::ios::app);
                if (fresh)
                    f << "dataset,n,k,mode,threads,schedule,rep,t_features,t_std,t_kmeans,t_total,"
                         "iterations,labels_hash\n";
            }
            do_bench(st, f.is_open() ? &f : nullptr);
        } else if (cmd == "report") {
            do_elbow(st);
            do_bench(st, nullptr);
            do_cluster(st);
            do_report(st);
        } else {
            std::fprintf(stderr, "Команды: run | elbow | bench | report; без аргументов – меню\n");
            return 2;
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Ошибка: %s\n", e.what());
        return 1;
    }
    return 0;
}
