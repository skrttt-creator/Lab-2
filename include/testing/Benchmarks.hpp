#pragma once

#include <string>

void runDictionaryBenchmarks(const std::string& csvPath = "data/dict_benchmarks.csv");
void runSparseMatrixBenchmarks(const std::string& csvPath = "data/sparse_benchmarks.csv");
void runAllBenchmarks();
