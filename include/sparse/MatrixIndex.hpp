#pragma once

#include <cstddef>
#include <cstdint>
#include "../structures/HashDictionary.hpp"

struct MatrixIndex {
    size_t row;
    size_t col;

    constexpr MatrixIndex(size_t r = 0, size_t c = 0) noexcept : row(r), col(c) {}

    constexpr bool operator==(const MatrixIndex& other) const noexcept {
        return row == other.row && col == other.col;
    }

    constexpr bool operator!=(const MatrixIndex& other) const noexcept {
        return !(*this == other);
    }

    constexpr bool operator<(const MatrixIndex& other) const noexcept {
        if (row != other.row) {
            return row < other.row;
        }
        return col < other.col;
    }
};

struct MatrixIndexHash {
    size_t operator()(const MatrixIndex& idx) const noexcept {
        uint64_t h1 = static_cast<uint64_t>(idx.row) + 0x9e3779b97f4a7c15ULL;
        h1 = (h1 ^ (h1 >> 30)) * 0xbf58476d1ce4e5b9ULL;
        h1 = (h1 ^ (h1 >> 27)) * 0x94d049bb133111ebULL;
        h1 = h1 ^ (h1 >> 31);

        uint64_t h2 = static_cast<uint64_t>(idx.col) + 0x9e3779b97f4a7c15ULL;
        h2 = (h2 ^ (h2 >> 30)) * 0xbf58476d1ce4e5b9ULL;
        h2 = (h2 ^ (h2 >> 27)) * 0x94d049bb133111ebULL;
        h2 = h2 ^ (h2 >> 31);

        // Асимметричное смешивание: диагональ (i, i) != 0 и hash(i, j) != hash(j, i)
        uint64_t combined = h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
        return static_cast<size_t>(combined);
    }
};

template <>
struct DefaultHash<MatrixIndex> {
    size_t operator()(const MatrixIndex& idx) const noexcept {
        return MatrixIndexHash{}(idx);
    }
};
