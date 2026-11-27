/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* MIT licensed. See LICENSE. Language encodings follow the families exposed
 * by XDemangle; this file does not depend on Qt or compiler demangler APIs. */
#include "xxdemangle_internal.h"

static int hex_digit(char ch)
{
    if (xxd_digit(ch)) return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int append_utf8(xxd_buffer *out, uint32_t cp)
{
    char bytes[4];
    size_t n;
    if (!cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return 0;
    if (cp < 0x80) {
        bytes[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        bytes[0] = (char)(0xc0 | (cp >> 6));
        bytes[1] = (char)(0x80 | (cp & 63));
        n = 2;
    } else if (cp < 0x10000) {
        bytes[0] = (char)(0xe0 | (cp >> 12));
        bytes[1] = (char)(0x80 | ((cp >> 6) & 63));
        bytes[2] = (char)(0x80 | (cp & 63));
        n = 3;
    } else {
        bytes[0] = (char)(0xf0 | (cp >> 18));
        bytes[1] = (char)(0x80 | ((cp >> 12) & 63));
        bytes[2] = (char)(0x80 | ((cp >> 6) & 63));
        bytes[3] = (char)(0x80 | (cp & 63));
        n = 4;
    }
    return xxd_append_n(out, bytes, n);
}

char *xxd_haskell(const char *symbol)
{
    static const char lower_codes[] = "zabcdeghilmnpqrstuv";
    static const char lower_chars[] = "z&|^$=>#.<-!+'\\/*_%";
    static const char upper_codes[] = "LRMNCZ";
    static const char upper_chars[] = "()[]:Z";
    const char *p = symbol, *code;
    xxd_buffer out = {0};
    while (*p) {
        char prefix = *p++;
        if (prefix != 'z' && prefix != 'Z') {
            xxd_char(&out, prefix);
            continue;
        }
        if (!*p) goto fail;
        if (xxd_digit(*p)) {
            uint32_t value = 0;
            if (prefix == 'Z') {
                while (xxd_digit(*p)) {
                    if (value > 4096) goto fail;
                    value = value * 10 + (unsigned)(*p++ - '0');
                }
                if (value > 4096 || (*p != 'T' && *p != 'H')) goto fail;
                if (*p == 'H') {
                    xxd_append(&out, value == 1 ? "(# #" : "(#");
                    if (value != 1) {
                        uint32_t i;
                        for (i = 1; i < value; ++i) xxd_char(&out, ',');
                        xxd_char(&out, '#');
                    }
                } else {
                    uint32_t i;
                    xxd_char(&out, '(');
                    for (i = 1; i < value; ++i) xxd_char(&out, ',');
                }
                xxd_char(&out, ')');
                ++p;
            } else {
                int digit;
                while ((digit = hex_digit(*p)) >= 0) {
                    if (value > 0x10ffffu / 16) goto fail;
                    value = value * 16 + (unsigned)digit;
                    ++p;
                }
                if (*p++ != 'U' || !append_utf8(&out, value)) goto fail;
            }
        } else {
            code = strchr(prefix == 'z' ? lower_codes : upper_codes, *p++);
            if (!code) goto fail;
            xxd_char(&out, prefix == 'z' ? lower_chars[code - lower_codes] : upper_chars[code - upper_codes]);
        }
    }
    return xxd_take(&out);
fail:
    xxd_dispose(&out);
    return NULL;
}

char *xxd_ocaml(const char *symbol)
{
    const char *p, *tail;
    xxd_buffer decoded = {0}, out = {0};
    size_t i;
    if (!xxd_starts(symbol, "caml") || !symbol[4]) return NULL;
    p = symbol + 4;
    while (*p) {
        if (*p == '$') {
            int hi, lo;
            if (!p[1] || !p[2]) goto fail;
            hi = hex_digit(p[1]);
            lo = hex_digit(p[2]);
            if (hi < 0 || lo < 0 || !append_utf8(&decoded, (unsigned)(hi * 16 + lo))) goto fail;
            p += 3;
        } else xxd_char(&decoded, *p++);
    }
    if (decoded.failed || !decoded.data) goto fail;
    tail = strrchr(decoded.data, '_');
    if (tail && tail[1]) {
        for (p = tail + 1; xxd_digit(*p); ++p) {
        }
        if (!*p) decoded.length = (size_t)(tail - decoded.data);
    }
    for (i = 0; i < decoded.length; ++i) {
        if (decoded.data[i] == '_' && i + 1 < decoded.length && decoded.data[i + 1] == '_') {
            xxd_char(&out, '.');
            ++i;
        } else xxd_char(&out, decoded.data[i]);
    }
    xxd_dispose(&decoded);
    return xxd_take(&out);
fail:
    xxd_dispose(&decoded);
    xxd_dispose(&out);
    return NULL;
}

char *xxd_go(const char *symbol)
{
    const char *p = symbol;
    xxd_buffer out = {0};
    while (*p) {
        if (xxd_starts(p, "\xc2\xb7")) {
            xxd_char(&out, '.');
            p += 2;
        } else if (xxd_starts(p, "\xe2\x88\x95")) {
            xxd_char(&out, '/');
            p += 3;
        } else if (*p == '%') {
            int hi, lo;
            if (!p[1] || !p[2]) goto fail;
            hi = hex_digit(p[1]);
            lo = hex_digit(p[2]);
            if (hi < 0 || lo < 0 || !(hi * 16 + lo)) goto fail;
            xxd_char(&out, (char)(hi * 16 + lo));
            p += 3;
        } else xxd_char(&out, *p++);
    }
    return xxd_take(&out);
fail:
    xxd_dispose(&out);
    return NULL;
}

static int ada_lower(char ch)
{
    return ch >= 'a' && ch <= 'z';
}

char *xxd_gnat(const char *symbol)
{
    static const char *const operators[][2] = {{"Oabs", "abs"},  {"Oand", "and"},    {"Omod", "mod"},  {"Onot", "not"}, {"Oor", "or"},
                                               {"Orem", "rem"},  {"Oxor", "xor"},    {"Oeq", "="},     {"One", "/="},   {"Olt", "<"},
                                               {"Ole", "<="},    {"Ogt", ">"},       {"Oge", ">="},    {"Oadd", "+"},   {"Osubtract", "-"},
                                               {"Oconcat", "&"}, {"Omultiply", "*"}, {"Odivide", "/"}, {"Oexpon", "**"}};
    static const char *const special[][2] = {
        {"_elabb", "'Elab_Body"}, {"_elabs", "'Elab_Spec"}, {"_size", "'Size"}, {"_alignment", "'Alignment"}, {"_assign", ".\":=\""}};
    const char *p = xxd_starts(symbol, "_ada_") ? symbol + 5 : symbol;
    xxd_buffer out = {0};
    size_t i;
    if (!ada_lower(*p)) return NULL;
    for (;;) {
        if (ada_lower(*p)) {
            do {
                xxd_char(&out, *p++);
            } while (ada_lower(*p) || xxd_digit(*p) || (*p == '_' && (ada_lower(p[1]) || xxd_digit(p[1]))));
        } else if (*p == 'O') {
            for (i = 0; i < sizeof(operators) / sizeof(operators[0]); ++i) {
                if (xxd_starts(p, operators[i][0])) {
                    p += strlen(operators[i][0]);
                    xxd_char(&out, '"');
                    xxd_append(&out, operators[i][1]);
                    xxd_char(&out, '"');
                    break;
                }
            }
            if (i == sizeof(operators) / sizeof(operators[0])) goto fail;
        } else goto fail;
        if (!strcmp(p, "TKB") || !strcmp(p, "P") || !strcmp(p, "N")) break;
        if (xxd_starts(p, "TK__")) {
            p += 4;
            xxd_char(&out, '.');
            continue;
        }
        if (*p == 'X') {
            ++p;
            while (*p == 'n' || *p == 'b') ++p;
        }
        if (*p == 'S' && p[1] && (!p[2] || p[2] == '_')) {
            const char *name = p[1] == 'R' ? "'Read" : p[1] == 'W' ? "'Write" : p[1] == 'I' ? "'Input" : p[1] == 'O' ? "'Output" : NULL;
            if (!name) goto fail;
            xxd_append(&out, name);
            p += 2;
        }
        if (!strcmp(p, "DF") || !strcmp(p, "DA")) {
            xxd_append(&out, p[1] == 'F' ? ".Finalize" : ".Adjust");
            break;
        }
        if (xxd_starts(p, "__")) {
            p += 2;
            if (xxd_digit(*p)) {
                do {
                    ++p;
                } while (xxd_digit(*p) || (*p == '_' && xxd_digit(p[1])));
                if (*p == 'X') {
                    ++p;
                    while (*p == 'n' || *p == 'b') ++p;
                }
            } else if (*p == '_') {
                for (i = 0; i < sizeof(special) / sizeof(special[0]); ++i) {
                    if (!strcmp(p, special[i][0])) {
                        xxd_append(&out, special[i][1]);
                        break;
                    }
                }
                if (i == sizeof(special) / sizeof(special[0])) goto fail;
                break;
            } else {
                xxd_char(&out, '.');
                continue;
            }
        } else if (*p == '_' && (p[1] == 'B' || p[1] == 'E')) {
            p += 2;
            while (xxd_digit(*p)) ++p;
            if (strcmp(p, "s")) goto fail;
            break;
        }
        if (*p == '.' && xxd_digit(p[1])) {
            ++p;
            while (xxd_digit(*p)) ++p;
        }
        if (!*p) break;
        goto fail;
    }
    return xxd_take(&out);
fail:
    xxd_dispose(&out);
    return NULL;
}
