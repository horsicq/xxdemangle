/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Objective-C runtime, Apple method, and GNU method spellings. */
#include "xxdemangle_internal.h"

static int objc_ident(const char *p, const char *end)
{
    if (p == end) return 0;
    for (; p < end; ++p)
        if (!xxd_alpha(*p) && !xxd_digit(*p) && *p != '_' && *p != '$') return 0;
    return 1;
}

static char *objc_method(const char *class_name, size_t class_length, const char *selector, size_t selector_length, const char *kind, char separator)
{
    const char *first = (const char *)memchr(selector, separator, selector_length);
    size_t i, arguments = 0, name_length = first ? (size_t)(first - selector) : selector_length;
    xxd_buffer out = {0};
    if (!objc_ident(class_name, class_name + class_length) || !objc_ident(selector, selector + name_length)) return NULL;
    for (i = 0; i < selector_length; ++i)
        if (selector[i] == separator) ++arguments;
        else if (!xxd_alpha(selector[i]) && !xxd_digit(selector[i]) && selector[i] != '_' && selector[i] != '$') return NULL;
    if (!xxd_append(&out, kind) || !xxd_append(&out, " int ") || !xxd_append_n(&out, class_name, class_length) || !xxd_append(&out, "::") ||
        !xxd_append_n(&out, selector, name_length) || !xxd_char(&out, '('))
        goto fail;
    for (i = 0; i < arguments; ++i) {
        if (i && !xxd_append(&out, ", ")) goto fail;
        if (!xxd_append(&out, "int")) goto fail;
    }
    if (!xxd_char(&out, ')')) goto fail;
    return xxd_take(&out);
fail:
    xxd_dispose(&out);
    return NULL;
}

char *xxd_objc(const char *symbol)
{
    const char *p, *split, *end;
    xxd_buffer out = {0};
    size_t length;
    if (!symbol) return NULL;
    end = symbol + strlen(symbol);
    if (xxd_starts(symbol, "_OBJC_CLASS_$_")) {
        p = symbol + 14;
        if (!objc_ident(p, end) || !xxd_append(&out, "class ") || !xxd_append(&out, p)) goto fail;
        return xxd_take(&out);
    }
    if (xxd_starts(symbol, "_OBJC_Class_")) {
        p = symbol + 12;
        if (!objc_ident(p, end) || !xxd_append(&out, "class ") || !xxd_append(&out, p)) goto fail;
        return xxd_take(&out);
    }
    if (xxd_starts(symbol, "_OBJC_IVAR_$_")) {
        p = symbol + 13;
        split = strchr(p, '.');
        if (!split || !objc_ident(p, split) || !objc_ident(split + 1, end) || !xxd_append(&out, "field int ") || !xxd_append_n(&out, p, (size_t)(split - p)) ||
            !xxd_append(&out, "::") || !xxd_append(&out, split + 1))
            goto fail;
        return xxd_take(&out);
    }
    if ((symbol[0] == '-' || symbol[0] == '+') && symbol[1] == '[' && end > symbol + 3 && end[-1] == ']') {
        p = symbol + 2;
        split = (const char *)memchr(p, ' ', (size_t)(end - 1 - p));
        if (!split || split + 1 >= end - 1) return NULL;
        return objc_method(p, (size_t)(split - p), split + 1, (size_t)(end - 1 - (split + 1)), symbol[0] == '+' ? "static" : "public", ':');
    }
    if (symbol[0] == '_' && (symbol[1] == 'i' || symbol[1] == 'c') && symbol[2] == '_') {
        p = symbol + 3;
        split = strstr(p, "__");
        if (!split || split == p || !split[2]) return NULL;
        length = (size_t)(end - (split + 2));
        return objc_method(p, (size_t)(split - p), split + 2, length, symbol[1] == 'c' ? "static" : "public", '_');
    }
    return NULL;
fail:
    xxd_dispose(&out);
    return NULL;
}
