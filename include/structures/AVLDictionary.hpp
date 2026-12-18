#pragma once

#include <algorithm>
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

enum class TraversalOrder {
    KLP,
    KPL,
    LKP,
    PKL,
    LPK,
    PLK
};

template <typename K>
concept ValidTreeKey =
    requires(const K& a, const K& b) {
        { a < b } -> std::convertible_to<bool>;
    } &&
    !std::is_function_v<std::remove_pointer_t<std::decay_t<K>>>;

template <ValidTreeKey K, typename V>
class AVLDictionary : public IDictionary<K, V> {
private:
    struct Node {
        KeyValue<K, V> data;
        UnqPtr<Node> left;
        UnqPtr<Node> right;
        int height;

        Node(const K& key, const V& value)
            : data(key, value), left(nullptr), right(nullptr), height(1) {}
    };

    class AVLDictionaryIterator : public IIterator<KeyValue<K, V>> {
    private:
        struct StackFrame {
            const Node* node;
            bool visited;
            UnqPtr<StackFrame> next;

            StackFrame(const Node* n, bool v, UnqPtr<StackFrame> nxt)
                : node(n), visited(v), next(std::move(nxt)) {}
        };

        const Node* root;
        TraversalOrder order;
        UnqPtr<StackFrame> stackTop;
        const Node* current;

        void push(const Node* node, bool visited) {
            if (!node) {
                return;
            }
            stackTop = makeUnq<StackFrame>(node, visited, std::move(stackTop));
        }

        void pop(const Node*& outNode, bool& outVisited) {
            UnqPtr<StackFrame> top = std::move(stackTop);
            stackTop = std::move(top->next);
            outNode = top->node;
            outVisited = top->visited;
        }

        void clearStack() noexcept {
            while (stackTop) {
                stackTop = std::move(stackTop->next);
            }
        }

        void expandFrame(const Node* node) {
            switch (order) {
                case TraversalOrder::KLP:
                    push(node->right.Get(), false);
                    push(node->left.Get(), false);
                    push(node, true);
                    break;
                case TraversalOrder::KPL:
                    push(node->left.Get(), false);
                    push(node->right.Get(), false);
                    push(node, true);
                    break;
                case TraversalOrder::LKP:
                    push(node->right.Get(), false);
                    push(node, true);
                    push(node->left.Get(), false);
                    break;
                case TraversalOrder::PKL:
                    push(node->left.Get(), false);
                    push(node, true);
                    push(node->right.Get(), false);
                    break;
                case TraversalOrder::LPK:
                    push(node, true);
                    push(node->right.Get(), false);
                    push(node->left.Get(), false);
                    break;
                case TraversalOrder::PLK:
                    push(node, true);
                    push(node->left.Get(), false);
                    push(node->right.Get(), false);
                    break;
            }
        }

    public:
        AVLDictionaryIterator(const Node* rootNode, TraversalOrder traversalOrder = TraversalOrder::LKP)
            : root(rootNode), order(traversalOrder), stackTop(nullptr), current(nullptr) {
            reset();
        }

        AVLDictionaryIterator(const AVLDictionaryIterator&) = delete;
        AVLDictionaryIterator& operator=(const AVLDictionaryIterator&) = delete;

        ~AVLDictionaryIterator() override {
            clearStack();
        }

        bool hasNext() const override {
            return static_cast<bool>(stackTop);
        }

        void next() override {
            if (!stackTop) {
                throw InvalidOperationException("AVLDictionaryIterator: no more elements");
            }
            while (stackTop) {
                const Node* node = nullptr;
                bool visited = false;
                pop(node, visited);
                if (visited) {
                    current = node;
                    return;
                }
                expandFrame(node);
            }
            current = nullptr;
        }

        const KeyValue<K, V>& getCurrentItem() const override {
            if (!current) {
                throw InvalidOperationException("AVLDictionaryIterator: not positioned on a valid element");
            }
            return current->data;
        }

        const KeyValue<K, V>* tryGetCurrentItem() const override {
            return current ? &current->data : nullptr;
        }

        void reset() override {
            clearStack();
            current = nullptr;
            if (root) {
                push(root, false);
            }
        }
    };

    UnqPtr<Node> root;
    size_t count;

    static void validateKey(const K& key) {
        if constexpr (std::is_floating_point_v<K>) {
            if (std::isnan(key)) {
                throw InvalidArgumentException("Key cannot be NaN");
            }
        }
        if (key < key) {
            throw InvalidArgumentException("Key violates strict weak ordering (key < key is true)");
        }
    }

    static bool entriesEqual(const KeyValue<K, V>& a, const KeyValue<K, V>& b) {
        return !(a.key < b.key) && !(b.key < a.key) && (a.value == b.value);
    }

    static int getNodeHeight(const Node* node) noexcept {
        return node ? node->height : 0;
    }

    static void updateHeight(Node* node) noexcept {
        node->height = 1 + std::max(getNodeHeight(node->left.Get()), getNodeHeight(node->right.Get()));
    }

    static int getBalanceFactor(const Node* node) noexcept {
        return node ? getNodeHeight(node->left.Get()) - getNodeHeight(node->right.Get()) : 0;
    }

    static UnqPtr<Node> rotateRight(UnqPtr<Node> y) noexcept {
        UnqPtr<Node> x = std::move(y->left);
        y->left = std::move(x->right);
        updateHeight(y.Get());
        x->right = std::move(y);
        updateHeight(x.Get());
        return x;
    }

    static UnqPtr<Node> rotateLeft(UnqPtr<Node> x) noexcept {
        UnqPtr<Node> y = std::move(x->right);
        x->right = std::move(y->left);
        updateHeight(x.Get());
        y->left = std::move(x);
        updateHeight(y.Get());
        return y;
    }

    static UnqPtr<Node> balance(UnqPtr<Node> node) noexcept {
        updateHeight(node.Get());
        int bf = getBalanceFactor(node.Get());
        if (bf > 1) {
            if (getBalanceFactor(node->left.Get()) < 0) {
                node->left = rotateLeft(std::move(node->left));
            }
            return rotateRight(std::move(node));
        }
        if (bf < -1) {
            if (getBalanceFactor(node->right.Get()) > 0) {
                node->right = rotateRight(std::move(node->right));
            }
            return rotateLeft(std::move(node));
        }
        return node;
    }

    static UnqPtr<Node> insertNode(UnqPtr<Node> node, const K& key, const V& value, bool& inserted) {
        if (!node) {
            inserted = true;
            return makeUnq<Node>(key, value);
        }
        if (key < node->data.key) {
            node->left = insertNode(std::move(node->left), key, value, inserted);
        } else if (node->data.key < key) {
            node->right = insertNode(std::move(node->right), key, value, inserted);
        } else {
            node->data.value = value;
            inserted = false;
            return node;
        }
        return balance(std::move(node));
    }

    static UnqPtr<Node> detachMin(UnqPtr<Node> node, UnqPtr<Node>& extracted) noexcept {
        if (!node->left) {
            UnqPtr<Node> rightSub = std::move(node->right);
            extracted = std::move(node);
            return rightSub;
        }
        node->left = detachMin(std::move(node->left), extracted);
        return balance(std::move(node));
    }

    static UnqPtr<Node> removeNode(UnqPtr<Node> node, const K& key, bool& removed) {
        if (!node) {
            removed = false;
            return nullptr;
        }
        if (key < node->data.key) {
            node->left = removeNode(std::move(node->left), key, removed);
        } else if (node->data.key < key) {
            node->right = removeNode(std::move(node->right), key, removed);
        } else {
            removed = true;
            UnqPtr<Node> leftChild = std::move(node->left);
            UnqPtr<Node> rightChild = std::move(node->right);
            if (!rightChild) {
                return leftChild;
            }
            UnqPtr<Node> minNode;
            UnqPtr<Node> newRight = detachMin(std::move(rightChild), minNode);
            minNode->left = std::move(leftChild);
            minNode->right = std::move(newRight);
            return balance(std::move(minNode));
        }
        return balance(std::move(node));
    }

    static const Node* findNode(const Node* node, const K& key) {
        const Node* current = node;
        while (current) {
            if (key < current->data.key) {
                current = current->left.Get();
            } else if (current->data.key < key) {
                current = current->right.Get();
            } else {
                return current;
            }
        }
        return nullptr;
    }

    static Node* findNode(Node* node, const K& key) {
        Node* current = node;
        while (current) {
            if (key < current->data.key) {
                current = current->left.Get();
            } else if (current->data.key < key) {
                current = current->right.Get();
            } else {
                return current;
            }
        }
        return nullptr;
    }

    static UnqPtr<Node> cloneNode(const Node* node) {
        if (!node) {
            return nullptr;
        }
        UnqPtr<Node> copy = makeUnq<Node>(node->data.key, node->data.value);
        copy->height = node->height;
        copy->left = cloneNode(node->left.Get());
        copy->right = cloneNode(node->right.Get());
        return copy;
    }

    static size_t countNodes(const Node* node) noexcept {
        if (!node) {
            return 0;
        }
        return 1 + countNodes(node->left.Get()) + countNodes(node->right.Get());
    }

    static bool areIdentical(const Node* a, const Node* b) {
        if (!a && !b) {
            return true;
        }
        if (!a || !b) {
            return false;
        }
        return entriesEqual(a->data, b->data) &&
               areIdentical(a->left.Get(), b->left.Get()) &&
               areIdentical(a->right.Get(), b->right.Get());
    }

    static bool isSubtree(const Node* mainNode, const Node* subNode) {
        if (!subNode) {
            return true;
        }
        if (!mainNode) {
            return false;
        }
        if (areIdentical(mainNode, subNode)) {
            return true;
        }
        return isSubtree(mainNode->left.Get(), subNode) ||
               isSubtree(mainNode->right.Get(), subNode);
    }

public:
    AVLDictionary() noexcept : root(nullptr), count(0) {}

    AVLDictionary(const AVLDictionary& other)
        : root(cloneNode(other.root.Get())), count(other.count) {}

    AVLDictionary& operator=(const AVLDictionary& other) {
        if (this != &other) {
            AVLDictionary temp(other);
            std::swap(root, temp.root);
            std::swap(count, temp.count);
        }
        return *this;
    }

    AVLDictionary(AVLDictionary&& other) noexcept
        : root(std::move(other.root)), count(other.count) {
        other.count = 0;
    }

    AVLDictionary& operator=(AVLDictionary&& other) noexcept {
        if (this != &other) {
            root = std::move(other.root);
            count = other.count;
            other.count = 0;
        }
        return *this;
    }

    ~AVLDictionary() override = default;

    

    size_t getCount() const override {
        return count;
    }

    size_t getCapacity() const override {
        return count;
    }

    bool isEmpty() const override {
        return count == 0;
    }

    V& get(const K& key) override {
        validateKey(key);
        Node* found = findNode(root.Get(), key);
        if (!found) {
            throw KeyNotFoundException("Key not found in AVLDictionary");
        }
        return found->data.value;
    }

    const V& get(const K& key) const override {
        validateKey(key);
        const Node* found = findNode(root.Get(), key);
        if (!found) {
            throw KeyNotFoundException("Key not found in AVLDictionary");
        }
        return found->data.value;
    }

    V* tryGet(const K& key) override {
        validateKey(key);
        Node* found = findNode(root.Get(), key);
        return found ? &found->data.value : nullptr;
    }

    const V* tryGet(const K& key) const override {
        validateKey(key);
        const Node* found = findNode(root.Get(), key);
        return found ? &found->data.value : nullptr;
    }

    bool containsKey(const K& key) const override {
        validateKey(key);
        return findNode(root.Get(), key) != nullptr;
    }

    void add(const K& key, const V& value) override {
        validateKey(key);
        bool inserted = false;
        root = insertNode(std::move(root), key, value, inserted);
        if (inserted) {
            ++count;
        }
    }

    bool remove(const K& key) override {
        validateKey(key);
        bool removed = false;
        root = removeNode(std::move(root), key, removed);
        if (removed) {
            --count;
        }
        return removed;
    }

    void clear() override {
        root.Reset();
        count = 0;
    }

    UnqPtr<IIterator<KeyValue<K, V>>> getIterator() const override {
        return makeUnq<AVLDictionaryIterator>(root.Get(), TraversalOrder::LKP);
    }

    UnqPtr<IIterator<KeyValue<K, V>>> getIterator(TraversalOrder order) const {
        return makeUnq<AVLDictionaryIterator>(root.Get(), order);
    }

    UnqPtr<IDictionary<K, V>> createEmpty() const override {
        return makeUnq<AVLDictionary<K, V>>();
    }

    

    void insert(const K& key, const V& value) {
        add(key, value);
    }

    bool contains(const K& key) const {
        return containsKey(key);
    }

    size_t getSize() const {
        return count;
    }

    int getHeight() const noexcept {
        return getNodeHeight(root.Get());
    }

    V& operator[](const K& key) {
        validateKey(key);
        Node* found = findNode(root.Get(), key);
        if (!found) {
            add(key, V{});
            found = findNode(root.Get(), key);
        }
        return found->data.value;
    }

    AVLDictionary<K, V> extractSubtree(const K& key) const {
        validateKey(key);
        const Node* found = findNode(root.Get(), key);
        if (!found) {
            throw KeyNotFoundException("Subtree root key not found in AVLDictionary");
        }
        AVLDictionary<K, V> subtree;
        subtree.root = cloneNode(found);
        subtree.count = countNodes(subtree.root.Get());
        return subtree;
    }

    bool containsSubtree(const AVLDictionary<K, V>& other) const {
        return isSubtree(root.Get(), other.root.Get());
    }

    AVLDictionary<K, V> merge(const AVLDictionary<K, V>& other) const {
        AVLDictionary<K, V> result(*this);
        auto it = other.getIterator(TraversalOrder::KLP);
        while (it->hasNext()) {
            it->next();
            const auto& entry = it->getCurrentItem();
            result.add(entry.key, entry.value);
        }
        return result;
    }

    bool operator==(const AVLDictionary<K, V>& other) const {
        if (count != other.count) {
            return false;
        }
        auto itA = getIterator(TraversalOrder::LKP);
        auto itB = other.getIterator(TraversalOrder::LKP);
        while (itA->hasNext() && itB->hasNext()) {
            itA->next();
            itB->next();
            if (!entriesEqual(itA->getCurrentItem(), itB->getCurrentItem())) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const AVLDictionary<K, V>& other) const {
        return !(*this == other);
    }
};
