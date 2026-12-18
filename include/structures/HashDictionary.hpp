#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include "../core/DynamicArray.hpp"
#include "../core/Exceptions.hpp"
#include "../core/KeyValue.hpp"
#include "../core/UnqPtr.hpp"
#include "../interfaces/IDictionary.hpp"
#include "../interfaces/IIterator.hpp"

template <typename K>
struct DefaultHash {
    size_t operator()(const K& key) const {
        if constexpr (std::is_integral_v<K>) {
            
            uint64_t x = static_cast<uint64_t>(key);
            x += 0x9e3779b97f4a7c15ULL;
            x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
            x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
            x = x ^ (x >> 31);
            return static_cast<size_t>(x);
        } else {
            return std::hash<K>{}(key);
        }
    }
};

template <>
struct DefaultHash<std::string> {
    size_t operator()(const std::string& key) const noexcept {
        
        uint64_t hash = 14695981039346656037ULL;
        for (unsigned char ch : key) {
            hash ^= static_cast<uint64_t>(ch);
            hash *= 1099511628211ULL;
        }
        return static_cast<size_t>(hash);
    }
};

template <typename K, typename Hash>
concept ValidHashKey =
    requires(const K& a, const K& b, const Hash& h) {
        { a == b } -> std::convertible_to<bool>;
        { h(a) } -> std::convertible_to<size_t>;
    } &&
    !std::is_function_v<std::remove_pointer_t<std::decay_t<K>>>;

template <typename K, typename V, typename Hash = DefaultHash<K>>
    requires ValidHashKey<K, Hash>
class HashDictionary : public IDictionary<K, V> {
private:
    struct ChainNode {
        KeyValue<K, V> data;
        UnqPtr<ChainNode> next;

        ChainNode(const K& key, const V& value, UnqPtr<ChainNode> nextNode = nullptr)
            : data(key, value), next(std::move(nextNode)) {}
    };

    class HashDictionaryIterator : public IIterator<KeyValue<K, V>> {
    private:
        const DynamicArray<UnqPtr<ChainNode>>* buckets;
        const ChainNode* current;
        size_t nextBucket;
        const ChainNode* nextNode;

        void findNextFromBucket(size_t startBucket) noexcept {
            nextNode = nullptr;
            nextBucket = startBucket;
            while (nextBucket < buckets->size()) {
                if ((*buckets)[nextBucket]) {
                    nextNode = (*buckets)[nextBucket].Get();
                    return;
                }
                ++nextBucket;
            }
        }

    public:
        explicit HashDictionaryIterator(const DynamicArray<UnqPtr<ChainNode>>* tableBuckets) noexcept
            : buckets(tableBuckets), current(nullptr), nextBucket(0), nextNode(nullptr) {
            reset();
        }

        bool hasNext() const override {
            return nextNode != nullptr;
        }

        void next() override {
            if (!nextNode) {
                throw InvalidOperationException("HashDictionaryIterator: no more elements");
            }
            current = nextNode;
            if (current->next) {
                nextNode = current->next.Get();
            } else {
                findNextFromBucket(nextBucket + 1);
            }
        }

        const KeyValue<K, V>& getCurrentItem() const override {
            if (!current) {
                throw InvalidOperationException("HashDictionaryIterator: not positioned on a valid element");
            }
            return current->data;
        }

        const KeyValue<K, V>* tryGetCurrentItem() const override {
            return current ? &current->data : nullptr;
        }

        void reset() override {
            current = nullptr;
            findNextFromBucket(0);
        }
    };

    DynamicArray<UnqPtr<ChainNode>> buckets;
    size_t count;
    size_t minCapacity;
    size_t growthFactor;     
    size_t shrinkThreshold;  
    size_t rehashCount;
    Hash hasher;

    static void destroyChain(UnqPtr<ChainNode>& head) noexcept {
        while (head) {
            head = std::move(head->next);
        }
    }

    void destroyAllChains() noexcept {
        for (size_t i = 0; i < buckets.size(); ++i) {
            destroyChain(buckets[i]);
        }
    }

    size_t bucketIndex(const K& key, size_t capacity) const {
        return hasher(key) % capacity;
    }

    ChainNode* findNode(const K& key) {
        if (buckets.empty()) {
            return nullptr;
        }
        size_t idx = bucketIndex(key, buckets.size());
        ChainNode* node = buckets[idx].Get();
        while (node) {
            if (node->data.key == key) {
                return node;
            }
            node = node->next.Get();
        }
        return nullptr;
    }

    const ChainNode* findNode(const K& key) const {
        if (buckets.empty()) {
            return nullptr;
        }
        size_t idx = bucketIndex(key, buckets.size());
        const ChainNode* node = buckets[idx].Get();
        while (node) {
            if (node->data.key == key) {
                return node;
            }
            node = node->next.Get();
        }
        return nullptr;
    }

    void rehash(size_t newCapacity) {
        if (newCapacity < minCapacity) {
            newCapacity = minCapacity;
        }
        if (newCapacity == buckets.size()) {
            return;
        }

        DynamicArray<UnqPtr<ChainNode>> newBuckets(newCapacity);
        for (size_t i = 0; i < buckets.size(); ++i) {
            while (buckets[i]) {
                UnqPtr<ChainNode> node = std::move(buckets[i]);
                buckets[i] = std::move(node->next);

                size_t newIdx = bucketIndex(node->data.key, newCapacity);
                node->next = std::move(newBuckets[newIdx]);
                newBuckets[newIdx] = std::move(node);
            }
        }
        buckets = std::move(newBuckets);
        ++rehashCount;
    }

public:
    explicit HashDictionary(size_t initialCapacity = 16,
                            size_t q = 2,
                            size_t p = 4,
                            Hash hashFunc = Hash{})
        : buckets(initialCapacity > 0 ? initialCapacity : 16),
          count(0),
          minCapacity(initialCapacity > 0 ? initialCapacity : 16),
          growthFactor(q),
          shrinkThreshold(p),
          rehashCount(0),
          hasher(std::move(hashFunc)) {
        if (initialCapacity == 0) {
            throw InvalidArgumentException("HashDictionary initialCapacity must be > 0");
        }
        if (q <= 1 || p < q) {
            throw InvalidArgumentException("HashDictionary requires p >= q > 1");
        }
    }

    HashDictionary(const HashDictionary& other)
        : buckets(other.buckets.size() > 0 ? other.buckets.size() : other.minCapacity),
          count(0),
          minCapacity(other.minCapacity),
          growthFactor(other.growthFactor),
          shrinkThreshold(other.shrinkThreshold),
          rehashCount(0),
          hasher(other.hasher) {
        auto it = other.getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            add(kv.key, kv.value);
        }
    }

    HashDictionary& operator=(const HashDictionary& other) {
        if (this != &other) {
            HashDictionary temp(other);
            *this = std::move(temp);
        }
        return *this;
    }

    HashDictionary(HashDictionary&& other) noexcept
        : buckets(std::move(other.buckets)),
          count(other.count),
          minCapacity(other.minCapacity),
          growthFactor(other.growthFactor),
          shrinkThreshold(other.shrinkThreshold),
          rehashCount(other.rehashCount),
          hasher(std::move(other.hasher)) {
        other.count = 0;
        other.rehashCount = 0;
    }

    HashDictionary& operator=(HashDictionary&& other) noexcept {
        if (this != &other) {
            destroyAllChains();
            buckets = std::move(other.buckets);
            count = other.count;
            minCapacity = other.minCapacity;
            growthFactor = other.growthFactor;
            shrinkThreshold = other.shrinkThreshold;
            rehashCount = other.rehashCount;
            hasher = std::move(other.hasher);
            other.count = 0;
            other.rehashCount = 0;
        }
        return *this;
    }

    ~HashDictionary() override {
        destroyAllChains();
    }

    

    size_t getCount() const override {
        return count;
    }

    size_t getCapacity() const override {
        return buckets.size();
    }

    bool isEmpty() const override {
        return count == 0;
    }

    V& get(const K& key) override {
        ChainNode* found = findNode(key);
        if (!found) {
            throw KeyNotFoundException("Key not found in HashDictionary");
        }
        return found->data.value;
    }

    const V& get(const K& key) const override {
        const ChainNode* found = findNode(key);
        if (!found) {
            throw KeyNotFoundException("Key not found in HashDictionary");
        }
        return found->data.value;
    }

    V* tryGet(const K& key) override {
        ChainNode* found = findNode(key);
        return found ? &found->data.value : nullptr;
    }

    const V* tryGet(const K& key) const override {
        const ChainNode* found = findNode(key);
        return found ? &found->data.value : nullptr;
    }

    bool containsKey(const K& key) const override {
        return findNode(key) != nullptr;
    }

    void add(const K& key, const V& value) override {
        if (buckets.empty()) {
            buckets = DynamicArray<UnqPtr<ChainNode>>(minCapacity);
        }

        size_t idx = bucketIndex(key, buckets.size());
        ChainNode* node = buckets[idx].Get();
        while (node) {
            if (node->data.key == key) {
                node->data.value = value;
                return;
            }
            node = node->next.Get();
        }

        buckets[idx] = makeUnq<ChainNode>(key, value, std::move(buckets[idx]));
        ++count;

        
        if (count >= buckets.size()) {
            rehash(buckets.size() * growthFactor);
        }
    }

    bool remove(const K& key) override {
        if (buckets.empty()) {
            return false;
        }

        size_t idx = bucketIndex(key, buckets.size());
        UnqPtr<ChainNode>* link = &buckets[idx];
        while (*link) {
            if ((*link)->data.key == key) {
                UnqPtr<ChainNode> victim = std::move(*link);
                *link = std::move(victim->next);
                --count;

                
                if (buckets.size() > minCapacity && count * shrinkThreshold <= buckets.size()) {
                    size_t target = std::max(minCapacity, buckets.size() / growthFactor);
                    if (target < buckets.size()) {
                        rehash(target);
                    }
                }
                return true;
            }
            link = &((*link)->next);
        }
        return false;
    }

    void clear() override {
        destroyAllChains();
        count = 0;
        if (buckets.size() != minCapacity) {
            buckets = DynamicArray<UnqPtr<ChainNode>>(minCapacity);
        }
    }

    UnqPtr<IIterator<KeyValue<K, V>>> getIterator() const override {
        return makeUnq<HashDictionaryIterator>(&buckets);
    }

    UnqPtr<IDictionary<K, V>> createEmpty() const override {
        return makeUnq<HashDictionary<K, V, Hash>>(minCapacity, growthFactor, shrinkThreshold, hasher);
    }

    

    V& operator[](const K& key) {
        if (ChainNode* found = findNode(key)) {
            return found->data.value;
        }
        add(key, V{});
        return findNode(key)->data.value;
    }

    double getLoadFactor() const noexcept {
        return buckets.empty() ? 0.0 : static_cast<double>(count) / static_cast<double>(buckets.size());
    }

    size_t getGrowthFactor() const noexcept {
        return growthFactor;
    }

    size_t getShrinkThreshold() const noexcept {
        return shrinkThreshold;
    }

    size_t getRehashCount() const noexcept {
        return rehashCount;
    }

    bool operator==(const HashDictionary& other) const {
        if (count != other.count) {
            return false;
        }
        auto it = getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            const V* otherVal = other.tryGet(kv.key);
            if (!otherVal || !(*otherVal == kv.value)) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const HashDictionary& other) const {
        return !(*this == other);
    }
};
