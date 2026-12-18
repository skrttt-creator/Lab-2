#pragma once

#include <cmath>
#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>
#include "../core/Exceptions.hpp"
#include "../core/KeyValue.hpp"
#include "../core/UnqPtr.hpp"
#include "../interfaces/IDictionary.hpp"
#include "../interfaces/IIterator.hpp"

template <typename T>
class SparseVector {
private:
    size_t logicalSize;
    UnqPtr<IDictionary<size_t, T>> storage;

    static bool isZero(const T& value) {
        if constexpr (std::is_floating_point_v<T>) {
            return std::fabs(value) <= static_cast<T>(1e-12);
        } else {
            return value == T{};
        }
    }

    static bool valuesEqual(const T& a, const T& b) {
        if constexpr (std::is_floating_point_v<T>) {
            return std::fabs(a - b) <= static_cast<T>(1e-9);
        } else {
            return a == b;
        }
    }

    static void validateValue(const T& value) {
        if constexpr (std::is_floating_point_v<T>) {
            if (std::isnan(value)) {
                throw InvalidArgumentException("SparseVector value cannot be NaN");
            }
        }
    }

    void checkIndex(size_t index) const {
        if (index >= logicalSize) {
            throw IndexOutOfRangeException("SparseVector index out of range");
        }
    }

    void checkStorage() const {
        if (!storage) {
            throw NullPointerException("SparseVector storage dictionary is null");
        }
    }

public:
    SparseVector(size_t size, UnqPtr<IDictionary<size_t, T>> dictionary)
        : logicalSize(size), storage(std::move(dictionary)) {
        checkStorage();
    }

    SparseVector(const SparseVector& other)
        : logicalSize(other.logicalSize), storage(nullptr) {
        other.checkStorage();
        storage = other.storage->createEmpty();
        auto it = other.storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            storage->add(kv.key, kv.value);
        }
    }

    SparseVector& operator=(const SparseVector& other) {
        if (this != &other) {
            SparseVector temp(other);
            *this = std::move(temp);
        }
        return *this;
    }

    SparseVector(SparseVector&& other) noexcept
        : logicalSize(other.logicalSize), storage(std::move(other.storage)) {
        other.logicalSize = 0;
    }

    SparseVector& operator=(SparseVector&& other) noexcept {
        if (this != &other) {
            logicalSize = other.logicalSize;
            storage = std::move(other.storage);
            other.logicalSize = 0;
        }
        return *this;
    }

    ~SparseVector() = default;

    

    T get(size_t index) const {
        checkStorage();
        checkIndex(index);
        const T* found = storage->tryGet(index);
        return found ? *found : T{};
    }

    void set(size_t index, const T& value) {
        checkStorage();
        checkIndex(index);
        validateValue(value);

        if (isZero(value)) {
            storage->remove(index);
        } else {
            storage->add(index, value);
        }
    }

    bool hasNonZero(size_t index) const {
        checkStorage();
        checkIndex(index);
        return storage->containsKey(index);
    }

    void clear() {
        checkStorage();
        storage->clear();
    }

    void resize(size_t newSize) {
        checkStorage();
        if (newSize < logicalSize) {
            UnqPtr<IDictionary<size_t, T>> filtered = storage->createEmpty();
            auto it = storage->getIterator();
            while (it->hasNext()) {
                it->next();
                const auto& kv = it->getCurrentItem();
                if (kv.key < newSize) {
                    filtered->add(kv.key, kv.value);
                }
            }
            storage = std::move(filtered);
        }
        logicalSize = newSize;
    }

    

    size_t getSize() const noexcept {
        return logicalSize;
    }

    size_t getNonZeroCount() const {
        checkStorage();
        return storage->getCount();
    }

    size_t getCapacity() const {
        checkStorage();
        return storage->getCapacity();
    }

    double getDensity() const {
        if (logicalSize == 0) {
            return 0.0;
        }
        return static_cast<double>(getNonZeroCount()) / static_cast<double>(logicalSize);
    }

    UnqPtr<IIterator<KeyValue<size_t, T>>> getIterator() const {
        checkStorage();
        return storage->getIterator();
    }

    

    SparseVector<T> add(const SparseVector<T>& other) const {
        checkStorage();
        other.checkStorage();
        if (logicalSize != other.logicalSize) {
            throw DimensionMismatchException("SparseVector::add: vector sizes do not match");
        }

        SparseVector<T> result(*this);
        auto it = other.storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            T sum = result.get(kv.key) + kv.value;
            result.set(kv.key, sum);
        }
        return result;
    }

    SparseVector<T> scale(const T& factor) const {
        checkStorage();
        validateValue(factor);
        if (isZero(factor)) {
            return SparseVector<T>(logicalSize, storage->createEmpty());
        }
        return map([&factor](const T& value) { return value * factor; });
    }

    T dotProduct(const SparseVector<T>& other) const {
        checkStorage();
        other.checkStorage();
        if (logicalSize != other.logicalSize) {
            throw DimensionMismatchException("SparseVector::dotProduct: vector sizes do not match");
        }

        
        const SparseVector<T>* smaller = this;
        const SparseVector<T>* larger = &other;
        if (other.getNonZeroCount() < getNonZeroCount()) {
            smaller = &other;
            larger = this;
        }

        T sum = T{};
        auto it = smaller->storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            if (const T* otherVal = larger->storage->tryGet(kv.key)) {
                sum = sum + (kv.value * (*otherVal));
            }
        }
        return sum;
    }

    

    template <typename Func>
    SparseVector<T> map(Func&& func) const {
        checkStorage();
        SparseVector<T> result(logicalSize, storage->createEmpty());
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            T mapped{};
            if constexpr (std::invocable<Func, size_t, const T&>) {
                mapped = func(kv.key, kv.value);
            } else {
                mapped = func(kv.value);
            }
            result.set(kv.key, mapped);
        }
        return result;
    }

    template <typename Pred>
    SparseVector<T> where(Pred&& predicate) const {
        checkStorage();
        SparseVector<T> result(logicalSize, storage->createEmpty());
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            bool keep = false;
            if constexpr (std::invocable<Pred, size_t, const T&>) {
                keep = predicate(kv.key, kv.value);
            } else {
                keep = predicate(kv.value);
            }
            if (keep) {
                result.storage->add(kv.key, kv.value);
            }
        }
        return result;
    }

    template <typename Acc, typename Func>
    Acc reduce(Func&& func, Acc initial) const {
        checkStorage();
        Acc acc = std::move(initial);
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            if constexpr (std::invocable<Func, const Acc&, size_t, const T&>) {
                acc = func(acc, kv.key, kv.value);
            } else {
                acc = func(acc, kv.value);
            }
        }
        return acc;
    }

    

    bool operator==(const SparseVector<T>& other) const {
        checkStorage();
        other.checkStorage();
        if (logicalSize != other.logicalSize || getNonZeroCount() != other.getNonZeroCount()) {
            return false;
        }
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            const T* otherVal = other.storage->tryGet(kv.key);
            if (!otherVal || !valuesEqual(kv.value, *otherVal)) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const SparseVector<T>& other) const {
        return !(*this == other);
    }
};
