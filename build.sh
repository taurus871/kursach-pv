#!/bin/sh
# Сборка CryptoRegimes. На macOS используется Apple clang + libomp (Homebrew),
# на Linux – g++ с -fopenmp.
set -e
cd "$(dirname "$0")"
mkdir -p bin
SRC="src/main.cpp src/candles.cpp src/features.cpp src/kmeans.cpp src/report.cpp"
FLAGS="-O3 -std=c++17 -Wall -Wextra -ffp-contract=off"
if [ "$(uname)" = "Darwin" ]; then
  OMP=$(brew --prefix libomp)
  clang++ $FLAGS -Xpreprocessor -fopenmp -I"$OMP/include" $SRC -L"$OMP/lib" -lomp -o bin/cryptoregime
else
  g++ $FLAGS -fopenmp $SRC -o bin/cryptoregime
fi
echo "Собрано: bin/cryptoregime"
