#pragma once

/*
 * What ACRE2Core and ACRE2Shared use of the Windows headers, for the plugin for
 * TBDSpeak, which is WebAssembly: types, and a few functions on top of the C
 * library. Found through the include path instead of the real one. What has to do
 * with pipes, windows and folders is not here: plugin/main has its own sources for it.
 */

#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

typedef int BOOL;
typedef uint8_t BYTE;
typedef BYTE *LPBYTE;
typedef uint32_t DWORD;
typedef uint32_t UINT32;
typedef int16_t SHORT;
typedef void *HANDLE;
typedef void *PSECURITY_ATTRIBUTES;

#define TRUE 1
#define FALSE 0

#define MAX_PATH 260
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)

#define __isascii(c) ((unsigned)(c) < 0x80)

inline DWORD GetLastError() { return static_cast<DWORD>(errno); }

/* Memory */

#define LMEM_FIXED    0x0000
#define LMEM_MOVEABLE 0x0002
#define LPTR          0x0040 // zeroed

inline void *LocalAlloc(const unsigned int flags, const size_t size) { return (flags & LPTR) ? calloc(1, size) : malloc(size); }
inline void *LocalReAlloc(void *const memory, const size_t size, const unsigned int) { return realloc(memory, size); }
inline void *LocalFree(void *const memory) { free(memory); return nullptr; }

/* COM, for the real X3DAudio */

inline long CoInitializeEx(void *, DWORD) { return 0; }
inline void CoUninitialize() {}

/* The safe versions of text functions. What does not fit is cut short: Microsoft's
 * would end the program. */

inline int vsprintf_s(char *const buffer, const size_t size, const char *const format, va_list arguments) {
    return vsnprintf(buffer, size, format, arguments);
}

inline int strcat_s(char *const buffer, const size_t size, const char *const text) {
    const size_t length = strlen(buffer);
    if (length + 1 < size) {
        snprintf(buffer + length, size - length, "%s", text);
    }
    return 0;
}

inline int strncpy_s(char *const buffer, const size_t size, const char *const text, const size_t count) {
    snprintf(buffer, size, "%.*s", static_cast<int>(count < size ? count : size), text);
    return 0;
}

#define _snprintf_s(buffer, size, count, ...) snprintf(buffer, size, __VA_ARGS__)

/* Reads one of MemoryFiles.h */
int fopen_s(FILE **file, const char *path, const char *mode);
