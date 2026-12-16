/*
 * rand() and srand() for every build of the game (PC test, emulator, printer): newlib's
 * algorithm (a 64-bit linear congruential generator, 31 bits out, RAND_MAX 0x7fffffff as both C
 * libraries have), so the PC test with glibc and the M4 builds with newlib draw the same
 * numbers and play the same game from the same seed (carma_seed(), Dethrace init.c).
 */
#include <stdint.h>
#include <stdlib.h>

static uint64_t next = 1;

void srand(unsigned int seed) {
    next = seed;
}

int rand(void) {
    next = next * 6364136223846793005ull + 1;
    return (int)((next >> 32) & 0x7fffffff);
}
