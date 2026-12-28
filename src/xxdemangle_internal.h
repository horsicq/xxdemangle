/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#ifndef XXDEMANGLE_INTERNAL_H
#define XXDEMANGLE_INTERNAL_H

#include "xxdemangle/xxdemangle.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#define XXD_MAX_OUTPUT 1048576u
#define XXD_MAX_DEPTH 128u

/* Track allocator failure per call and per thread, so family parsers can use
 * NULL for unsupported grammar without hiding an actual allocation failure. */
void *xxd_malloc(size_t size);
void *xxd_calloc(size_t count, size_t size);
void *xxd_realloc(void *memory, size_t size);
void xxd_reset_allocation_error(void);
int xxd_allocation_error(void);
#define malloc xxd_malloc
#define calloc xxd_calloc
#define realloc xxd_realloc

typedef struct xxd_buffer {
    char *data;
    size_t length;
    size_t capacity;
    int failed;
} xxd_buffer;

char *xxd_strndup(const char *text, size_t length);
char *xxd_strdup(const char *text);
int xxd_append_n(xxd_buffer *buffer, const char *text, size_t length);
int xxd_append(xxd_buffer *buffer, const char *text);
int xxd_append_utf8(xxd_buffer *buffer, uint32_t codepoint);
int xxd_char(xxd_buffer *buffer, char ch);
char *xxd_take(xxd_buffer *buffer);
void xxd_dispose(xxd_buffer *buffer);
int xxd_starts(const char *text, const char *prefix);
int xxd_digit(char ch);
int xxd_alpha(char ch);
/* GCC has used underscore, dot and dollar separators in this internal marker. */
static inline const char *xxd_itanium_source_name(const char *text)
{
    if (text && xxd_starts(text, "_GLOBAL_") &&
        (text[8] == '_' || text[8] == '.' || text[8] == '$') && text[9] == 'N')
        return "(anonymous namespace)";
    return text;
}
/* Read a decimal length without overflow; reject zero and out-of-bounds lengths. */
int xxd_length(const char **cursor, const char *end, size_t *value);

int xxd_rust_legacy_hash(const char *name, size_t length);

/* Return a malloc-owned string only on a completely understood encoding.
 * NULL means unrecognized, malformed, unsupported, or allocation failure.
 * Family parsers must bound recursion and leave unsupported names untouched. */
char *xxd_itanium(const char *symbol, xxdemangle_mode mode);
char *xxd_java(const char *symbol);
char *xxd_msvc(const char *symbol, xxdemangle_mode mode);
char *xxd_borland(const char *symbol);
char *xxd_watcom(const char *symbol);
char *xxd_rust(const char *symbol);
char *xxd_dlang(const char *symbol);
char *xxd_swift(const char *symbol);
char *xxd_gnu2(const char *symbol, int tru64);
char *xxd_sun(const char *symbol);
char *xxd_gnat(const char *symbol);
char *xxd_haskell(const char *symbol);
char *xxd_ocaml(const char *symbol);
char *xxd_go(const char *symbol);
char *xxd_objc(const char *symbol);
char *xxd_pascal(const char *symbol);

#endif
