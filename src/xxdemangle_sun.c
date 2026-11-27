/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle_internal.h"

/* Match XDemangle's conservative SunPro subset: qualified free functions,
 * short length codes and fundamental parameter/return types. */
static const char *sun_builtin(char code)
{
    switch (code) {
        case 'v': return "void";
        case 'b': return "bool";
        case 'c': return "char";
        case 's': return "short";
        case 'i': return "int";
        case 'l': return "long";
        case 'f': return "float";
        case 'd': return "double";
        default: return NULL;
    }
}

char *xxd_sun(const char *symbol)
{
    const char *p, *end, *type;
    xxd_buffer name = {0}, args = {0}, out = {0};
    size_t count = 0;
    if (!xxd_starts(symbol, "__1c")) return NULL;
    p = symbol + 4;
    end = symbol + strlen(symbol);
    while (*p >= 'B' && *p <= 'Z') {
        size_t length = (size_t)(*p++ - 'A');
        if (length > (size_t)(end - p)) goto fail;
        if (name.length) xxd_append(&name, "::");
        xxd_append_n(&name, p, length);
        p += length;
    }
    if (!name.length || name.failed || !xxd_starts(p, "6F")) goto fail;
    p += 2;
    while (*p && *p != '_') {
        type = sun_builtin(*p++);
        if (!type) goto fail;
        if (!strcmp(type, "void") && (count || *p != '_')) goto fail;
        if (count++) xxd_append(&args, ", ");
        xxd_append(&args, type);
    }
    if (*p != '_') goto fail;
    ++p;
    type = sun_builtin(*p);
    if (!type) goto fail;
    ++p;
    if (strcmp(p, "_")) goto fail;
    xxd_append(&out, type);
    xxd_char(&out, ' ');
    xxd_append(&out, name.data);
    xxd_char(&out, '(');
    xxd_append(&out, count ? args.data : "void");
    xxd_char(&out, ')');
    xxd_dispose(&name);
    xxd_dispose(&args);
    return xxd_take(&out);
fail:
    xxd_dispose(&name);
    xxd_dispose(&args);
    xxd_dispose(&out);
    return NULL;
}
