/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* D ABI names, types, template arguments and relative backreferences. */
#include "xxdemangle_internal.h"
#include <inttypes.h>

typedef struct dlang_parser {
    const char *base, *p, *end;
    unsigned depth, work;
    const char *special;
} dlang_parser;

static int dlang_type(dlang_parser *, xxd_buffer *);
static int dlang_identifier(dlang_parser *, xxd_buffer *);
static int dlang_qualified(dlang_parser *, xxd_buffer *, int);
static int dlang_value(dlang_parser *, xxd_buffer *, char);

static int dlang_enter(dlang_parser *d)
{
    if (d->depth >= XXD_MAX_DEPTH || d->work >= 200000u) return 0;
    ++d->depth;
    ++d->work;
    return 1;
}

static int dlang_eat(dlang_parser *d, char c)
{
    if (d->p < d->end && *d->p == c) {
        ++d->p;
        return 1;
    }
    return 0;
}

static int dlang_number(dlang_parser *d, size_t *n)
{
    size_t value = 0;
    if (d->p == d->end || !xxd_digit(*d->p)) return 0;
    do {
        unsigned digit = (unsigned)(*d->p++ - '0');
        if (value > (SIZE_MAX - digit) / 10u) return 0;
        value = value * 10u + digit;
    } while (d->p < d->end && xxd_digit(*d->p));
    *n = value;
    return 1;
}

static int dlang_uint(xxd_buffer *b, size_t n)
{
    char text[32];
    snprintf(text, sizeof(text), "%" PRIu64, (uint64_t)n);
    return xxd_append(b, text);
}

static int dlang_ref(dlang_parser *d, const char **target)
{
    const char *start = d->p;
    size_t value = 0;
    if (!dlang_eat(d, 'Q')) return 0;
    while (d->p < d->end) {
        char c = *d->p++;
        unsigned digit;
        if (c >= 'A' && c <= 'Z') digit = (unsigned)(c - 'A');
        else if (c >= 'a' && c <= 'z') digit = (unsigned)(c - 'a');
        else return 0;
        if (value > (SIZE_MAX - digit) / 26u) return 0;
        value = value * 26u + digit;
        if (c >= 'a' && c <= 'z') {
            if (!value || value > (size_t)(start - d->base)) return 0;
            *target = start - value;
            return 1;
        }
    }
    return 0;
}

static int dlang_name_ahead(dlang_parser *d)
{
    if (d->p == d->end) return 0;
    if (xxd_digit(*d->p)) return 1;
    if (d->end - d->p >= 3 && d->p[0] == '_' && d->p[1] == '_' && (d->p[2] == 'T' || d->p[2] == 'U')) return 1;
    if (*d->p == 'Q') {
        dlang_parser probe = *d;
        const char *target;
        return dlang_ref(&probe, &target) && target < d->p && xxd_digit(*target);
    }
    return 0;
}

static int dlang_call(char c)
{
    return c && strchr("FUWVRY", c) != NULL;
}

static int dlang_modifiers(dlang_parser *d, xxd_buffer *b)
{
    unsigned count = 0;
    while (d->p < d->end) {
        const char *text;
        switch (*d->p) {
            case 'x':
                text = " const";
                ++d->p;
                break;
            case 'y':
                text = " immutable";
                ++d->p;
                break;
            case 'O':
                text = " shared";
                ++d->p;
                break;
            case 'N':
                if (d->end - d->p < 2 || d->p[1] != 'g') return 0;
                text = " inout";
                d->p += 2;
                break;
            default: return 1;
        }
        if (++count > XXD_MAX_DEPTH || !xxd_append(b, text)) return 0;
    }
    return 0;
}

static const char *dlang_attribute(char c)
{
    switch (c) {
        case 'a': return "pure ";
        case 'b': return "nothrow ";
        case 'c': return "ref ";
        case 'd': return "@property ";
        case 'e': return "@trusted ";
        case 'f': return "@safe ";
        case 'i': return "@nogc ";
        case 'j': return "return ";
        case 'l': return "scope ";
        case 'm': return "@live ";
        default: return NULL;
    }
}

static int dlang_arguments(dlang_parser *d, xxd_buffer *args, xxd_buffer *calling, xxd_buffer *attributes)
{
    unsigned count = 0;
    char call;
    if (d->p == d->end || !dlang_call(*d->p)) return 0;
    call = *d->p++;
    if (calling) {
        const char *text = call == 'U'   ? "extern(C) "
                           : call == 'W' ? "extern(Windows) "
                           : call == 'V' ? "extern(Pascal) "
                           : call == 'R' ? "extern(C++) "
                           : call == 'Y' ? "extern(Objective-C) "
                                         : "";
        if (!xxd_append(calling, text)) return 0;
    }
    while (d->end - d->p >= 2 && d->p[0] == 'N') {
        const char *text = dlang_attribute(d->p[1]);
        if (!text) break;
        d->p += 2;
        if (attributes && !xxd_append(attributes, text)) return 0;
    }
    if (!xxd_char(args, '(')) return 0;
    while (d->p < d->end) {
        char c = *d->p;
        if (c == 'Z' || c == 'X' || c == 'Y') {
            ++d->p;
            if (c != 'Z') {
                if (c == 'Y' && count && !xxd_append(args, ", ")) return 0;
                if (!xxd_append(args, "...")) return 0;
            }
            return xxd_char(args, ')');
        }
        if (count++ && !xxd_append(args, ", ")) return 0;
        if (dlang_eat(d, 'M') && !xxd_append(args, "scope ")) return 0;
        if (d->end - d->p >= 2 && d->p[0] == 'N' && d->p[1] == 'k') {
            d->p += 2;
            if (!xxd_append(args, "return ")) return 0;
        }
        if (d->p == d->end) return 0;
        switch (*d->p) {
            case 'I':
                ++d->p;
                if (!xxd_append(args, "in ")) return 0;
                if (dlang_eat(d, 'K') && !xxd_append(args, "ref ")) return 0;
                break;
            case 'J':
                ++d->p;
                if (!xxd_append(args, "out ")) return 0;
                break;
            case 'K':
                ++d->p;
                if (!xxd_append(args, "ref ")) return 0;
                break;
            case 'L':
                ++d->p;
                if (!xxd_append(args, "lazy ")) return 0;
                break;
            default: break;
        }
        if (!dlang_type(d, args)) return 0;
    }
    return 0;
}

static int dlang_function(dlang_parser *d, xxd_buffer *b, const char *kind)
{
    xxd_buffer args = {0}, call = {0}, attrs = {0}, result = {0};
    int ok = dlang_arguments(d, &args, &call, &attrs) && dlang_type(d, &result);
    if (ok) {
        ok = xxd_append_n(b, call.data, call.length) && xxd_append_n(b, result.data, result.length) && xxd_char(b, ' ') && xxd_append(b, kind) &&
             xxd_append_n(b, args.data, args.length);
        if (ok && attrs.length) {
            if (attrs.data[attrs.length - 1] == ' ') --attrs.length;
            ok = xxd_char(b, ' ') && xxd_append_n(b, attrs.data, attrs.length);
        }
    }
    xxd_dispose(&args);
    xxd_dispose(&call);
    xxd_dispose(&attrs);
    xxd_dispose(&result);
    return ok;
}

static const char *dlang_primitive(char c)
{
    switch (c) {
        case 'n': return "none";
        case 'v': return "void";
        case 'g': return "byte";
        case 'h': return "ubyte";
        case 's': return "short";
        case 't': return "ushort";
        case 'i': return "int";
        case 'k': return "uint";
        case 'l': return "long";
        case 'm': return "ulong";
        case 'f': return "float";
        case 'd': return "double";
        case 'e': return "real";
        case 'o': return "ifloat";
        case 'p': return "idouble";
        case 'j': return "ireal";
        case 'q': return "cfloat";
        case 'r': return "cdouble";
        case 'c': return "creal";
        case 'b': return "bool";
        case 'a': return "char";
        case 'u': return "wchar";
        case 'w': return "dchar";
        default: return NULL;
    }
}

static int dlang_type(dlang_parser *d, xxd_buffer *b)
{
    char c;
    const char *primitive;
    size_t n, i;
    int ok = 0;
    if (!dlang_enter(d)) return 0;
    if (d->p == d->end) goto done;
    c = *d->p++;
    primitive = dlang_primitive(c);
    if (primitive) {
        ok = xxd_append(b, primitive);
        goto done;
    }
    switch (c) {
        case 'O':
        case 'x':
        case 'y': ok = xxd_append(b, c == 'O' ? "shared(" : c == 'x' ? "const(" : "immutable(") && dlang_type(d, b) && xxd_char(b, ')'); break;
        case 'N':
            if (d->p == d->end || (*d->p != 'g' && *d->p != 'h')) break;
            c = *d->p++;
            ok = xxd_append(b, c == 'g' ? "inout(" : "__vector(") && dlang_type(d, b) && xxd_char(b, ')');
            break;
        case 'A': ok = dlang_type(d, b) && xxd_append(b, "[]"); break;
        case 'G': ok = dlang_number(d, &n) && dlang_type(d, b) && xxd_char(b, '[') && dlang_uint(b, n) && xxd_char(b, ']'); break;
        case 'H': {
            xxd_buffer key = {0};
            ok = dlang_type(d, &key) && dlang_type(d, b) && xxd_char(b, '[') && xxd_append_n(b, key.data, key.length) && xxd_char(b, ']');
            xxd_dispose(&key);
            break;
        }
        case 'P':
            if (d->p < d->end && dlang_call(*d->p)) ok = dlang_function(d, b, "function");
            else ok = dlang_type(d, b) && xxd_char(b, '*');
            break;
        case 'F':
        case 'U':
        case 'W':
        case 'V':
        case 'R':
        case 'Y':
            --d->p;
            ok = dlang_function(d, b, "function");
            break;
        case 'D': {
            xxd_buffer mods = {0};
            ok = dlang_modifiers(d, &mods) && dlang_function(d, b, "delegate") && xxd_append_n(b, mods.data, mods.length);
            xxd_dispose(&mods);
            break;
        }
        case 'C':
        case 'S':
        case 'E':
        case 'T': ok = dlang_qualified(d, b, 0); break;
        case 'z':
            if (dlang_eat(d, 'i')) ok = xxd_append(b, "cent");
            else if (dlang_eat(d, 'k')) ok = xxd_append(b, "ucent");
            break;
        case 'B':
            if (!dlang_number(d, &n) || n > XXDEMANGLE_MAX_INPUT || !xxd_append(b, "Tuple!(")) break;
            for (i = 0; i < n; ++i)
                if ((i && !xxd_append(b, ", ")) || !dlang_type(d, b)) goto done;
            ok = xxd_char(b, ')');
            break;
        case 'Q': {
            const char *start = --d->p, *target, *resume;
            if (!dlang_ref(d, &target)) break;
            resume = d->p;
            d->p = target;
            ok = dlang_type(d, b) && d->p <= start;
            d->p = resume;
            break;
        }
        default: break;
    }
done:
    --d->depth;
    return ok;
}

static int dlang_hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static int dlang_string_value(dlang_parser *d, xxd_buffer *b, char kind)
{
    size_t i, n;
    if (!dlang_number(d, &n) || !dlang_eat(d, '_') || n > (size_t)(d->end - d->p) / 2 || !xxd_char(b, '"')) return 0;
    for (i = 0; i < n; ++i) {
        int hi = dlang_hex(d->p[0]), lo = dlang_hex(d->p[1]), ch;
        char text[16];
        int ok;
        if (hi < 0 || lo < 0) return 0;
        ch = hi * 16 + lo;
        d->p += 2;
        if (ch == '\n') ok = xxd_append(b, "\\n");
        else if (ch == '\r') ok = xxd_append(b, "\\r");
        else if (ch == '\t') ok = xxd_append(b, "\\t");
        else if (ch == '"' || ch == '\\') ok = xxd_char(b, '\\') && xxd_char(b, (char)ch);
        else if (ch >= 32 && ch <= 126) ok = xxd_char(b, (char)ch);
        else {
            snprintf(text, sizeof(text), "\\x%02x", (unsigned)ch);
            ok = xxd_append(b, text);
        }
        if (!ok) return 0;
    }
    return xxd_char(b, '"') && (kind == 'a' || xxd_char(b, kind));
}

static int dlang_value(dlang_parser *d, xxd_buffer *b, char type)
{
    char c;
    size_t n, i;
    const char *start;
    int ok = 0;
    if (!dlang_enter(d)) return 0;
    if (d->p == d->end) goto done;
    c = *d->p++;
    if (c == 'n') {
        ok = xxd_append(b, "null");
        goto done;
    }
    if (c == 'N' || c == 'i' || xxd_digit(c)) {
        if (c == 'N' && !xxd_char(b, '-')) goto done;
        if (xxd_digit(c)) --d->p;
        start = d->p;
        if (!dlang_number(d, &n)) goto done;
        if (type == 'b') {
            if (n > 1 || c == 'N') goto done;
            ok = xxd_append(b, n ? "true" : "false");
        } else if (type == 'a' || type == 'u' || type == 'w') {
            char text[32];
            if (n > 0x10ffffu || c == 'N') goto done;
            if (type == 'a' && n >= 32 && n < 127) {
                ok = xxd_char(b, '\'');
                if (ok && (n == '\'' || n == '\\')) ok = xxd_char(b, '\\');
                ok = ok && xxd_char(b, (char)n) && xxd_char(b, '\'');
            } else {
                snprintf(text, sizeof(text), type == 'a' ? "'\\x%02x'" : type == 'u' ? "'\\u%04x'" : "'\\U%08x'", (unsigned)n);
                ok = xxd_append(b, text);
            }
        } else {
            ok = xxd_append_n(b, start, (size_t)(d->p - start));
            if (ok && (type == 'h' || type == 't' || type == 'k' || type == 'm')) ok = xxd_char(b, 'u');
            if (ok && (type == 'l' || type == 'm')) ok = xxd_char(b, 'L');
        }
        goto done;
    }
    if (c == 'a' || c == 'w' || c == 'd') {
        ok = dlang_string_value(d, b, c);
        goto done;
    }
    if (c == 'A') {
        if (!dlang_number(d, &n) || n > XXDEMANGLE_MAX_INPUT || !xxd_char(b, '[')) goto done;
        for (i = 0; i < n; ++i) {
            if ((i && !xxd_append(b, ", ")) || !dlang_value(d, b, 0)) goto done;
            if (type == 'H' && (!xxd_char(b, ':') || !dlang_value(d, b, 0))) goto done;
        }
        ok = xxd_char(b, ']');
    }
done:
    --d->depth;
    return ok;
}

static int dlang_template(dlang_parser *d, xxd_buffer *b)
{
    unsigned count = 0;
    if (d->end - d->p < 3 || d->p[0] != '_' || d->p[1] != '_' || (d->p[2] != 'T' && d->p[2] != 'U')) return 0;
    d->p += 3;
    if (!dlang_identifier(d, b) || !xxd_append(b, "!(")) return 0;
    while (d->p < d->end && *d->p != 'Z') {
        char c, type;
        size_t n;
        if (count++ && !xxd_append(b, ", ")) return 0;
        dlang_eat(d, 'H');
        if (d->p == d->end) return 0;
        c = *d->p++;
        if (c == 'T') {
            if (!dlang_type(d, b)) return 0;
        } else if (c == 'V') {
            xxd_buffer discarded = {0};
            int ok;
            if (d->p == d->end) return 0;
            type = *d->p;
            if (type == 'Q') {
                dlang_parser probe = *d;
                const char *target;
                if (!dlang_ref(&probe, &target)) return 0;
                type = *target;
            }
            ok = dlang_type(d, &discarded);
            xxd_dispose(&discarded);
            if (!ok || !dlang_value(d, b, type)) return 0;
        } else if (c == 'X') {
            if (!dlang_number(d, &n) || n > (size_t)(d->end - d->p) || !xxd_append_n(b, d->p, n)) return 0;
            d->p += n;
        } else if (c == 'S') {
            if (d->end - d->p >= 2 && d->p[0] == '_' && d->p[1] == 'D') {
                xxd_buffer discarded = {0};
                int ok;
                d->p += 2;
                ok = dlang_qualified(d, b, 1) && dlang_type(d, &discarded);
                xxd_dispose(&discarded);
                if (!ok) return 0;
            } else if (!dlang_qualified(d, b, 0)) return 0;
        } else return 0;
    }
    return dlang_eat(d, 'Z') && xxd_char(b, ')');
}

static int dlang_identifier(dlang_parser *d, xxd_buffer *b)
{
    const char *name;
    size_t n;
    int ok = 0;
    if (!dlang_enter(d)) return 0;
    if (d->p == d->end) goto done;
    if (*d->p == 'Q') {
        const char *start = d->p, *target, *resume;
        if (!dlang_ref(d, &target) || !xxd_digit(*target)) goto done;
        resume = d->p;
        d->p = target;
        ok = dlang_identifier(d, b) && d->p <= start;
        d->p = resume;
        goto done;
    }
    if (*d->p == '_') {
        ok = dlang_template(d, b);
        goto done;
    }
    if (!dlang_number(d, &n) || !n || n > (size_t)(d->end - d->p)) goto done;
    name = d->p;
    if (n >= 3 && name[0] == '_' && name[1] == '_' && (name[2] == 'T' || name[2] == 'U')) {
        const char *end = d->end;
        d->end = name + n;
        ok = dlang_template(d, b) && d->p == d->end;
        d->end = end;
        goto done;
    }
    d->p += n;
    if (n == 6 && !memcmp(name, "__ctor", 6)) ok = xxd_append(b, "this");
    else if (n == 6 && !memcmp(name, "__dtor", 6)) ok = xxd_append(b, "~this");
    else if (d->p < d->end && *d->p == 'Z') {
        const char *special = n == 6 && !memcmp(name, "__init", 6)           ? "initializer for "
                              : n == 6 && !memcmp(name, "__vtbl", 6)         ? "vtable for "
                              : n == 7 && !memcmp(name, "__Class", 7)        ? "ClassInfo for "
                              : n == 11 && !memcmp(name, "__Interface", 11)  ? "Interface for "
                              : n == 12 && !memcmp(name, "__ModuleInfo", 12) ? "ModuleInfo for "
                                                                             : NULL;
        if (special) {
            d->special = special;
            ok = 1;
        } else ok = xxd_append_n(b, name, n);
    } else ok = xxd_append_n(b, name, n);
done:
    --d->depth;
    return ok;
}

static int dlang_qualified(dlang_parser *d, xxd_buffer *b, int functions)
{
    unsigned count = 0;
    if (!dlang_enter(d)) return 0;
    while (dlang_name_ahead(d)) {
        xxd_buffer name = {0};
        int ok;
        while (d->p < d->end && *d->p == '0') ++d->p;
        ok = dlang_identifier(d, &name);
        if (ok && name.length) ok = (!count || xxd_char(b, '.')) && xxd_append_n(b, name.data, name.length);
        xxd_dispose(&name);
        if (!ok) {
            --d->depth;
            return 0;
        }
        ++count;
        if (functions && d->p < d->end && (*d->p == 'M' || dlang_call(*d->p))) {
            xxd_buffer mods = {0};
            if (dlang_eat(d, 'M')) ok = dlang_modifiers(d, &mods);
            if (ok) ok = dlang_arguments(d, b, NULL, NULL) && xxd_append_n(b, mods.data, mods.length);
            xxd_dispose(&mods);
            if (!ok) {
                --d->depth;
                return 0;
            }
        }
    }
    --d->depth;
    return count != 0;
}

char *xxd_dlang(const char *symbol)
{
    dlang_parser d = {0};
    xxd_buffer out = {0}, discarded = {0};
    int ok;
    if (!strcmp(symbol, "_Dmain")) return xxd_strdup("D main");
    if (!xxd_starts(symbol, "_D")) return NULL;
    d.base = symbol;
    d.p = symbol + 2;
    d.end = symbol + strlen(symbol);
    ok = dlang_qualified(&d, &out, 1) && (dlang_eat(&d, 'Z') || dlang_type(&d, &discarded)) && d.p == d.end;
    xxd_dispose(&discarded);
    if (ok && d.special) {
        xxd_buffer special = {0};
        ok = xxd_append(&special, d.special) && xxd_append_n(&special, out.data, out.length);
        xxd_dispose(&out);
        out = special;
    }
    if (!ok || !out.length) {
        xxd_dispose(&out);
        return NULL;
    }
    return xxd_take(&out);
}
