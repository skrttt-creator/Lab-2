#include "testing/Tests.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include "app/TransportNetwork.hpp"
#include "core/DynamicArray.hpp"
#include "core/Exceptions.hpp"
#include "core/UnqPtr.hpp"
#include "sparse/MatrixIndex.hpp"
#include "sparse/SparseMatrix.hpp"
#include "sparse/SparseVector.hpp"
#include "structures/AVLDictionary.hpp"
#include "structures/HashDictionary.hpp"

namespace {

// --- Типы для compile-time проверки концептов ---
struct NoCompareKey {};
struct NoEqualityKey {};
struct DummyNoEqHash {
    size_t operator()(const NoEqualityKey&) const noexcept { return 0; }
};
struct InvalidHasher {};

static_assert(ValidTreeKey<int>);
static_assert(ValidTreeKey<std::string>);
static_assert(ValidTreeKey<MatrixIndex>);
static_assert(!ValidTreeKey<NoCompareKey>);
static_assert(!ValidTreeKey<void()>);

static_assert(ValidHashKey<int, DefaultHash<int>>);
static_assert(ValidHashKey<std::string, DefaultHash<std::string>>);
static_assert(ValidHashKey<MatrixIndex, DefaultHash<MatrixIndex>>);
static_assert(!ValidHashKey<NoEqualityKey, DummyNoEqHash>);
static_assert(!ValidHashKey<int, InvalidHasher>);

// Хеш-функция с намеренными 100% коллизиями для проверки цепочек
struct ConstantHash {
    size_t operator()(int) const noexcept {
        return 42;
    }
};

bool approxEqual(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

void assertTrue(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error("Assertion failed: " + message);
    }
}

template <typename Ex, typename Func>
void assertThrows(Func&& func, const std::string& message) {
    bool caught = false;
    try {
        func();
    } catch (const Ex&) {
        caught = true;
    }
    if (!caught) {
        throw std::runtime_error("Expected exception was not thrown: " + message);
    }
}

// --- 1. Тесты AVLDictionary ---
void testAVLDictionaryBasicAndBalance() {
    AVLDictionary<int, int> dict;
    assertTrue(dict.isEmpty(), "Empty AVL must report isEmpty()");
    assertTrue(dict.getCount() == 0, "Empty AVL count must be 0");
    assertTrue(dict.tryGet(10) == nullptr, "tryGet on empty AVL must return nullptr");
    assertTrue(!dict.remove(10), "remove on empty AVL must return false");
    assertThrows<KeyNotFoundException>([&]() { (void)dict.get(10); }, "get missing key");

    // Вставка 1000 отсортированных ключей — худший случай для обычного BST
    constexpr int N = 1000;
    for (int i = 0; i < N; ++i) {
        dict.add(i, i * 10);
    }
    assertTrue(dict.getCount() == N, "AVL count after 1000 inserts");
    int maxAllowedHeight = static_cast<int>(std::ceil(1.44 * std::log2(N + 2)));
    assertTrue(dict.getHeight() <= maxAllowedHeight, "AVL height must satisfy 1.44*log2(N+2)");

    // Обновление существующего ключа
    dict.add(500, 9999);
    assertTrue(dict.getCount() == N, "Update must not increase count");
    assertTrue(dict.get(500) == 9999, "Updated value must match");

    // Проверка итератора (LKP должен давать строго отсортированный порядок)
    auto it = dict.getIterator();
    assertTrue(it->tryGetCurrentItem() == nullptr, "Before first next(), tryGetCurrentItem is null");
    assertThrows<InvalidOperationException>([&]() { (void)it->getCurrentItem(); }, "getCurrent before next");

    int prevKey = -1;
    size_t visited = 0;
    while (it->hasNext()) {
        it->next();
        const auto& kv = it->getCurrentItem();
        assertTrue(kv.key > prevKey, "AVL LKP iterator must be strictly ascending");
        prevKey = kv.key;
        ++visited;
    }
    assertTrue(visited == N, "AVL iterator must visit all N elements");
    assertThrows<InvalidOperationException>([&]() { it->next(); }, "next() past end must throw");

    it->reset();
    assertTrue(it->hasNext(), "reset() must restore iterator");
    it->next();
    assertTrue(it->getCurrentItem().key == 0, "First key after reset must be 0");

    // Удаление чётных ключей
    for (int i = 0; i < N; i += 2) {
        assertTrue(dict.remove(i), "Existing even key must be removed");
    }
    assertTrue(dict.getCount() == N / 2, "Count after removing half of keys");
    for (int i = 0; i < N; ++i) {
        if (i % 2 == 0) {
            assertTrue(!dict.containsKey(i), "Removed key must not exist");
        } else {
            assertTrue(dict.get(i) == i * 10, "Remaining odd key value must match");
        }
    }

    // Проверка копирования и перемещения
    AVLDictionary<int, int> copy(dict);
    assertTrue(copy == dict, "Copied AVL must equal original");
    AVLDictionary<int, int> moved(std::move(copy));
    assertTrue(moved == dict, "Moved AVL must equal original");

    // Проверка защиты от NaN-ключей
    AVLDictionary<double, int> doubleDict;
    double nanVal = std::numeric_limits<double>::quiet_NaN();
    assertThrows<InvalidArgumentException>([&]() { doubleDict.add(nanVal, 1); }, "NaN key must throw");
}

// --- 2. Тесты HashDictionary (коллизии, автоперестройка p/q, итератор) ---
void testHashDictionaryCollisionsAndRehash() {
    assertThrows<InvalidArgumentException>([]() { HashDictionary<int, int> bad(0, 2, 4); }, "capacity 0");
    assertThrows<InvalidArgumentException>([]() { HashDictionary<int, int> bad(8, 1, 4); }, "q <= 1");
    assertThrows<InvalidArgumentException>([]() { HashDictionary<int, int> bad(8, 4, 2); }, "p < q");

    // 100% коллизий в один бакет
    HashDictionary<int, int, ConstantHash> collided(8, 2, 4);
    for (int i = 0; i < 30; ++i) {
        collided.add(i, i * 3);
    }
    assertTrue(collided.getCount() == 30, "Collided HashDictionary count");
    for (int i = 0; i < 30; ++i) {
        assertTrue(collided.get(i) == i * 3, "Lookup in long collision chain");
    }
    for (int i = 0; i < 30; i += 3) {
        assertTrue(collided.remove(i), "Remove from collision chain");
    }
    assertTrue(collided.getCount() == 20, "Count after removals in collision chain");

    // Проверка авторасширения и автосжатия (initialCapacity = 8, q = 2, p = 4)
    HashDictionary<int, int> ht(8, 2, 4);
    assertTrue(ht.getCapacity() == 8, "Initial capacity must be 8");
    for (int i = 0; i < 40; ++i) {
        ht.add(i, i + 100);
    }
    assertTrue(ht.getCapacity() >= 64, "Capacity must expand on fill");
    assertTrue(ht.getRehashCount() >= 3, "Multiple expand rehashes must occur");
    size_t peakCapacity = ht.getCapacity();

    // Обновление существующего ключа
    ht.add(10, 777);
    assertTrue(ht.get(10) == 777, "Updated value in HashDictionary");
    assertTrue(ht.getCount() == 40, "Update must not change count");

    // Итератор должен обойти все 40 элементов ровно по одному разу
    auto it = ht.getIterator();
    assertTrue(it->tryGetCurrentItem() == nullptr, "Hash iterator initially unpositioned");
    assertThrows<InvalidOperationException>([&]() { (void)it->getCurrentItem(); }, "Hash getCurrent before next");

    DynamicArray<int> seen(40);
    size_t countSeen = 0;
    while (it->hasNext()) {
        it->next();
        const auto& kv = it->getCurrentItem();
        assertTrue(kv.key >= 0 && kv.key < 40, "Key range check");
        seen[static_cast<size_t>(kv.key)] += 1;
        ++countSeen;
    }
    assertTrue(countSeen == 40, "Hash iterator must visit all 40 elements");
    for (size_t i = 0; i < 40; ++i) {
        assertTrue(seen[i] == 1, "Each key visited exactly once");
    }
    assertThrows<InvalidOperationException>([&]() { it->next(); }, "Hash next() past end");

    // Удаление большей части элементов должно запустить автосжатие
    for (int i = 5; i < 40; ++i) {
        assertTrue(ht.remove(i), "Remove existing key");
    }
    assertTrue(ht.getCount() == 5, "5 elements remaining");
    assertTrue(ht.getCapacity() < peakCapacity, "Capacity must shrink when n <= c / p");
    assertTrue(ht.getCapacity() >= 8, "Capacity must never shrink below minCapacity");
    for (int i = 0; i < 5; ++i) {
        assertTrue(ht.get(i) == i + 100, "Remaining keys survive shrink rehash");
    }

    // Копирование и перемещение
    HashDictionary<int, int> copy(ht);
    assertTrue(copy == ht, "Copied HashDictionary equals original");
    HashDictionary<int, int> moved(std::move(copy));
    assertTrue(moved == ht, "Moved HashDictionary equals original");
}

// --- 3. Тесты SparseVector на обоих движках + кросс-сравнение ---
template <typename DictType>
void testSparseVectorWithEngine() {
    SparseVector<double> v(100, makeUnq<DictType>());
    assertTrue(v.getSize() == 100, "Logical size");
    assertTrue(v.getNonZeroCount() == 0, "Initially zero non-zeros");
    assertTrue(approxEqual(v.get(50), 0.0), "Unset element returns 0");

    // Установка нулевого значения не создаёт запись
    v.set(10, 0.0);
    assertTrue(v.getNonZeroCount() == 0, "Setting 0 must not insert into dictionary");

    v.set(10, 25.0);
    v.set(42, -10.0);
    v.set(99, 5.0);
    assertTrue(v.getNonZeroCount() == 3, "3 non-zero entries");
    assertTrue(approxEqual(v.get(10), 25.0), "get(10)");

    // Обнуление существующего элемента удаляет его из словаря
    v.set(42, 0.0);
    assertTrue(v.getNonZeroCount() == 2, "Setting existing key to 0 removes it");
    assertTrue(!v.hasNonZero(42), "Key 42 must be removed");

    // Границы и NaN
    assertThrows<IndexOutOfRangeException>([&]() { (void)v.get(100); }, "Vector get out of range");
    assertThrows<IndexOutOfRangeException>([&]() { v.set(100, 1.0); }, "Vector set out of range");
    assertThrows<InvalidArgumentException>([&]() {
        v.set(1, std::numeric_limits<double>::quiet_NaN());
    }, "Vector NaN value");

    // Сложение с взаимоуничтожением до нуля
    SparseVector<double> u(100, makeUnq<DictType>());
    u.set(10, -25.0);
    u.set(50, 12.0);
    u.set(99, 3.0);

    SparseVector<double> sum = v.add(u);
    assertTrue(sum.getNonZeroCount() == 2, "Cancelled sum entry must be dropped");
    assertTrue(!sum.hasNonZero(10), "25 + (-25) == 0 must not be stored");
    assertTrue(approxEqual(sum.get(50), 12.0), "sum[50] == 12");
    assertTrue(approxEqual(sum.get(99), 8.0), "sum[99] == 8");

    // Несовпадение размеров
    SparseVector<double> small(10, makeUnq<DictType>());
    assertThrows<DimensionMismatchException>([&]() { (void)v.add(small); }, "add size mismatch");
    assertThrows<DimensionMismatchException>([&]() { (void)v.dotProduct(small); }, "dot size mismatch");

    // Скалярное произведение: 10: 25*(-25)=-625, 99: 5*3=15 -> -610
    assertTrue(approxEqual(v.dotProduct(u), -610.0), "dotProduct result");

    // Масштабирование
    SparseVector<double> scaledZero = v.scale(0.0);
    assertTrue(scaledZero.getNonZeroCount() == 0, "scale(0) must produce empty vector");

    // map (с отбрасыванием ставших нулями), where, reduce
    SparseVector<double> mapped = v.map([](double val) { return val - 5.0; });
    assertTrue(mapped.getNonZeroCount() == 1, "map must drop values becoming 0");
    assertTrue(approxEqual(mapped.get(10), 20.0), "mapped[10] == 20");

    SparseVector<double> filtered = sum.where([](double val) { return val > 10.0; });
    assertTrue(filtered.getNonZeroCount() == 1 && approxEqual(filtered.get(50), 12.0), "where filter");

    double reducedSum = sum.reduce([](double acc, double val) { return acc + val; }, 0.0);
    assertTrue(approxEqual(reducedSum, 20.0), "reduce sum == 20");
}

void testSparseVectorCrossEngineEquivalence() {
    testSparseVectorWithEngine<AVLDictionary<size_t, double>>();
    testSparseVectorWithEngine<HashDictionary<size_t, double>>();

    SparseVector<double> avlVec(50, makeUnq<AVLDictionary<size_t, double>>());
    SparseVector<double> hashVec(50, makeUnq<HashDictionary<size_t, double>>());

    for (size_t i = 0; i < 50; i += 7) {
        double val = static_cast<double>(i) * 1.5 + 1.0;
        avlVec.set(i, val);
        hashVec.set(i, val);
    }
    assertTrue(avlVec == hashVec, "AVL and Hash SparseVectors must be equal");
    assertTrue(avlVec.scale(2.0) == hashVec.scale(2.0), "Scaled AVL and Hash vectors must match");
    assertTrue(avlVec.where([](double x) { return x > 20.0; }) ==
               hashVec.where([](double x) { return x > 20.0; }),
               "Filtered AVL and Hash vectors must match");
}

// --- 4. Тесты SparseMatrix на обоих движках + кросс-сравнение ---
template <typename DictType>
void testSparseMatrixWithEngine() {
    SparseMatrix<double> m(4, 5, makeUnq<DictType>());
    assertTrue(m.getRows() == 4 && m.getCols() == 5, "Matrix dimensions");
    assertTrue(m.getNonZeroCount() == 0, "Empty matrix non-zeros");
    assertTrue(approxEqual(m.get(2, 3), 0.0), "Absent cell is 0");

    m.set(0, 1, 0.0);
    assertTrue(m.getNonZeroCount() == 0, "Setting 0 does not store");

    m.set(0, 1, 80.0);
    m.set(2, 4, 120.0);
    m.set(3, 0, 50.0);
    assertTrue(m.getNonZeroCount() == 3, "3 non-zero cells");
    assertTrue(approxEqual(m.getDensity(), 3.0 / 20.0), "Matrix density");

    // Удаление через запись 0
    m.set(3, 0, 0.0);
    assertTrue(m.getNonZeroCount() == 2, "Setting cell to 0 removes it");
    assertTrue(!m.hasNonZero(3, 0), "Removed cell is absent");

    // Границы
    assertThrows<IndexOutOfRangeException>([&]() { (void)m.get(4, 0); }, "Row out of range");
    assertThrows<IndexOutOfRangeException>([&]() { m.set(0, 5, 1.0); }, "Col out of range");

    // Транспонирование (4x5 -> 5x4)
    SparseMatrix<double> t = m.transpose();
    assertTrue(t.getRows() == 5 && t.getCols() == 4, "Transposed dimensions");
    assertTrue(approxEqual(t.get(1, 0), 80.0), "t(1,0) == m(0,1)");
    assertTrue(approxEqual(t.get(4, 2), 120.0), "t(4,2) == m(2,4)");

    // Сложение с взаимоуничтожением
    SparseMatrix<double> m2(4, 5, makeUnq<DictType>());
    m2.set(0, 1, -80.0);
    m2.set(1, 2, 40.0);
    SparseMatrix<double> sum = m.add(m2);
    assertTrue(sum.getNonZeroCount() == 2, "Cancelled cell dropped in matrix add");
    assertTrue(!sum.hasNonZero(0, 1), "80 + (-80) == 0 not stored");
    assertTrue(approxEqual(sum.get(1, 2), 40.0), "sum(1,2) == 40");
    assertTrue(approxEqual(sum.get(2, 4), 120.0), "sum(2,4) == 120");

    // Срезы в SparseVector
    SparseVector<double> row2 = sum.getRowVector(2, makeUnq<HashDictionary<size_t, double>>());
    assertTrue(row2.getSize() == 5 && row2.getNonZeroCount() == 1, "Row vector size & count");
    assertTrue(approxEqual(row2.get(4), 120.0), "Row vector element");

    SparseVector<double> col2 = sum.getColVector(2, makeUnq<AVLDictionary<size_t, double>>());
    assertTrue(col2.getSize() == 4 && col2.getNonZeroCount() == 1, "Col vector size & count");
    assertTrue(approxEqual(col2.get(1), 40.0), "Col vector element");

    // map / where / reduce
    SparseMatrix<double> high = sum.where([](double val) { return val > 100.0; });
    assertTrue(high.getNonZeroCount() == 1 && approxEqual(high.get(2, 4), 120.0), "Matrix where");

    SparseMatrix<double> shifted = sum.map([](double val) { return val - 40.0; });
    assertTrue(shifted.getNonZeroCount() == 1 && approxEqual(shifted.get(2, 4), 80.0), "Matrix map drops 0");

    double total = sum.reduce([](double acc, const MatrixIndex&, double val) { return acc + val; }, 0.0);
    assertTrue(approxEqual(total, 160.0), "Matrix reduce total");

    // resize с уменьшением отбрасывает вышедшие за границы элементы
    sum.resize(2, 3);
    assertTrue(sum.getNonZeroCount() == 1 && approxEqual(sum.get(1, 2), 40.0), "Matrix resize shrink");
}

void testSparseMatrixCrossEngineEquivalence() {
    testSparseMatrixWithEngine<AVLDictionary<MatrixIndex, double>>();
    testSparseMatrixWithEngine<HashDictionary<MatrixIndex, double>>();

    SparseMatrix<double> avlM(20, 20, makeUnq<AVLDictionary<MatrixIndex, double>>());
    SparseMatrix<double> hashM(20, 20, makeUnq<HashDictionary<MatrixIndex, double>>());

    for (size_t r = 0; r < 20; r += 3) {
        for (size_t c = 0; c < 20; c += 4) {
            double val = static_cast<double>(r * 10 + c + 1);
            avlM.set(r, c, val);
            hashM.set(r, c, val);
        }
    }
    assertTrue(avlM == hashM, "AVL and Hash SparseMatrices must be equal");
    assertTrue(avlM.transpose() == hashM.transpose(), "Transposed matrices must match");
    assertTrue(avlM.scale(1.5) == hashM.scale(1.5), "Scaled matrices must match");
}

// --- 5. Тесты прикладного слоя TransportNetwork ---
void testTransportNetwork() {
    TransportNetwork netAVL(StorageEngine::AVL);
    TransportNetwork netHash(StorageEngine::Hash);

    netAVL.loadDemoNetwork();
    netHash.loadDemoNetwork();

    assertTrue(netAVL.getHubCount() == 5 && netHash.getHubCount() == 5, "Demo hub count");
    assertTrue(netAVL.getActiveRouteCount() == 6 && netHash.getActiveRouteCount() == 6, "Demo route count");
    assertTrue(netAVL.getRouteMatrix() == netHash.getRouteMatrix(), "AVL and Hash network matrices match");
    assertTrue(netAVL.getHubVector() == netHash.getHubVector(), "AVL and Hash network hub vectors match");

    // Расчёт загруженности по трафику: 300 / 500 = 60%
    double calc = netHash.setRouteByTraffic("Сочи", "Казань", 300.0, 500.0);
    assertTrue(approxEqual(calc, 60.0), "Traffic load percent calculation");
    assertTrue(approxEqual(netHash.getRouteLoad("Сочи", "Казань"), 60.0), "Stored traffic load");

    // Закрытие маршрута (удаление нуля)
    netHash.closeRoute("Сочи", "Казань");
    assertTrue(netHash.getActiveRouteCount() == 6, "Closed route removed from storage");

    // Срез исходящих маршрутов Москвы (Питер, Казань, Сочи -> 3 маршрута)
    SparseVector<double> moscowOut = netHash.getOutboundRoutes("Москва");
    assertTrue(moscowOut.getNonZeroCount() == 3, "Moscow has 3 outbound demo routes");
    assertTrue(approxEqual(moscowOut.get(netHash.getHubId("Санкт-Петербург")), 84.0), "Moscow->SPb load");

    // Поиск перегруженных участков (> 100%)
    SparseMatrix<double> overloaded = netHash.getOverloadedRoutes(100.0);
    assertTrue(overloaded.getNonZeroCount() == 2, "Demo has 2 routes > 100%");

    // Самый загруженный маршрут (Казань -> Екатеринбург, 113.33%)
    RoutePeakInfo peak = netHash.getMostLoadedRoute();
    assertTrue(peak.found, "Peak route must be found");
    assertTrue(netHash.getHubName(peak.fromId) == "Казань" &&
               netHash.getHubName(peak.toId) == "Екатеринбург",
               "Peak route endpoints");

    // Ошибочные входы
    assertThrows<InvalidArgumentException>([&]() { netHash.addHub(""); }, "Empty hub name");
    assertThrows<InvalidArgumentException>([&]() { netHash.addHub("Москва"); }, "Duplicate hub name");
    assertThrows<InvalidArgumentException>([&]() {
        netHash.setRouteByTraffic("Москва", "Сочи", 100.0, 0.0);
    }, "Zero capacity");
}

void runOneTest(const std::string& name, void (*fn)(), TestSummary& summary) {
    try {
        fn();
        std::cout << "  [PASS] " << name << "\n";
        ++summary.passed;
    } catch (const std::exception& ex) {
        std::cout << "  [FAIL] " << name << " -> " << ex.what() << "\n";
        ++summary.failed;
    }
}

}  // namespace

TestSummary runAllTests() {
    TestSummary summary{};
    std::cout << "\n=== Запуск модульных и кросс-тестов (ЛР-2) ===\n";

    runOneTest("AVLDictionary: операции, баланс, итератор, NaN", testAVLDictionaryBasicAndBalance, summary);
    runOneTest("HashDictionary: коллизии, автоперестройка p/q, итератор", testHashDictionaryCollisionsAndRehash, summary);
    runOneTest("SparseVector: AVL + Hash + кросс-эквивалентность", testSparseVectorCrossEngineEquivalence, summary);
    runOneTest("SparseMatrix: AVL + Hash + кросс-эквивалентность", testSparseMatrixCrossEngineEquivalence, summary);
    runOneTest("TransportNetwork: узлы, расчёт трафика, аналитика", testTransportNetwork, summary);

    std::cout << "Итого: пройдено " << summary.passed
              << ", провалено " << summary.failed << ".\n";
    return summary;
}
