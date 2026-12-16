// Общие определения: блочное разбиение и запуск блоков последовательно или параллельно.
#pragma once
#include <cstddef>
#include <cstdint>
#include <chrono>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace cr {

// Число блоков фиксировано и не зависит от числа потоков. Частичные суммы
// считаются по блокам и складываются в порядке номеров блоков, поэтому
// последовательная и параллельная версии дают побитово одинаковый результат.
constexpr std::size_t kBlocks = 512;

inline std::size_t block_begin(std::size_t n, std::size_t b, std::size_t nb = kBlocks) {
    return n * b / nb;
}

// Выполняет f(b) для каждого блока b = 0..nb-1.
// PAR = false: обычный цикл без OpenMP (последовательная версия).
// PAR = true: цикл распределяется между потоками OpenMP; вид расписания
// (static, dynamic, guided) задаётся во время выполнения через omp_set_schedule.
template <bool PAR, class F>
inline void run_blocks(std::size_t nb, F&& f) {
    if constexpr (PAR) {
        #pragma omp parallel for schedule(runtime)
        for (long b = 0; b < static_cast<long>(nb); ++b) f(static_cast<std::size_t>(b));
    } else {
        for (std::size_t b = 0; b < nb; ++b) f(b);
    }
}

inline double now_sec() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

}  // namespace cr
