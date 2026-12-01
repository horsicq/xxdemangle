/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#ifndef XXDEMANGLE_XXDEMANGLE_H
#define XXDEMANGLE_XXDEMANGLE_H

#include <stddef.h>

/* Maximum symbol length in bytes, excluding the terminating NUL. */
#define XXDEMANGLE_MAX_INPUT 65536u

#if defined(_WIN32) && !defined(XXDEMANGLE_STATIC)
#if defined(XXDEMANGLE_BUILDING_LIBRARY)
#define XXDEMANGLE_API __declspec(dllexport)
#else
#define XXDEMANGLE_API __declspec(dllimport)
#endif
#else
#define XXDEMANGLE_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Values and modes follow XDemangle::MODE. */
typedef enum xxdemangle_mode {
    XXDEMANGLE_MODE_UNKNOWN = 0,
    XXDEMANGLE_MODE_AUTO,
    XXDEMANGLE_MODE_MSVC,
    XXDEMANGLE_MODE_MSVC32,
    XXDEMANGLE_MODE_MSVC64,
    XXDEMANGLE_MODE_MSVCARM32,
    XXDEMANGLE_MODE_MSVCARM64,
    XXDEMANGLE_MODE_GNU_V2,
    XXDEMANGLE_MODE_GNU_V3,
    XXDEMANGLE_MODE_GCC_WIN,
    XXDEMANGLE_MODE_GCC_MAC,
    XXDEMANGLE_MODE_JAVA,
    XXDEMANGLE_MODE_BORLAND32,
    XXDEMANGLE_MODE_BORLAND64,
    XXDEMANGLE_MODE_WATCOM,
    XXDEMANGLE_MODE_RUST,
    XXDEMANGLE_MODE_GNAT,
    XXDEMANGLE_MODE_DLANG,
    XXDEMANGLE_MODE_SWIFT,
    XXDEMANGLE_MODE_GO,
    XXDEMANGLE_MODE_HASKELL,
    XXDEMANGLE_MODE_OCAML,
    XXDEMANGLE_MODE_TRU64,
    XXDEMANGLE_MODE_SUN,
    XXDEMANGLE_MODE_OBJC,
    XXDEMANGLE_MODE_PASCAL
} xxdemangle_mode;

typedef enum xxdemangle_status {
    XXDEMANGLE_STATUS_OK = 0,
    XXDEMANGLE_STATUS_UNRECOGNIZED,
    XXDEMANGLE_STATUS_BUFFER_TOO_SMALL,
    XXDEMANGLE_STATUS_INVALID_ARGUMENT,
    XXDEMANGLE_STATUS_OUT_OF_MEMORY,
    XXDEMANGLE_STATUS_LIMIT_REACHED
} xxdemangle_status;

XXDEMANGLE_API const char *xxdemangle_version(void);
XXDEMANGLE_API const char *xxdemangle_mode_name(xxdemangle_mode mode);
XXDEMANGLE_API const char *xxdemangle_status_name(xxdemangle_status status);
/* Detection is heuristic. Use an explicit mode for ambiguous names. */
XXDEMANGLE_API xxdemangle_mode xxdemangle_detect_mode(const char *symbol);

/* Demangle a NUL-terminated UTF-8 symbol. required_size includes the NUL.
 * A NULL output with capacity 0 queries the size. An unrecognized or unsupported
 * encoding is copied unchanged and returns UNRECOGNIZED. No partial output is
 * written when capacity is too small. Input and output may overlap. Symbols
 * longer than 65536 bytes return LIMIT_REACHED. */
XXDEMANGLE_API xxdemangle_status xxdemangle_demangle(const char *symbol, xxdemangle_mode mode, char *output, size_t capacity, size_t *required_size);

/* The allocated form also copies unrecognized symbols. Release the returned
 * string with xxdemangle_free (including when using the Windows DLL).
 * On argument/limit/allocation failure, *output is NULL. */
XXDEMANGLE_API xxdemangle_status xxdemangle_alloc(const char *symbol, xxdemangle_mode mode, char **output);
XXDEMANGLE_API void xxdemangle_free(void *memory);

#ifdef __cplusplus
}
#endif
#endif
