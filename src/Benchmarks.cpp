#include "testing/Benchmarks.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include "core/DynamicArray.hpp"
#include "core/UnqPtr.hpp"
#include "sparse/MatrixIndex.hpp"
#include "sparse/SparseMatrix.hpp"
#include "structures/AVLDictionary.hpp"
#include "structures/HashDictionary.hpp"

namespace {

using Clock = std::chrono::steady_clock;

enum class KeyOrder {
    Sorted,
    Reverse,
    Random
};

std::string orderToString(KeyOrder order) {
    switch (order) {
        case KeyOrder::Sorted:  return "Sorted";
        case KeyOrder::Reverse: return "Reverse";
        case KeyOrder::Random:  return "Random";
    }
    return "Unknown";
}

DynamicArray<int> generateKeys(size_t n, KeyOrder order, uint64_t seed) {
    DynamicArray<int> keys(n);
    for (size_t i = 0; i < n; ++i) {
        keys[i] = static_cast<int>(i);
    }
    if (order == KeyOrder::Reverse) {
        for (size_t i = 0; i < n / 2; ++i) {
            std::swap(keys[i], keys[n - 1 - i]);
        }
    } else if (order == KeyOrder::Random) {
        std::mt19937_64 rng(seed);
        std::shuffle(keys.begin(), keys.end(), rng);
    }
    return keys;
}

struct DictBenchResult {
    double insertTotalMs;
    double insertPerOpNs;
    double searchPerOpNs;
    double iterateMs;
    double removePerOpNs;
    size_t auxMetric;  // Height для AVL, Capacity для Hash
};

template <typename DictType>
DictBenchResult benchmarkDictionary(const DynamicArray<int>& insertKeys,
                                    const DynamicArray<int>& queryKeys,
                                    const DynamicArray<int>& removeKeys,
                                    bool isAVL) {
    DictType dict;
    volatile long long sink = 0;

    // 1. Вставка N элементов
    auto t0 = Clock::now();
    for (size_t i = 0; i < insertKeys.size(); ++i) {
        dict.add(insertKeys[i], insertKeys[i] * 2);
    }
    auto t1 = Clock::now();

    size_t aux = 0;
    if constexpr (std::is_same_v<DictType, AVLDictionary<int, int>>) {
        aux = static_cast<size_t>(dict.getHeight());
    } else {
        aux = dict.getCapacity();
    }
    (void)isAVL;

    // 2. Поиск (смесь существующих и отсутствующих ключей)
    auto t2 = Clock::now();
    long long sumFound = 0;
    for (size_t i = 0; i < queryKeys.size(); ++i) {
        if (const int* val = dict.tryGet(queryKeys[i])) {
            sumFound += *val;
        }
    }
    auto t3 = Clock::now();
    sink += sumFound;

    // 3. Полный обход через IIterator
    auto t4 = Clock::now();
    long long iterSum = 0;
    auto it = dict.getIterator();
    while (it->hasNext()) {
        it->next();
        iterSum += it->getCurrentItem().value;
    }
    auto t5 = Clock::now();
    sink += iterSum;

    // 4. Удаление половины элементов
    auto t6 = Clock::now();
    for (size_t i = 0; i < removeKeys.size(); ++i) {
        dict.remove(removeKeys[i]);
    }
    auto t7 = Clock::now();
    (void)sink;

    double insertNs = std::chrono::duration<double, std::nano>(t1 - t0).count();
    double searchNs = std::chrono::duration<double, std::nano>(t3 - t2).count();
    double iterMs   = std::chrono::duration<double, std::milli>(t5 - t4).count();
    double removeNs = std::chrono::duration<double, std::nano>(t7 - t6).count();

    return DictBenchResult{
        insertNs / 1e6,
        insertNs / static_cast<double>(insertKeys.size()),
        searchNs / static_cast<double>(queryKeys.size()),
        iterMs,
        removeNs / static_cast<double>(removeKeys.size()),
        aux
    };
}

struct SparseBenchResult {
    double populateMs;
    double queryPerOpNs;
    double whereMs;
    double mapMs;
    double reduceMs;
    double addMs;
};

template <typename DictType>
SparseBenchResult benchmarkSparseMatrix(size_t dim,
                                        const DynamicArray<MatrixIndex>& coordsA,
                                        const DynamicArray<double>& valuesA,
                                        const DynamicArray<MatrixIndex>& coordsB,
                                        const DynamicArray<double>& valuesB,
                                        const DynamicArray<MatrixIndex>& queries) {
    SparseMatrix<double> matA(dim, dim, makeUnq<DictType>());
    SparseMatrix<double> matB(dim, dim, makeUnq<DictType>());
    volatile double sink = 0.0;

    // 1. Заполнение сети маршрутами
    auto t0 = Clock::now();
    for (size_t i = 0; i < coordsA.size(); ++i) {
        matA.set(coordsA[i].row, coordsA[i].col, valuesA[i]);
    }
    auto t1 = Clock::now();

    for (size_t i = 0; i < coordsB.size(); ++i) {
        matB.set(coordsB[i].row, coordsB[i].col, valuesB[i]);
    }

    // 2. Запросы get (50% попаданий, 50% нулей)
    auto t2 = Clock::now();
    double qSum = 0.0;
    for (size_t i = 0; i < queries.size(); ++i) {
        qSum += matA.get(queries[i].row, queries[i].col);
    }
    auto t3 = Clock::now();
    sink += qSum;

    // 3. Фильтрация where (перегруженные маршруты > 80%)
    auto t4 = Clock::now();
    SparseMatrix<double> overloaded = matA.where([](double v) { return v > 80.0; });
    auto t5 = Clock::now();
    sink += static_cast<double>(overloaded.getNonZeroCount());

    // 4. Масштабирование map (час пик +15%)
    auto t6 = Clock::now();
    SparseMatrix<double> scaled = matA.map([](double v) { return v * 1.15; });
    auto t7 = Clock::now();
    sink += static_cast<double>(scaled.getNonZeroCount());

    // 5. Свёртка reduce (суммарная нагрузка сети)
    auto t8 = Clock::now();
    double total = matA.reduce([](double acc, double v) { return acc + v; }, 0.0);
    auto t9 = Clock::now();
    sink += total;

    // 6. Объединение двух сетей (add)
    auto t10 = Clock::now();
    SparseMatrix<double> combined = matA.add(matB);
    auto t11 = Clock::now();
    sink += static_cast<double>(combined.getNonZeroCount());
    (void)sink;

    return SparseBenchResult{
        std::chrono::duration<double, std::milli>(t1 - t0).count(),
        std::chrono::duration<double, std::nano>(t3 - t2).count() / static_cast<double>(queries.size()),
        std::chrono::duration<double, std::milli>(t5 - t4).count(),
        std::chrono::duration<double, std::milli>(t7 - t6).count(),
        std::chrono::duration<double, std::milli>(t9 - t8).count(),
        std::chrono::duration<double, std::milli>(t11 - t10).count()
    };
}

void ensureParentDir(const std::string& pathStr) {
    std::filesystem::path p(pathStr);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }
}

}  // namespace

void runDictionaryBenchmarks(const std::string& csvPath) {
    ensureParentDir(csvPath);
    std::ofstream out(csvPath);
    if (!out.is_open()) {
        std::cerr << "Ошибка: не удалось открыть файл " << csvPath << "\n";
        return;
    }

    out << "Order,Size,Engine,InsertTotal_ms,InsertPerOp_ns,SearchPerOp_ns,Iterate_ms,RemovePerOp_ns,AuxMetric\n";

    DynamicArray<size_t> sizes = {1000, 2500, 5000, 10000, 20000, 40000};
    DynamicArray<KeyOrder> orders = {KeyOrder::Sorted, KeyOrder::Reverse, KeyOrder::Random};

    std::cout << "\n=== Бенчмарк словарей: AVLDictionary vs HashDictionary ===\n";
    std::cout << std::left
              << std::setw(9)  << "Order"
              << std::setw(8)  << "N"
              << std::setw(8)  << "Engine"
              << std::setw(12) << "Ins(ns)"
              << std::setw(12) << "Find(ns)"
              << std::setw(12) << "Iter(ms)"
              << std::setw(12) << "Del(ns)"
              << std::setw(10) << "H/Cap" << "\n";
    std::cout << std::string(83, '-') << "\n";

    for (size_t oi = 0; oi < orders.size(); ++oi) {
        KeyOrder order = orders[oi];
        std::string orderName = orderToString(order);

        for (size_t si = 0; si < sizes.size(); ++si) {
            size_t n = sizes[si];
            DynamicArray<int> insertKeys = generateKeys(n, order, 1000 + si * 37 + oi);

            // Подготовка запросов (50% присутствуют, 50% отсутствуют)
            size_t queryCount = 10000;
            DynamicArray<int> queryKeys(queryCount);
            std::mt19937_64 rng(2026 + si * 13 + oi);
            std::uniform_int_distribution<int> dist(0, static_cast<int>(n * 2 - 1));
            for (size_t i = 0; i < queryCount; ++i) {
                queryKeys[i] = dist(rng);
            }

            // Удаляем половину ключей в случайном порядке
            DynamicArray<int> allShuffled = generateKeys(n, KeyOrder::Random, 777 + si);
            size_t removeCount = n / 2;
            DynamicArray<int> removeKeys(removeCount);
            for (size_t i = 0; i < removeCount; ++i) {
                removeKeys[i] = allShuffled[i];
            }

            DictBenchResult avlRes = benchmarkDictionary<AVLDictionary<int, int>>(
                insertKeys, queryKeys, removeKeys, true);
            DictBenchResult hashRes = benchmarkDictionary<HashDictionary<int, int>>(
                insertKeys, queryKeys, removeKeys, false);

            auto writeRow = [&](const std::string& eng, const DictBenchResult& r) {
                out << orderName << "," << n << "," << eng << ","
                    << std::fixed << std::setprecision(3)
                    << r.insertTotalMs << "," << r.insertPerOpNs << ","
                    << r.searchPerOpNs << "," << r.iterateMs << ","
                    << r.removePerOpNs << "," << r.auxMetric << "\n";

                std::cout << std::left
                          << std::setw(9)  << orderName
                          << std::setw(8)  << n
                          << std::setw(8)  << eng
                          << std::setw(12) << std::fixed << std::setprecision(1) << r.insertPerOpNs
                          << std::setw(12) << r.searchPerOpNs
                          << std::setw(12) << std::setprecision(3) << r.iterateMs
                          << std::setw(12) << std::setprecision(1) << r.removePerOpNs
                          << std::setw(10) << r.auxMetric << "\n";
            };

            writeRow("AVL", avlRes);
            writeRow("Hash", hashRes);
        }
    }

    std::cout << "Результаты сохранены в: " << csvPath << "\n";
}

void runSparseMatrixBenchmarks(const std::string& csvPath) {
    ensureParentDir(csvPath);
    std::ofstream out(csvPath);
    if (!out.is_open()) {
        std::cerr << "Ошибка: не удалось открыть файл " << csvPath << "\n";
        return;
    }

    out << "Dimension,NonZeros,Engine,Populate_ms,Query_ns,Where_ms,Map_ms,Reduce_ms,Add_ms\n";

    constexpr size_t DIM = 10000;  // Сеть из 10 000 узлов (100 млн возможных маршрутов)
    DynamicArray<size_t> nnzList = {1000, 5000, 10000, 25000, 50000};

    std::cout << "\n=== Бенчмарк разреженной матрицы транспортной сети (" << DIM << "x" << DIM << ") ===\n";
    std::cout << std::left
              << std::setw(8)  << "Routes"
              << std::setw(8)  << "Engine"
              << std::setw(12) << "Fill(ms)"
              << std::setw(12) << "Get(ns)"
              << std::setw(11) << "Where(ms)"
              << std::setw(11) << "Map(ms)"
              << std::setw(11) << "Red(ms)"
              << std::setw(11) << "Add(ms)" << "\n";
    std::cout << std::string(84, '-') << "\n";

    for (size_t idx = 0; idx < nnzList.size(); ++idx) {
        size_t nnz = nnzList[idx];
        std::mt19937_64 rng(9001 + idx * 17);
        std::uniform_int_distribution<size_t> coordDist(0, DIM - 1);
        std::uniform_real_distribution<double> loadDist(5.0, 130.0);

        DynamicArray<MatrixIndex> coordsA(nnz);
        DynamicArray<double> valuesA(nnz);
        DynamicArray<MatrixIndex> coordsB(nnz / 2);
        DynamicArray<double> valuesB(nnz / 2);

        for (size_t i = 0; i < nnz; ++i) {
            coordsA[i] = MatrixIndex{coordDist(rng), coordDist(rng)};
            valuesA[i] = loadDist(rng);
        }
        for (size_t i = 0; i < coordsB.size(); ++i) {
            coordsB[i] = MatrixIndex{coordDist(rng), coordDist(rng)};
            valuesB[i] = loadDist(rng);
        }

        // 10 000 запросов: половина — реальные маршруты, половина — случайные
        constexpr size_t Q = 10000;
        DynamicArray<MatrixIndex> queries(Q);
        for (size_t i = 0; i < Q; ++i) {
            if (i % 2 == 0) {
                queries[i] = coordsA[i % nnz];
            } else {
                queries[i] = MatrixIndex{coordDist(rng), coordDist(rng)};
            }
        }

        SparseBenchResult avlRes = benchmarkSparseMatrix<AVLDictionary<MatrixIndex, double>>(
            DIM, coordsA, valuesA, coordsB, valuesB, queries);
        SparseBenchResult hashRes = benchmarkSparseMatrix<HashDictionary<MatrixIndex, double>>(
            DIM, coordsA, valuesA, coordsB, valuesB, queries);

        auto writeRow = [&](const std::string& eng, const SparseBenchResult& r) {
            out << DIM << "," << nnz << "," << eng << ","
                << std::fixed << std::setprecision(3)
                << r.populateMs << "," << r.queryPerOpNs << ","
                << r.whereMs << "," << r.mapMs << ","
                << r.reduceMs << "," << r.addMs << "\n";

            std::cout << std::left
                      << std::setw(8)  << nnz
                      << std::setw(8)  << eng
                      << std::setw(12) << std::fixed << std::setprecision(2) << r.populateMs
                      << std::setw(12) << std::setprecision(1) << r.queryPerOpNs
                      << std::setw(11) << std::setprecision(2) << r.whereMs
                      << std::setw(11) << r.mapMs
                      << std::setw(11) << r.reduceMs
                      << std::setw(11) << r.addMs << "\n";
        };

        writeRow("AVL", avlRes);
        writeRow("Hash", hashRes);
    }

    std::cout << "Результаты сохранены в: " << csvPath << "\n";
}

void runAllBenchmarks() {
    runDictionaryBenchmarks();
    runSparseMatrixBenchmarks();
}
