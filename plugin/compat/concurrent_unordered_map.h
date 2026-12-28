#pragma once

// There are no threads in the plugin: the containers of the standard library do.
#include <unordered_map>

namespace concurrency {
    template <typename K, typename V> using concurrent_unordered_map = std::unordered_map<K, V>;
}
