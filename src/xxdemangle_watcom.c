/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Open Watcom grammar from XDemangle (MIT, hors, 2021-2026). */
#include "xxdemangle_internal.h"

typedef struct wc_state {
    const char *p, *end;
    unsigned depth;
    char *names[10];
    unsigned count;
} wc_state;
static int wc_accept(wc_state *s, char c)
{
    if (s->p < s->end && *s->p == c) {
        ++s->p;
        return 1;
    }
    return 0;
}
static char *wc_type(wc_state *s, const char *core);
static char *wc_scope(wc_state *s, int operators);
static const char *wc_memory(char c)
{
    return c == 'n' ? "" : c == 'h' ? "__huge " : "__far ";
}
static int wc_digit(char c)
{
    if (xxd_digit(c)) return c - '0';
    if (c >= 'A' && c <= 'V') return c - 'A' + 10;
    if (c >= 'a' && c <= 'v') return c - 'a' + 10;
    return -1;
}
static char *wc_name(wc_state *s)
{
    const char *start = s->p;
    char *name;
    if (s->p == s->end) return NULL;
    if (xxd_digit(*s->p)) {
        unsigned i = (unsigned)(*s->p++ - '0');
        return i < s->count ? xxd_strdup(s->names[i]) : NULL;
    }
    while (s->p < s->end && (xxd_alpha(*s->p) || xxd_digit(*s->p) || *s->p == '_')) ++s->p;
    if (s->p == start || !wc_accept(s, '$')) return NULL;
    name = xxd_strndup(start, (size_t)(s->p - start - 1));
    if (name && s->count < 10) {
        s->names[s->count] = xxd_strdup(name);
        if (!s->names[s->count]) {
            free(name);
            return NULL;
        }
        ++s->count;
    }
    return name;
}
static char *wc_template(wc_state *s)
{
    xxd_buffer b = {0};
    unsigned count = 0;
    xxd_char(&b, '<');
    while (s->p < s->end && (*s->p == '0' || *s->p == '1')) {
        char *arg = NULL;
        if (*s->p++ == '1') arg = wc_type(s, "");
        else {
            uint64_t value = 0;
            unsigned digits = 0;
            int d, neg;
            char text[32];
            while (s->p < s->end && (d = wc_digit(*s->p)) >= 0) {
                if (value > (UINT64_MAX - (unsigned)d) / 32) goto fail;
                value = value * 32 + (unsigned)d;
                ++s->p;
                ++digits;
            }
            if (!digits || s->p == s->end || (*s->p != 'z' && *s->p != 'y')) goto fail;
            neg = *s->p++ == 'y';
            snprintf(text, sizeof(text), "%s%llu", neg ? "-" : "", (unsigned long long)value);
            arg = xxd_strdup(text);
        }
        if (!arg) goto fail;
        if (count++) xxd_append(&b, ", ");
        xxd_append(&b, arg);
        free(arg);
    }
    if (!count) goto fail;
    xxd_char(&b, '>');
    return xxd_take(&b);
fail:
    xxd_dispose(&b);
    return NULL;
}
static const char *wc_operator(wc_state *s, int *special)
{
    const char *r = NULL;
    char a, b;
    static const char *const arithmetic[] = {"operator>>", "operator<<", "operator!", "operator[]", "operator->",  "operator*",  "operator++",
                                             "operator--", "operator-",  "operator+", "operator&",  "operator->*", "operator/",  "operator%",
                                             "operator,",  "operator()", "operator~", "operator^",  "operator|",   "operator&&", "operator||"};
    static const char *const relational[] = {"operator==", "operator!=", "operator<", "operator<=", "operator>", "operator>="};
    static const char *const assignment[] = {
        "operator=", "operator*=", "operator+=", "operator-=", "operator/=", "operator%=", "operator>>=", "operator<<=", "operator&=", "operator|=", "operator^="};
    if (!wc_accept(s, '$') || s->end - s->p < 2) return NULL;
    a = *s->p++;
    b = *s->p++;
    if (a == 'c' && b == 't') {
        *special = 1;
        return "";
    }
    if (a == 'd' && b == 't') {
        *special = 2;
        return "";
    }
    if (a == 'n' && b == 'w') return "operator new";
    if (a == 'd' && b == 'l') return "operator delete";
    if (a == 'n' && b == 'a') return "operator new[]";
    if (a == 'd' && b == 'a') return "operator delete[]";
    if (a == 'o' && b >= 'a' && b <= 'u') r = arithmetic[b - 'a'];
    if (a == 'r' && b >= 'a' && b <= 'f') r = relational[b - 'a'];
    if (a == 'a' && b >= 'a' && b <= 'k') r = assignment[b - 'a'];
    return r;
}
static char *wc_scope(wc_state *s, int operators)
{
    char *parts[XXD_MAX_DEPTH] = {0};
    unsigned count = 0, i;
    int special = 0;
    xxd_buffer out = {0};
    if (s->depth++ >= XXD_MAX_DEPTH) goto fail;
    if (operators && s->p < s->end && *s->p == '$') {
        const char *op = wc_operator(s, &special);
        if (op) parts[count++] = xxd_strdup(op);
        else goto fail;
    } else parts[count++] = wc_name(s);
    if (!parts[0]) goto fail;
    while (wc_accept(s, ':')) {
        if (wc_accept(s, ':')) {
            char *arg = wc_template(s);
            xxd_buffer part = {0};
            if (!arg) goto fail;
            xxd_append(&part, parts[count - 1]);
            xxd_append(&part, arg);
            free(arg);
            free(parts[count - 1]);
            parts[count - 1] = xxd_take(&part);
            if (!parts[count - 1]) goto fail;
        } else {
            if (count >= XXD_MAX_DEPTH) goto fail;
            parts[count] = wc_name(s);
            if (!parts[count++]) goto fail;
        }
    }
    if (special) {
        xxd_buffer part = {0};
        const char *end;
        if (count < 2) goto fail;
        end = strchr(parts[1], '<');
        if (special == 2) xxd_char(&part, '~');
        xxd_append_n(&part, parts[1], end ? (size_t)(end - parts[1]) : strlen(parts[1]));
        free(parts[0]);
        parts[0] = xxd_take(&part);
        if (!parts[0]) goto fail;
    }
    for (i = count; i > 0; --i) {
        if (i != count) xxd_append(&out, "::");
        xxd_append(&out, parts[i - 1]);
    }
    for (i = 0; i < count; ++i) free(parts[i]);
    --s->depth;
    return xxd_take(&out);
fail:
    for (i = 0; i < count; ++i) free(parts[i]);
    xxd_dispose(&out);
    --s->depth;
    return NULL;
}
static char *wc_join(const char *base, const char *core)
{
    xxd_buffer b = {0};
    size_t n = strlen(core);
    while (n && core[n - 1] == ' ') --n;
    xxd_append(&b, base);
    if (n) {
        if (*base) xxd_char(&b, ' ');
        xxd_append_n(&b, core, n);
    }
    return xxd_take(&b);
}
static char *wc_type(wc_state *s, const char *core)
{
    char c;
    char *result = NULL, *inner = NULL;
    const char *base = NULL;
    xxd_buffer b = {0};
    if (s->depth++ >= XXD_MAX_DEPTH || s->p == s->end) goto done;
    c = *s->p++;
    if (c == 'p' || c == 'r') {
        const char *look, *memory = "";
        int paren;
        if (s->p < s->end && strchr("nfgh", *s->p)) memory = wc_memory(*s->p++);
        look = s->p;
        while (look < s->end && strchr("nfghxy", *look)) ++look;
        paren = look < s->end && (*look == '[' || *look == '(');
        if (paren) xxd_char(&b, '(');
        xxd_append(&b, memory);
        xxd_char(&b, c == 'p' ? '*' : '&');
        xxd_append(&b, core);
        if (paren) xxd_char(&b, ')');
        if (!b.failed) result = wc_type(s, b.data);
        goto done;
    }
    if (c == '[') {
        xxd_append(&b, core);
        do {
            const char *start = s->p;
            xxd_char(&b, '[');
            while (s->p < s->end && xxd_digit(*s->p)) ++s->p;
            if ((size_t)(s->p - start) > 20 || !wc_accept(s, ']')) goto done;
            xxd_append_n(&b, start, (size_t)(s->p - start - 1));
            xxd_char(&b, ']');
        } while (wc_accept(s, '['));
        if (!b.failed) result = wc_type(s, b.data);
        goto done;
    }
    if (c == 'x' || c == 'y') {
        int is_const = c == 'x', is_volatile = c == 'y';
        const char *look;
        while (s->p < s->end && (*s->p == 'x' || *s->p == 'y')) {
            if (*s->p++ == 'x') is_const = 1;
            else is_volatile = 1;
        }
        look = s->p;
        while (look < s->end && strchr("nfgh", *look)) ++look;
        /* cv before p/r qualifies that pointer; cv after p/r qualifies its pointee. */
        if (look < s->end && (*look == 'p' || *look == 'r')) {
            xxd_char(&b, ' ');
            if (is_const) xxd_append(&b, "const ");
            if (is_volatile) xxd_append(&b, "volatile ");
            xxd_append(&b, core);
            if (!b.failed) result = wc_type(s, b.data);
            goto done;
        }
        inner = wc_type(s, core);
        if (!inner) goto done;
        if (is_const) xxd_append(&b, "const ");
        if (is_volatile) xxd_append(&b, "volatile ");
        xxd_append(&b, inner);
        result = xxd_take(&b);
        goto done;
    }
    if (strchr("nfgh", c)) {
        inner = wc_type(s, core);
        if (!inner) goto done;
        xxd_append(&b, wc_memory(c));
        xxd_append(&b, inner);
        result = xxd_take(&b);
        goto done;
    }
    if (c == '(') {
        unsigned count = 0;
        xxd_append(&b, core);
        xxd_char(&b, '(');
        while (s->p < s->end && *s->p != ')') {
            char *arg = wc_type(s, "");
            int last = s->p < s->end && *s->p == ')';
            if (!arg) goto done;
            if (!*arg || (!strcmp(arg, "void") && (count || !last)) || (!strcmp(arg, "...") && !last)) {
                free(arg);
                goto done;
            }
            if (count++) xxd_append(&b, ", ");
            xxd_append(&b, arg);
            free(arg);
        }
        if (!wc_accept(s, ')')) goto done;
        xxd_char(&b, ')');
        if (!b.failed) result = wc_type(s, b.data);
        goto done;
    }
    if (c == '$') {
        inner = wc_scope(s, 0);
        if (!inner || !wc_accept(s, '$')) goto done;
        result = wc_join(inner, core);
        goto done;
    }
    if (c == '_') {
        if (*core) result = xxd_strdup(core);
        goto done;
    }
    if (c == 'u') {
        if (s->p == s->end) goto done;
        switch (*s->p++) {
            case 'c': base = "unsigned char"; break;
            case 's': base = "unsigned short"; break;
            case 'i': base = "unsigned int"; break;
            case 'l': base = "unsigned long"; break;
            case 'z': base = "unsigned __int64"; break;
            default: goto done;
        }
    } else switch (c) {
            case 'a': base = "char"; break;
            case 'c': base = "signed char"; break;
            case 's': base = "short"; break;
            case 'i': base = "int"; break;
            case 'l': base = "long"; break;
            case 'z': base = "__int64"; break;
            case 'b': base = "float"; break;
            case 'd': base = "double"; break;
            case 't': base = "long double"; break;
            case 'q': base = "bool"; break;
            case 'w': base = "wchar_t"; break;
            case 'e': base = "..."; break;
            case 'v': base = "void"; break;
            default: goto done;
        }
    result = wc_join(base, core);
done:
    free(inner);
    xxd_dispose(&b);
    --s->depth;
    return result;
}
char *xxd_watcom(const char *symbol)
{
    wc_state s = {0};
    char *name, *result = NULL;
    unsigned i;
    if (!symbol || !xxd_starts(symbol, "W?")) return NULL;
    s.p = symbol + 2;
    s.end = symbol + strlen(symbol);
    name = wc_scope(&s, 1);
    if (name) {
        result = wc_type(&s, name);
        free(name);
        if (s.p != s.end) {
            free(result);
            result = NULL;
        }
    }
    for (i = 0; i < s.count; ++i) free(s.names[i]);
    return result;
}
