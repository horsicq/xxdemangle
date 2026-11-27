/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Microsoft grammar adapted from XDemangle (MIT, hors, 2021-2026).
 * Unsupported intrinsic encodings deliberately fail as a whole. */
#include "xxdemangle_internal.h"

typedef struct ms_type {
    char *base;
    char *decl;
} ms_type;
typedef struct ms_state {
    const char *p, *end;
    xxdemangle_mode mode;
    unsigned depth;
    char *names[10];
    unsigned name_count;
    unsigned char spelled_name_indices[10];
    unsigned spelled_name_count;
    int managed_name_backrefs;
    ms_type args[10];
    unsigned arg_count;
} ms_state;

static void ms_free_type(ms_type *t)
{
    free(t->base);
    free(t->decl);
    t->base = t->decl = NULL;
}
static void ms_clear(ms_state *s)
{
    unsigned i;
    for (i = 0; i < s->name_count; ++i) free(s->names[i]);
    for (i = 0; i < s->arg_count; ++i) {
        ms_free_type(&s->args[i]);
    }
}
static ms_type ms_copy(const ms_type *t)
{
    ms_type r = {NULL, NULL};
    if (t->base && t->decl) {
        r.base = xxd_strdup(t->base);
        r.decl = xxd_strdup(t->decl);
    }
    return r;
}
static int ms_valid(const ms_type *t)
{
    return t->base && t->decl;
}
static int ms_accept(ms_state *s, char c)
{
    if (s->p < s->end && *s->p == c) {
        ++s->p;
        return 1;
    }
    return 0;
}
static int ms_prefix(ms_state *s, const char *code)
{
    size_t n = strlen(code);
    if ((size_t)(s->end - s->p) < n || memcmp(s->p, code, n)) return 0;
    s->p += n;
    return 1;
}
static char *ms_replace(const char *decl, const char *core)
{
    const char *hole = strchr(decl, '#');
    xxd_buffer b = {0};
    if (!hole) return NULL;
    xxd_append_n(&b, decl, (size_t)(hole - decl));
    xxd_append(&b, core);
    xxd_append(&b, hole + 1);
    return xxd_take(&b);
}
static char *ms_render(const ms_type *t, const char *name)
{
    xxd_buffer b = {0};
    char *decl;
    size_t n, i, j;
    if (!ms_valid(t)) return NULL;
    decl = ms_replace(t->decl, name);
    if (!decl) return NULL;
    n = strlen(decl);
    while (n && decl[n - 1] == ' ') decl[--n] = 0;
    for (i = j = 0; i < n; ++i) {
        if (decl[i] == ' ' && (decl[i + 1] == ')' || decl[i + 1] == ' ')) continue;
        decl[j++] = decl[i];
    }
    decl[j] = 0;
    xxd_append(&b, t->base);
    if (*decl) {
        if (*t->base) xxd_char(&b, ' ');
        xxd_append(&b, decl);
    }
    free(decl);
    return xxd_take(&b);
}
static int ms_set_decl(ms_type *t, const char *core)
{
    char *d = ms_replace(t->decl, core);
    free(t->decl);
    t->decl = d;
    return d != NULL;
}
static int ms_qualify(ms_type *t, int qual)
{
    xxd_buffer b = {0};
    if (!qual) return ms_valid(t);
    if (!ms_valid(t)) return 0;
    /* A qualification on a pointer belongs to that pointer, not its pointee. */
    if (*t->decl != '#') {
        const char *q = qual == 1 ? " const #" : qual == 2 ? " volatile #" : " const volatile #";
        return ms_set_decl(t, q);
    }
    xxd_append(&b, t->base);
    xxd_append(&b, qual == 1 ? " const" : qual == 2 ? " volatile" : " const volatile");
    free(t->base);
    t->base = xxd_take(&b);
    return t->base != NULL;
}
static int ms_number(ms_state *s, uint64_t *n, int *negative)
{
    uint64_t v = 0;
    unsigned digits = 0;
    *negative = ms_accept(s, '?');
    if (s->p < s->end && xxd_digit(*s->p)) {
        *n = (uint64_t)(*s->p++ - '0' + 1);
        return 1;
    }
    while (s->p < s->end && *s->p >= 'A' && *s->p <= 'P') {
        unsigned d = (unsigned)(*s->p++ - 'A');
        if (v > (UINT64_MAX - d) / 16) return 0;
        v = v * 16 + d;
        ++digits;
    }
    if (!digits || !ms_accept(s, '@')) return 0;
    *n = v;
    return 1;
}
static int ms_save_name(ms_state *s, const char *name)
{
    unsigned i;
    for (i = 0; i < s->name_count; ++i)
        if (!strcmp(name, s->names[i])) break;
    if (i == s->name_count && s->name_count < 10) {
        s->names[i] = xxd_strdup(name);
        if (!s->names[i]) return 0;
        ++s->name_count;
    }
    /* Native MSVC names deduplicate identifiers before assigning name
     * back-reference slots.  The C++/CLI and C++/CX mangler instead numbers
     * every explicitly spelled identifier, including repeated scopes.  Keep
     * both views so seeing a managed handle/tracking-reference marker can
     * switch the lookup rule without changing ordinary MSVC symbols. */
    if (i < 10 && s->spelled_name_count < 10) s->spelled_name_indices[s->spelled_name_count++] = (unsigned char)i;
    return 1;
}
static ms_type ms_parse_type(ms_state *s);
static char *ms_scoped(ms_state *s, int symbol, int *special, char **class_name);
static const char *ms_operator(ms_state *s, int *special);
static const char *ms_call(ms_state *s);
static char *ms_params(ms_state *s);
static int ms_cv(ms_state *s);
static void ms_extended(ms_state *s);
static char *ms_parse_symbol(ms_state *s, int require_end);

static int ms_starts_local_scope(const ms_state *s)
{
    const char *p, *question;
    if (s->p == s->end || *s->p != '?') return 0;
    p = s->p + 1;
    question = memchr(p, '?', (size_t)(s->end - p));
    if (!question || question == p) return 0;
    if (question == p + 1) return *p == '@' || xxd_digit(*p);
    if (question[-1] != '@' || *p < 'B' || *p > 'P') return 0;
    for (++p; p + 1 < question; ++p)
        if (*p < 'A' || *p > 'P') return 0;
    return 1;
}

/* A local-scope component embeds a complete decorated symbol after its
 * discriminator.  Decode the shortest complete prefix; the following '@'
 * belongs to the surrounding scope. */
static char *ms_local_component(ms_state *s)
{
    uint64_t discriminator;
    int negative;
    char *scope;
    xxd_buffer result = {0};

    if (!ms_accept(s, '?')) return NULL;
    if (ms_accept(s, '@')) {
        discriminator = 0;
        negative = 0;
    } else if (!ms_number(s, &discriminator, &negative)) {
        return NULL;
    }
    if (negative || !ms_accept(s, '?') || s->p == s->end || *s->p != '?') return NULL;
    scope = ms_parse_symbol(s, 0);
    if (!scope) return NULL;
    xxd_char(&result, '`');
    xxd_append(&result, scope);
    xxd_append(&result, "'::`");
    {
        char number[32];
        snprintf(number, sizeof(number), "%llu", (unsigned long long)discriminator);
        xxd_append(&result, number);
    }
    xxd_char(&result, '\'');
    free(scope);
    if (result.failed) {
        xxd_dispose(&result);
        return NULL;
    }
    return xxd_take(&result);
}

static char *ms_component(ms_state *s)
{
    const char *start;
    char *name = NULL;
    if (s->p == s->end) return NULL;
    if (xxd_digit(*s->p)) {
        unsigned i = (unsigned)(*s->p++ - '0');
        if (s->managed_name_backrefs) {
            if (i >= s->spelled_name_count) return NULL;
            i = s->spelled_name_indices[i];
        }
        return i < s->name_count ? xxd_strdup(s->names[i]) : NULL;
    }
    if (ms_prefix(s, "?Q")) {
        int dummy = 0;
        char *inner = ms_scoped(s, 0, &dummy, NULL);
        xxd_buffer wrapped = {0};
        if (!inner) return NULL;
        xxd_char(&wrapped, '[');
        xxd_append(&wrapped, inner);
        xxd_char(&wrapped, ']');
        free(inner);
        name = xxd_take(&wrapped);
    } else if (ms_prefix(s, "?$")) {
        ms_state local = {0};
        xxd_buffer b = {0};
        unsigned count = 0;
        int failed = 0;
        if (s->depth >= XXD_MAX_DEPTH) return NULL;
        local.p = s->p;
        local.end = s->end;
        local.mode = s->mode;
        local.depth = s->depth + 1;
        if (local.p < local.end && *local.p == '?') {
            int operator_special = 0;
            const char *operator_name = ms_operator(&local, &operator_special);
            if (operator_name && !operator_special) name = xxd_strdup(operator_name);
        } else name = ms_component(&local);
        if (!name) {
            ms_clear(&local);
            return NULL;
        }
        xxd_append(&b, name);
        free(name);
        xxd_char(&b, '<');
        while (local.p < local.end && *local.p != '@') {
            char *arg = NULL;
            if (ms_prefix(&local, "$0") || ms_prefix(&local, "$H")) {
                uint64_t n;
                int negative;
                char text[32];
                if (!ms_number(&local, &n, &negative)) {
                    failed = 1;
                    break;
                }
                snprintf(text, sizeof(text), "%s%llu", negative ? "-" : "", (unsigned long long)n);
                arg = xxd_strdup(text);
            } else if (ms_prefix(&local, "$1")) {
                int symbol_special = 0;
                char *symbol_name = ms_accept(&local, '?') ? ms_scoped(&local, 1, &symbol_special, NULL) : NULL;
                char *rendered = NULL;
                xxd_buffer address = {0};
                if (!symbol_name || local.p == local.end) failed = 1;
                else {
                    char storage = *local.p++;
                    if (storage >= '0' && storage <= '4') {
                        ms_type symbol_type = ms_parse_type(&local);
                        int cv;
                        ms_extended(&local);
                        cv = ms_cv(&local);
                        if (ms_valid(&symbol_type) && cv >= 0 && ms_qualify(&symbol_type, cv)) rendered = ms_render(&symbol_type, symbol_name);
                        ms_free_type(&symbol_type);
                    } else if (storage == 'Y' || storage == 'Z') {
                        const char *symbol_call = ms_call(&local);
                        ms_type symbol_type = ms_parse_type(&local);
                        char *symbol_params = ms_params(&local);
                        xxd_buffer core = {0};
                        if (symbol_call && ms_valid(&symbol_type) && symbol_params && ms_accept(&local, 'Z')) {
                            xxd_append(&core, symbol_call);
                            xxd_char(&core, ' ');
                            xxd_append(&core, symbol_name);
                            xxd_char(&core, '(');
                            xxd_append(&core, symbol_params);
                            xxd_char(&core, ')');
                            rendered = ms_render(&symbol_type, core.data);
                        }
                        xxd_dispose(&core);
                        free(symbol_params);
                        ms_free_type(&symbol_type);
                    } else failed = 1;
                }
                free(symbol_name);
                if (rendered) {
                    xxd_char(&address, '&');
                    xxd_append(&address, rendered);
                    free(rendered);
                    arg = xxd_take(&address);
                } else {
                    xxd_dispose(&address);
                    failed = 1;
                }
            } else if (local.p + 2 <= local.end && local.p[0] == '$' && strchr("FI", local.p[1])) {
                uint64_t first, second;
                int first_negative, second_negative;
                char text[96];
                local.p += 2;
                if (!ms_number(&local, &first, &first_negative) || !ms_number(&local, &second, &second_negative)) {
                    failed = 1;
                    break;
                }
                snprintf(text, sizeof(text), "{%s%llu, %s%llu}", first_negative ? "-" : "", (unsigned long long)first, second_negative ? "-" : "",
                         (unsigned long long)second);
                arg = xxd_strdup(text);
            } else if (local.p + 2 <= local.end && local.p[0] == '$' && strchr("GJ", local.p[1])) {
                uint64_t first, second, third;
                int first_negative, second_negative, third_negative;
                char text[128];
                local.p += 2;
                if (!ms_number(&local, &first, &first_negative) || !ms_number(&local, &second, &second_negative) || !ms_number(&local, &third, &third_negative)) {
                    failed = 1;
                    break;
                }
                snprintf(text, sizeof(text), "{%s%llu, %s%llu, %s%llu}", first_negative ? "-" : "", (unsigned long long)first, second_negative ? "-" : "",
                         (unsigned long long)second, third_negative ? "-" : "", (unsigned long long)third);
                arg = xxd_strdup(text);
            } else {
                ms_type t = ms_parse_type(&local);
                arg = ms_render(&t, "");
                ms_free_type(&t);
            }
            if (!arg) {
                failed = 1;
                break;
            }
            if (count++) xxd_append(&b, ", ");
            xxd_append(&b, arg);
            free(arg);
        }
        if (failed || local.p >= local.end || *local.p != '@' || b.failed) {
            ms_clear(&local);
            xxd_dispose(&b);
            return NULL;
        }
        ++local.p;
        xxd_char(&b, '>');
        s->p = local.p;
        ms_clear(&local);
        name = xxd_take(&b);
    } else if (ms_prefix(s, "?A0x")) {
        start = s->p;
        while (s->p < s->end && ((xxd_digit(*s->p)) || (*s->p >= 'a' && *s->p <= 'f'))) ++s->p;
        if (s->p == start || !ms_accept(s, '@')) return NULL;
        name = xxd_strdup("`anonymous namespace'");
    } else if (ms_starts_local_scope(s)) {
        /* Nested parsing has already populated the ABI back-reference tables.
         * The synthesized local-scope spelling itself is not a back-reference. */
        return ms_local_component(s);
    } else {
        start = s->p;
        while (s->p < s->end && *s->p != '@') {
            unsigned char c = (unsigned char)*s->p;
            if (c < 33 || c == '?' || c == '#') return NULL;
            ++s->p;
        }
        if (s->p == start || s->p == s->end) return NULL;
        name = xxd_strndup(start, (size_t)(s->p - start));
        ++s->p;
    }
    if (name && !ms_save_name(s, name)) {
        free(name);
        name = NULL;
    }
    return name;
}
static const char *ms_operator(ms_state *s, int *special)
{
    static const char *const ops[] = {"",           "",           "operator new", "operator delete", "operator=",  "operator>>", "operator<<", "operator!",
                                      "operator==", "operator!=", "operator[]",   "operator",        "operator->", "operator*",  "operator++", "operator--",
                                      "operator-",  "operator+",  "operator&",    "operator->*",     "operator/",  "operator%",  "operator<",  "operator<=",
                                      "operator>",  "operator>=", "operator,",    "operator()",      "operator~",  "operator^",  "operator|",  "operator&&",
                                      "operator||", "operator*=", "operator+=",   "operator-="};
    char c;
    if (!ms_accept(s, '?') || s->p == s->end) return NULL;
    c = *s->p++;
    if (c == '_') {
        static const char *const ext[] = {"operator/=", "operator%=", "operator>>=", "operator<<=", "operator&=", "operator|=", "operator^="};
        if (s->p == s->end) return NULL;
        c = *s->p++;
        if (c >= '0' && c <= '6') return ext[c - '0'];
        if (c == 'U') return "operator new[]";
        if (c == 'V') return "operator delete[]";
        if (c == 'G') return "`scalar deleting destructor'";
        if (c == 'E') return "`vector deleting destructor'";
        return NULL;
    }
    if (c == '0') *special = 1;
    if (c == '1') *special = 2;
    if (c == 'B') *special = 3;
    if (xxd_digit(c)) return ops[c - '0'];
    if (c >= 'A' && c <= 'Z') return ops[c - 'A' + 10];
    return NULL;
}
static char *ms_scoped(ms_state *s, int symbol, int *special, char **class_name)
{
    char *parts[XXD_MAX_DEPTH] = {0};
    unsigned count = 0, i;
    unsigned leaf_name_count = s->name_count;
    unsigned leaf_spelled_name_count = s->spelled_name_count;
    int leaf_function_template = symbol && xxd_starts(s->p, "?$");
    xxd_buffer b = {0};
    const char *op = NULL;
    if (s->depth++ >= XXD_MAX_DEPTH) {
        --s->depth;
        return NULL;
    }
    if (symbol && s->p < s->end && *s->p == '?' && !xxd_starts(s->p, "?$")) {
        op = ms_operator(s, special);
        if (!op) goto fail;
        parts[count++] = xxd_strdup(op);
    } else {
        parts[count++] = ms_component(s);
    }
    if (!parts[0]) goto fail;
    /* Function-template leaf names are parsed with an isolated template
     * back-reference context, but the rendered leaf itself is not a name
     * back-reference.  Scope components that follow it are. */
    if (leaf_function_template) {
        while (s->name_count > leaf_name_count) {
            free(s->names[--s->name_count]);
            s->names[s->name_count] = NULL;
        }
        s->spelled_name_count = leaf_spelled_name_count;
    }
    while (s->p < s->end && *s->p != '@') {
        if (count >= XXD_MAX_DEPTH) goto fail;
        parts[count] = ms_component(s);
        if (!parts[count++]) goto fail;
    }
    if (!ms_accept(s, '@')) goto fail;
    if (class_name && count >= 2) {
        *class_name = xxd_strdup(parts[1]);
        if (!*class_name) goto fail;
    }
    if (symbol && (*special == 1 || *special == 2)) {
        xxd_buffer ctor = {0};
        const char *template_start;
        if (count < 2) goto fail;
        if (*special == 2) xxd_char(&ctor, '~');
        template_start = strchr(parts[1], '<');
        xxd_append_n(&ctor, parts[1], template_start ? (size_t)(template_start - parts[1]) : strlen(parts[1]));
        free(parts[0]);
        parts[0] = xxd_take(&ctor);
        if (!parts[0]) goto fail;
    }
    for (i = count; i > 0; --i) {
        if (i != count) xxd_append(&b, "::");
        xxd_append(&b, parts[i - 1]);
    }
    for (i = 0; i < count; ++i) free(parts[i]);
    --s->depth;
    return xxd_take(&b);
fail:
    for (i = 0; i < count; ++i) free(parts[i]);
    xxd_dispose(&b);
    --s->depth;
    return NULL;
}
static const char *ms_call(ms_state *s)
{
    char c;
    if (s->p == s->end) return NULL;
    c = *s->p++;
    switch (c) {
        case 'A': return s->mode == XXDEMANGLE_MODE_MSVC64 ? "__fastcall" : "__cdecl";
        case 'B': return "__cdecl";
        case 'C':
        case 'D': return "__pascal";
        case 'E':
        case 'F': return "__thiscall";
        case 'G':
        case 'H': return "__stdcall";
        case 'I':
        case 'J': return "__fastcall";
        case 'M':
        case 'N': return "__clrcall";
        case 'O':
        case 'P': return "__eabi";
        case 'Q': return "__vectorcall";
        case 'S': return "__swiftcall";
        default: return NULL;
    }
}
static int ms_cv(ms_state *s)
{
    if (s->p == s->end || *s->p < 'A' || *s->p > 'D') return -1;
    return *s->p++ - 'A';
}
static void ms_extended(ms_state *s)
{
    while (s->p < s->end && (*s->p == 'E' || *s->p == 'F' || *s->p == 'I')) ++s->p;
}
static char *ms_params(ms_state *s)
{
    xxd_buffer b = {0};
    unsigned count = 0;
    if (ms_accept(s, 'X')) return xxd_strdup("void");
    while (s->p < s->end && *s->p != '@') {
        ms_type t = {NULL, NULL};
        const char *start = s->p;
        char *arg;
        if (ms_accept(s, 'Z')) {
            if (count) xxd_append(&b, ", ");
            xxd_append(&b, "...");
            return xxd_take(&b);
        }
        if (xxd_digit(*s->p)) {
            unsigned i = (unsigned)(*s->p++ - '0');
            if (i < s->arg_count) t = ms_copy(&s->args[i]);
        } else {
            t = ms_parse_type(s);
            if (ms_valid(&t) && s->p - start > 1 && s->arg_count < 10) {
                unsigned i = s->arg_count;
                s->args[i] = ms_copy(&t);
                if (!ms_valid(&s->args[i])) {
                    ms_free_type(&s->args[i]);
                    ms_free_type(&t);
                    goto fail;
                }
                ++s->arg_count;
            }
        }
        arg = ms_render(&t, "");
        ms_free_type(&t);
        if (!arg) goto fail;
        if (!strcmp(arg, "void") || !strcmp(arg, "...")) {
            free(arg);
            goto fail;
        }
        if (count++) xxd_append(&b, ", ");
        xxd_append(&b, arg);
        free(arg);
    }
    if (!count || !ms_accept(s, '@')) goto fail;
    return xxd_take(&b);
fail:
    xxd_dispose(&b);
    return NULL;
}
static ms_type ms_function_type(ms_state *s, int member)
{
    ms_type t = {NULL, NULL};
    const char *call;
    char *params = NULL;
    xxd_buffer core = {0};
    int qual = 0;
    char ref = 0;
    if (member) {
        ms_extended(s);
        if (s->p < s->end && (*s->p == 'G' || *s->p == 'H')) ref = *s->p++;
        qual = ms_cv(s);
        if (qual < 0) goto fail;
    }
    call = ms_call(s);
    if (!call) goto fail;
    t = ms_parse_type(s);
    if (!ms_valid(&t)) goto fail;
    params = ms_params(s);
    if (!params || !ms_accept(s, 'Z')) goto fail;
    xxd_char(&core, '(');
    xxd_append(&core, call);
    xxd_append(&core, " #)(");
    xxd_append(&core, params);
    xxd_char(&core, ')');
    if (qual) xxd_append(&core, qual == 1 ? " const" : qual == 2 ? " volatile" : " const volatile");
    if (ref) xxd_append(&core, ref == 'G' ? " &" : " &&");
    if (core.failed || !ms_set_decl(&t, core.data)) goto fail;
    free(params);
    xxd_dispose(&core);
    return t;
fail:
    free(params);
    xxd_dispose(&core);
    ms_free_type(&t);
    return t;
}
static ms_type ms_parse_type(ms_state *s)
{
    ms_type t = {NULL, NULL};
    char c = 0;
    const char *base = NULL;
    int qual = 0;
    int rvalue_volatile = 0;
    if (s->depth++ >= XXD_MAX_DEPTH || s->p == s->end) goto fail;
    if (ms_accept(s, '?')) {
        qual = ms_cv(s);
        if (qual < 0) goto fail;
    }
    if (ms_prefix(s, "$$T")) base = "std::nullptr_t";
    else if (ms_prefix(s, "$$Q")) c = '&';
    else if (ms_prefix(s, "$$R")) {
        c = '&';
        rvalue_volatile = 1;
    } else if (ms_prefix(s, "$$A6")) {
        t = ms_function_type(s, 0);
        goto done;
    } else if (ms_prefix(s, "$$A8@@")) {
        t = ms_function_type(s, 1);
        goto done;
    } else if (ms_prefix(s, "$$C")) {
        int cv = ms_cv(s);
        if (cv < 0) goto fail;
        t = ms_parse_type(s);
        if (!ms_qualify(&t, cv)) goto fail;
        goto done;
    } else {
        if (s->p == s->end) goto fail;
        c = *s->p++;
    }
    if (base) {
        t.base = xxd_strdup(base);
        t.decl = xxd_strdup("#");
        goto done;
    }
    if (c == 'P' || c == 'Q' || c == 'R' || c == 'S' || c == 'A' || c == '&') {
        int cv;
        char *owner = NULL;
        xxd_buffer core = {0};
        int ptr = c != 'A' && c != '&';
        char managed = 0;
        ms_extended(s);
        if (ms_prefix(s, "$A")) managed = '^';
        else if (ms_prefix(s, "$C")) managed = '%';
        if (managed) s->managed_name_backrefs = 1;
        if (ms_accept(s, '6')) {
            t = ms_function_type(s, 0);
        } else if (ms_accept(s, '8')) {
            int dummy = 0;
            owner = ms_scoped(s, 0, &dummy, NULL);
            if (owner) t = ms_function_type(s, 1);
        } else {
            if (s->p == s->end) goto pointer_fail;
            if (*s->p >= 'Q' && *s->p <= 'T') {
                cv = *s->p++ - 'Q';
                {
                    int dummy = 0;
                    owner = ms_scoped(s, 0, &dummy, NULL);
                }
                if (!owner) goto pointer_fail;
            } else {
                cv = ms_cv(s);
                if (cv < 0) goto pointer_fail;
            }
            ms_prefix(s, "__Z");
            t = ms_parse_type(s);
            if (!ms_qualify(&t, cv)) goto pointer_fail;
        }
        if (!ms_valid(&t)) goto pointer_fail;
        {
            const char *hole = strchr(t.decl, '#');
            int paren = hole && (hole[1] == '[' || hole[1] == '(');
            if (paren) xxd_char(&core, '(');
            if (owner) {
                xxd_append(&core, owner);
                xxd_append(&core, "::");
            }
            if (managed) xxd_char(&core, managed);
            else xxd_append(&core, ptr ? "*" : c == 'A' ? "&" : "&&");
            if (rvalue_volatile) xxd_append(&core, " volatile ");
            else if (c == 'Q') xxd_append(&core, " const ");
            else if (c == 'R') xxd_append(&core, " volatile ");
            else if (c == 'S') xxd_append(&core, " const volatile ");
            xxd_char(&core, '#');
            if (paren) xxd_char(&core, ')');
        }
        if (core.failed || !ms_set_decl(&t, core.data)) goto pointer_fail;
        free(owner);
        xxd_dispose(&core);
        goto done;
    pointer_fail:
        free(owner);
        xxd_dispose(&core);
        goto fail;
    }
    if (c == 'Y') {
        uint64_t rank, n;
        int neg;
        xxd_buffer dims = {0};
        unsigned i;
        if (!ms_number(s, &rank, &neg) || neg || rank == 0 || rank > XXD_MAX_DEPTH) goto fail;
        xxd_char(&dims, '#');
        for (i = 0; i < (unsigned)rank; ++i) {
            char text[32];
            if (!ms_number(s, &n, &neg) || neg) {
                xxd_dispose(&dims);
                goto fail;
            }
            snprintf(text, sizeof(text), "[%llu]", (unsigned long long)n);
            xxd_append(&dims, text);
        }
        t = ms_parse_type(s);
        if (!ms_valid(&t) || dims.failed || !ms_set_decl(&t, dims.data)) {
            xxd_dispose(&dims);
            goto fail;
        }
        xxd_dispose(&dims);
        goto done;
    }
    if (c == 'T' || c == 'U' || c == 'V' || c == 'W') {
        int dummy = 0;
        char *name;
        xxd_buffer b = {0};
        if (c == 'W' && !ms_accept(s, '4')) goto fail;
        name = ms_scoped(s, 0, &dummy, NULL);
        if (!name) goto fail;
        xxd_append(&b, c == 'T' ? "union " : c == 'U' ? "struct " : c == 'V' ? "class " : "enum ");
        xxd_append(&b, name);
        free(name);
        t.base = xxd_take(&b);
        t.decl = xxd_strdup("#");
        goto done;
    }
    switch (c) {
        case 'X': base = "void"; break;
        case 'C': base = "signed char"; break;
        case 'D': base = "char"; break;
        case 'E': base = "unsigned char"; break;
        case 'F': base = "short"; break;
        case 'G': base = "unsigned short"; break;
        case 'H': base = "int"; break;
        case 'I': base = "unsigned int"; break;
        case 'J': base = "long"; break;
        case 'K': base = "unsigned long"; break;
        case 'M': base = "float"; break;
        case 'N': base = "double"; break;
        case 'O': base = "long double"; break;
        case '_':
            if (s->p == s->end) goto fail;
            switch (*s->p++) {
                case 'J': base = "__int64"; break;
                case 'K': base = "unsigned __int64"; break;
                case 'N': base = "bool"; break;
                case 'Q': base = "char8_t"; break;
                case 'S': base = "char16_t"; break;
                case 'U': base = "char32_t"; break;
                case 'W': base = "wchar_t"; break;
                default: goto fail;
            }
            break;
        default: goto fail;
    }
    t.base = xxd_strdup(base);
    t.decl = xxd_strdup("#");
done:
    if (!ms_valid(&t) || !ms_qualify(&t, qual)) goto fail;
    --s->depth;
    return t;
fail:
    ms_free_type(&t);
    --s->depth;
    return t;
}

static char *ms_parse_symbol(ms_state *s, int require_end)
{
    const char *symbol = s->p;
    char *name = NULL, *class_name = NULL, *params = NULL, *result = NULL;
    ms_type type = {NULL, NULL};
    xxd_buffer out = {0};
    const char *access = "", *call = NULL;
    int special = 0, qual = 0, member = 0, is_static = 0, is_virtual = 0, is_thunk = 0;
    uint64_t thunk_adjustment = 0;
    int thunk_negative = 0;
    char ref = 0, code;
    if (*symbol == 'N') {
        xxd_buffer encoded = {0};
        char *itanium;
        xxd_append(&encoded, "_Z");
        xxd_append(&encoded, symbol);
        if (encoded.failed) {
            xxd_dispose(&encoded);
            return NULL;
        }
        itanium = xxd_itanium(encoded.data, XXDEMANGLE_MODE_GNU_V3);
        xxd_dispose(&encoded);
        return itanium;
    }
    if (xxd_starts(symbol, ".?A")) {
        char *decl;
        s->p = symbol + 3;
        type = ms_parse_type(s);
        if (!ms_valid(&type) || (require_end && s->p != s->end)) goto done;
        decl = ms_render(&type, "");
        if (!decl) goto done;
        xxd_append(&out, decl);
        free(decl);
        goto finish;
    }
    if (xxd_starts(symbol, "??_R0")) {
        char *decl;
        s->p = symbol + 5;
        type = ms_parse_type(s);
        if (!ms_valid(&type)) goto done;
        if (ms_accept(s, '@')) {
        }
        if (!ms_accept(s, '8') || (require_end && s->p != s->end)) goto done;
        decl = ms_render(&type, "");
        if (!decl) goto done;
        xxd_append(&out, decl);
        xxd_append(&out, " `RTTI Type Descriptor'");
        free(decl);
        goto finish;
    }
    if (*symbol != '?') return NULL;
    s->p = symbol + 1;
    if (s->end - s->p >= 3 && s->p[0] == '?' && s->p[1] == '_' && (s->p[2] == '7' || s->p[2] == '8')) {
        char table = s->p[2];
        char *target = NULL, *secondary_target = NULL;
        s->p += 3;
        name = ms_scoped(s, 0, &special, NULL);
        if (!name || s->p == s->end || (*s->p != '6' && *s->p != '7')) goto done;
        ++s->p;
        qual = ms_cv(s);
        if (qual < 0) goto done;
        if (!ms_accept(s, '@')) {
            target = ms_scoped(s, 0, &special, NULL);
            if (!target) goto done;
            if (s->p < s->end && *s->p != '@') {
                secondary_target = ms_scoped(s, 0, &special, NULL);
                if (!secondary_target) {
                    free(target);
                    goto done;
                }
            }
            ms_accept(s, '@');
        }
        if (qual) xxd_append(&out, qual == 1 ? "const " : qual == 2 ? "volatile " : "const volatile ");
        xxd_append(&out, name);
        xxd_append(&out, table == '7' ? "::`vftable'" : "::`vbtable'");
        if (target) {
            xxd_append(&out, "{for `");
            xxd_append(&out, target);
            if (secondary_target) {
                xxd_append(&out, "'s `");
                xxd_append(&out, secondary_target);
            }
            xxd_append(&out, "'}");
        }
        free(target);
        free(secondary_target);
        goto finish;
    }
    name = ms_scoped(s, 1, &special, &class_name);
    if (!name || s->p == s->end) goto done;
    ms_prefix(s, "$$F");
    if (s->p == s->end) goto done;
    code = *s->p++;
    if (code >= '0' && code <= '4') {
        char *decl;
        type = ms_parse_type(s);
        if (!ms_valid(&type)) goto done;
        ms_extended(s);
        qual = ms_cv(s);
        if (qual < 0 || !ms_qualify(&type, qual)) goto done;
        if (code == '0') access = "private: static ";
        else if (code == '1') access = "protected: static ";
        else if (code == '2') access = "public: static ";
        decl = ms_render(&type, name);
        if (!decl) goto done;
        xxd_append(&out, access);
        xxd_append(&out, decl);
        free(decl);
    } else {
        char *decl;
        xxd_buffer core = {0};
        if (code == '9') {
            xxd_append(&out, "extern \"C\" ");
            xxd_append(&out, name);
            goto finish;
        }
        switch (code) {
            case 'A':
            case 'B':
                access = "private: ";
                member = 1;
                break;
            case 'C':
            case 'D':
                access = "private: ";
                is_static = 1;
                break;
            case 'E':
            case 'F':
                access = "private: ";
                member = 1;
                is_virtual = 1;
                break;
            case 'I':
            case 'J':
                access = "protected: ";
                member = 1;
                break;
            case 'K':
            case 'L':
                access = "protected: ";
                is_static = 1;
                break;
            case 'M':
            case 'N':
                access = "protected: ";
                member = 1;
                is_virtual = 1;
                break;
            case 'Q':
            case 'R':
                access = "public: ";
                member = 1;
                break;
            case 'S':
            case 'T':
                access = "public: ";
                is_static = 1;
                break;
            case 'U':
            case 'V':
                access = "public: ";
                member = 1;
                is_virtual = 1;
                break;
            case 'W':
                access = "public: ";
                member = 1;
                is_virtual = 1;
                is_thunk = 1;
                if (!ms_number(s, &thunk_adjustment, &thunk_negative)) goto done;
                break;
            case 'Y':
            case 'Z': break;
            default: goto done;
        }
        if (member) {
            ms_extended(s);
            if (ms_prefix(s, "$A")) s->managed_name_backrefs = 1;
            if (s->p < s->end && (*s->p == 'G' || *s->p == 'H')) ref = *s->p++;
            qual = ms_cv(s);
            if (qual < 0) goto done;
        }
        call = ms_call(s);
        if (!call) goto done;
        if (special == 1 || special == 2) {
            if (!ms_accept(s, '@')) goto done;
            type.base = xxd_strdup("");
            type.decl = xxd_strdup("#");
        } else {
            type = ms_parse_type(s);
            if (!ms_valid(&type)) goto done;
        }
        params = ms_params(s);
        if (!params || !ms_accept(s, 'Z')) goto done;
        if (special == 3) {
            char *target = ms_render(&type, "");
            if (!target) goto done;
            {
                xxd_buffer n = {0};
                xxd_append(&n, name);
                xxd_char(&n, ' ');
                xxd_append(&n, target);
                free(name);
                name = xxd_take(&n);
            }
            free(target);
            ms_free_type(&type);
            type.base = xxd_strdup("");
            type.decl = xxd_strdup("#");
        }
        xxd_append(&core, call);
        xxd_char(&core, ' ');
        xxd_append(&core, name);
        if (is_thunk) {
            char adjustment[64];
            snprintf(adjustment, sizeof(adjustment), "`adjustor{%s%llu}'", thunk_negative ? "-" : "", (unsigned long long)thunk_adjustment);
            xxd_append(&core, adjustment);
        }
        xxd_char(&core, '(');
        xxd_append(&core, params);
        xxd_char(&core, ')');
        if (qual) xxd_append(&core, qual == 1 ? " const" : qual == 2 ? " volatile" : " const volatile");
        if (ref) xxd_append(&core, ref == 'G' ? " &" : " &&");
        decl = core.failed ? NULL : ms_render(&type, core.data);
        xxd_dispose(&core);
        if (!decl) goto done;
        if (is_thunk) xxd_append(&out, "[thunk]:");
        xxd_append(&out, access);
        if (is_static) xxd_append(&out, "static ");
        if (is_virtual) xxd_append(&out, "virtual ");
        xxd_append(&out, decl);
        free(decl);
    }
finish:
    if (!require_end || s->p == s->end) result = xxd_take(&out);
done:
    free(name);
    free(class_name);
    free(params);
    ms_free_type(&type);
    xxd_dispose(&out);
    return result;
}

char *xxd_msvc(const char *symbol, xxdemangle_mode mode)
{
    ms_state s = {0};
    char *result;
    if (!symbol) return NULL;
    s.p = symbol;
    s.end = symbol + strlen(symbol);
    s.mode = mode;
    result = ms_parse_symbol(&s, 1);
    ms_clear(&s);
    return result;
}
