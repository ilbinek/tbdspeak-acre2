#include "compat.h"

int fopen_s(FILE **const file, const char *const path, const char *) {
    const auto it = acre::MemoryFiles::all().find(path);
    if ((it == acre::MemoryFiles::all().end()) || it->second.empty()) {
        *file = nullptr;
        return ENOENT;
    }
    *file = fmemopen(&it->second[0], it->second.size(), "r");
    return (*file == nullptr) ? errno : 0;
}
