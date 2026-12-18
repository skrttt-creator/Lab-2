#pragma once

#include <cstddef>
#include "../core/KeyValue.hpp"
#include "../core/UnqPtr.hpp"
#include "IIterator.hpp"

template <typename K, typename V>
class IDictionary {
public:
    virtual ~IDictionary() = default;

    virtual size_t getCount() const = 0;
    virtual size_t getCapacity() const = 0;
    virtual bool isEmpty() const = 0;

    virtual V& get(const K& key) = 0;
    virtual const V& get(const K& key) const = 0;
    virtual V* tryGet(const K& key) = 0;
    virtual const V* tryGet(const K& key) const = 0;

    virtual bool containsKey(const K& key) const = 0;

    
    virtual void add(const K& key, const V& value) = 0;

    
    virtual bool remove(const K& key) = 0;

    virtual void clear() = 0;

    
    virtual UnqPtr<IIterator<KeyValue<K, V>>> getIterator() const = 0;

    
    virtual UnqPtr<IDictionary<K, V>> createEmpty() const = 0;
};
