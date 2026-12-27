/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Shared parts of the structured name parsers. Everything a parser creates
 * lies in one fixed block, so damaged input cannot use unbounded memory. */
#ifndef XXDEMANGLE_INFO_H
#define XXDEMANGLE_INFO_H

#include "xxdemangle_internal.h"

#define XI_MAX_DEPTH 256u     /* Nested parser calls. */
#define XI_MAX_PARTS 512u     /* Components of one qualified name. */
#define XI_MAX_STEPS 2000000u /* Parser and printer steps for one name. */
#define XI_MAX_MEMORY (16u * 1024u * 1024u)

typedef struct xi_arena {
    char *base;
    size_t capacity, used;
    unsigned steps, depth;
    int full;  /* The block is too small: try a larger one. */
    int limit; /* The name is too complex for any block. */
} xi_arena;

/* A name component; next is the enclosing one. */
typedef struct xi_part {
    xxdemangle_part pub;
    struct xi_part *next;
} xi_part;

typedef struct xi_type {
    xxdemangle_type pub;  /* First, so that pointers convert. */
    const char *spelling; /* Builtin type without qualifiers. */
    struct xi_part *part; /* Class or enum: the name. */
    char managed;         /* C++/CLI and C++/CX: '^' or '%'. */
    char done;            /* All reachable types have their text. */
} xi_type;

typedef struct xi_list {
    const xxdemangle_type *type;
    struct xi_list *next;
} xi_list;

/* Zeroed and aligned memory. */
void *xi_new(xi_arena *a, size_t size);
/* Count one step; 0 when the name is over the limit. */
int xi_step(xi_arena *a);
/* Recursion guard: every successful enter needs a leave. */
int xi_enter(xi_arena *a);
void xi_leave(xi_arena *a);
int xi_failed(const xi_arena *a);

/* Text is written at the end of the arena. Between begin and end nothing else
 * may be created there. */
size_t xi_begin(const xi_arena *a);
void xi_put_n(xi_arena *a, const char *text, size_t length);
void xi_put(xi_arena *a, const char *text);
void xi_put_char(xi_arena *a, char ch);
void xi_put_number(xi_arena *a, long long value);
char xi_last(const xi_arena *a, size_t begin);
const char *xi_end(xi_arena *a, size_t begin);

const char *xi_copy(xi_arena *a, const char *text, size_t length);
const char *xi_join(xi_arena *a, const char *first, const char *second, const char *third);

xi_type *xi_new_type(xi_arena *a, xxdemangle_type_kind kind);
/* Turn a list in reverse order into an array. */
const xxdemangle_type *const *xi_type_array(xi_arena *a, const xi_list *last, size_t count);
int xi_types_known(const xxdemangle_type *const *types, size_t count);
/* Fill scope, name, qualified_name, parts and scope_kind from the leaf. */
int xi_set_names(xi_arena *a, xxdemangle_info *info, const xi_part *leaf);
const char *xi_qualified(xi_arena *a, const xi_part *leaf);

/* The parsers work on the copy of the symbol in the arena. They return 0 when
 * the name is not understood or the arena is exhausted. */
int xi_msvc(xi_arena *a, xxdemangle_info *info);
int xi_itanium(xi_arena *a, xxdemangle_info *info, xxdemangle_mode mode);

#endif
