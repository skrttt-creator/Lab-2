#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include "../core/DynamicArray.hpp"
#include "../core/Exceptions.hpp"
#include "../core/UnqPtr.hpp"
#include "../sparse/MatrixIndex.hpp"
#include "../sparse/SparseMatrix.hpp"
#include "../sparse/SparseVector.hpp"
#include "../structures/AVLDictionary.hpp"
#include "../structures/HashDictionary.hpp"

enum class StorageEngine {
    AVL,
    Hash
};

struct RoutePeakInfo {
    bool found;
    size_t fromId;
    size_t toId;
    double loadPercent;
};

class TransportNetwork {
private:
    StorageEngine engine;
    DynamicArray<std::string> hubNames;
    HashDictionary<std::string, size_t> nameToId;
    SparseMatrix<double> routeLoads;
    SparseVector<double> hubLoads;

    static void validateLoad(double load) {
        if (std::isnan(load) || std::isinf(load) || load < 0.0) {
            throw InvalidArgumentException("Load value must be a finite non-negative number");
        }
    }

public:
    static UnqPtr<IDictionary<MatrixIndex, double>> createMatrixDictionary(StorageEngine eng) {
        if (eng == StorageEngine::AVL) {
            return makeUnq<AVLDictionary<MatrixIndex, double>>();
        }
        return makeUnq<HashDictionary<MatrixIndex, double>>();
    }

    static UnqPtr<IDictionary<size_t, double>> createVectorDictionary(StorageEngine eng) {
        if (eng == StorageEngine::AVL) {
            return makeUnq<AVLDictionary<size_t, double>>();
        }
        return makeUnq<HashDictionary<size_t, double>>();
    }

    explicit TransportNetwork(StorageEngine storageEngine = StorageEngine::Hash,
                              size_t initialHubs = 0)
        : engine(storageEngine),
          hubNames(),
          nameToId(),
          routeLoads(initialHubs, initialHubs, createMatrixDictionary(storageEngine)),
          hubLoads(initialHubs, createVectorDictionary(storageEngine)) {
        for (size_t i = 0; i < initialHubs; ++i) {
            std::string defaultName = "Hub_" + std::to_string(i);
            hubNames.pushBack(defaultName);
            nameToId.add(defaultName, i);
        }
    }

    StorageEngine getEngine() const noexcept {
        return engine;
    }

    std::string getEngineName() const {
        return engine == StorageEngine::AVL ? "AVLDictionary" : "HashDictionary";
    }

    // --- Управление узлами (хабами) ---

    size_t addHub(const std::string& name) {
        if (name.empty()) {
            throw InvalidArgumentException("Hub name cannot be empty");
        }
        if (nameToId.containsKey(name)) {
            throw InvalidArgumentException("Hub with this name already exists: " + name);
        }

        size_t newId = hubNames.size();
        hubNames.pushBack(name);
        nameToId.add(name, newId);
        routeLoads.resize(newId + 1, newId + 1);
        hubLoads.resize(newId + 1);
        return newId;
    }

    bool hasHub(const std::string& name) const {
        return nameToId.containsKey(name);
    }

    size_t getHubId(const std::string& name) const {
        const size_t* id = nameToId.tryGet(name);
        if (!id) {
            throw KeyNotFoundException("Hub not found: " + name);
        }
        return *id;
    }

    std::string getHubName(size_t id) const {
        if (id >= hubNames.size()) {
            throw IndexOutOfRangeException("Hub ID out of range");
        }
        return hubNames[id];
    }

    size_t getHubCount() const noexcept {
        return hubNames.size();
    }

    // --- Управление маршрутами (SparseMatrix) ---

    void setRouteLoad(size_t fromId, size_t toId, double loadPercent) {
        validateLoad(loadPercent);
        routeLoads.set(fromId, toId, loadPercent);
    }

    void setRouteLoad(const std::string& fromName, const std::string& toName, double loadPercent) {
        setRouteLoad(getHubId(fromName), getHubId(toName), loadPercent);
    }

    double setRouteByTraffic(size_t fromId, size_t toId, double currentFlow, double capacity) {
        if (std::isnan(currentFlow) || std::isinf(currentFlow) || currentFlow < 0.0) {
            throw InvalidArgumentException("Current traffic flow must be non-negative");
        }
        if (std::isnan(capacity) || std::isinf(capacity) || capacity <= 0.0) {
            throw InvalidArgumentException("Route capacity must be strictly positive");
        }
        double loadPercent = (currentFlow / capacity) * 100.0;
        routeLoads.set(fromId, toId, loadPercent);
        return loadPercent;
    }

    double setRouteByTraffic(const std::string& fromName,
                             const std::string& toName,
                             double currentFlow,
                             double capacity) {
        return setRouteByTraffic(getHubId(fromName), getHubId(toName), currentFlow, capacity);
    }

    void closeRoute(size_t fromId, size_t toId) {
        routeLoads.set(fromId, toId, 0.0);
    }

    void closeRoute(const std::string& fromName, const std::string& toName) {
        closeRoute(getHubId(fromName), getHubId(toName));
    }

    double getRouteLoad(size_t fromId, size_t toId) const {
        return routeLoads.get(fromId, toId);
    }

    double getRouteLoad(const std::string& fromName, const std::string& toName) const {
        return routeLoads.get(getHubId(fromName), getHubId(toName));
    }

    // --- Управление нагрузкой узлов и срезами (SparseVector) ---

    void setHubLoad(size_t hubId, double load) {
        validateLoad(load);
        hubLoads.set(hubId, load);
    }

    void setHubLoad(const std::string& hubName, double load) {
        setHubLoad(getHubId(hubName), load);
    }

    double getHubLoad(size_t hubId) const {
        return hubLoads.get(hubId);
    }

    double getHubLoad(const std::string& hubName) const {
        return hubLoads.get(getHubId(hubName));
    }

    SparseVector<double> getOutboundRoutes(size_t hubId) const {
        return routeLoads.getRowVector(hubId, createVectorDictionary(engine));
    }

    SparseVector<double> getOutboundRoutes(const std::string& hubName) const {
        return getOutboundRoutes(getHubId(hubName));
    }

    SparseVector<double> getInboundRoutes(size_t hubId) const {
        return routeLoads.getColVector(hubId, createVectorDictionary(engine));
    }

    SparseVector<double> getInboundRoutes(const std::string& hubName) const {
        return getInboundRoutes(getHubId(hubName));
    }

    double computeHubWeightedMetric(const SparseVector<double>& weights) const {
        return hubLoads.dotProduct(weights);
    }

    // --- Прикладная аналитика на базе map / where / reduce / add / transpose ---

    SparseMatrix<double> getOverloadedRoutes(double thresholdPercent) const {
        validateLoad(thresholdPercent);
        return routeLoads.where([thresholdPercent](double load) {
            return load > thresholdPercent;
        });
    }

    SparseVector<double> getOverloadedHubs(double threshold) const {
        validateLoad(threshold);
        return hubLoads.where([threshold](double load) {
            return load > threshold;
        });
    }

    SparseMatrix<double> simulateLoadChange(double multiplier) const {
        validateLoad(multiplier);
        return routeLoads.scale(multiplier);
    }

    void applyLoadMultiplier(double multiplier) {
        validateLoad(multiplier);
        routeLoads = routeLoads.scale(multiplier);
    }

    SparseMatrix<double> getReversedRoutes() const {
        return routeLoads.transpose();
    }

    TransportNetwork combineWith(const TransportNetwork& other) const {
        if (getHubCount() != other.getHubCount()) {
            throw DimensionMismatchException("TransportNetwork::combineWith: hub counts must match");
        }
        TransportNetwork combined(engine, 0);
        for (size_t i = 0; i < hubNames.size(); ++i) {
            combined.addHub(hubNames[i]);
        }
        combined.routeLoads = routeLoads.add(other.routeLoads);
        combined.hubLoads = hubLoads.add(other.hubLoads);
        return combined;
    }

    double getTotalRouteLoad() const {
        return routeLoads.reduce(
            [](double acc, double val) { return acc + val; },
            0.0
        );
    }

    double getAverageActiveRouteLoad() const {
        size_t active = routeLoads.getNonZeroCount();
        if (active == 0) {
            return 0.0;
        }
        return getTotalRouteLoad() / static_cast<double>(active);
    }

    RoutePeakInfo getMostLoadedRoute() const {
        RoutePeakInfo initial{false, 0, 0, 0.0};
        return routeLoads.reduce(
            [](const RoutePeakInfo& best, const MatrixIndex& idx, double val) {
                if (!best.found || val > best.loadPercent) {
                    return RoutePeakInfo{true, idx.row, idx.col, val};
                }
                return best;
            },
            initial
        );
    }

    double getTotalHubLoad() const {
        return hubLoads.reduce(
            [](double acc, double val) { return acc + val; },
            0.0
        );
    }

    // --- Доступ к базовым структурам и статистике ---

    const SparseMatrix<double>& getRouteMatrix() const noexcept {
        return routeLoads;
    }

    const SparseVector<double>& getHubVector() const noexcept {
        return hubLoads;
    }

    size_t getActiveRouteCount() const {
        return routeLoads.getNonZeroCount();
    }

    size_t getActiveHubLoadCount() const {
        return hubLoads.getNonZeroCount();
    }

    double getRouteDensity() const {
        return routeLoads.getDensity();
    }

    double getHubLoadDensity() const {
        return hubLoads.getDensity();
    }

    // Демонстрационная сеть (5 городов), чтобы сразу было что показать на защите
    void loadDemoNetwork() {
        hubNames.clear();
        nameToId.clear();
        routeLoads = SparseMatrix<double>(0, 0, createMatrixDictionary(engine));
        hubLoads = SparseVector<double>(0, createVectorDictionary(engine));

        addHub("Москва");
        addHub("Санкт-Петербург");
        addHub("Казань");
        addHub("Екатеринбург");
        addHub("Сочи");

        setRouteByTraffic("Москва", "Санкт-Петербург", 420, 500);  // 84%
        setRouteByTraffic("Санкт-Петербург", "Москва", 380, 500);  // 76%
        setRouteByTraffic("Москва", "Казань", 290, 400);           // 72.5%
        setRouteByTraffic("Казань", "Екатеринбург", 340, 300);     // 113.3% (перегрузка)
        setRouteByTraffic("Москва", "Сочи", 480, 450);             // 106.7% (перегрузка)
        setRouteByTraffic("Екатеринбург", "Москва", 180, 400);     // 45%

        setHubLoad("Москва", 92.0);
        setHubLoad("Казань", 64.5);
        setHubLoad("Екатеринбург", 88.0);
    }
};
