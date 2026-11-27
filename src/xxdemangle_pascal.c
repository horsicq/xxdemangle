/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Free Pascal symbol grammar used by FPC 2.x and 3.x. */
#include "xxdemangle_internal.h"

static int pascal_name_char(char c)
{
    return xxd_alpha(c) || xxd_digit(c) || c == '_';
}

static int pascal_lower(xxd_buffer *out, const char *text, size_t length)
{
    size_t i;
    if (!length) return 0;
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (!pascal_name_char((char)c)) return 0;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if (!xxd_char(out, (char)c)) return 0;
    }
    return 1;
}

static int pascal_function(xxd_buffer *out, const char *text, const char *end)
{
    const char *separator = (const char *)memchr(text, '$', (size_t)(end - text));
    const char *p, *next;
    int first = 1;
    if (!separator || separator == text || !pascal_lower(out, text, (size_t)(separator - text)) || !xxd_char(out, '(')) return 0;
    p = separator + 1;
    while (p < end) {
        next = (const char *)memchr(p, '$', (size_t)(end - p));
        if (!next) {
            if (!first && !xxd_char(out, ',')) return 0;
            return pascal_lower(out, p, (size_t)(end - p)) && xxd_char(out, ')');
        }
        if (next == p) {
            ++p;
            if (!xxd_char(out, ')')) return 0;
            return p == end || pascal_lower(out, p, (size_t)(end - p));
        }
        if (!first && !xxd_char(out, ',')) return 0;
        if (!pascal_lower(out, p, (size_t)(next - p))) return 0;
        first = 0;
        p = next + 1;
    }
    return xxd_char(out, ')');
}

char *xxd_pascal(const char *symbol)
{
    const char *end, *split, *body;
    xxd_buffer out = {0};
    if (!symbol || !*symbol) return NULL;
    end = symbol + strlen(symbol);
    split = strstr(symbol, "$_$");
    if (split && split != symbol) {
        if (!xxd_append(&out, "unit ") || !pascal_lower(&out, symbol, (size_t)(split - symbol)) || !xxd_char(&out, ' ')) goto fail;
        body = split + 3;
    } else {
        split = strstr(symbol, "_$$_");
        if (!split || split == symbol) goto fail;
        if (!xxd_append(&out, "unit ") || !pascal_lower(&out, symbol, (size_t)(split - symbol)) || !xxd_char(&out, ' ')) goto fail;
        body = split + 4;
    }
    if (body >= end || !pascal_function(&out, body, end) || out.failed) goto fail;
    return xxd_take(&out);
fail:
    xxd_dispose(&out);
    return NULL;
}
