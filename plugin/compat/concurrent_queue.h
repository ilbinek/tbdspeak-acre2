#pragma once

// See concurrent_unordered_map.h
#include <queue>

namespace concurrency {
    template <typename T> class concurrent_queue {
    public:
        void push(const T &item) { m_queue.push(item); }
        bool try_pop(T &item) {
            if (m_queue.empty()) {
                return false;
            }
            item = m_queue.front();
            m_queue.pop();
            return true;
        }
        size_t unsafe_size() const { return m_queue.size(); }
        void clear() { std::queue<T>().swap(m_queue); }

    private:
        std::queue<T> m_queue;
    };
}

namespace Concurrency = concurrency;
