/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Rust legacy and v0 mangling, implemented without a compiler runtime. */
#include "xxdemangle_internal.h"
#include <inttypes.h>

typedef struct rust_parser {
    const char *base, *p, *end;
    unsigned depth, work, lifetimes;
} rust_parser;

static int rust_path(rust_parser *, xxd_buffer *, int);
static int rust_type(rust_parser *, xxd_buffer *);
static int rust_const(rust_parser *, xxd_buffer *);
static int rust_pattern(rust_parser *, xxd_buffer *);
static int rust_hex(char);

static int rust_enter(rust_parser *r)
{
    if (r->depth >= XXD_MAX_DEPTH || r->work >= 200000u) return 0;
    ++r->depth;
    ++r->work;
    return 1;
}

static int rust_eat(rust_parser *r, char c)
{
    if (r->p < r->end && *r->p == c) {
        ++r->p;
        return 1;
    }
    return 0;
}

static int rust_decimal(rust_parser *r, size_t *value)
{
    size_t n = 0;
    if (r->p == r->end || !xxd_digit(*r->p)) return 0;
    if (*r->p == '0') {
        ++r->p;
        *value = 0;
        return 1;
    }
    do {
        unsigned d = (unsigned)(*r->p++ - '0');
        if (n > (SIZE_MAX - d) / 10u) return 0;
        n = n * 10u + d;
    } while (r->p < r->end && xxd_digit(*r->p));
    *value = n;
    return 1;
}

static int rust_number(rust_parser *r, uint64_t *value)
{
    uint64_t n = 0;
    if (rust_eat(r, '_')) {
        *value = 0;
        return 1;
    }
    while (r->p < r->end && *r->p != '_') {
        unsigned d;
        char c = *r->p++;
        if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'z') d = (unsigned)(c - 'a') + 10;
        else if (c >= 'A' && c <= 'Z') d = (unsigned)(c - 'A') + 36;
        else return 0;
        if (n > (UINT64_MAX - d) / 62u) return 0;
        n = n * 62u + d;
    }
    if (!rust_eat(r, '_') || n == UINT64_MAX) return 0;
    *value = n + 1;
    return 1;
}

static int rust_disambiguator(rust_parser *r, uint64_t *value)
{
    *value = 0;
    if (!rust_eat(r, 's')) return 1;
    if (!rust_number(r, value) || *value == UINT64_MAX) return 0;
    ++*value;
    return 1;
}

static int rust_uint(xxd_buffer *b, uint64_t n)
{
    char text[32];
    snprintf(text, sizeof(text), "%" PRIu64, n);
    return xxd_append(b, text);
}

/* Rust's punycode identifier uses '_' instead of the RFC 3492 delimiter. */
static int rust_punycode(xxd_buffer *b, const char *p, size_t length)
{
    size_t ascii = 0, pos = 0, count = 0, k;
    uint32_t *points;
    uint64_t index = 0, cp = 128, bias = 72;
    int first = 1, ok = 0;
    for (k = 0; k < length; ++k)
        if (p[k] == '_') {
            ascii = k;
            pos = k + 1;
        }
    if (pos == length || length > XXDEMANGLE_MAX_INPUT) return 0;
    points = (uint32_t *)malloc((length + 1) * sizeof(*points));
    if (!points) return 0;
    for (k = 0; k < ascii; ++k) points[count++] = (unsigned char)p[k];
    while (pos < length) {
        uint64_t old = index, weight = 1, delta, kk, threshold;
        for (kk = 36;; kk += 36) {
            unsigned d;
            char c;
            threshold = kk <= bias ? 1 : kk >= bias + 26 ? 26 : kk - bias;
            if (pos == length) goto done;
            c = p[pos++];
            if (c >= 'a' && c <= 'z') d = (unsigned)(c - 'a');
            else if (c >= '0' && c <= '9') d = (unsigned)(c - '0') + 26;
            else goto done;
            if (d > (UINT64_MAX - index) / weight) goto done;
            index += d * weight;
            if (d < threshold) break;
            if (weight > UINT64_MAX / (36 - threshold)) goto done;
            weight *= 36 - threshold;
        }
        delta = (index - old) / (first ? 700u : 2u);
        first = 0;
        delta += delta / (count + 1);
        bias = 0;
        while (delta > 455u) {
            delta /= 35u;
            bias += 36;
        }
        bias += 36u * delta / (delta + 38u);
        if (cp > 0x10ffffu || index / (count + 1) > 0x10ffffu - cp) goto done;
        cp += index / (count + 1);
        index %= count + 1;
        if ((cp >= 0xd800u && cp <= 0xdfffu) || cp < 128u || count >= length) goto done;
        memmove(points + index + 1, points + index, (count - (size_t)index) * sizeof(*points));
        points[index] = (uint32_t)cp;
        ++count;
        ++index;
    }
    for (k = 0; k < count; ++k)
        if (!xxd_append_utf8(b, points[k])) goto done;
    ok = 1;
done:
    free(points);
    return ok;
}

static int rust_identifier(rust_parser *r, xxd_buffer *b)
{
    size_t n, i;
    const char *name;
    int puny = rust_eat(r, 'u');
    if (!rust_decimal(r, &n)) return 0;
    rust_eat(r, '_');
    if (n > (size_t)(r->end - r->p)) return 0;
    name = r->p;
    r->p += n;
    for (i = 0; i < n; ++i)
        if (!xxd_alpha(name[i]) && !xxd_digit(name[i]) && name[i] != '_') return 0;
    return puny ? rust_punycode(b, name, n) : xxd_append_n(b, name, n);
}

static int rust_lifetime(rust_parser *r, xxd_buffer *b, uint64_t n)
{
    if (!xxd_char(b, '\'')) return 0;
    if (!n) return xxd_char(b, '_');
    if (n > r->lifetimes) return 0;
    n = r->lifetimes - n;
    if (n < 26) return xxd_char(b, (char)('a' + n));
    return xxd_char(b, '_') && rust_uint(b, n);
}

static int rust_binder(rust_parser *r, xxd_buffer *b)
{
    uint64_t n, i;
    if (!rust_eat(r, 'G')) return 1;
    if (!rust_number(r, &n) || n >= XXD_MAX_DEPTH || r->lifetimes + n + 1 > XXD_MAX_DEPTH) return 0;
    ++n;
    if (!xxd_append(b, "for<")) return 0;
    for (i = 0; i < n; ++i) {
        if (i && !xxd_append(b, ", ")) return 0;
        ++r->lifetimes;
        if (!rust_lifetime(r, b, 1)) return 0;
    }
    return xxd_append(b, "> ");
}

static int rust_arg(rust_parser *r, xxd_buffer *b)
{
    uint64_t n;
    if (rust_eat(r, 'L')) return rust_number(r, &n) && rust_lifetime(r, b, n);
    if (rust_eat(r, 'K')) return rust_const(r, b);
    return rust_type(r, b);
}

static int rust_backref(rust_parser *r, xxd_buffer *b, const char *start, int kind, int value)
{
    const char *resume;
    uint64_t offset;
    int ok;
    if (!rust_number(r, &offset) || offset >= (uint64_t)(start - r->base)) return 0;
    resume = r->p;
    r->p = r->base + (size_t)offset;
    ok = kind == 0 ? rust_path(r, b, value) : kind == 1 ? rust_type(r, b) : rust_const(r, b);
    if (r->p > start) ok = 0;
    r->p = resume;
    return ok;
}

static int rust_const(rust_parser *r, xxd_buffer *b)
{
    const char *start = r->p, *hex;
    uint64_t n = 0;
    size_t length;
    char tag, text[40];
    int ok = 0, negative = 0;
    if (!rust_enter(r)) return 0;
    if (r->p == r->end) goto done;
    tag = *r->p++;
    if (tag == 'B') {
        ok = rust_backref(r, b, start, 2, 0);
        goto done;
    }
    if (tag == 'p') {
        ok = xxd_char(b, '_');
        goto done;
    }
    if (tag == 'e') {
        unsigned char byte = 0;
        int half = 0;
        if (!xxd_append(b, "{*\"")) goto done;
        while (r->p < r->end && *r->p != '_') {
            int h = rust_hex(*r->p++);
            char escaped[5];
            if (h < 0) goto done;
            if (!half) {
                byte = (unsigned char)(h << 4);
                half = 1;
                continue;
            }
            byte = (unsigned char)(byte | (unsigned char)h);
            half = 0;
            if (byte == '\\' || byte == '"') {
                if (!xxd_char(b, '\\') || !xxd_char(b, (char)byte)) goto done;
            } else if (byte >= 32 && byte <= 126) {
                if (!xxd_char(b, (char)byte)) goto done;
            } else {
                snprintf(escaped, sizeof(escaped), "\\x%02x", (unsigned)byte);
                if (!xxd_append(b, escaped)) goto done;
            }
        }
        ok = !half && rust_eat(r, '_') && xxd_append(b, "\"}");
        goto done;
    }
    if (!strchr("htmyoj aslxnibc", tag) || tag == ' ') goto done;
    if (strchr("aslxni", tag)) negative = rust_eat(r, 'n');
    hex = r->p;
    while (r->p < r->end && ((*r->p >= '0' && *r->p <= '9') || (*r->p >= 'a' && *r->p <= 'f'))) {
        char c = *r->p++;
        if ((size_t)(r->p - hex) <= 16) n = n * 16u + (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    length = (size_t)(r->p - hex);
    if (!length || !rust_eat(r, '_')) goto done;
    if (tag == 'b') {
        if (length != 1 || n > 1) goto done;
        ok = xxd_append(b, n ? "true" : "false");
    } else if (tag == 'c') {
        if (length > 6 || n > 0x10ffffu || (n >= 0xd800u && n <= 0xdfffu)) goto done;
        if (!xxd_char(b, '\'')) goto done;
        if (n == '\n') ok = xxd_append(b, "\\n");
        else if (n == '\r') ok = xxd_append(b, "\\r");
        else if (n == '\t') ok = xxd_append(b, "\\t");
        else if (n == '\'' || n == '\\') ok = xxd_char(b, '\\') && xxd_char(b, (char)n);
        else if (n >= 32 && n <= 126) ok = xxd_char(b, (char)n);
        else {
            snprintf(text, sizeof(text), "\\u{%" PRIx64 "}", n);
            ok = xxd_append(b, text);
        }
        ok = ok && xxd_char(b, '\'');
    } else {
        if (negative && !xxd_char(b, '-')) goto done;
        ok = length <= 16 ? rust_uint(b, n) : xxd_append(b, "0x") && xxd_append_n(b, hex, length);
    }
done:
    --r->depth;
    return ok;
}

static const char *rust_primitive(char tag)
{
    switch (tag) {
        case 'b': return "bool";
        case 'c': return "char";
        case 'e': return "str";
        case 'u': return "()";
        case 'a': return "i8";
        case 's': return "i16";
        case 'l': return "i32";
        case 'x': return "i64";
        case 'n': return "i128";
        case 'i': return "isize";
        case 'h': return "u8";
        case 't': return "u16";
        case 'm': return "u32";
        case 'y': return "u64";
        case 'o': return "u128";
        case 'j': return "usize";
        case 'f': return "f32";
        case 'd': return "f64";
        case 'z': return "!";
        case 'p': return "_";
        case 'v': return "...";
        default: return NULL;
    }
}

static int rust_pattern(rust_parser *r, xxd_buffer *b)
{
    char tag;
    if (r->p == r->end) return 0;
    tag = *r->p++;
    if (tag == 'R' || tag == 'O') return rust_const(r, b) && xxd_append(b, tag == 'R' ? "..=" : "..") && rust_const(r, b);
    --r->p;
    return rust_const(r, b);
}

static int rust_type(rust_parser *r, xxd_buffer *b)
{
    const char *start = r->p, *primitive;
    char tag;
    uint64_t n;
    unsigned count = 0, old_lifetimes = r->lifetimes;
    int ok = 0;
    if (!rust_enter(r)) return 0;
    if (r->p == r->end) goto done;
    tag = *r->p++;
    primitive = rust_primitive(tag);
    if (primitive) {
        ok = xxd_append(b, primitive);
        goto done;
    }
    switch (tag) {
        case 'B': ok = rust_backref(r, b, start, 1, 0); break;
        case 'R':
        case 'Q':
            if (!xxd_char(b, '&')) break;
            if (rust_eat(r, 'L')) {
                if (!rust_number(r, &n)) break;
                if (n && (!rust_lifetime(r, b, n) || !xxd_char(b, ' '))) break;
            }
            ok = (tag == 'R' || xxd_append(b, "mut ")) && rust_type(r, b);
            break;
        case 'P':
        case 'O': ok = xxd_append(b, tag == 'P' ? "*const " : "*mut ") && rust_type(r, b); break;
        case 'A':
        case 'S':
            ok = xxd_char(b, '[') && rust_type(r, b);
            if (ok && tag == 'A') ok = xxd_append(b, "; ") && rust_const(r, b);
            ok = ok && xxd_char(b, ']');
            break;
        case 'T':
            if (!xxd_char(b, '(')) break;
            while (r->p < r->end && *r->p != 'E') {
                if ((count++ && !xxd_append(b, ", ")) || !rust_type(r, b)) goto done;
            }
            ok = rust_eat(r, 'E') && (count != 1 || xxd_char(b, ',')) && xxd_char(b, ')');
            break;
        case 'F':
            if (!rust_binder(r, b)) break;
            if (rust_eat(r, 'U') && !xxd_append(b, "unsafe ")) break;
            if (rust_eat(r, 'K')) {
                xxd_buffer abi = {0};
                if (rust_eat(r, 'C')) ok = xxd_char(&abi, 'C');
                else ok = rust_identifier(r, &abi);
                if (ok) {
                    size_t i;
                    for (i = 0; i < abi.length; ++i)
                        if (abi.data[i] == '_') abi.data[i] = '-';
                    ok = xxd_append(b, "extern \"") && xxd_append_n(b, abi.data, abi.length) && xxd_append(b, "\" ");
                }
                xxd_dispose(&abi);
                if (!ok) break;
            }
            ok = 0;
            if (!xxd_append(b, "fn(")) break;
            while (r->p < r->end && *r->p != 'E') {
                if ((count++ && !xxd_append(b, ", ")) || !rust_type(r, b)) goto done;
            }
            if (!rust_eat(r, 'E') || !xxd_char(b, ')')) break;
            ok = rust_eat(r, 'u') || (xxd_append(b, " -> ") && rust_type(r, b));
            break;
        case 'w': ok = xxd_append(b, "#[splat] ") && rust_type(r, b); break;
        case 'W': {
            xxd_buffer type = {0}, pattern = {0};
            ok = rust_type(r, &type) && rust_pattern(r, &pattern) && xxd_append_n(b, type.data, type.length) && xxd_append(b, " is ") &&
                 xxd_append_n(b, pattern.data, pattern.length);
            xxd_dispose(&type);
            xxd_dispose(&pattern);
            break;
        }
        case 'D':
            if (!xxd_append(b, "dyn ") || !rust_binder(r, b)) break;
            while (r->p < r->end && *r->p != 'E') {
                size_t before;
                int open;
                if (count++ && !xxd_append(b, " + ")) goto done;
                before = b->length;
                if (!rust_path(r, b, 0)) goto done;
                open = b->length > before && b->data[b->length - 1] == '>';
                while (rust_eat(r, 'p')) {
                    if (open) {
                        --b->length;
                        b->data[b->length] = 0;
                    }
                    if (!xxd_append(b, open ? ", " : "<") || !rust_identifier(r, b) || !xxd_append(b, " = ") || !rust_type(r, b) || !xxd_char(b, '>')) goto done;
                    open = 1;
                }
            }
            if (!count || !rust_eat(r, 'E') || !rust_eat(r, 'L') || !rust_number(r, &n)) break;
            ok = !n || (xxd_append(b, " + ") && rust_lifetime(r, b, n));
            break;
        default:
            --r->p;
            ok = rust_path(r, b, 0);
            break;
    }
done:
    r->lifetimes = old_lifetimes;
    --r->depth;
    return ok;
}

static int rust_path(rust_parser *r, xxd_buffer *b, int value)
{
    const char *start = r->p;
    char tag, ns;
    uint64_t dis = 0;
    unsigned count = 0;
    int ok = 0;
    if (!rust_enter(r)) return 0;
    if (r->p == r->end) goto done;
    tag = *r->p++;
    switch (tag) {
        case 'C': ok = rust_disambiguator(r, &dis) && rust_identifier(r, b); break;
        case 'N': {
            xxd_buffer name = {0};
            if (r->p == r->end || !xxd_alpha(*r->p)) break;
            ns = *r->p++;
            ok = rust_path(r, b, value) && rust_disambiguator(r, &dis) && rust_identifier(r, &name);
            if (ok && ns >= 'A' && ns <= 'Z') {
                ok = xxd_append(b, "::{") && (ns == 'C' ? xxd_append(b, "closure") : ns == 'S' ? xxd_append(b, "shim") : xxd_char(b, ns));
                if (ok && name.length) ok = xxd_char(b, ':') && xxd_append_n(b, name.data, name.length);
                ok = ok && xxd_char(b, '#') && rust_uint(b, dis) && xxd_char(b, '}');
            } else if (ok && name.length) ok = xxd_append(b, "::") && xxd_append_n(b, name.data, name.length);
            xxd_dispose(&name);
            break;
        }
        case 'I':
            if (!rust_path(r, b, value) || (value && !xxd_append(b, "::")) || !xxd_char(b, '<')) break;
            while (r->p < r->end && *r->p != 'E') {
                if ((count++ && !xxd_append(b, ", ")) || !rust_arg(r, b)) goto done;
            }
            ok = rust_eat(r, 'E') && xxd_char(b, '>');
            break;
        case 'M':
        case 'X': {
            xxd_buffer skipped = {0};
            ok = rust_disambiguator(r, &dis) && rust_path(r, &skipped, value);
            xxd_dispose(&skipped);
            if (!ok) break;
            ok = xxd_char(b, '<') && rust_type(r, b);
            if (ok && tag == 'X') ok = xxd_append(b, " as ") && rust_path(r, b, 0);
            ok = ok && xxd_char(b, '>');
            break;
        }
        case 'Y': ok = xxd_char(b, '<') && rust_type(r, b) && xxd_append(b, " as ") && rust_path(r, b, 0) && xxd_char(b, '>'); break;
        case 'B': ok = rust_backref(r, b, start, 0, value); break;
        default: break;
    }
done:
    --r->depth;
    return ok;
}

static int rust_hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int rust_legacy_name(xxd_buffer *b, const char *p, size_t length)
{
    const char *end = p + length;
    if (length > 1 && p[0] == '_' && p[1] == '$') ++p;
    while (p < end) {
        if (*p == '$') {
            const char *close = (const char *)memchr(p + 1, '$', (size_t)(end - p - 1));
            size_t n;
            const char *replacement = NULL;
            if (!close) return 0;
            n = (size_t)(close - p - 1);
            if (n == 1 && p[1] == 'C') replacement = ",";
            else if (n == 2) {
                if (!memcmp(p + 1, "SP", 2)) replacement = "@";
                else if (!memcmp(p + 1, "BP", 2)) replacement = "*";
                else if (!memcmp(p + 1, "RF", 2)) replacement = "&";
                else if (!memcmp(p + 1, "LT", 2)) replacement = "<";
                else if (!memcmp(p + 1, "GT", 2)) replacement = ">";
                else if (!memcmp(p + 1, "LP", 2)) replacement = "(";
                else if (!memcmp(p + 1, "RP", 2)) replacement = ")";
            }
            if (replacement) {
                if (!xxd_append(b, replacement)) return 0;
            } else if (n >= 2 && n <= 7 && p[1] == 'u') {
                uint32_t cp = 0;
                size_t i;
                for (i = 2; i <= n; ++i) {
                    int h = rust_hex(p[i]);
                    if (h < 0) return 0;
                    cp = cp * 16u + (unsigned)h;
                }
                if (cp < 32 || !xxd_append_utf8(b, cp)) return 0;
            } else return 0;
            p = close + 1;
        } else if (end - p >= 2 && p[0] == '.' && p[1] == '.') {
            if (!xxd_append(b, "::")) return 0;
            p += 2;
        } else {
            if (!xxd_alpha(*p) && !xxd_digit(*p) && *p != '_' && *p != '.' && *p != ':') return 0;
            if (!xxd_char(b, *p++)) return 0;
        }
    }
    return 1;
}

int xxd_rust_legacy_hash(const char *name, size_t length)
{
    size_t i;
    if (length != 17 || name[0] != 'h') return 0;
    for (i = 1; i < length; ++i)
        if (rust_hex(name[i]) < 0) return 0;
    return 1;
}

static int rust_legacy_path(rust_parser *r, xxd_buffer *out)
{
    int escaped = 0, leading_underscore = 0;
    while (r->p < r->end) {
        size_t n;
        const char *name;
        int last;
        if (!rust_decimal(r, &n) || !n || n > (size_t)(r->end - r->p)) return 0;
        name = r->p;
        r->p += n;
        last = rust_eat(r, 'E');
        if (last && out->length && n == 17 && name[0] == 'h') return xxd_rust_legacy_hash(name, n);
        if (memchr(name, '$', n)) escaped = 1;
        if (!out->length) leading_underscore = n > 1 && name[0] == '_' && name[1] == '$';
        else if (!xxd_append(out, "::")) return 0;
        if (!rust_legacy_name(out, name, n)) return 0;
        if (last) {
            if (!escaped) return 0;
            if (leading_underscore) {
                xxd_buffer prefixed = {0};
                xxd_char(&prefixed, '_');
                xxd_append_n(&prefixed, out->data, out->length);
                xxd_dispose(out);
                *out = prefixed;
            }
            return !out->failed;
        }
    }
    return 0;
}

static int rust_suffix(const rust_parser *r, xxd_buffer *out)
{
    const char *p;
    if (r->p == r->end) return 1;
    if (*r->p != '.' || r->p + 1 == r->end) return 0;
    for (p = r->p + 1; p < r->end; ++p)
        if (!xxd_alpha(*p) && !xxd_digit(*p) && *p != '_' && *p != '.' && *p != '$') return 0;
    return xxd_starts(r->p, ".llvm.") || xxd_append_n(out, r->p, (size_t)(r->end - r->p));
}

char *xxd_rust(const char *symbol)
{
    rust_parser r = {0};
    xxd_buffer out = {0};
    int legacy, ok;
    if (xxd_starts(symbol, "_ZNSt") || xxd_starts(symbol, "__ZNSt")) return xxd_itanium(symbol, XXDEMANGLE_MODE_GNU_V3);
    if (xxd_starts(symbol, "__")) ++symbol;
    legacy = xxd_starts(symbol, "_ZN");
    if (legacy) r.p = symbol + 3;
    else if (xxd_starts(symbol, "_R")) r.p = symbol + 2;
    else if (symbol[0] == 'R') r.p = symbol + 1;
    else return NULL;
    r.base = r.p;
    r.end = symbol + strlen(symbol);
    if (legacy) ok = rust_legacy_path(&r, &out);
    else {
        xxd_buffer skipped = {0};
        ok = rust_path(&r, &out, 1);
        if (ok && r.p < r.end && *r.p != '.') ok = rust_path(&r, &skipped, 0);
        xxd_dispose(&skipped);
    }
    if (!ok || !rust_suffix(&r, &out) || !out.length) {
        xxd_dispose(&out);
        return NULL;
    }
    return xxd_take(&out);
}
