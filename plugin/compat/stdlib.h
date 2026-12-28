#pragma once

/*
 * rand() as it is with Microsoft's C library. The radio noise is made of it, and is
 * scaled by RAND_MAX, which has to be a number a float holds exactly: 0x7fffffff is
 * not one, and RAND_MAX + 1 overflows there.
 */

#include_next <stdlib.h>

#undef RAND_MAX
#define RAND_MAX 0x7fff
