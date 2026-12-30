/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* MIT licensed. See LICENSE. An independent C implementation of the
 * Itanium families exposed by XDemangle; no platform demangler is required. */
#include "xxdemangle_internal.h"
#include <limits.h>

#define IT_MAX_ITEMS 1024u
#define IT_MAX_ALLOCS 32768u
#define IT_MAX_MEMORY (8u * XXD_MAX_OUTPUT)

typedef enum it_kind {
    IT_TEXT,
    IT_PTR,
    IT_REF,
    IT_RREF,
    IT_QUAL,
    IT_ARRAY,
    IT_FUNCTION,
    IT_MEMBER,
    IT_PACK,
    IT_ARGUMENT_PACK
} it_kind;

typedef struct it_type {
    it_kind kind;
    unsigned qualifiers; /* r/V/K flags; zero for a vendor U qualifier. */
    const char *text;
    struct it_type *child;
    struct it_type *owner;
    struct it_type **items;
    size_t item_count;
} it_type;

typedef struct it_memory {
    struct it_memory *next;
    void *data;
} it_memory;

typedef struct it_context {
    const char *p, *end;
    xxdemangle_mode mode;
    unsigned depth, steps, allocations;
    size_t memory;
    int failed;
    unsigned suppress_return;
    it_memory *blocks;
    it_type *subs[IT_MAX_ITEMS];
    size_t sub_count;
    it_type *templates[IT_MAX_ITEMS];
    size_t template_count;
} it_context;

typedef struct it_name {
    const char *text;
    const char *qualifiers;
    int templated;
    int no_return;
    int substituted;
} it_name;

static it_type *it_parse_type(it_context *c);
static int it_parse_name(it_context *c, it_name *name, int bind_templates);
static const char *it_encoding(it_context *c);
static const char *it_render(it_context *c, it_type *type, const char *decl);
static const char *it_render_impl(it_context *c, it_type *type, const char *decl, it_type *argument_pack, it_type *replacement);
static const char *it_parameters(it_context *c, char terminator);

static int it_enter(it_context *c)
{
    if (c->failed || ++c->steps > 131072u || c->depth >= XXD_MAX_DEPTH) {
        c->failed = 1;
        return 0;
    }
    ++c->depth;
    return 1;
}

static void *it_own(it_context *c, void *data, size_t size)
{
    it_memory *block;
    if (!data) {
        c->failed = 1;
        return NULL;
    }
    if (c->failed || c->allocations >= IT_MAX_ALLOCS || size > IT_MAX_MEMORY - c->memory) {
        free(data);
        c->failed = 1;
        return NULL;
    }
    block = (it_memory *)malloc(sizeof(*block));
    if (!block) {
        free(data);
        c->failed = 1;
        return NULL;
    }
    block->data = data;
    block->next = c->blocks;
    c->blocks = block;
    ++c->allocations;
    c->memory += size;
    return data;
}

static const char *it_take(it_context *c, xxd_buffer *buffer)
{
    size_t size = buffer->length + 1;
    return (const char *)it_own(c, xxd_take(buffer), size);
}

static const char *it_copy(it_context *c, const char *text, size_t length)
{
    return (const char *)it_own(c, xxd_strndup(text, length), length + 1);
}

static const char *it_join(it_context *c, const char *a, const char *b, const char *d)
{
    xxd_buffer buffer = {0};
    if (!a || !b || !d) {
        c->failed = 1;
        return NULL;
    }
    xxd_append(&buffer, a);
    xxd_append(&buffer, b);
    xxd_append(&buffer, d);
    return it_take(c, &buffer);
}

static it_type *it_node(it_context *c, it_kind kind, const char *text, it_type *child)
{
    it_type *node = (it_type *)it_own(c, calloc(1, sizeof(*node)), sizeof(*node));
    if (node) {
        node->kind = kind;
        node->text = text;
        node->child = child;
    }
    return node;
}

static int it_has(it_context *c, const char *s)
{
    size_t n = strlen(s);
    return n <= (size_t)(c->end - c->p) && memcmp(c->p, s, n) == 0;
}

static int it_char(it_context *c, char ch)
{
    if (c->p < c->end && *c->p == ch) {
        ++c->p;
        return 1;
    }
    return 0;
}

static int it_add_sub(it_context *c, it_type *type)
{
    if (!type || c->sub_count == IT_MAX_ITEMS) {
        c->failed = 1;
        return 0;
    }
    c->subs[c->sub_count++] = type;
    return 1;
}

static int it_add_name_sub(it_context *c, const char *name)
{
    return name && it_add_sub(c, it_node(c, IT_TEXT, name, NULL));
}

/* Sequence IDs use base 36. S_ is entry zero, S0_ entry one. */
static int it_index(it_context *c, unsigned base, size_t *index)
{
    size_t n = 0;
    unsigned digit;
    int digits = 0;
    while (c->p < c->end && *c->p != '_') {
        if (*c->p >= '0' && *c->p <= '9') digit = (unsigned)(*c->p - '0');
        else if (*c->p >= 'A' && *c->p <= 'Z') digit = (unsigned)(*c->p - 'A' + 10);
        else return 0;
        if (digit >= base || n > (IT_MAX_ITEMS - digit) / base) return 0;
        n = n * base + digit;
        ++digits;
        ++c->p;
    }
    if (!it_char(c, '_')) return 0;
    *index = digits ? n + 1 : 0;
    return 1;
}

static const char *it_number(it_context *c, int allow_negative)
{
    const char *start = c->p;
    int negative = allow_negative && it_char(c, 'n');
    const char *digits = c->p;
    while (c->p < c->end && xxd_digit(*c->p)) ++c->p;
    if (digits == c->p) return NULL;
    if (negative) {
        const char *value = it_copy(c, digits, (size_t)(c->p - digits));
        return it_join(c, "-", value, "");
    }
    return it_copy(c, start, (size_t)(c->p - start));
}

static const char *it_source(it_context *c)
{
    size_t n;
    const char *result;
    if (!xxd_length(&c->p, c->end, &n)) return NULL;
    result = it_copy(c, c->p, n);
    c->p += n;
    return result;
}

/* DF<number>_ and DF<number>x are extended floating builtins. The
 * bfloat16 spelling uses b in place of the trailing underscore. */
static const char *it_sized_float(it_context *c)
{
    const char *digits = c->p + 2, *p = digits, *name;
    int bits = 0;
    while (p < c->end && xxd_digit(*p)) {
        int digit = *p++ - '0';
        if (bits > (INT_MAX - digit) / 10) return NULL;
        bits = bits * 10 + digit;
    }
    if (p == digits || p == c->end) return NULL;
    if (*p == 'b' && bits == 16) name = "std::bfloat16_t";
    else if (*p == '_' || *p == 'x') {
        while (digits + 1 < p && *digits == '0') ++digits;
        name = it_join(c, "_Float", it_copy(c, digits, (size_t)(p - digits)), *p == 'x' ? "x" : "");
    } else return NULL;
    if (name) c->p = p + 1;
    return name;
}

static const char *it_builtin(it_context *c)
{
    const char *name = NULL;
    if (c->p == c->end) return NULL;
    switch (*c->p) {
        case 'v': name = "void"; break;
        case 'w': name = "wchar_t"; break;
        case 'b': name = "bool"; break;
        case 'c': name = "char"; break;
        case 'a': name = "signed char"; break;
        case 'h': name = "unsigned char"; break;
        case 's': name = "short"; break;
        case 't': name = "unsigned short"; break;
        case 'i': name = "int"; break;
        case 'j': name = "unsigned int"; break;
        case 'l': name = "long"; break;
        case 'm': name = "unsigned long"; break;
        case 'x': name = "long long"; break;
        case 'y': name = "unsigned long long"; break;
        case 'n': name = "__int128"; break;
        case 'o': name = "unsigned __int128"; break;
        case 'f': name = "float"; break;
        case 'd': name = "double"; break;
        case 'e': name = "long double"; break;
        case 'g': name = "__float128"; break;
        case 'z': name = "..."; break;
        default: break;
    }
    if (name) {
        ++c->p;
        return name;
    }
    if (it_has(c, "DF")) return it_sized_float(c);
    if (it_has(c, "D")) {
        const char *code = c->p;
        if (it_has(c, "Dn")) name = "decltype(nullptr)";
        else if (it_has(c, "Da")) name = "auto";
        else if (it_has(c, "Dc")) name = "decltype(auto)";
        else if (it_has(c, "Ds")) name = "char16_t";
        else if (it_has(c, "Di")) name = "char32_t";
        else if (it_has(c, "Du")) name = "char8_t";
        else if (it_has(c, "Dh")) name = "half";
        else if (it_has(c, "Df")) name = "decimal32";
        else if (it_has(c, "Dd")) name = "decimal64";
        else if (it_has(c, "De")) name = "decimal128";
        if (name) c->p = code + 2;
    }
    return name;
}

static it_type *it_substitution(it_context *c)
{
    size_t index;
    const char *standard = NULL;
    if (!it_char(c, 'S')) return NULL;
    if (c->p == c->end) return NULL;
    switch (*c->p) {
        case 't': standard = "std"; break;
        case 'a': standard = "std::allocator"; break;
        case 'b': standard = "std::basic_string"; break;
        case 's': standard = "std::string"; break;
        case 'i': standard = "std::istream"; break;
        case 'o': standard = "std::ostream"; break;
        case 'd': standard = "std::iostream"; break;
        default: break;
    }
    if (standard) {
        ++c->p;
        return it_node(c, IT_TEXT, standard, NULL);
    }
    if (!it_index(c, 36, &index) || index >= c->sub_count) return NULL;
    return c->subs[index];
}

static const char *it_template_args(it_context *c, int bind_templates)
{
    it_type *arguments[IT_MAX_ITEMS];
    size_t count = 0, printed = 0;
    xxd_buffer buffer = {0};
    const char *result;
    if (!it_char(c, 'I')) return NULL;
    xxd_char(&buffer, '<');
    while (c->p < c->end && *c->p != 'E') {
        it_type *arg;
        const char *text;
        if (count == IT_MAX_ITEMS) goto fail;
        arg = it_parse_type(c);
        if (!arg || !(text = it_render(c, arg, ""))) goto fail;
        if (*text) {
            if (printed++) xxd_append(&buffer, ", ");
            xxd_append(&buffer, text);
        }
        arguments[count++] = arg;
    }
    if (!count || !it_char(c, 'E')) goto fail;
    xxd_char(&buffer, '>');
    result = it_take(c, &buffer);
    /* Only the encoded function name introduces bindings for its signature. */
    if (bind_templates) {
        memcpy(c->templates, arguments, count * sizeof(*arguments));
        c->template_count = count;
    }
    return result;
fail:
    xxd_dispose(&buffer);
    c->failed = 1;
    return NULL;
}

typedef struct it_operator {
    const char *code, *text;
} it_operator;
static const it_operator it_operators[] = {
    {"nw", "operator new"},     {"na", "operator new[]"}, {"dl", "operator delete"}, {"da", "operator delete[]"}, {"ps", "operator+"},   {"ng", "operator-"},
    {"ad", "operator&"},        {"de", "operator*"},      {"co", "operator~"},       {"pl", "operator+"},         {"mi", "operator-"},   {"ml", "operator*"},
    {"dv", "operator/"},        {"rm", "operator%"},      {"an", "operator&"},       {"or", "operator|"},         {"eo", "operator^"},   {"aS", "operator="},
    {"pL", "operator+="},       {"mI", "operator-="},     {"mL", "operator*="},      {"dV", "operator/="},        {"rM", "operator%="},  {"aN", "operator&="},
    {"oR", "operator|="},       {"eO", "operator^="},     {"ls", "operator<<"},      {"rs", "operator>>"},        {"lS", "operator<<="}, {"rS", "operator>>="},
    {"eq", "operator=="},       {"ne", "operator!="},     {"lt", "operator<"},       {"gt", "operator>"},         {"le", "operator<="},  {"ge", "operator>="},
    {"ss", "operator<=>"},      {"nt", "operator!"},      {"aa", "operator&&"},      {"oo", "operator||"},        {"pp", "operator++"},  {"mm", "operator--"},
    {"cm", "operator,"},        {"pm", "operator->*"},    {"pt", "operator->"},      {"cl", "operator()"},        {"ix", "operator[]"},  {"qu", "operator?"},
    {"aw", "operator co_await"}};

static const char *it_last_class(it_context *c, const char *prefix)
{
    const char *last = prefix, *p;
    int angle = 0;
    for (p = prefix; *p; ++p) {
        if (*p == '<') ++angle;
        else if (*p == '>' && angle) --angle;
        else if (!angle && *p == ':' && p[1] == ':') {
            last = p + 2;
            ++p;
        } else if (!angle && c->mode == XXDEMANGLE_MODE_JAVA && *p == '.') last = p + 1;
    }
    p = last;
    while (*p && *p != '<' && *p != '[') ++p;
    return it_copy(c, last, (size_t)(p - last));
}

static const char *it_component(it_context *c, const char *prefix, int *sub, int *no_return)
{
    size_t i;
    if (c->p == c->end) return NULL;
    *sub = 0;
    *no_return = 0;
    /* GCC's internal-linkage marker prefixes a component, not a substitution. */
    if (it_char(c, 'L') && (c->p == c->end || *c->p == 'S')) return NULL;
    if (xxd_digit(*c->p)) return xxd_itanium_source_name(it_source(c));
    if (*c->p == 'S') {
        it_type *type = it_substitution(c);
        *sub = 1;
        return type ? it_render(c, type, "") : NULL;
    }
    if (c->end - c->p >= 2 &&
        ((*c->p == 'C' && ((c->p[1] >= '1' && c->p[1] <= '3') || c->p[1] == '5')) ||
         (*c->p == 'D' && ((c->p[1] >= '0' && c->p[1] <= '2') || c->p[1] == '5')))) {
        int destructor = *c->p == 'D';
        const char *name;
        if (!prefix || !*prefix) return NULL;
        c->p += 2;
        *no_return = 1;
        name = it_last_class(c, prefix);
        return destructor ? it_join(c, "~", name, "") : name;
    }
    if (it_has(c, "cv")) {
        it_type *type;
        const char *text;
        c->p += 2;
        *no_return = 1;
        type = it_parse_type(c);
        text = type ? it_render(c, type, "") : NULL;
        return text ? it_join(c, "operator ", text, "") : NULL;
    }
    if (it_has(c, "li")) {
        const char *name;
        c->p += 2;
        name = it_source(c);
        return name ? it_join(c, "operator\"\" ", name, "") : NULL;
    }
    for (i = 0; i < sizeof(it_operators) / sizeof(it_operators[0]); ++i) {
        if (it_has(c, it_operators[i].code)) {
            c->p += 2;
            return it_operators[i].text;
        }
    }
    if (it_has(c, "Ut") || it_has(c, "Ul")) {
        int lambda = c->p[1] == 'l';
        const char *parameters = NULL, *base;
        char number[32];
        size_t ordinal;
        c->p += 2;
        if (lambda) {
            parameters = it_parameters(c, 'E');
            if (!parameters || !it_char(c, 'E')) return NULL;
        }
        if (!it_index(c, 10, &ordinal)) return NULL;
        snprintf(number, sizeof(number), "%u", (unsigned)(ordinal + 1));
        if (lambda) {
            base = it_join(c, "{lambda(", parameters, ")#");
            base = it_join(c, base, number, "}");
        } else base = it_join(c, "{unnamed type#", number, "}");
        return base;
    }
    return NULL;
}

static int it_discriminator(it_context *c)
{
    int long_form;
    if (!it_char(c, '_')) return 1;
    long_form = it_char(c, '_');
    if (!it_number(c, 0)) return 0;
    return !long_form || it_char(c, '_');
}

static int it_parse_name(it_context *c, it_name *name, int bind_templates)
{
    const char *prefix = "", *separator = c->mode == XXDEMANGLE_MODE_JAVA ? "." : "::";
    xxd_buffer qualifiers = {0};
    int nested;
    unsigned component_count = 0;
    if (!it_enter(c)) return 0;
    memset(name, 0, sizeof(*name));
    name->qualifiers = "";
    if (it_char(c, 'Z')) {
        const char *outer, *inner;
        it_name local;
        ++c->suppress_return;
        outer = it_encoding(c);
        --c->suppress_return;
        if (!outer || !it_char(c, 'E')) goto fail;
        if (it_char(c, 's')) inner = "string literal";
        else {
            if (!it_parse_name(c, &local, bind_templates)) goto fail;
            inner = local.text;
            name->templated = local.templated;
            name->no_return = local.no_return;
            name->qualifiers = local.qualifiers;
        }
        if (!it_discriminator(c)) goto fail;
        name->text = it_join(c, outer, separator, inner);
        --c->depth;
        return !c->failed && name->text != NULL;
    }
    nested = it_char(c, 'N');
    if (nested) {
        int is_const = 0, is_volatile = 0, is_restrict = 0;
        while (c->p < c->end && (*c->p == 'K' || *c->p == 'V' || *c->p == 'r')) {
            if (*c->p == 'K') is_const = 1;
            else if (*c->p == 'V') is_volatile = 1;
            else is_restrict = 1;
            ++c->p;
        }
        if (is_const) xxd_append(&qualifiers, " const");
        if (is_volatile) xxd_append(&qualifiers, " volatile");
        if (is_restrict) xxd_append(&qualifiers, " restrict");
        if (it_char(c, 'R')) xxd_append(&qualifiers, " &");
        else if (it_char(c, 'O')) xxd_append(&qualifiers, " &&");
    }
    do {
        int sub, no_return, templated = 0, standard_prefix = it_has(c, "St");
        const char *part = it_component(c, prefix, &sub, &no_return);
        const char *whole;
        if (!part) goto fail;
        whole = *prefix ? it_join(c, prefix, separator, part) : part;
        if (!whole) goto fail;
        while (it_char(c, 'B')) {
            const char *tag = it_source(c);
            const char *suffix;
            if (!tag) goto fail;
            suffix = it_join(c, "[abi:", tag, "]");
            whole = it_join(c, whole, suffix, "");
            if (!whole) goto fail;
        }
        if (c->p < c->end && *c->p == 'I') {
            const char *args;
            if (!sub && !it_add_name_sub(c, whole)) goto fail;
            args = it_template_args(c, bind_templates);
            if (!args) goto fail;
            whole = it_join(c, whole, args, "");
            templated = 1;
        }
        prefix = whole;
        ++component_count;
        name->templated = templated;
        name->no_return = no_return;
        name->substituted = sub && !templated;
        if (nested) {
            if (it_char(c, 'E')) break;
            if ((!sub || templated) && !it_add_name_sub(c, prefix)) goto fail;
        } else if (!standard_prefix) break;
        if (component_count >= IT_MAX_ITEMS || c->p == c->end) goto fail;
    } while (1);
    if (!component_count) goto fail;
    name->text = prefix;
    name->qualifiers = it_take(c, &qualifiers);
    --c->depth;
    return !c->failed && name->qualifiers != NULL;
fail:
    xxd_dispose(&qualifiers);
    c->failed = 1;
    --c->depth;
    return 0;
}

static int it_end_of_parameters(const it_context *c, char terminator)
{
    if (c->p == c->end || *c->p == terminator || *c->p == '@' || *c->p == '.') return 1;
    return terminator == 'E' && c->end - c->p >= 2 && (*c->p == 'R' || *c->p == 'O') && c->p[1] == 'E';
}

static const char *it_parameters(it_context *c, char terminator)
{
    xxd_buffer buffer = {0};
    size_t count = 0, parsed = 0;
    while (!it_end_of_parameters(c, terminator)) {
        const char *text;
        it_type *type = it_parse_type(c);
        if (!type || !(text = it_render(c, type, ""))) goto fail;
        ++parsed;
        if (!*text && (type->kind == IT_ARGUMENT_PACK || type->kind == IT_PACK)) continue;
        if (strcmp(text, "void") == 0) {
            if (count || !it_end_of_parameters(c, terminator)) goto fail;
            ++count;
            break;
        }
        if (strcmp(text, "...") == 0 && !it_end_of_parameters(c, terminator)) goto fail;
        if (count++) xxd_append(&buffer, ", ");
        xxd_append(&buffer, text);
        if (count >= IT_MAX_ITEMS) goto fail;
    }
    if (!parsed) goto fail;
    return it_take(c, &buffer);
fail:
    xxd_dispose(&buffer);
    c->failed = 1;
    return NULL;
}

/* A group of CV qualifiers introduces one substitution. For a function the
 * qualifiers and exception specification are part of the function type itself. */
static it_type *it_qualified_type(it_context *c)
{
    static const char *const qualifiers[] = {
        "", "const", "volatile", "const volatile", "restrict", "const restrict", "volatile restrict", "const volatile restrict"};
    unsigned flags = 0;
    int no_throw;
    it_type *child, *qualified;
    if (it_char(c, 'r')) flags |= XXDEMANGLE_RESTRICT;
    if (it_char(c, 'V')) flags |= XXDEMANGLE_VOLATILE;
    if (it_char(c, 'K')) flags |= XXDEMANGLE_CONST;
    no_throw = it_has(c, "Do");
    if (no_throw) c->p += 2;
    if (it_char(c, 'F')) {
        const char *parameters, *text, *suffix = "";
        it_char(c, 'Y');
        child = it_parse_type(c);
        if (!child || !(parameters = it_parameters(c, 'E'))) return NULL;
        if (it_char(c, 'R')) suffix = " &";
        else if (it_char(c, 'O')) suffix = " &&";
        if (!it_char(c, 'E')) return NULL;
        text = it_join(c, "(", parameters, flags ? ") " : ")");
        text = it_join(c, text, qualifiers[flags], suffix);
        if (no_throw) text = it_join(c, text, " noexcept", "");
        return text ? it_node(c, IT_FUNCTION, text, child) : NULL;
    }
    if (no_throw || !flags) return NULL;
    child = it_parse_type(c);
    if (!child) return NULL;
    if (!(flags & XXDEMANGLE_RESTRICT) && (child->kind == IT_REF || child->kind == IT_RREF)) return child;
    qualified = it_node(c, IT_QUAL, qualifiers[flags], child);
    if (qualified) qualified->qualifiers = flags;
    return qualified;
}

static it_type *it_parse_type(it_context *c)
{
    it_type *node = NULL, *child;
    const char *text;
    char code;
    int add = 1;
    if (!it_enter(c)) return NULL;
    if (c->p == c->end) goto fail;
    if (*c->p == 'r' || *c->p == 'V' || *c->p == 'K' || *c->p == 'F' || it_has(c, "Do")) {
        node = it_qualified_type(c);
        goto done;
    }
    text = it_builtin(c);
    if (text) {
        node = it_node(c, IT_TEXT, text, NULL);
        add = 0;
        goto done;
    }
    code = *c->p++;
    switch (code) {
        case 'P':
        case 'R':
        case 'O':
            child = it_parse_type(c);
            if (!child) goto fail;
            if (code != 'P' && (child->kind == IT_REF || child->kind == IT_RREF)) {
                if (code == 'R' || child->kind == IT_REF) code = 'R';
                child = child->child;
            }
            node = it_node(c, code == 'P' ? IT_PTR : code == 'R' ? IT_REF : IT_RREF, NULL, child);
            break;
        case 'A':
            text = c->p < c->end && *c->p == '_' ? "" : it_number(c, 0);
            if (!text || !it_char(c, '_') || !(child = it_parse_type(c))) goto fail;
            node = it_node(c, IT_ARRAY, text, child);
            break;
        case 'M': {
            it_type *owner = it_parse_type(c);
            child = it_parse_type(c);
            if (!owner || !child) goto fail;
            node = it_node(c, IT_MEMBER, NULL, child);
            if (node) node->owner = owner;
            break;
        }
        case 'S': {
            --c->p;
            if (it_has(c, "St")) {
                it_name name;
                if (!it_parse_name(c, &name, 0)) goto fail;
                node = it_node(c, IT_TEXT, name.text, NULL);
            } else {
                node = it_substitution(c);
                add = 0;
                if (!node) goto fail;
                if (c->p < c->end && *c->p == 'I') {
                    const char *base = it_render(c, node, "");
                    const char *args = it_template_args(c, 0);
                    if (!base || !args) goto fail;
                    node = it_node(c, IT_TEXT, it_join(c, base, args, ""), NULL);
                    add = 1;
                }
            }
            break;
        }
        case 'T': {
            size_t index;
            if (!it_index(c, 10, &index) || index >= c->template_count) goto fail;
            node = c->templates[index];
            break;
        }
        case 'L': {
            const char *value;
            child = it_parse_type(c);
            if (!child) goto fail;
            text = it_render(c, child, "");
            if (!text) goto fail;
            if (!strcmp(text, "float") || !strcmp(text, "double") || !strcmp(text, "long double") || !strcmp(text, "__float128") || !strcmp(text, "half") ||
                xxd_starts(text, "decimal") || xxd_starts(text, "_Float") || !strcmp(text, "std::bfloat16_t"))
                goto fail;
            if (!strcmp(text, "decltype(nullptr)") && it_char(c, 'E')) value = "nullptr";
            else {
                value = it_number(c, 1);
                if (!value || !it_char(c, 'E')) goto fail;
                if (!strcmp(text, "bool")) {
                    if (!strcmp(value, "0")) value = "false";
                    else if (!strcmp(value, "1")) value = "true";
                    else goto fail;
                } else if (!strcmp(text, "unsigned int")) value = it_join(c, value, "u", "");
                else if (!strcmp(text, "long")) value = it_join(c, value, "l", "");
                else if (!strcmp(text, "unsigned long")) value = it_join(c, value, "ul", "");
                else if (!strcmp(text, "long long")) value = it_join(c, value, "ll", "");
                else if (!strcmp(text, "unsigned long long")) value = it_join(c, value, "ull", "");
                else if (strcmp(text, "int")) {
                    const char *cast = it_join(c, "(", text, ")");
                    value = it_join(c, cast, value, "");
                }
            }
            node = it_node(c, IT_TEXT, value, NULL);
            add = 0;
            break;
        }
        case 'J': {
            it_type *items[IT_MAX_ITEMS];
            it_type **owned_items = NULL;
            xxd_buffer pack = {0};
            size_t count = 0;
            while (c->p < c->end && *c->p != 'E') {
                child = it_parse_type(c);
                text = child ? it_render(c, child, "") : NULL;
                if (!text || count == IT_MAX_ITEMS) {
                    xxd_dispose(&pack);
                    goto fail;
                }
                if (count++) xxd_append(&pack, ", ");
                xxd_append(&pack, text);
                items[count - 1] = child;
            }
            if (!it_char(c, 'E')) {
                xxd_dispose(&pack);
                goto fail;
            }
            node = it_node(c, IT_ARGUMENT_PACK, it_take(c, &pack), NULL);
            if (node && count) {
                owned_items = (it_type **)it_own(c, malloc(count * sizeof(*owned_items)), count * sizeof(*owned_items));
                if (!owned_items) goto fail;
                memcpy(owned_items, items, count * sizeof(*owned_items));
                node->items = owned_items;
                node->item_count = count;
            }
            add = 0;
            break;
        }
        case 'D':
            if (it_char(c, 'p')) {
                child = it_parse_type(c);
                if (!child) goto fail;
                node = child->kind == IT_ARGUMENT_PACK ? child : it_node(c, IT_PACK, NULL, child);
            } else goto fail;
            break;
        case 'C':
        case 'G':
            child = it_parse_type(c);
            text = child ? it_render(c, child, "") : NULL;
            if (!text) goto fail;
            node = it_node(c, IT_TEXT, it_join(c, text, code == 'C' ? " _Complex" : " _Imaginary", ""), NULL);
            break;
        case 'u':
            text = it_source(c);
            if (!text) goto fail;
            node = it_node(c, IT_TEXT, text, NULL);
            break;
        case 'U': {
            const char *qual;
            if (c->p < c->end && (*c->p == 't' || *c->p == 'l')) {
                it_name name;
                --c->p;
                if (!it_parse_name(c, &name, 0)) goto fail;
                node = it_node(c, IT_TEXT, name.text, NULL);
                break;
            }
            qual = it_source(c);
            if (!qual) goto fail;
            if (c->p < c->end && *c->p == 'I') {
                const char *args = it_template_args(c, 0);
                if (!args) goto fail;
                qual = it_join(c, qual, args, "");
            }
            child = it_parse_type(c);
            if (!child) goto fail;
            node = it_node(c, IT_QUAL, qual, child);
            break;
        }
        default: {
            it_name name;
            --c->p;
            if (!it_parse_name(c, &name, 0)) goto fail;
            node = it_node(c, IT_TEXT, name.text, NULL);
            if (name.substituted) add = 0;
            break;
        }
    }
done:
    if (!node || ((node->kind == IT_TEXT || node->kind == IT_ARGUMENT_PACK) && !node->text)) goto fail;
    if (add && !it_add_sub(c, node)) goto fail;
    --c->depth;
    return node;
fail:
    c->failed = 1;
    --c->depth;
    return NULL;
}

/* Render abstract declarators inside out, preserving pointer/function/array
 * precedence (e.g. int (*)(double), int (&)[3], int A::*). */
static it_type *it_find_argument_pack(it_type *type)
{
    it_type *found;
    if (!type) return NULL;
    if (type->kind == IT_ARGUMENT_PACK) return type;
    found = it_find_argument_pack(type->child);
    return found ? found : it_find_argument_pack(type->owner);
}

static int it_is_reference(const it_type *type)
{
    return type && (type->kind == IT_REF || type->kind == IT_RREF);
}

/* Discard CV only when it qualifies a reference alias, not its referent.
 * Selecting a pack element ends that binding, as in the direct pack case. */
static it_type *it_reference_alias(it_type *type, it_type **pack, it_type **replacement)
{
    it_type *plain;
    int selected = 0;
    if (type == *pack) {
        type = *replacement;
        *pack = *replacement = NULL;
    }
    plain = type;
    while (plain && plain->kind == IT_QUAL && plain->qualifiers && !(plain->qualifiers & XXDEMANGLE_RESTRICT)) plain = plain->child;
    if (plain && plain == *pack) { plain = *replacement; selected = 1; }
    if (it_is_reference(plain)) {
        if (selected) *pack = *replacement = NULL;
        return plain;
    }
    return type;
}

static const char *it_render_impl(it_context *c, it_type *type, const char *decl, it_type *argument_pack, it_type *replacement)
{
    const char *result = NULL, *next;
    if (!type || !it_enter(c)) return NULL;
    if (type == argument_pack) {
        result = it_render_impl(c, replacement, decl, NULL, NULL);
        --c->depth;
        return result;
    }
    if (type->kind == IT_QUAL) {
        it_type *pack = argument_pack, *item = replacement;
        it_type *plain = it_reference_alias(type, &pack, &item);
        if (plain != type) {
            result = it_render_impl(c, plain, decl, pack, item);
            --c->depth;
            return result;
        }
    }
    /* Pack selection can introduce CV-qualified references after parsing.
     * Collapse on a local copy, keeping shared substitutions intact. */
    if (it_is_reference(type)) {
        it_type reference = *type;
        it_type *pack = argument_pack, *item = replacement;
        reference.child = it_reference_alias(reference.child, &pack, &item);
        while (it_is_reference(reference.child)) {
            if (reference.child->kind == IT_REF) reference.kind = IT_REF;
            reference.child = it_reference_alias(reference.child->child, &pack, &item);
        }
        if (reference.child != type->child || reference.kind != type->kind || pack != argument_pack) {
            result = it_render_impl(c, &reference, decl, pack, item);
            --c->depth;
            return result;
        }
    }
    switch (type->kind) {
        case IT_TEXT:
        case IT_ARGUMENT_PACK: result = it_join(c, type->text, *decl && *decl != '*' && *decl != '&' ? " " : "", decl); break;
        case IT_PTR:
        case IT_REF:
        case IT_RREF:
        case IT_MEMBER: {
            it_type *target = type->child;
            const char *token = type->kind == IT_PTR ? "*" : type->kind == IT_REF ? "&" : "&&";
            if (c->mode == XXDEMANGLE_MODE_JAVA && type->kind == IT_PTR) {
                const char *inner = it_render_impl(c, type->child, decl, argument_pack, replacement);
                if (!inner) break;
                if (xxd_starts(inner, "JArray<") && strlen(inner) > 8 && inner[strlen(inner) - 1] == '>') {
                    inner = it_copy(c, inner + 7, strlen(inner) - 8);
                    result = it_join(c, inner, "[]", "");
                } else result = inner;
                break;
            }
            if (type->kind == IT_MEMBER) {
                const char *owner = it_render_impl(c, type->owner, "", argument_pack, replacement);
                if (!owner) break;
                token = it_join(c, owner, "::*", "");
            }
            next = it_join(c, token, decl, "");
            if (!next) break;
            while (target->kind == IT_QUAL) target = target->child;
            if (target == argument_pack) target = replacement;
            if (target->kind == IT_ARRAY || target->kind == IT_FUNCTION) next = it_join(c, "(", next, ")");
            result = next ? it_render_impl(c, type->child, next, argument_pack, replacement) : NULL;
            break;
        }
        case IT_QUAL:
            if (type->child->kind == IT_ARRAY) {
                it_type element_qualifier = *type;
                it_type array = *type->child;
                element_qualifier.child = array.child;
                array.child = &element_qualifier;
                result = it_render_impl(c, &array, decl, argument_pack, replacement);
            } else if (type->child->kind == IT_PTR || type->child->kind == IT_REF || type->child->kind == IT_RREF || type->child->kind == IT_MEMBER) {
                next = it_join(c, " ", type->text, *decl && *decl != '*' && *decl != '&' ? " " : "");
                next = it_join(c, next, decl, "");
                result = next ? it_render_impl(c, type->child, next, argument_pack, replacement) : NULL;
            } else if (type->child->kind == IT_FUNCTION) {
                next = it_render_impl(c, type->child, decl, argument_pack, replacement);
                result = next ? it_join(c, next, " ", type->text) : NULL;
            } else {
                next = it_render_impl(c, type->child, "", argument_pack, replacement);
                next = next ? it_join(c, next, " ", type->text) : NULL;
                result = next ? it_join(c, next, *decl && *decl != '*' && *decl != '&' ? " " : "", decl) : NULL;
            }
            break;
        case IT_ARRAY:
            next = it_join(c, "[", type->text, "]");
            if (*decl && decl[strlen(decl) - 1] == ')') next = next ? it_join(c, decl, " ", next) : NULL;
            else next = next ? it_join(c, decl, next, "") : NULL;
            result = next ? it_render_impl(c, type->child, next, argument_pack, replacement) : NULL;
            break;
        case IT_FUNCTION:
            next = it_join(c, decl, type->text, "");
            result = next ? it_render_impl(c, type->child, next, argument_pack, replacement) : NULL;
            break;
        case IT_PACK: {
            it_type *pack = it_find_argument_pack(type->child);
            if (pack) {
                xxd_buffer expanded = {0};
                size_t i;
                for (i = 0; i < pack->item_count; ++i) {
                    const char *item = it_render_impl(c, type->child, decl, pack, pack->items[i]);
                    if (!item) {
                        xxd_dispose(&expanded);
                        result = NULL;
                        break;
                    }
                    if (i) xxd_append(&expanded, ", ");
                    xxd_append(&expanded, item);
                }
                if (i == pack->item_count) result = it_take(c, &expanded);
            } else {
                next = it_render_impl(c, type->child, decl, argument_pack, replacement);
                result = next ? it_join(c, next, "...", "") : NULL;
            }
            break;
        }
    }
    --c->depth;
    return result;
}

static const char *it_render(it_context *c, it_type *type, const char *decl)
{
    return it_render_impl(c, type, decl, NULL, NULL);
}

static int it_offset(it_context *c)
{
    if (it_char(c, 'h')) return it_number(c, 1) && it_char(c, '_');
    if (it_char(c, 'v')) return it_number(c, 1) && it_char(c, '_') && it_number(c, 1) && it_char(c, '_');
    return 0;
}

static const char *it_encoding(it_context *c)
{
    const char *result = NULL, *prefix = NULL;
    if (!it_enter(c)) return NULL;
    if (it_has(c, "TV")) prefix = "vtable for ";
    else if (it_has(c, "TT")) prefix = "VTT for ";
    else if (it_has(c, "TI")) prefix = "typeinfo for ";
    else if (it_has(c, "TS")) prefix = "typeinfo name for ";
    if (prefix) {
        it_type *type;
        c->p += 2;
        type = it_parse_type(c);
        result = type ? it_render(c, type, "") : NULL;
        if (result) result = it_join(c, prefix, result, "");
    } else if (it_has(c, "Th") || it_has(c, "Tv")) {
        int virtual_thunk = c->p[1] == 'v';
        ++c->p;
        if (!it_offset(c)) goto done;
        result = it_encoding(c);
        if (result) result = it_join(c, virtual_thunk ? "virtual thunk to " : "non-virtual thunk to ", result, "");
    } else if (it_has(c, "Tc")) {
        c->p += 2;
        if (!it_offset(c) || !it_offset(c)) goto done;
        result = it_encoding(c);
        if (result) result = it_join(c, "covariant return thunk to ", result, "");
    } else if (it_has(c, "TC")) {
        it_type *derived, *base;
        const char *d, *b;
        c->p += 2;
        derived = it_parse_type(c);
        if (!derived || !it_number(c, 1) || !it_char(c, '_')) goto done;
        base = it_parse_type(c);
        d = it_render(c, derived, "");
        b = base ? it_render(c, base, "") : NULL;
        if (!d || !b) goto done;
        result = it_join(c, "construction vtable for ", b, "-in-");
        result = it_join(c, result, d, "");
    } else if (it_has(c, "GV") || it_has(c, "TW") || it_has(c, "TH")) {
        it_name name;
        prefix = it_has(c, "GV") ? "guard variable for " : it_has(c, "TW") ? "TLS wrapper function for " : "TLS init function for ";
        c->p += 2;
        if (it_parse_name(c, &name, 0)) result = it_join(c, prefix, name.text, "");
    } else if (it_has(c, "GTt") || it_has(c, "GTn")) {
        prefix = c->p[2] == 't' ? "transaction clone for " : "non-transaction clone for ";
        c->p += 3;
        result = it_encoding(c);
        if (result) result = it_join(c, prefix, result, "");
    } else {
        it_name name;
        const char *return_type = NULL, *parameters;
        if (!it_parse_name(c, &name, 1)) goto done;
        result = name.text;
        if (c->p == c->end || *c->p == 'E' || *c->p == '@' || *c->p == '.') goto done;
        if (name.templated && !name.no_return) {
            it_type *type = it_parse_type(c);
            const char *encoded_return = type ? it_render(c, type, "") : NULL;
            if (!encoded_return) {
                result = NULL;
                goto done;
            }
            if (!c->suppress_return) return_type = encoded_return;
        }
        parameters = it_parameters(c, 'E');
        if (!parameters) {
            result = NULL;
            goto done;
        }
        result = it_join(c, result, "(", parameters);
        result = it_join(c, result, ")", name.qualifiers);
        if (return_type) result = it_join(c, return_type, " ", result);
    }
done:
    --c->depth;
    return c->failed ? NULL : result;
}

char *xxd_itanium(const char *symbol, xxdemangle_mode mode)
{
    it_context c = {0};
    const char *parsed;
    char *result = NULL;
    int fastcall = 0;
    it_memory *block;
    if (xxd_starts(symbol, "CXX$_Z")) symbol += 4;
    if (xxd_starts(symbol, "@_Z") && mode == XXDEMANGLE_MODE_GCC_WIN) {
        symbol += 3;
        fastcall = 1;
    } else if (xxd_starts(symbol, "__Z") && (mode == XXDEMANGLE_MODE_GNU_V3 || mode == XXDEMANGLE_MODE_GCC_MAC)) symbol += 3;
    else if (xxd_starts(symbol, "_Z")) symbol += 2;
    else return NULL;
    c.p = symbol;
    c.end = symbol + strlen(symbol);
    c.mode = mode;
    parsed = it_encoding(&c);
    if (parsed && mode == XXDEMANGLE_MODE_GCC_WIN && it_char(&c, '@')) {
        const char *bytes = it_number(&c, 0);
        if (!bytes) parsed = NULL;
        else parsed = it_join(&c, fastcall ? "__fastcall " : "__stdcall ", parsed, "");
    } else if (parsed && fastcall) parsed = it_join(&c, "__fastcall ", parsed, "");
    if (parsed && !c.failed && c.p < c.end && *c.p == '.') {
        /* Like the structured API, retain the complete opaque clone suffix. */
        parsed = it_join(&c, parsed, " [clone ", c.p);
        parsed = it_join(&c, parsed, "]", "");
        c.p = c.end;
    }
    if (parsed && !c.failed && c.p == c.end) result = xxd_strdup(parsed);
    block = c.blocks;
    while (block) {
        it_memory *next = block->next;
        free(block->data);
        free(block);
        block = next;
    }
    return result;
}
