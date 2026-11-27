/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Borland 32-bit grammar inspired by XDemangle (MIT, hors, 2021-2026).
 * Return types are not encoded for ordinary Borland functions. */
#include "xxdemangle_internal.h"

typedef struct bc_type {
    char *base, *decl;
} bc_type;
typedef struct bc_state {
    const char *p, *end;
    unsigned depth;
    bc_type args[36];
    unsigned count;
} bc_state;
static void bc_free(bc_type *t)
{
    free(t->base);
    free(t->decl);
    t->base = t->decl = NULL;
}
static int bc_valid(const bc_type *t)
{
    return t->base && t->decl;
}
static bc_type bc_copy(const bc_type *t)
{
    bc_type r = {NULL, NULL};
    if (bc_valid(t)) {
        r.base = xxd_strdup(t->base);
        r.decl = xxd_strdup(t->decl);
    }
    return r;
}
static int bc_accept(bc_state *s, char c)
{
    if (s->p < s->end && *s->p == c) {
        ++s->p;
        return 1;
    }
    return 0;
}
static char *bc_replace(const char *decl, const char *core)
{
    const char *hole = strchr(decl, '#');
    xxd_buffer b = {0};
    if (!hole) return NULL;
    xxd_append_n(&b, decl, (size_t)(hole - decl));
    xxd_append(&b, core);
    xxd_append(&b, hole + 1);
    return xxd_take(&b);
}
static int bc_set(bc_type *t, const char *core)
{
    char *d = bc_replace(t->decl, core);
    free(t->decl);
    t->decl = d;
    return d != NULL;
}
static char *bc_render(const bc_type *t, const char *name)
{
    xxd_buffer b = {0};
    char *d;
    size_t n, i, j;
    if (!bc_valid(t)) return NULL;
    d = bc_replace(t->decl, name);
    if (!d) return NULL;
    n = strlen(d);
    while (n && d[n - 1] == ' ') d[--n] = 0;
    for (i = j = 0; i < n; ++i) {
        if (d[i] == ' ' && (d[i + 1] == ')' || d[i + 1] == ' ')) continue;
        d[j++] = d[i];
    }
    d[j] = 0;
    xxd_append(&b, t->base);
    if (*d) {
        if (*t->base) xxd_char(&b, ' ');
        xxd_append(&b, d);
    }
    free(d);
    return xxd_take(&b);
}
static bc_type bc_type_parse(bc_state *s);
static char *bc_params(bc_state *s, char terminator)
{
    xxd_buffer b = {0};
    unsigned count = 0;
    if (s->end - s->p >= 2 && s->p[0] == 'v' && s->p[1] == 'e' && (s->p + 2 == s->end || s->p[2] == terminator)) {
        s->p += 2;
        return xxd_strdup("...");
    }
    if (s->p < s->end && *s->p == 'v' && (s->p + 1 == s->end || s->p[1] == terminator)) {
        ++s->p;
        return xxd_strdup("");
    }
    while (s->p < s->end && *s->p != terminator) {
        bc_type t = bc_type_parse(s);
        char *text = bc_render(&t, "");
        if (!text) {
            bc_free(&t);
            goto fail;
        }
        if (!strcmp(text, "void")) {
            bc_free(&t);
            free(text);
            goto fail;
        }
        if (!strcmp(text, "...") && s->p != s->end && *s->p != terminator) {
            bc_free(&t);
            free(text);
            goto fail;
        }
        if (s->count < 36) {
            s->args[s->count] = bc_copy(&t);
            if (!bc_valid(&s->args[s->count])) {
                bc_free(&s->args[s->count]);
                bc_free(&t);
                free(text);
                goto fail;
            }
            ++s->count;
        }
        bc_free(&t);
        if (count++) xxd_append(&b, ", ");
        xxd_append(&b, text);
        free(text);
        if (s->p > s->end) goto fail;
    }
    if (!count) goto fail;
    return xxd_take(&b);
fail:
    xxd_dispose(&b);
    return NULL;
}
static char *bc_named(const char *text, size_t n)
{
    xxd_buffer b = {0};
    size_t i;
    if (!n) return NULL;
    for (i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '@') xxd_append(&b, "::");
        else if (c < 33 || c == '#' || c == '$' || c == '%') {
            xxd_dispose(&b);
            return NULL;
        } else xxd_char(&b, (char)c);
    }
    return xxd_take(&b);
}
static bc_type bc_type_parse(bc_state *s)
{
    bc_type t = {NULL, NULL};
    char c;
    const char *base = NULL;
    xxd_buffer b = {0};
    if (s->depth++ >= XXD_MAX_DEPTH || s->p == s->end) goto done;
    c = *s->p++;
    if (c == 't') {
        unsigned index;
        if (s->p == s->end) goto done;
        c = *s->p++;
        if (xxd_digit(c)) index = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'z') index = (unsigned)(c - 'a' + 10);
        else goto done;
        if (index && index <= s->count) t = bc_copy(&s->args[index - 1]);
        goto done;
    }
    if (c == 'p' || c == 'r') {
        const char *hole;
        int paren;
        t = bc_type_parse(s);
        if (!bc_valid(&t)) goto done;
        hole = strchr(t.decl, '#');
        paren = hole && (hole[1] == '[' || hole[1] == '(');
        if (paren) xxd_char(&b, '(');
        xxd_char(&b, c == 'p' ? '*' : '&');
        xxd_char(&b, '#');
        if (paren) xxd_char(&b, ')');
        if (b.failed || !bc_set(&t, b.data)) bc_free(&t);
        goto done;
    }
    if (c == 'x' || c == 'w' || c == 'u' || c == 'z') {
        t = bc_type_parse(s);
        if (!bc_valid(&t)) goto done;
        if (c == 'x' || c == 'w') {
            if (*t.decl != '#') {
                if (!bc_set(&t, c == 'x' ? " const #" : " volatile #")) bc_free(&t);
            } else {
                xxd_append(&b, t.base);
                xxd_append(&b, c == 'x' ? " const" : " volatile");
                free(t.base);
                t.base = xxd_take(&b);
            }
        } else {
            if (strcmp(t.decl, "#") || !(xxd_starts(t.base, "char") || xxd_starts(t.base, "short") || xxd_starts(t.base, "int") || xxd_starts(t.base, "long") ||
                                         xxd_starts(t.base, "__int64"))) {
                bc_free(&t);
                goto done;
            }
            xxd_append(&b, c == 'u' ? "unsigned " : "signed ");
            xxd_append(&b, t.base);
            free(t.base);
            t.base = xxd_take(&b);
        }
        goto done;
    }
    if (c == 'a') {
        const char *start = s->p;
        while (s->p < s->end && xxd_digit(*s->p)) ++s->p;
        if (s->p == start || (size_t)(s->p - start) > 20 || !bc_accept(s, '$')) goto done;
        xxd_append(&b, "#[");
        xxd_append_n(&b, start, (size_t)(s->p - start - 1));
        xxd_char(&b, ']');
        t = bc_type_parse(s);
        if (!bc_valid(&t) || b.failed || !bc_set(&t, b.data)) bc_free(&t);
        goto done;
    }
    if (c == 'q') {
        bc_state local = {0};
        const char *call = "";
        char *params = NULL;
        unsigned i;
        local.p = s->p;
        local.end = s->end;
        local.depth = s->depth;
        if (local.end - local.p >= 2 && local.p[0] == 'q' && (local.p[1] == 'r' || local.p[1] == 's')) {
            call = local.p[1] == 'r' ? "__fastcall " : "__stdcall ";
            local.p += 2;
        }
        params = bc_params(&local, '$');
        if (params && bc_accept(&local, '$')) t = bc_type_parse(&local);
        if (bc_valid(&t)) {
            xxd_char(&b, '(');
            xxd_append(&b, call);
            xxd_append(&b, "#)(");
            xxd_append(&b, params);
            xxd_char(&b, ')');
            if (b.failed || !bc_set(&t, b.data)) bc_free(&t);
            else s->p = local.p;
        }
        free(params);
        for (i = 0; i < local.count; ++i) bc_free(&local.args[i]);
        goto done;
    }
    if (xxd_digit(c)) {
        size_t n;
        --s->p;
        if (!xxd_length(&s->p, s->end, &n)) goto done;
        t.base = bc_named(s->p, n);
        s->p += n;
        t.decl = xxd_strdup("#");
        goto done;
    }
    switch (c) {
        case 'v': base = "void"; break;
        case 'c': base = "char"; break;
        case 's': base = "short"; break;
        case 'i': base = "int"; break;
        case 'j': base = "__int64"; break;
        case 'l': base = "long"; break;
        case 'f': base = "float"; break;
        case 'd': base = "double"; break;
        case 'g': base = "long double"; break;
        case 'e': base = "..."; break;
        case 'o': base = "bool"; break;
        case 'b': base = "wchar_t"; break;
        case 'C':
            if (s->p == s->end) goto done;
            c = *s->p++;
            if (c == 's') base = "char16_t";
            else if (c == 'i') base = "char32_t";
            else goto done;
            break;
        default: goto done;
    }
    t.base = xxd_strdup(base);
    t.decl = xxd_strdup("#");
done:
    if (!bc_valid(&t)) bc_free(&t);
    xxd_dispose(&b);
    --s->depth;
    return t;
}
static char *bc_template(bc_state *s)
{
    const char *start = s->p;
    char *args[32] = {0}, *values[32] = {0}, *result = NULL;
    unsigned count = 0, nvalues = 0, i;
    xxd_buffer b = {0};
    while (s->p < s->end && *s->p != '$') {
        if (!xxd_alpha(*s->p) && !xxd_digit(*s->p) && *s->p != '_') goto done;
        ++s->p;
    }
    if (s->p == start || !bc_accept(s, '$')) goto done;
    xxd_append_n(&b, start, (size_t)(s->p - start - 1));
    xxd_char(&b, '<');
    while (s->p < s->end && *s->p != '$' && *s->p != '%') {
        bc_type t;
        if (count == 32) goto done;
        t = bc_type_parse(s);
        args[count] = bc_render(&t, "");
        bc_free(&t);
        if (!args[count++]) goto done;
    }
    if (bc_accept(s, '$')) {
        while (s->p < s->end && *s->p != '%') {
            const char *v;
            if (nvalues == 32 || !bc_accept(s, 'i')) goto done;
            v = s->p;
            bc_accept(s, '-');
            while (s->p < s->end && xxd_digit(*s->p)) ++s->p;
            if (s->p == v || (s->p == v + 1 && *v == '-') || !bc_accept(s, '$')) goto done;
            values[nvalues++] = xxd_strndup(v, (size_t)(s->p - v - 1));
            if (!values[nvalues - 1]) goto done;
        }
    }
    if (!bc_accept(s, '%') || !count || nvalues > count) goto done;
    for (i = 0; i < count; ++i) {
        if (i) xxd_append(&b, ", ");
        xxd_append(&b, i < count - nvalues ? args[i] : values[i - (count - nvalues)]);
    }
    xxd_char(&b, '>');
    result = xxd_take(&b);
done:
    for (i = 0; i < count; ++i) free(args[i]);
    for (i = 0; i < nvalues; ++i) free(values[i]);
    xxd_dispose(&b);
    return result;
}
static const char *bc_operator(const char *name, size_t n, int *special)
{
    static const struct {
        const char *code, *name;
    } ops[] = {{"new", "operator new"}, {"dele", "operator delete"}, {"nwa", "operator new[]"}, {"dla", "operator delete[]"}, {"asg", "operator="},
               {"rsh", "operator>>"},   {"lsh", "operator<<"},       {"not", "operator!"},      {"eql", "operator=="},        {"neq", "operator!="},
               {"subs", "operator[]"},  {"arow", "operator->"},      {"ind", "operator*"},      {"adr", "operator&"},         {"inc", "operator++"},
               {"dec", "operator--"},   {"sub", "operator-"},        {"add", "operator+"},      {"and", "operator&"},         {"arwm", "operator->*"},
               {"mul", "operator*"},    {"div", "operator/"},        {"mod", "operator%"},      {"lss", "operator<"},         {"leq", "operator<="},
               {"gtr", "operator>"},    {"geq", "operator>="},       {"coma", "operator,"},     {"call", "operator()"},       {"cmp", "operator~"},
               {"xor", "operator^"},    {"or", "operator|"},         {"land", "operator&&"},    {"lor", "operator||"},        {"rmul", "operator*="},
               {"rplu", "operator+="},  {"rmin", "operator-="},      {"rdiv", "operator/="},    {"rmod", "operator%="},       {"rrsh", "operator>>="},
               {"rlsh", "operator<<="}, {"rand", "operator&="},      {"ror", "operator|="},     {"rxor", "operator^="}};
    size_t i;
    if (n == 3 && !memcmp(name, "ctr", 3)) {
        *special = 1;
        return "";
    }
    if (n == 3 && !memcmp(name, "dtr", 3)) {
        *special = 2;
        return "";
    }
    for (i = 0; i < sizeof(ops) / sizeof(ops[0]); ++i)
        if (strlen(ops[i].code) == n && !memcmp(name, ops[i].code, n)) return ops[i].name;
    return NULL;
}
char *xxd_borland(const char *symbol)
{
    bc_state s = {0};
    char *parts[XXD_MAX_DEPTH] = {0}, *params = NULL, *result = NULL;
    unsigned count = 0, i;
    int special = 0;
    xxd_buffer b = {0};
    const char *call = "";
    if (!symbol || *symbol != '@') return NULL;
    s.p = symbol + 1;
    s.end = symbol + strlen(symbol);
    while (s.p < s.end) {
        char *part = NULL;
        const char *start = s.p;
        if (count == XXD_MAX_DEPTH) goto done;
        if (bc_accept(&s, '%')) part = bc_template(&s);
        else if (s.end - s.p >= 2 && s.p[0] == '$' && s.p[1] == 'b') {
            const char *op;
            s.p += 2;
            start = s.p;
            while (s.p < s.end && *s.p != '$') ++s.p;
            op = bc_operator(start, (size_t)(s.p - start), &special);
            if (op) part = xxd_strdup(op);
        } else {
            while (s.p < s.end && *s.p != '@' && *s.p != '$') ++s.p;
            part = bc_named(start, (size_t)(s.p - start));
        }
        if (!part) goto done;
        parts[count++] = part;
        if (!bc_accept(&s, '@')) break;
    }
    if (!count) goto done;
    if (special) {
        xxd_buffer n = {0};
        const char *template_start;
        if (count < 2) goto done;
        if (special == 2) xxd_char(&n, '~');
        template_start = strchr(parts[count - 2], '<');
        xxd_append_n(&n, parts[count - 2], template_start ? (size_t)(template_start - parts[count - 2]) : strlen(parts[count - 2]));
        free(parts[count - 1]);
        parts[count - 1] = xxd_take(&n);
        if (!parts[count - 1]) goto done;
    }
    if (s.p < s.end) {
        if (!bc_accept(&s, '$') || !bc_accept(&s, 'q')) goto done;
        if (s.end - s.p >= 2 && s.p[0] == 'q' && (s.p[1] == 'r' || s.p[1] == 's')) {
            call = s.p[1] == 'r' ? "__fastcall " : "__stdcall ";
            s.p += 2;
        }
        params = bc_params(&s, 0);
        if (!params || s.p != s.end) goto done;
    }
    xxd_append(&b, call);
    for (i = 0; i < count; ++i) {
        if (i) xxd_append(&b, "::");
        xxd_append(&b, parts[i]);
    }
    if (params) {
        xxd_char(&b, '(');
        xxd_append(&b, params);
        xxd_char(&b, ')');
    }
    if (s.p == s.end) result = xxd_take(&b);
done:
    for (i = 0; i < count; ++i) free(parts[i]);
    for (i = 0; i < s.count; ++i) bc_free(&s.args[i]);
    free(params);
    xxd_dispose(&b);
    return result;
}
