#pragma once

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <utility>
#include "Exceptions.hpp"

template <typename T>
class DynamicArray {
private:
    T* data;
    size_t count;
    size_t capacity;

    void reallocate(size_t newCapacity) {
        T* newData = newCapacity > 0 ? new T[newCapacity]() : nullptr;
        for (size_t i = 0; i < count; ++i) {
            newData[i] = std::move(data[i]);
        }
        delete[] data;
        data = newData;
        capacity = newCapacity;
    }

public:
    DynamicArray() : data(nullptr), count(0), capacity(0) {}

    explicit DynamicArray(size_t initialSize)
        : data(initialSize > 0 ? new T[initialSize]() : nullptr),
          count(initialSize),
          capacity(initialSize) {}

    DynamicArray(std::initializer_list<T> init)
        : data(init.size() > 0 ? new T[init.size()]() : nullptr),
          count(init.size()),
          capacity(init.size()) {
        size_t i = 0;
        for (const T& item : init) {
            data[i++] = item;
        }
    }

    DynamicArray(const DynamicArray& other)
        : data(other.count > 0 ? new T[other.count]() : nullptr),
          count(other.count),
          capacity(other.count) {
        for (size_t i = 0; i < count; ++i) {
            data[i] = other.data[i];
        }
    }

    DynamicArray& operator=(const DynamicArray& other) {
        if (this != &other) {
            DynamicArray temp(other);
            std::swap(data, temp.data);
            std::swap(count, temp.count);
            std::swap(capacity, temp.capacity);
        }
        return *this;
    }

    DynamicArray(DynamicArray&& other) noexcept
        : data(other.data), count(other.count), capacity(other.capacity) {
        other.data = nullptr;
        other.count = 0;
        other.capacity = 0;
    }

    DynamicArray& operator=(DynamicArray&& other) noexcept {
        if (this != &other) {
            delete[] data;
            data = other.data;
            count = other.count;
            capacity = other.capacity;
            other.data = nullptr;
            other.count = 0;
            other.capacity = 0;
        }
        return *this;
    }

    ~DynamicArray() {
        delete[] data;
    }

    void reserve(size_t newCapacity) {
        if (newCapacity > capacity) {
            reallocate(newCapacity);
        }
    }

    void pushBack(const T& value) {
        if (count == capacity) {
            reallocate(capacity == 0 ? 4 : capacity * 2);
        }
        data[count++] = value;
    }

    void pushBack(T&& value) {
        if (count == capacity) {
            reallocate(capacity == 0 ? 4 : capacity * 2);
        }
        data[count++] = std::move(value);
    }

    void clear() {
        delete[] data;
        data = nullptr;
        count = 0;
        capacity = 0;
    }

    size_t size() const noexcept {
        return count;
    }

    size_t getCapacity() const noexcept {
        return capacity;
    }

    bool empty() const noexcept {
        return count == 0;
    }

    T& operator[](size_t index) {
        if (index >= count) {
            throw IndexOutOfRangeException("DynamicArray index out of range");
        }
        return data[index];
    }

    const T& operator[](size_t index) const {
        if (index >= count) {
            throw IndexOutOfRangeException("DynamicArray index out of range");
        }
        return data[index];
    }

    T* begin() { return data; }
    T* end() { return data + count; }
    const T* begin() const { return data; }
    const T* end() const { return data + count; }

    bool operator==(const DynamicArray& other) const {
        if (count != other.count) {
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            if (!(data[i] == other.data[i])) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const DynamicArray& other) const {
        return !(*this == other);
    }
};
