/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Java VM method descriptors, as emitted by JNI-facing symbol tables. */
#include "xxdemangle_internal.h"

static int java_name_char(char ch)
{
    return xxd_alpha(ch) || xxd_digit(ch) || ch == '_' || ch == '$' || ch == '<' || ch == '>';
}

static int java_type(const char **cursor, const char *end, xxd_buffer *out, int allow_void)
{
    const char *p = *cursor, *name;
    const char *builtin = NULL;
    size_t dimensions = 0;
    int previous_slash = 0;
    while (p < end && *p == '[') {
        if (++dimensions > 255) return 0;
        ++p;
    }
    if (p == end) return 0;
    switch (*p++) {
        case 'Z': builtin = "boolean"; break;
        case 'B': builtin = "byte"; break;
        case 'C': builtin = "char"; break;
        case 'S': builtin = "short"; break;
        case 'I': builtin = "int"; break;
        case 'J': builtin = "long"; break;
        case 'F': builtin = "float"; break;
        case 'D': builtin = "double"; break;
        case 'V':
            if (!allow_void || dimensions) return 0;
            builtin = "void";
            break;
        case 'L':
            name = p;
            if (p == end || *p == '/' || *p == ';') return 0;
            while (p < end && *p != ';') {
                if (*p == '.' || *p == '\\' || (!java_name_char(*p) && *p != '/')) return 0;
                if (*p == '/') {
                    if (previous_slash || p + 1 == end || p[1] == ';') return 0;
                    previous_slash = 1;
                } else previous_slash = 0;
                ++p;
            }
            if (p == end || p == name || previous_slash) return 0;
            while (name < p) {
                if (!xxd_char(out, *name == '/' ? '.' : *name)) return 0;
                ++name;
            }
            ++p;
            break;
        default: return 0;
    }
    if (builtin && !xxd_append(out, builtin)) return 0;
    while (dimensions--) {
        if (!xxd_append(out, "[]")) return 0;
    }
    *cursor = p;
    return 1;
}

char *xxd_java(const char *symbol)
{
    const char *open = strchr(symbol, '('), *p, *end;
    xxd_buffer result = {0};
    xxd_buffer return_type = {0};
    size_t argc = 0;
    if (!open || open == symbol) return NULL;
    for (p = symbol; p < open; ++p)
        if (!java_name_char(*p)) return NULL;
    end = symbol + strlen(symbol);
    p = open + 1;
    while (p < end && *p != ')') {
        if (argc++ && !xxd_append(&result, ", ")) goto fail;
        if (!java_type(&p, end, &result, 0)) goto fail;
    }
    if (p == end || *p++ != ')' || !java_type(&p, end, &return_type, 1) || p != end) goto fail;
    {
        xxd_buffer output = {0};
        if (!xxd_append_n(&output, return_type.data, return_type.length) || !xxd_char(&output, ' ') || !xxd_append_n(&output, symbol, (size_t)(open - symbol)) ||
            !xxd_append(&output, " (") || !xxd_append_n(&output, result.data, result.length) || !xxd_char(&output, ')')) {
            xxd_dispose(&output);
            goto fail;
        }
        xxd_dispose(&result);
        xxd_dispose(&return_type);
        return xxd_take(&output);
    }
fail:
    xxd_dispose(&result);
    xxd_dispose(&return_type);
    return NULL;
}
