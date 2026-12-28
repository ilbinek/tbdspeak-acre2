#include <stdlib.h>

/*
 * Microsoft's generator. Every thread has a seed of its own there, and TeamSpeak's
 * audio thread never sets it: ACRE2 calls srand() where filters are made, which is on
 * another one. So the noise begins with a seed of 1, and srand() does nothing here.
 */

static unsigned int state = 1;

extern "C" int rand(void) {
    state = state * 214013u + 2531011u;
    return static_cast<int>((state >> 16) & RAND_MAX);
}

extern "C" void srand(unsigned int) {}
