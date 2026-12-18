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
#include "MatrixIndex.hpp"
#include "SparseVector.hpp"

template <typename T>
class SparseMatrix {
private:
    size_t rows;
    size_t cols;
    UnqPtr<IDictionary<MatrixIndex, T>> storage;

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
                throw InvalidArgumentException("SparseMatrix value cannot be NaN");
            }
        }
    }

    void checkBounds(size_t row, size_t col) const {
        if (row >= rows || col >= cols) {
            throw IndexOutOfRangeException("SparseMatrix index (row, col) out of range");
        }
    }

    void checkStorage() const {
        if (!storage) {
            throw NullPointerException("SparseMatrix storage dictionary is null");
        }
    }

public:
    SparseMatrix(size_t rowCount, size_t colCount, UnqPtr<IDictionary<MatrixIndex, T>> dictionary)
        : rows(rowCount), cols(colCount), storage(std::move(dictionary)) {
        checkStorage();
    }

    SparseMatrix(const SparseMatrix& other)
        : rows(other.rows), cols(other.cols), storage(nullptr) {
        other.checkStorage();
        storage = other.storage->createEmpty();
        auto it = other.storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            storage->add(kv.key, kv.value);
        }
    }

    SparseMatrix& operator=(const SparseMatrix& other) {
        if (this != &other) {
            SparseMatrix temp(other);
            *this = std::move(temp);
        }
        return *this;
    }

    SparseMatrix(SparseMatrix&& other) noexcept
        : rows(other.rows), cols(other.cols), storage(std::move(other.storage)) {
        other.rows = 0;
        other.cols = 0;
    }

    SparseMatrix& operator=(SparseMatrix&& other) noexcept {
        if (this != &other) {
            rows = other.rows;
            cols = other.cols;
            storage = std::move(other.storage);
            other.rows = 0;
            other.cols = 0;
        }
        return *this;
    }

    ~SparseMatrix() = default;

    

    T get(size_t row, size_t col) const {
        checkStorage();
        checkBounds(row, col);
        const T* found = storage->tryGet(MatrixIndex{row, col});
        return found ? *found : T{};
    }

    void set(size_t row, size_t col, const T& value) {
        checkStorage();
        checkBounds(row, col);
        validateValue(value);

        MatrixIndex key{row, col};
        if (isZero(value)) {
            storage->remove(key);
        } else {
            storage->add(key, value);
        }
    }

    bool hasNonZero(size_t row, size_t col) const {
        checkStorage();
        checkBounds(row, col);
        return storage->containsKey(MatrixIndex{row, col});
    }

    void clear() {
        checkStorage();
        storage->clear();
    }

    void resize(size_t newRows, size_t newCols) {
        checkStorage();
        if (newRows < rows || newCols < cols) {
            UnqPtr<IDictionary<MatrixIndex, T>> filtered = storage->createEmpty();
            auto it = storage->getIterator();
            while (it->hasNext()) {
                it->next();
                const auto& kv = it->getCurrentItem();
                if (kv.key.row < newRows && kv.key.col < newCols) {
                    filtered->add(kv.key, kv.value);
                }
            }
            storage = std::move(filtered);
        }
        rows = newRows;
        cols = newCols;
    }

    

    size_t getRows() const noexcept {
        return rows;
    }

    size_t getCols() const noexcept {
        return cols;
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
        if (rows == 0 || cols == 0) {
            return 0.0;
        }
        double total = static_cast<double>(rows) * static_cast<double>(cols);
        return static_cast<double>(getNonZeroCount()) / total;
    }

    UnqPtr<IIterator<KeyValue<MatrixIndex, T>>> getIterator() const {
        checkStorage();
        return storage->getIterator();
    }

    

    SparseVector<T> getRowVector(size_t row, UnqPtr<IDictionary<size_t, T>> vectorStorage) const {
        checkStorage();
        if (row >= rows) {
            throw IndexOutOfRangeException("SparseMatrix::getRowVector: row index out of range");
        }
        SparseVector<T> vec(cols, std::move(vectorStorage));
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            if (kv.key.row == row) {
                vec.set(kv.key.col, kv.value);
            }
        }
        return vec;
    }

    SparseVector<T> getColVector(size_t col, UnqPtr<IDictionary<size_t, T>> vectorStorage) const {
        checkStorage();
        if (col >= cols) {
            throw IndexOutOfRangeException("SparseMatrix::getColVector: col index out of range");
        }
        SparseVector<T> vec(rows, std::move(vectorStorage));
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            if (kv.key.col == col) {
                vec.set(kv.key.row, kv.value);
            }
        }
        return vec;
    }

    

    SparseMatrix<T> add(const SparseMatrix<T>& other) const {
        checkStorage();
        other.checkStorage();
        if (rows != other.rows || cols != other.cols) {
            throw DimensionMismatchException("SparseMatrix::add: matrix dimensions do not match");
        }

        SparseMatrix<T> result(*this);
        auto it = other.storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            T sum = result.get(kv.key.row, kv.key.col) + kv.value;
            result.set(kv.key.row, kv.key.col, sum);
        }
        return result;
    }

    SparseMatrix<T> scale(const T& factor) const {
        checkStorage();
        validateValue(factor);
        if (isZero(factor)) {
            return SparseMatrix<T>(rows, cols, storage->createEmpty());
        }
        return map([&factor](const T& value) { return value * factor; });
    }

    SparseMatrix<T> transpose() const {
        checkStorage();
        SparseMatrix<T> result(cols, rows, storage->createEmpty());
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            result.storage->add(MatrixIndex{kv.key.col, kv.key.row}, kv.value);
        }
        return result;
    }

    

    template <typename Func>
    SparseMatrix<T> map(Func&& func) const {
        checkStorage();
        SparseMatrix<T> result(rows, cols, storage->createEmpty());
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            T mapped{};
            if constexpr (std::invocable<Func, const MatrixIndex&, const T&>) {
                mapped = func(kv.key, kv.value);
            } else {
                mapped = func(kv.value);
            }
            result.set(kv.key.row, kv.key.col, mapped);
        }
        return result;
    }

    template <typename Pred>
    SparseMatrix<T> where(Pred&& predicate) const {
        checkStorage();
        SparseMatrix<T> result(rows, cols, storage->createEmpty());
        auto it = storage->getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            bool keep = false;
            if constexpr (std::invocable<Pred, const MatrixIndex&, const T&>) {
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
            if constexpr (std::invocable<Func, const Acc&, const MatrixIndex&, const T&>) {
                acc = func(acc, kv.key, kv.value);
            } else {
                acc = func(acc, kv.value);
            }
        }
        return acc;
    }

    

    bool operator==(const SparseMatrix<T>& other) const {
        checkStorage();
        other.checkStorage();
        if (rows != other.rows || cols != other.cols ||
            getNonZeroCount() != other.getNonZeroCount()) {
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

    bool operator!=(const SparseMatrix<T>& other) const {
        return !(*this == other);
    }
};
