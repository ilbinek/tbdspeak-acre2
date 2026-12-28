/*
 * Memory for audio.wasm. ACRE2 allocates while it processes (a string for the name of
 * every parameter, buffers for every block), and a sound callback must not wait for
 * that nor run out: so malloc is replaced with lists of free blocks in sizes of powers
 * of two, cut from one fixed area. Taking and giving back a block takes the same few
 * instructions whatever has happened before, and the module's memory never grows.
 *
 * The area is enough for all of TBDSpeak's slots at once; test/ measures it.
 */

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#define AREA_SIZE (12 * 1024 * 1024)
#define SMALLEST 4  // 16 bytes
#define LARGEST 16  // 64 KB
#define HEADER 16

alignas(16) static uint8_t area[AREA_SIZE];
static size_t used;
static void *freeBlocks[LARGEST + 1];

static int sizeClass(const size_t size) {
    return (size <= (1u << SMALLEST)) ? SMALLEST : (32 - __builtin_clz(static_cast<uint32_t>(size) - 1));
}

extern "C" {

size_t acre_audio_memory(void) { return used; }

void *malloc(const size_t size) {
    if (size > (1u << LARGEST)) {
        __builtin_trap();
    }
    const int c = sizeClass(size);
    uint8_t *block = static_cast<uint8_t *>(freeBlocks[c]);
    if (block != nullptr) {
        memcpy(&freeBlocks[c], block, sizeof(void *));
        return block;
    }
    const size_t whole = HEADER + (static_cast<size_t>(1) << c);
    if (whole > AREA_SIZE - used) {
        __builtin_trap(); // TBDSpeak ends the plugin
    }
    block = area + used + HEADER;
    used += whole;
    memcpy(block - HEADER, &c, sizeof(c));
    return block;
}

void free(void *const block) {
    if (block == nullptr) {
        return;
    }
    int c;
    memcpy(&c, static_cast<uint8_t *>(block) - HEADER, sizeof(c));
    memcpy(block, &freeBlocks[c], sizeof(void *));
    freeBlocks[c] = block;
}

void *calloc(const size_t count, const size_t size) {
    void *const block = malloc(count * size);
    memset(block, 0x00, count * size);
    return block;
}

void *realloc(void *const block, const size_t size) {
    if (block == nullptr) {
        return malloc(size);
    }
    int c;
    memcpy(&c, static_cast<uint8_t *>(block) - HEADER, sizeof(c));
    if (size <= (static_cast<size_t>(1) << c)) {
        return block;
    }
    void *const larger = malloc(size);
    memcpy(larger, block, static_cast<size_t>(1) << c);
    free(block);
    return larger;
}

}

void *operator new(const size_t size) { return malloc(size); }
void *operator new[](const size_t size) { return malloc(size); }
void operator delete(void *const block) noexcept { free(block); }
void operator delete[](void *const block) noexcept { free(block); }
void operator delete(void *const block, size_t) noexcept { free(block); }
void operator delete[](void *const block, size_t) noexcept { free(block); }
