#pragma once

#include <concepts>

template <typename K, typename V>
struct KeyValue {
    const K key;
    V value;

    KeyValue(const K& k, const V& v) : key(k), value(v) {}

    bool operator==(const KeyValue& other) const {
        if constexpr (requires(const K& a, const K& b) {
                          { a == b } -> std::convertible_to<bool>;
                      }) {
            return (key == other.key) && (value == other.value);
        } else {
            return !(key < other.key) && !(other.key < key) && (value == other.value);
        }
    }

    bool operator!=(const KeyValue& other) const {
        return !(*this == other);
    }
};
