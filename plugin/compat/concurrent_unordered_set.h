#pragma once

// See concurrent_unordered_map.h
#include <unordered_set>

namespace concurrency {
    template <typename T> class concurrent_unordered_set : public std::unordered_set<T> {
    public:
        void unsafe_erase(const T &item) { this->erase(item); }
    };
}
