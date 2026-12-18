#pragma once

#include <cstddef>
#include <type_traits>
#include <utility>
#include "Exceptions.hpp"

template <class T>
class UnqPtr {
private:
    T* ptr;

    template <class U>
    friend class UnqPtr;

public:
    UnqPtr() noexcept : ptr(nullptr) {}
    UnqPtr(std::nullptr_t) noexcept : ptr(nullptr) {}
    explicit UnqPtr(T* rawPtr) noexcept : ptr(rawPtr) {}

    UnqPtr(const UnqPtr<T>&) = delete;
    UnqPtr<T>& operator=(const UnqPtr<T>&) = delete;

    UnqPtr(UnqPtr<T>&& other) noexcept : ptr(other.ptr) {
        other.ptr = nullptr;
    }

    template <class U, typename = std::enable_if_t<std::is_convertible_v<U*, T*>>>
    UnqPtr(UnqPtr<U>&& other) noexcept : ptr(static_cast<T*>(other.ptr)) {
        other.ptr = nullptr;
    }

    ~UnqPtr() {
        delete ptr;
    }

    UnqPtr<T>& operator=(std::nullptr_t) noexcept {
        Reset(nullptr);
        return *this;
    }

    UnqPtr<T>& operator=(UnqPtr<T>&& other) noexcept {
        if (this != &other) {
            T* old = ptr;
            ptr = other.ptr;
            other.ptr = nullptr;
            delete old;
        }
        return *this;
    }

    template <class U, typename = std::enable_if_t<std::is_convertible_v<U*, T*>>>
    UnqPtr<T>& operator=(UnqPtr<U>&& other) noexcept {
        if (static_cast<const void*>(this) != static_cast<const void*>(&other)) {
            T* old = ptr;
            ptr = static_cast<T*>(other.ptr);
            other.ptr = nullptr;
            delete old;
        }
        return *this;
    }

    T& operator*() const {
        if (ptr == nullptr) {
            throw NullPointerException("UnqPtr::operator*: Dereferencing null pointer");
        }
        return *ptr;
    }

    T* operator->() const {
        if (ptr == nullptr) {
            throw NullPointerException("UnqPtr::operator->: Dereferencing null pointer");
        }
        return ptr;
    }

    explicit operator bool() const noexcept {
        return ptr != nullptr;
    }

    T* Get() const noexcept {
        return ptr;
    }

    bool IsNull() const noexcept {
        return ptr == nullptr;
    }

    T* Release() noexcept {
        T* temp = ptr;
        ptr = nullptr;
        return temp;
    }

    void Reset(T* newPtr = nullptr) noexcept {
        if (ptr != newPtr) {
            T* old = ptr;
            ptr = newPtr;
            delete old;
        }
    }
};

template <class T>
class UnqPtr<T[]> {
private:
    T* ptr;

public:
    UnqPtr() noexcept : ptr(nullptr) {}
    UnqPtr(std::nullptr_t) noexcept : ptr(nullptr) {}
    explicit UnqPtr(T* rawArray) noexcept : ptr(rawArray) {}

    UnqPtr(const UnqPtr<T[]>&) = delete;
    UnqPtr<T[]>& operator=(const UnqPtr<T[]>&) = delete;

    UnqPtr(UnqPtr<T[]>&& other) noexcept : ptr(other.ptr) {
        other.ptr = nullptr;
    }

    UnqPtr<T[]>& operator=(std::nullptr_t) noexcept {
        Reset(nullptr);
        return *this;
    }

    UnqPtr<T[]>& operator=(UnqPtr<T[]>&& other) noexcept {
        if (this != &other) {
            T* old = ptr;
            ptr = other.ptr;
            other.ptr = nullptr;
            delete[] old;
        }
        return *this;
    }

    ~UnqPtr() {
        delete[] ptr;
    }

    T& operator[](size_t index) const {
        if (ptr == nullptr) {
            throw NullPointerException("UnqPtr<T[]>::operator[]: Dereferencing null pointer");
        }
        return ptr[index];
    }

    explicit operator bool() const noexcept {
        return ptr != nullptr;
    }

    T* Get() const noexcept {
        return ptr;
    }

    bool IsNull() const noexcept {
        return ptr == nullptr;
    }

    void Reset(T* newArray = nullptr) noexcept {
        if (ptr != newArray) {
            T* old = ptr;
            ptr = newArray;
            delete[] old;
        }
    }
};

template <typename T, typename... Args>
UnqPtr<T> makeUnq(Args&&... args) {
    return UnqPtr<T>(new T(std::forward<Args>(args)...));
}
