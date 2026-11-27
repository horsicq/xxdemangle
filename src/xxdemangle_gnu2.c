/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle_internal.h"

/* GNU 2 / ARM / Tru64 grammar. Kept independent of libiberty and any global
 * demangler state. Unsupported expression encodings are left unchanged. */
typedef struct gnu_parser {
    const char *p, *end;
    unsigned depth;
    char *remembered[256];
    size_t remembered_count;
    char *templates[64];
    size_t template_count;
} gnu_parser;

static char *gnu_type(gnu_parser *parser);
static char *gnu_name(gnu_parser *parser);

static char *gnu_replace_hole(const char *text, const char *declarator)
{
    const char *hole = strchr(text, '#');
    xxd_buffer out = {0};
    if (!hole) return NULL;
    xxd_append_n(&out, text, (size_t)(hole - text));
    xxd_append(&out, declarator);
    xxd_append(&out, hole + 1);
    return xxd_take(&out);
}

static int number(gnu_parser *parser, size_t *value)
{
    size_t n = 0;
    const char *p = parser->p;
    if (!xxd_digit(*p)) return 0;
    while (xxd_digit(*p)) {
        unsigned digit = (unsigned)(*p++ - '0');
        if (n > (XXD_MAX_INPUT - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    parser->p = p;
    *value = n;
    return 1;
}

static int count(gnu_parser *parser, size_t *value)
{
    const char *start = parser->p;
    if (!number(parser, value)) return 0;
    if (*parser->p == '_') ++parser->p;
    else {
        *value = (size_t)(*start - '0');
        parser->p = start + 1;
    }
    return 1;
}

static void cleanup(gnu_parser *parser)
{
    size_t i;
    for (i = 0; i < parser->remembered_count; ++i) free(parser->remembered[i]);
    for (i = 0; i < parser->template_count; ++i) free(parser->templates[i]);
}

static int remember(gnu_parser *parser, const char *type)
{
    char *copy;
    if (parser->remembered_count == 256) return 0;
    copy = xxd_strdup(type);
    if (!copy) return 0;
    parser->remembered[parser->remembered_count++] = copy;
    return 1;
}

static char *gnu_template(gnu_parser *parser)
{
    xxd_buffer out = {0};
    char *name = NULL, *type = NULL;
    size_t length, argc, i;
    ++parser->p;
    if (!xxd_length(&parser->p, parser->end, &length)) return NULL;
    name = xxd_strndup(parser->p, length);
    parser->p += length;
    if (!name || !count(parser, &argc) || argc > 64) goto fail;
    xxd_append(&out, name);
    xxd_char(&out, '<');
    for (i = 0; i < argc; ++i) {
        if (i) xxd_append(&out, ", ");
        if (*parser->p == 'Z') {
            ++parser->p;
            type = gnu_type(parser);
            if (!type) goto fail;
            xxd_append(&out, type);
            free(type);
            type = NULL;
        } else {
            const char *start;
            int wrapped = 0;
            type = gnu_type(parser);
            if (!type) goto fail;
            /* Integral template arguments. Floating/expression values fail. */
            if (strcmp(type, "int") && strcmp(type, "unsigned int") && strcmp(type, "long") && strcmp(type, "unsigned long") && strcmp(type, "bool") &&
                strcmp(type, "char"))
                goto fail;
            free(type);
            type = NULL;
            if (*parser->p == '_') {
                ++parser->p;
                wrapped = 1;
            }
            if (*parser->p == 'm') {
                xxd_char(&out, '-');
                ++parser->p;
            }
            start = parser->p;
            if (!number(parser, &length)) goto fail;
            xxd_append_n(&out, start, (size_t)(parser->p - start));
            if (wrapped) {
                if (*parser->p != '_') goto fail;
                ++parser->p;
            }
        }
    }
    if (out.length && out.data[out.length - 1] == '>') xxd_char(&out, ' ');
    xxd_char(&out, '>');
    free(name);
    return xxd_take(&out);
fail:
    free(name);
    free(type);
    xxd_dispose(&out);
    return NULL;
}

static char *gnu_cfront_identifier(const char *text, size_t length)
{
    const char *marker = NULL, *p, *end = text + length;
    size_t encoded_length = 0;
    gnu_parser nested = {0};
    xxd_buffer out = {0};
    char *type = NULL;
    for (p = text; p + 6 <= end; ++p)
        if (!memcmp(p, "__pt__", 6)) {
            marker = p;
            break;
        }
    if (!marker) return xxd_strndup(text, length);
    if (marker == text || !xxd_append_n(&out, text, (size_t)(marker - text))) goto fail;
    p = marker + 6;
    if (p == end || !xxd_digit(*p)) goto fail;
    while (p < end && xxd_digit(*p)) {
        unsigned digit = (unsigned)(*p++ - '0');
        if (encoded_length > (XXD_MAX_INPUT - digit) / 10u) goto fail;
        encoded_length = encoded_length * 10u + digit;
    }
    if (!encoded_length || p == end || *p != '_' || encoded_length > (size_t)(end - p) || p + encoded_length != end) goto fail;
    nested.p = p + 1;
    nested.end = p + encoded_length;
    type = gnu_type(&nested);
    if (!type || nested.p != nested.end || !xxd_char(&out, '<') || !xxd_append(&out, type) || !xxd_char(&out, '>')) goto fail;
    cleanup(&nested);
    free(type);
    return xxd_take(&out);
fail:
    cleanup(&nested);
    free(type);
    xxd_dispose(&out);
    return NULL;
}

static char *gnu_name(gnu_parser *parser)
{
    xxd_buffer out = {0};
    char *part;
    size_t components = 1, length, i;
    if (++parser->depth > XXD_MAX_DEPTH) {
        --parser->depth;
        return NULL;
    }
    if (*parser->p == 'Q') {
        ++parser->p;
        if (*parser->p == '_') {
            ++parser->p;
            if (!number(parser, &components) || *parser->p != '_') goto fail;
            ++parser->p;
        } else {
            if (!xxd_digit(*parser->p)) goto fail;
            components = (size_t)(*parser->p++ - '0');
            if (*parser->p == '_') ++parser->p; /* IBM XL Q2_1X1Y form */
        }
    }
    if (!components || components > 128) goto fail;
    for (i = 0; i < components; ++i) {
        if (*parser->p == 't') part = gnu_template(parser);
        else {
            if (!xxd_length(&parser->p, parser->end, &length)) goto fail;
            part = gnu_cfront_identifier(parser->p, length);
            parser->p += length;
        }
        if (!part) goto fail;
        if (parser->p < parser->end && *parser->p == 'X') {
            xxd_buffer specialized = {0};
            char *argument = NULL;
            unsigned arguments = 0;
            ++parser->p;
            if (parser->p < parser->end && *parser->p == 'T') ++parser->p;
            xxd_append(&specialized, part);
            xxd_char(&specialized, '<');
            while (parser->p < parser->end && *parser->p != '_') {
                argument = gnu_type(parser);
                if (!argument) {
                    xxd_dispose(&specialized);
                    free(part);
                    goto fail;
                }
                if (arguments++) xxd_append(&specialized, ", ");
                xxd_append(&specialized, argument);
                free(argument);
                argument = NULL;
            }
            if (!arguments || parser->p == parser->end || *parser->p++ != '_') {
                xxd_dispose(&specialized);
                free(part);
                goto fail;
            }
            free(part);
            xxd_char(&specialized, '>');
            part = xxd_take(&specialized);
        }
        if (i) xxd_append(&out, "::");
        xxd_append(&out, part);
        free(part);
    }
    --parser->depth;
    return xxd_take(&out);
fail:
    --parser->depth;
    xxd_dispose(&out);
    return NULL;
}

static const char *builtin(char code)
{
    switch (code) {
        case 'v': return "void";
        case 'x': return "long long";
        case 'l': return "long";
        case 'i': return "int";
        case 's': return "short";
        case 'b': return "bool";
        case 'c': return "char";
        case 'w': return "wchar_t";
        case 'r': return "long double";
        case 'd': return "double";
        case 'f': return "float";
        default: return NULL;
    }
}

static char *gnu_type(gnu_parser *parser)
{
    char code, *inner = NULL, *argument = NULL, *function_result = NULL;
    const char *base;
    xxd_buffer out = {0}, function_args = {0};
    size_t n;
    if (++parser->depth > XXD_MAX_DEPTH || parser->p >= parser->end) goto fail;
    code = *parser->p;
    if (code == 'Q' || code == 't' || xxd_digit(code)) {
        inner = gnu_name(parser);
        if (!inner) goto fail;
        --parser->depth;
        return inner;
    }
    ++parser->p;
    if (code == 'T') {
        if (!count(parser, &n) || n >= parser->remembered_count) goto fail;
        inner = xxd_strdup(parser->remembered[n]);
    } else if (code == 'X' || code == 'Y') {
        size_t unused;
        if (!count(parser, &n) || !count(parser, &unused) || n >= parser->template_count) goto fail;
        inner = xxd_strdup(parser->templates[n]);
    } else if (code == 'P' || code == 'p' || code == 'R' || code == 'O' || code == 'C' || code == 'V' || code == 'u' || code == 'U' || code == 'S') {
        char *declared = NULL;
        inner = gnu_type(parser);
        if (!inner) goto fail;
        /* Do not guess complex array/function pointer declarators. */
        if ((code == 'P' || code == 'p' || code == 'R' || code == 'O') && strchr(inner, '[')) goto fail;
        if (strchr(inner, '#') && (code == 'P' || code == 'p' || code == 'R' || code == 'O')) {
            declared = gnu_replace_hole(inner, code == 'P' || code == 'p' ? "*" : code == 'R' ? "&" : "&&");
            free(inner);
            inner = declared;
            if (!inner) goto fail;
        } else if (code == 'U' || code == 'S') {
            if (strchr(inner, '*') || strchr(inner, '&') || strchr(inner, '[') ||
                (strcmp(inner, "char") && strcmp(inner, "short") && strcmp(inner, "int") && strcmp(inner, "long") && strcmp(inner, "long long")))
                goto fail;
            xxd_append(&out, code == 'U' ? "unsigned " : "signed ");
            xxd_append(&out, inner);
        } else {
            xxd_append(&out, inner);
            xxd_append(&out, code == 'P' || code == 'p' ? " *"
                             : code == 'R'              ? " &"
                             : code == 'O'              ? " &&"
                             : code == 'C'              ? " const"
                             : code == 'V'              ? " volatile"
                                                        : " __restrict");
        }
        if (out.length) {
            free(inner);
            inner = xxd_take(&out);
        }
    } else if (code == 'F') {
        unsigned argc = 0;
        while (parser->p < parser->end && *parser->p != '_') {
            argument = gnu_type(parser);
            if (!argument) goto function_fail;
            if (argc++) xxd_append(&function_args, ", ");
            xxd_append(&function_args, argument);
            free(argument);
            argument = NULL;
        }
        if (parser->p == parser->end || *parser->p++ != '_') goto function_fail;
        function_result = gnu_type(parser);
        if (!function_result) goto function_fail;
        xxd_append(&out, function_result);
        xxd_append(&out, " (#)(");
        xxd_append_n(&out, function_args.data, function_args.length);
        xxd_char(&out, ')');
        free(function_result);
        function_result = NULL;
        xxd_dispose(&function_args);
        inner = xxd_take(&out);
    } else if (code == 'A') {
        const char *start = parser->p;
        if (!number(parser, &n) || *parser->p != '_') goto fail;
        ++parser->p;
        inner = gnu_type(parser);
        if (!inner) goto fail;
        xxd_append(&out, inner);
        xxd_char(&out, '[');
        xxd_append_n(&out, start, (size_t)(strchr(start, '_') - start));
        xxd_char(&out, ']');
        free(inner);
        inner = xxd_take(&out);
    } else {
        base = builtin(code);
        if (!base) goto fail;
        inner = xxd_strdup(base);
    }
    --parser->depth;
    return inner;
function_fail:
    free(argument);
    free(function_result);
    xxd_dispose(&function_args);
fail:
    --parser->depth;
    free(inner);
    xxd_dispose(&out);
    return NULL;
}

static char *gnu_args(gnu_parser *parser)
{
    xxd_buffer out = {0};
    char *type = NULL;
    size_t argc = 0;
    xxd_char(&out, '(');
    while (parser->p < parser->end && *parser->p != '_') {
        size_t repetitions = 1, index = 0, i;
        if (*parser->p == 'e') {
            ++parser->p;
            xxd_append(&out, argc ? ",..." : "...");
            ++argc;
            break;
        }
        if (*parser->p == 'N' || *parser->p == 'T') {
            char code = *parser->p++;
            if (code == 'N' && !count(parser, &repetitions)) goto fail;
            if (!count(parser, &index) || !repetitions || repetitions > 256) goto fail;
            /* GNU v2 uses zero-based T0 references while IBM XL emits T1 for
             * the first remembered argument.  The encodings are unambiguous
             * when the requested zero-based slot does not exist. */
            if (index >= parser->remembered_count) {
                if (!index || index - 1 >= parser->remembered_count) goto fail;
                --index;
            }
            type = xxd_strdup(parser->remembered[index]);
        } else {
            type = gnu_type(parser);
            if (!type || !remember(parser, type)) goto fail;
        }
        if (!type) goto fail;
        if (!strcmp(type, "void") && (argc || repetitions != 1 || (parser->p < parser->end && *parser->p != '_'))) goto fail;
        for (i = 0; i < repetitions; ++i) {
            if (argc++ >= 256) goto fail;
            if (argc > 1) xxd_append(&out, ", ");
            xxd_append(&out, type);
        }
        free(type);
        type = NULL;
    }
    if (!argc) xxd_append(&out, "void");
    xxd_char(&out, ')');
    return xxd_take(&out);
fail:
    free(type);
    xxd_dispose(&out);
    return NULL;
}

static const char *operator_name(const char *name, size_t length)
{
    static const char *const ops[][2] = {
        {"nw", "operator new"}, {"dl", "operator delete"}, {"vn", "operator new []"}, {"vd", "operator delete []"}, {"as", "operator="},   {"ne", "operator!="},
        {"eq", "operator=="},   {"ge", "operator>="},      {"gt", "operator>"},       {"le", "operator<="},         {"lt", "operator<"},   {"pl", "operator+"},
        {"apl", "operator+="},  {"mi", "operator-"},       {"ami", "operator-="},     {"ml", "operator*"},          {"aml", "operator*="}, {"md", "operator%"},
        {"amd", "operator%="},  {"dv", "operator/"},       {"adv", "operator/="},     {"aa", "operator&&"},         {"oo", "operator||"},  {"nt", "operator!"},
        {"pp", "operator++"},   {"mm", "operator--"},      {"or", "operator|"},       {"aor", "operator|="},        {"er", "operator^"},   {"aer", "operator^="},
        {"ad", "operator&"},    {"aad", "operator&="},     {"co", "operator~"},       {"cl", "operator()"},         {"ls", "operator<<"},  {"als", "operator<<="},
        {"rs", "operator>>"},   {"ars", "operator>>="},    {"rf", "operator->"},      {"vc", "operator[]"},         {"cm", "operator,"},   {"rm", "operator->*"}};
    size_t i;
    for (i = 0; i < sizeof(ops) / sizeof(ops[0]); ++i)
        if (strlen(ops[i][0]) == length && !memcmp(name, ops[i][0], length)) return ops[i][1];
    return NULL;
}

static char *try_function(const char *symbol, const char *signature, const char *function, size_t function_length, int ctor, int dtor, int implicit_function, int tru64)
{
    gnu_parser parser = {0};
    xxd_buffer out = {0}, quals = {0}, tmpl = {0};
    char *cls = NULL, *args = NULL, *ret = NULL;
    const char *bare = NULL;
    int expect_return = 0, has_function_syntax = implicit_function;
    parser.p = signature;
    parser.end = symbol + strlen(symbol);
    while (*parser.p == 'C' || *parser.p == 'V') {
        has_function_syntax = 1;
        xxd_append(&quals, *parser.p++ == 'C' ? " const" : " volatile");
    }
    if (xxd_digit(*parser.p) || *parser.p == 'Q' || *parser.p == 't') {
        const char *p;
        cls = gnu_name(&parser);
        if (!cls || !remember(&parser, cls)) goto fail;
        bare = cls;
        for (p = cls; *p; ++p)
            if (xxd_starts(p, "::")) bare = p + 2;
    }
    if ((ctor || dtor) && !bare) goto fail;
    if (*parser.p == 'S') {
        has_function_syntax = 1;
        ++parser.p;
    }
    if (*parser.p == 'H') {
        size_t n, i;
        ++parser.p;
        has_function_syntax = 1;
        expect_return = 1;
        if (!count(&parser, &n) || n > 64) goto fail;
        xxd_char(&tmpl, '<');
        for (i = 0; i < n; ++i) {
            char *type;
            if (*parser.p++ != 'Z') goto fail;
            type = gnu_type(&parser);
            if (!type) goto fail;
            parser.templates[parser.template_count++] = type;
            if (i) xxd_append(&tmpl, ", ");
            xxd_append(&tmpl, type);
        }
        if (tmpl.length && tmpl.data[tmpl.length - 1] == '>') xxd_char(&tmpl, ' ');
        xxd_char(&tmpl, '>');
        if (*parser.p == '_') ++parser.p;
    }
    if (*parser.p == 'F' || (tru64 && !expect_return && *parser.p == 'X')) {
        has_function_syntax = 1;
        ++parser.p;
    }
    if (parser.p < parser.end) has_function_syntax = 1;
    if (!has_function_syntax) goto fail;
    args = gnu_args(&parser);
    if (!args) goto fail;
    if (expect_return) {
        if (*parser.p == '_') ++parser.p;
        ret = gnu_type(&parser);
        if (!ret) goto fail;
    }
    if (parser.p != parser.end) goto fail;
    if (ret) {
        xxd_append(&out, ret);
        xxd_char(&out, ' ');
    }
    if (cls) {
        xxd_append(&out, cls);
        xxd_append(&out, "::");
    }
    if (dtor) xxd_char(&out, '~');
    if (ctor || dtor) {
        const char *angle = strchr(bare, '<');
        xxd_append_n(&out, bare, angle ? (size_t)(angle - bare) : strlen(bare));
    } else xxd_append_n(&out, function, function_length);
    if (tmpl.length) xxd_append(&out, tmpl.data);
    xxd_append(&out, args);
    if (quals.length) xxd_append(&out, quals.data);
    cleanup(&parser);
    free(cls);
    free(args);
    free(ret);
    xxd_dispose(&quals);
    xxd_dispose(&tmpl);
    return xxd_take(&out);
fail:
    cleanup(&parser);
    free(cls);
    free(args);
    free(ret);
    xxd_dispose(&quals);
    xxd_dispose(&tmpl);
    xxd_dispose(&out);
    return NULL;
}

static char *try_scoped_data(const char *symbol, const char *signature, const char *name, size_t name_length)
{
    gnu_parser parser = {0};
    xxd_buffer out = {0};
    char *scope = NULL;
    parser.p = signature;
    parser.end = symbol + strlen(symbol);
    if (!xxd_digit(*parser.p) && *parser.p != 'Q' && *parser.p != 't') return NULL;
    scope = gnu_name(&parser);
    if (!scope || parser.p != parser.end) goto fail;
    if (!xxd_append(&out, scope) || !xxd_append(&out, "::") || !xxd_append_n(&out, name, name_length)) goto fail;
    cleanup(&parser);
    free(scope);
    return xxd_take(&out);
fail:
    cleanup(&parser);
    free(scope);
    xxd_dispose(&out);
    return NULL;
}

char *xxd_gnu2(const char *symbol, int tru64)
{
    const char *split;
    unsigned attempts = 0;
    gnu_parser parser = {0};
    xxd_buffer out = {0};
    char *type;
    parser.end = symbol + strlen(symbol);
    split = strstr(symbol, "_GLOBAL_");
    if (split) {
        const char *key = split + 8;
        if (strlen(key) < 4 || (key[0] != '$' && key[0] != '.') || (key[2] != '$' && key[2] != '.')) return NULL;
        if (key[1] == 'I' || key[1] == 'D') {
            xxd_append(&out, key[1] == 'I' ? "global constructors keyed to " : "global destructors keyed to ");
            xxd_append(&out, key + 3);
            return xxd_take(&out);
        }
        if (key[1] == 'N') {
            const char *last = key + 2, *p;
            for (p = last + 1; *p; ++p)
                if (*p == '$' || *p == '.') last = p;
            if (!last[1]) return NULL;
            xxd_append(&out, "{anonymous}::");
            xxd_append(&out, last + 1);
            return xxd_take(&out);
        }
        return NULL;
    }
    if (xxd_starts(symbol, "__ti") || xxd_starts(symbol, "__tf") || xxd_starts(symbol, "__vt_")) {
        int table = symbol[2] == 'v';
        parser.p = symbol + (table ? 5 : 4);
        type = table ? gnu_name(&parser) : gnu_type(&parser);
        if (!type) return NULL;
        if (parser.p != parser.end) {
            free(type);
            return NULL;
        }
        xxd_append(&out, type);
        xxd_append(&out, table ? " virtual table" : symbol[3] == 'i' ? " type_info node" : " type_info function");
        free(type);
        return xxd_take(&out);
    }
    if (xxd_starts(symbol, "_vt$") || xxd_starts(symbol, "_vt.")) {
        const char *p = symbol + 4;
        if (!*p) return NULL;
        while (*p) {
            if (*p == '$' || *p == '.') {
                xxd_append(&out, "::");
                ++p;
            } else xxd_char(&out, *p++);
        }
        xxd_append(&out, " virtual table");
        return xxd_take(&out);
    }
    if (xxd_starts(symbol, "__ct__")) return try_function(symbol, symbol + 6, NULL, 0, 1, 0, 1, tru64);
    if (xxd_starts(symbol, "__dt__")) return try_function(symbol, symbol + 6, NULL, 0, 0, 1, 1, tru64);
    if (xxd_starts(symbol, "_$_") || xxd_starts(symbol, "_._")) return try_function(symbol, symbol + 3, NULL, 0, 0, 1, 1, tru64);
    if (xxd_starts(symbol, "__")) {
        if (xxd_digit(symbol[2]) || symbol[2] == 'Q' || symbol[2] == 't') return try_function(symbol, symbol + 2, NULL, 0, 1, 0, 1, tru64);
        split = strstr(symbol + 2, "__");
        if (split) {
            const char *op = operator_name(symbol + 2, (size_t)(split - symbol - 2));
            if (op) return try_function(symbol, split + 2, op, strlen(op), 0, 0, 1, tru64);
            if (xxd_starts(symbol + 2, "op")) {
                char *name, *result;
                parser.p = symbol + 4;
                parser.end = split;
                type = gnu_type(&parser);
                if (!type) return NULL;
                if (parser.p != split) {
                    free(type);
                    return NULL;
                }
                xxd_append(&out, "operator ");
                xxd_append(&out, type);
                free(type);
                name = xxd_take(&out);
                if (!name) return NULL;
                result = try_function(symbol, split + 2, name, strlen(name), 0, 0, 1, tru64);
                free(name);
                return result;
            }
        }
        return NULL;
    }
    /* Static class data: _<class>$member or _<class>.member. */
    if (symbol[0] == '_' && (xxd_digit(symbol[1]) || symbol[1] == 'Q' || symbol[1] == 't')) {
        parser.p = symbol + 1;
        type = gnu_name(&parser);
        if (!type) return NULL;
        if ((*parser.p != '$' && *parser.p != '.') || !parser.p[1]) {
            free(type);
            return NULL;
        }
        xxd_append(&out, type);
        xxd_append(&out, "::");
        xxd_append(&out, parser.p + 1);
        free(type);
        return xxd_take(&out);
    }
    /* IBM XL exposes a qualified type name directly as Q<n>_... . */
    if (symbol[0] == 'Q') {
        parser.p = symbol;
        type = gnu_name(&parser);
        if (!type || parser.p != parser.end) {
            free(type);
            return NULL;
        }
        return type;
    }
    split = symbol;
    while ((split = strstr(split, "__")) != NULL && ++attempts <= 64) {
        char *result;
        while (split[2] == '_') ++split;
        result = try_function(symbol, split + 2, symbol, (size_t)(split - symbol), 0, 0, 0, tru64);
        if (result) return result;
        result = try_scoped_data(symbol, split + 2, symbol, (size_t)(split - symbol));
        if (result) return result;
        split += 2;
    }
    return NULL;
}
