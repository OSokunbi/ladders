#!/bin/sh
set -e
mkdir -p build
cd build
cmake ..
cmake --build . --parallel
echo "Running unit tests..."
./unit_tests
echo "Running benchmark..."
./benchmark
