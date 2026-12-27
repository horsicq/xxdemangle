/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle_info.h"

#define XI_ALIGNMENT 8u
#define XI_FIRST_BLOCK 16384u

int xi_failed(const xi_arena *a)
{
    return a->full || a->limit;
}

void *xi_new(xi_arena *a, size_t size)
{
    size_t start = (a->used + XI_ALIGNMENT - 1) & ~(size_t)(XI_ALIGNMENT - 1);
    if (xi_failed(a)) return NULL;
    if (start > a->capacity || size > a->capacity - start) {
        a->full = 1;
        return NULL;
    }
    a->used = start + size;
    return memset(a->base + start, 0, size);
}

int xi_step(xi_arena *a)
{
    if (++a->steps > XI_MAX_STEPS) a->limit = 1;
    return !xi_failed(a);
}

int xi_enter(xi_arena *a)
{
    if (!xi_step(a)) return 0;
    if (a->depth >= XI_MAX_DEPTH) {
        a->limit = 1;
        return 0;
    }
    ++a->depth;
    return 1;
}

void xi_leave(xi_arena *a)
{
    --a->depth;
}

size_t xi_begin(const xi_arena *a)
{
    return a->used;
}

void xi_put_n(xi_arena *a, const char *text, size_t length)
{
    if (xi_failed(a)) return;
    if (length > a->capacity - a->used) {
        a->full = 1;
        return;
    }
    if (length) memmove(a->base + a->used, text, length);
    a->used += length;
}

void xi_put(xi_arena *a, const char *text)
{
    xi_put_n(a, text, strlen(text));
}

void xi_put_char(xi_arena *a, char ch)
{
    xi_put_n(a, &ch, 1);
}

void xi_put_number(xi_arena *a, long long value)
{
    char text[32];
    snprintf(text, sizeof(text), "%lld", value);
    xi_put(a, text);
}

char xi_last(const xi_arena *a, size_t begin)
{
    return a->used > begin ? a->base[a->used - 1] : '\0';
}

const char *xi_end(xi_arena *a, size_t begin)
{
    xi_put_n(a, "", 1);
    return xi_failed(a) ? NULL : a->base + begin;
}

const char *xi_copy(xi_arena *a, const char *text, size_t length)
{
    size_t begin = xi_begin(a);
    xi_put_n(a, text, length);
    return xi_end(a, begin);
}

const char *xi_join(xi_arena *a, const char *first, const char *second, const char *third)
{
    size_t begin = xi_begin(a);
    if (!first || !second || !third) return NULL;
    xi_put(a, first);
    xi_put(a, second);
    xi_put(a, third);
    return xi_end(a, begin);
}

xi_type *xi_new_type(xi_arena *a, xxdemangle_type_kind kind)
{
    xi_type *type = (xi_type *)xi_new(a, sizeof(*type));
    if (type) type->pub.kind = kind;
    return type;
}

const xxdemangle_type *const *xi_type_array(xi_arena *a, const xi_list *last, size_t count)
{
    const xxdemangle_type **items = (const xxdemangle_type **)xi_new(a, (count + 1) * sizeof(*items));
    if (!items) return NULL;
    while (last && count) {
        items[--count] = last->type;
        last = last->next;
    }
    return items;
}

int xi_types_known(const xxdemangle_type *const *types, size_t count)
{
    size_t i;
    for (i = 0; i < count; ++i) {
        const xxdemangle_type *type;
        /* Nested functions already record whether their own parameters are known. */
        for (type = types[i]; type; type = type->target) {
            if (type->kind == XXDEMANGLE_TYPE_UNKNOWN || (type->owner && type->owner->kind == XXDEMANGLE_TYPE_UNKNOWN) ||
                (type->kind == XXDEMANGLE_TYPE_FUNCTION && !type->parameters_complete)) return 0;
        }
    }
    return 1;
}

static void put_scopes(xi_arena *a, const xi_part *part, size_t count)
{
    /* The list runs outwards. */
    size_t i;
    while (count--) {
        const xi_part *p = part;
        for (i = 0; i < count; ++i) p = p->next;
        if (!xi_step(a)) return;
        xi_put(a, p->pub.text);
        if (count) xi_put(a, "::");
    }
}

static size_t part_count(xi_arena *a, const xi_part *part)
{
    size_t count = 0;
    for (; part; part = part->next) {
        if (++count > XI_MAX_PARTS) {
            a->limit = 1;
            return 0;
        }
    }
    return count;
}

const char *xi_qualified(xi_arena *a, const xi_part *leaf)
{
    size_t begin = xi_begin(a), count = part_count(a, leaf);
    put_scopes(a, leaf, count);
    return xi_end(a, begin);
}

int xi_set_names(xi_arena *a, xxdemangle_info *info, const xi_part *leaf)
{
    size_t count = part_count(a, leaf), i;
    xxdemangle_part *parts = (xxdemangle_part *)xi_new(a, (count + 1) * sizeof(*parts));
    if (!parts || !count) return 0;
    info->name = leaf->pub.text;
    info->scope = leaf->next ? xi_qualified(a, leaf->next) : "";
    info->qualified_name = leaf->next ? xi_qualified(a, leaf) : leaf->pub.text;
    info->scope_kind = leaf->next ? leaf->next->pub.kind : XXDEMANGLE_SCOPE_NOT_STATED;
    for (i = count; i > 0; --i, leaf = leaf->next) {
        parts[i - 1] = leaf->pub;
        if (leaf->pub.kind == XXDEMANGLE_SCOPE_FUNCTION) info->is_local = 1;
    }
    info->parts = parts;
    info->part_count = count;
    return !xi_failed(a);
}

/* Parse into a block. The start is aligned here, and the size that is
 * reported leaves room for that, so it does not depend on the address. */
static xxdemangle_status parse_block(const char *symbol, size_t length, xxdemangle_mode mode, void *block, size_t capacity, const xxdemangle_info **info)
{
    xi_arena a = {0};
    size_t skip = (size_t)(0 - (uintptr_t)block) & (XI_ALIGNMENT - 1);
    xxdemangle_info *result;
    int ok;
    if (capacity < XI_ALIGNMENT) return XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
    a.base = (char *)block + skip;
    a.capacity = capacity - (XI_ALIGNMENT - 1);
    result = (xxdemangle_info *)xi_new(&a, sizeof(*result));
    if (!result) return XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
    result->symbol = xi_copy(&a, symbol, length);
    if (!result->symbol) return XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
    result->scope = result->name = result->qualified_name = result->operator_name = result->suffix = "";
    result->scheme = mode >= XXDEMANGLE_MODE_MSVC && mode <= XXDEMANGLE_MODE_MSVCARM64 ? XXDEMANGLE_SCHEME_MSVC : XXDEMANGLE_SCHEME_ITANIUM;
    ok = result->scheme == XXDEMANGLE_SCHEME_MSVC ? xi_msvc(&a, result) : xi_itanium(&a, result, mode);
    if (a.limit) return XXDEMANGLE_STATUS_LIMIT_REACHED;
    if (a.full) return XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
    if (!ok) return XXDEMANGLE_STATUS_UNRECOGNIZED;
    if (result->function_kind == XXDEMANGLE_SYMBOL_OTHER) result->function_kind = result->kind;
    result->size = a.used + XI_ALIGNMENT - 1;
    *info = result;
    return XXDEMANGLE_STATUS_OK;
}

static xxdemangle_status check_symbol(const char *symbol, xxdemangle_mode *mode, size_t *length)
{
    size_t n = 0;
    if (!symbol || (unsigned)*mode > XXDEMANGLE_MODE_PASCAL) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    while (n <= XXDEMANGLE_MAX_INPUT && symbol[n]) ++n;
    if (n > XXDEMANGLE_MAX_INPUT) return XXDEMANGLE_STATUS_LIMIT_REACHED;
    *length = n;
    if (*mode == XXDEMANGLE_MODE_AUTO) *mode = xxdemangle_detect_mode(symbol);
    switch (*mode) {
        case XXDEMANGLE_MODE_MSVC:
        case XXDEMANGLE_MODE_MSVC32:
        case XXDEMANGLE_MODE_MSVC64:
        case XXDEMANGLE_MODE_MSVCARM32:
        case XXDEMANGLE_MODE_MSVCARM64:
        case XXDEMANGLE_MODE_GNU_V3:
        case XXDEMANGLE_MODE_GCC_WIN:
        case XXDEMANGLE_MODE_GCC_MAC: return XXDEMANGLE_STATUS_OK;
        default: return XXDEMANGLE_STATUS_UNRECOGNIZED;
    }
}

/* Parse with growing blocks of our own, then once more into a block of the
 * exact size, or only measure it when info is NULL. */
static xxdemangle_status parse_heap(const char *symbol, size_t length, xxdemangle_mode mode, xxdemangle_info **info, size_t *needed)
{
    size_t capacity = XI_FIRST_BLOCK + 4 * length;
    for (;;) {
        const xxdemangle_info *parsed = NULL;
        xxdemangle_status status;
        void *block = malloc(capacity);
        if (!block) return XXDEMANGLE_STATUS_OUT_OF_MEMORY;
        status = parse_block(symbol, length, mode, block, capacity, &parsed);
        *needed = parsed ? parsed->size : 0;
        free(block);
        if (status == XXDEMANGLE_STATUS_OK && info) {
            block = malloc(*needed);
            if (!block) return XXDEMANGLE_STATUS_OUT_OF_MEMORY;
            status = parse_block(symbol, length, mode, block, *needed, &parsed);
            if (status != XXDEMANGLE_STATUS_OK || (const void *)parsed != block) {
                /* Not reached: the heap aligns blocks and parsing is repeatable. */
                free(block);
                return XXDEMANGLE_STATUS_OUT_OF_MEMORY;
            }
            *info = (xxdemangle_info *)block;
        }
        if (status != XXDEMANGLE_STATUS_BUFFER_TOO_SMALL) return status;
        if (capacity >= XI_MAX_MEMORY) return XXDEMANGLE_STATUS_LIMIT_REACHED;
        capacity *= 4;
        if (capacity > XI_MAX_MEMORY) capacity = XI_MAX_MEMORY;
    }
}

xxdemangle_status xxdemangle_info_parse(const char *symbol, xxdemangle_mode mode, void *buffer, size_t capacity, size_t *required_size,
                                        const xxdemangle_info **info)
{
    xxdemangle_status status;
    size_t length = 0, needed = 0;
    if (required_size) *required_size = 0;
    if (!info) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    *info = NULL;
    if (!buffer && capacity) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    status = check_symbol(symbol, &mode, &length);
    if (status != XXDEMANGLE_STATUS_OK) return status;
    if (buffer) {
        status = parse_block(symbol, length, mode, buffer, capacity, info);
        if (status == XXDEMANGLE_STATUS_OK && required_size) *required_size = (*info)->size;
        if (status != XXDEMANGLE_STATUS_BUFFER_TOO_SMALL) return status;
        if (!required_size) return status;
    }
    status = parse_heap(symbol, length, mode, NULL, &needed);
    if (status != XXDEMANGLE_STATUS_OK) return status;
    if (required_size) *required_size = needed;
    return buffer ? XXDEMANGLE_STATUS_BUFFER_TOO_SMALL : XXDEMANGLE_STATUS_OK;
}

xxdemangle_status xxdemangle_info_alloc(const char *symbol, xxdemangle_mode mode, xxdemangle_info **info)
{
    xxdemangle_status status;
    size_t length = 0, needed = 0;
    if (!info) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    *info = NULL;
    status = check_symbol(symbol, &mode, &length);
    return status == XXDEMANGLE_STATUS_OK ? parse_heap(symbol, length, mode, info, &needed) : status;
}

static const char *table_name(const char *const *names, size_t count, unsigned index)
{
    return index < count ? names[index] : "unknown";
}
#define TABLE_NAME(names, index) table_name(names, sizeof(names) / sizeof((names)[0]), (unsigned)(index))

const char *xxdemangle_symbol_kind_name(xxdemangle_symbol_kind kind)
{
    static const char *const names[] = {"other",
                                        "function",
                                        "scoped function",
                                        "member function",
                                        "static member function",
                                        "constructor",
                                        "destructor",
                                        "operator",
                                        "conversion",
                                        "helper",
                                        "data",
                                        "static data member",
                                        "local static",
                                        "vtable",
                                        "vbtable",
                                        "VTT",
                                        "construction vtable",
                                        "typeinfo",
                                        "typeinfo name",
                                        "RTTI base descriptor",
                                        "RTTI base array",
                                        "RTTI hierarchy",
                                        "RTTI locator",
                                        "guard",
                                        "thunk",
                                        "string literal",
                                        "dynamic initializer",
                                        "dynamic destructor",
                                        "TLS wrapper",
                                        "TLS init",
                                        "reference temporary"};
    return TABLE_NAME(names, kind);
}

const char *xxdemangle_type_kind_name(xxdemangle_type_kind kind)
{
    static const char *const names[] = {"unknown", "void",   "bool",        "char",        "char8_t", "char16_t", "char32_t",  "wchar_t",          "integer",
                                        "float",   "double", "long double", "other float", "nullptr", "pointer",  "reference", "rvalue reference", "member pointer",
                                        "array",   "function", "enum",      "class",       "struct",  "union",    "record",    "named",            "variadic"};
    return TABLE_NAME(names, kind);
}

const char *xxdemangle_variant_name(xxdemangle_variant variant)
{
    static const char *const names[] = {"none",   "plain",           "complete",        "base",         "allocating",      "deleting",    "unified",
                                        "comdat", "scalar deleting", "vector deleting", "virtual base", "default closure", "copy closure"};
    return TABLE_NAME(names, variant);
}

const char *xxdemangle_call_name(xxdemangle_call call)
{
    static const char *const names[] = {"",           "__cdecl",   "__pascal",  "__thiscall",   "__stdcall",   "__fastcall",
                                        "__clrcall", "__eabi", "__vectorcall", "__swiftcall", "__swiftasynccall", "__regcall"};
    return TABLE_NAME(names, call);
}
