#include "tbd_plugin.h"

#include <ctime>

/*
 * clock() is time since the start with Microsoft's C library, which ACRE2 counts on.
 * In the WASI one it is processor time, and that is not there for a plugin.
 */
extern "C" clock_t clock(void) {
    static const int64_t start = tbd_now();
    return static_cast<clock_t>((tbd_now() - start) / (1000000000 / CLOCKS_PER_SEC));
}
