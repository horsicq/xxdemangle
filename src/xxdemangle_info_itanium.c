/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Structured reader of Itanium C++ ABI names. The name becomes a tree of
 * nodes, shared where the mangling refers back. Template parameters (T_) are
 * looked up while the tree is read out, because their meaning depends on the
 * signature they stand in, not on the place where they were first written. */
#include "xxdemangle_info.h"

typedef enum ii_kind {
    II_TEXT,          /* text */
    II_NESTED,        /* a::b */
    II_LOCAL,         /* b, declared inside the function a */
    II_TEMPLATE,      /* a<b> */
    II_ARGUMENTS,     /* list */
    II_PACK,          /* list */
    II_EXPANSION,     /* a... */
    II_PARAMETER,     /* T_ with number, or number -1 for one of another level */
    II_CONSTRUCTOR,   /* number: variant; a: the class */
    II_DESTRUCTOR,    /* the same */
    II_CONVERSION,    /* operator a */
    II_OPERATOR,      /* text; entry of the table in number */
    II_LITERAL,       /* operator"" text */
    II_UNNAMED,       /* number */
    II_LAMBDA,        /* list, number */
    II_BINDING,       /* structured binding: list */
    II_TAG,           /* a[abi:text] */
    II_FRIEND,        /* a */
    II_ABBREVIATION,  /* number: entry of the table; flags 1: written in full */
    II_BUILTIN,       /* number: entry of the table */
    II_POINTER,       /* a */
    II_REFERENCE,     /* a */
    II_RVALUE,        /* a */
    II_QUALIFIED,     /* a; number: qualifiers */
    II_VENDOR,        /* a text */
    II_ARRAY,         /* element a; b: dimension or NULL */
    II_FUNCTION,      /* result a, list; number: qualifiers, ref; flags 1: noexcept */
    II_MEMBER,        /* class a, member type b */
    II_SUFFIXED,      /* a text: complex, vector */
    II_ELABORATED,    /* a; number: 's', 'u' or 'e' */
    II_SEQUENCE,      /* list of pieces of an expression; flags 1: needs no parentheses */
    II_LIST,          /* list with commas */
    II_ENCODING,      /* name a, result b, list; arguments; number: qualifiers, ref; flags 1: has parameters */
    II_SPECIAL        /* number: ii_special; a, b; offsets */
} ii_kind;

typedef enum ii_special {
    II_VTABLE,
    II_VTT,
    II_TYPEINFO,
    II_TYPEINFO_NAME,
    II_CONSTRUCTION,
    II_THUNK_THIS,
    II_THUNK_VIRTUAL,
    II_THUNK_COVARIANT,
    II_GUARD,
    II_TLS_WRAPPER,
    II_TLS_INIT,
    II_TEMPORARY,
    II_TEMPLATE_OBJECT,
    II_TRANSACTION,
    II_NO_TRANSACTION
} ii_special;

typedef struct ii_cell {
    struct ii_node *node;
    struct ii_cell *next;
} ii_cell;

typedef struct ii_node {
    ii_kind kind;
    int number;
    int flags;
    xxdemangle_ref_qualifier ref;
    const char *text;
    struct ii_node *a, *b;
    ii_cell *first, *last;
    int count;
    struct ii_node *arguments; /* ENCODING: what T_ means in it. */
    long long *offsets;
    /* The public form of a type, valid for these arguments. */
    xi_type *type;
    struct ii_node *type_arguments;
} ii_node;

/* Facts about a function name that decide how its signature is read. */
typedef struct ii_name {
    int ends_with_arguments;
    int no_result; /* Constructor, destructor, conversion. */
    int qualifiers;
    xxdemangle_ref_qualifier ref;
    int explicit_object;
} ii_name;

typedef struct ii_state {
    xi_arena *a;
    const char *p, *end;
    ii_node **subs;
    size_t sub_count, sub_capacity;
    xxdemangle_mode mode;
    /* Parsing: argument list of the function name being read. */
    ii_node *arguments;
    int explicit_object;
    int nested_scope; /* How to read "srN": see xi_itanium. */
    int saw_nested_scope;
    /* Printing. */
    ii_node *meaning; /* Argument list T_ refers to now, or NULL. */
    int in_lambda;
    int pack_index; /* Element of a pack to show, or -1 for all. */
} ii_state;

typedef struct ii_builtin {
    const char *code;
    const char *text;
    xxdemangle_type_kind kind;
    unsigned bits;
    xxdemangle_sign sign;
} ii_builtin;

#define II_NONE XXDEMANGLE_SIGN_NOT_STATED
#define II_SIGNED XXDEMANGLE_SIGN_SIGNED
#define II_UNSIGNED XXDEMANGLE_SIGN_UNSIGNED

static const ii_builtin ii_builtins[] = {{"v", "void", XXDEMANGLE_TYPE_VOID, 0, II_NONE},
                                         {"w", "wchar_t", XXDEMANGLE_TYPE_WCHAR, 0, II_NONE},
                                         {"b", "bool", XXDEMANGLE_TYPE_BOOL, 8, II_NONE},
                                         {"c", "char", XXDEMANGLE_TYPE_CHAR, 8, II_NONE},
                                         {"a", "signed char", XXDEMANGLE_TYPE_CHAR, 8, II_SIGNED},
                                         {"h", "unsigned char", XXDEMANGLE_TYPE_CHAR, 8, II_UNSIGNED},
                                         {"s", "short", XXDEMANGLE_TYPE_INTEGER, 16, II_SIGNED},
                                         {"t", "unsigned short", XXDEMANGLE_TYPE_INTEGER, 16, II_UNSIGNED},
                                         {"i", "int", XXDEMANGLE_TYPE_INTEGER, 32, II_SIGNED},
                                         {"j", "unsigned int", XXDEMANGLE_TYPE_INTEGER, 32, II_UNSIGNED},
                                         {"l", "long", XXDEMANGLE_TYPE_INTEGER, 0, II_SIGNED},
                                         {"m", "unsigned long", XXDEMANGLE_TYPE_INTEGER, 0, II_UNSIGNED},
                                         {"x", "long long", XXDEMANGLE_TYPE_INTEGER, 64, II_SIGNED},
                                         {"y", "unsigned long long", XXDEMANGLE_TYPE_INTEGER, 64, II_UNSIGNED},
                                         {"n", "__int128", XXDEMANGLE_TYPE_INTEGER, 128, II_SIGNED},
                                         {"o", "unsigned __int128", XXDEMANGLE_TYPE_INTEGER, 128, II_UNSIGNED},
                                         {"f", "float", XXDEMANGLE_TYPE_FLOAT, 32, II_NONE},
                                         {"d", "double", XXDEMANGLE_TYPE_DOUBLE, 64, II_NONE},
                                         {"e", "long double", XXDEMANGLE_TYPE_LONG_DOUBLE, 0, II_NONE},
                                         {"g", "__float128", XXDEMANGLE_TYPE_OTHER_FLOAT, 128, II_NONE},
                                         {"z", "...", XXDEMANGLE_TYPE_VARIADIC, 0, II_NONE},
                                         {"Dn", "decltype(nullptr)", XXDEMANGLE_TYPE_NULLPTR, 0, II_NONE},
                                         {"Da", "auto", XXDEMANGLE_TYPE_UNKNOWN, 0, II_NONE},
                                         {"Dc", "decltype(auto)", XXDEMANGLE_TYPE_UNKNOWN, 0, II_NONE},
                                         {"Ds", "char16_t", XXDEMANGLE_TYPE_CHAR16, 16, II_UNSIGNED},
                                         {"Di", "char32_t", XXDEMANGLE_TYPE_CHAR32, 32, II_UNSIGNED},
                                         {"Du", "char8_t", XXDEMANGLE_TYPE_CHAR8, 8, II_UNSIGNED},
                                         {"Dh", "half", XXDEMANGLE_TYPE_OTHER_FLOAT, 16, II_NONE},
                                         {"Df", "decimal32", XXDEMANGLE_TYPE_OTHER_FLOAT, 32, II_NONE},
                                         {"Dd", "decimal64", XXDEMANGLE_TYPE_OTHER_FLOAT, 64, II_NONE},
                                         {"De", "decimal128", XXDEMANGLE_TYPE_OTHER_FLOAT, 128, II_NONE}};

/* How an operator appears in expressions. */
enum { II_NOT_IN_EXPRESSIONS, II_UNARY, II_BINARY, II_POSTFIX, II_ASSIGNMENT };
/* How many operands it can have: this tells members from free functions. */
enum { II_ANY, II_ONE, II_TWO, II_MEMBER_ONLY, II_CREMENT, II_STATIC };

typedef struct ii_operator {
    char code[3];
    const char *text;
    unsigned char use, operands;
} ii_operator;

static const ii_operator ii_operators[] = {
    {"nw", "new", II_NOT_IN_EXPRESSIONS, II_STATIC},
    {"na", "new[]", II_NOT_IN_EXPRESSIONS, II_STATIC},
    {"dl", "delete", II_NOT_IN_EXPRESSIONS, II_STATIC},
    {"da", "delete[]", II_NOT_IN_EXPRESSIONS, II_STATIC},
    {"ps", "+", II_UNARY, II_ANY},
    {"ng", "-", II_UNARY, II_ANY},
    {"ad", "&", II_UNARY, II_ANY},
    {"de", "*", II_UNARY, II_ANY},
    {"co", "~", II_UNARY, II_ONE},
    {"pl", "+", II_BINARY, II_ANY},
    {"mi", "-", II_BINARY, II_ANY},
    {"ml", "*", II_BINARY, II_ANY},
    {"dv", "/", II_BINARY, II_TWO},
    {"rm", "%", II_BINARY, II_TWO},
    {"an", "&", II_BINARY, II_ANY},
    {"or", "|", II_BINARY, II_TWO},
    {"eo", "^", II_BINARY, II_TWO},
    {"aS", "=", II_ASSIGNMENT, II_MEMBER_ONLY},
    {"pL", "+=", II_ASSIGNMENT, II_TWO},
    {"mI", "-=", II_ASSIGNMENT, II_TWO},
    {"mL", "*=", II_ASSIGNMENT, II_TWO},
    {"dV", "/=", II_ASSIGNMENT, II_TWO},
    {"rM", "%=", II_ASSIGNMENT, II_TWO},
    {"aN", "&=", II_ASSIGNMENT, II_TWO},
    {"oR", "|=", II_ASSIGNMENT, II_TWO},
    {"eO", "^=", II_ASSIGNMENT, II_TWO},
    {"ls", "<<", II_BINARY, II_TWO},
    {"rs", ">>", II_BINARY, II_TWO},
    {"lS", "<<=", II_ASSIGNMENT, II_TWO},
    {"rS", ">>=", II_ASSIGNMENT, II_TWO},
    {"eq", "==", II_BINARY, II_TWO},
    {"ne", "!=", II_BINARY, II_TWO},
    {"lt", "<", II_BINARY, II_TWO},
    {"gt", ">", II_BINARY, II_TWO},
    {"le", "<=", II_BINARY, II_TWO},
    {"ge", ">=", II_BINARY, II_TWO},
    {"ss", "<=>", II_BINARY, II_TWO},
    {"nt", "!", II_UNARY, II_ONE},
    {"aa", "&&", II_BINARY, II_TWO},
    {"oo", "||", II_BINARY, II_TWO},
    {"pp", "++", II_POSTFIX, II_CREMENT},
    {"mm", "--", II_POSTFIX, II_CREMENT},
    {"cm", ",", II_BINARY, II_TWO},
    {"pm", "->*", II_BINARY, II_TWO},
    {"pt", "->", II_NOT_IN_EXPRESSIONS, II_MEMBER_ONLY},
    {"cl", "()", II_NOT_IN_EXPRESSIONS, II_ANY},
    {"ix", "[]", II_NOT_IN_EXPRESSIONS, II_ANY},
    {"qu", "?", II_NOT_IN_EXPRESSIONS, II_ANY},
    {"aw", "co_await", II_UNARY, II_ONE}};

typedef struct ii_abbreviation {
    char code;
    const char *name, *full, *base;
} ii_abbreviation;

static const ii_abbreviation ii_abbreviations[] = {
    {'a', "allocator", "allocator", "allocator"},
    {'b', "basic_string", "basic_string", "basic_string"},
    {'s', "string", "basic_string<char, std::char_traits<char>, std::allocator<char>>", "basic_string"},
    {'i', "istream", "basic_istream<char, std::char_traits<char>>", "basic_istream"},
    {'o', "ostream", "basic_ostream<char, std::char_traits<char>>", "basic_ostream"},
    {'d', "iostream", "basic_iostream<char, std::char_traits<char>>", "basic_iostream"}};

static ii_node *ii_type(ii_state *s);
static ii_node *ii_expression(ii_state *s);
static ii_node *ii_encoding(ii_state *s);
static ii_node *ii_name_of(ii_state *s, ii_name *facts);
static ii_node *ii_arguments(ii_state *s, int bind);
static void ii_put(ii_state *s, ii_node *node);
static void ii_put_left(ii_state *s, ii_node *node);
static void ii_put_right(ii_state *s, ii_node *node);

/* ---- Small tools ---- */

static int ii_has(const ii_state *s, const char *code)
{
    size_t n = strlen(code);
    return (size_t)(s->end - s->p) >= n && !memcmp(s->p, code, n);
}

static int ii_accept(ii_state *s, const char *code)
{
    if (!ii_has(s, code)) return 0;
    s->p += strlen(code);
    return 1;
}

static char ii_peek(const ii_state *s, size_t distance)
{
    return (size_t)(s->end - s->p) > distance ? s->p[distance] : '\0';
}

static ii_node *ii_new(ii_state *s, ii_kind kind, ii_node *a, ii_node *b)
{
    ii_node *node = (ii_node *)xi_new(s->a, sizeof(*node));
    if (!node) return NULL;
    node->kind = kind;
    node->a = a;
    node->b = b;
    return node;
}

/* A node that needs its first child. */
static ii_node *ii_wrap(ii_state *s, ii_kind kind, ii_node *a)
{
    return a ? ii_new(s, kind, a, NULL) : NULL;
}

static ii_node *ii_text(ii_state *s, const char *text)
{
    ii_node *node = text ? ii_new(s, II_TEXT, NULL, NULL) : NULL;
    if (node) node->text = text;
    return node;
}

static int ii_append(ii_state *s, ii_node *list, ii_node *item)
{
    ii_cell *cell;
    if (!list || !item) return 0;
    cell = (ii_cell *)xi_new(s->a, sizeof(*cell));
    if (!cell) return 0;
    cell->node = item;
    if (list->last) list->last->next = cell;
    else list->first = cell;
    list->last = cell;
    ++list->count;
    return 1;
}

static ii_node *ii_item(ii_state *s, const ii_node *list, int index)
{
    const ii_cell *cell = list->first;
    while (cell && index--) {
        if (!xi_step(s->a)) return NULL;
        cell = cell->next;
    }
    return cell ? cell->node : NULL;
}

/* A piece of an expression: strings and nodes in turn, ended by NULL. A
 * missing node makes the whole result NULL. */
static ii_node *ii_sequence(ii_state *s, const char *before, ii_node *first, const char *between, ii_node *second, const char *after)
{
    ii_node *list = ii_new(s, II_SEQUENCE, NULL, NULL);
    if (*before && !ii_append(s, list, ii_text(s, before))) return NULL;
    if (!ii_append(s, list, first)) return NULL;
    if (between) {
        if (!ii_append(s, list, ii_text(s, between)) || !ii_append(s, list, second)) return NULL;
    }
    if (*after && !ii_append(s, list, ii_text(s, after))) return NULL;
    return list;
}

static int ii_subst(ii_state *s, ii_node *node)
{
    if (!node) return 0;
    if (s->sub_count == s->sub_capacity) {
        size_t capacity = s->sub_capacity ? s->sub_capacity * 2 : 16;
        ii_node **grown = (ii_node **)xi_new(s->a, capacity * sizeof(*grown));
        if (!grown) return 0;
        if (s->sub_count) memcpy(grown, s->subs, s->sub_count * sizeof(*grown));
        s->subs = grown;
        s->sub_capacity = capacity;
    }
    s->subs[s->sub_count++] = node;
    return 1;
}

/* Digits in base 10 or 36 up to "_": "_" is 0, "0_" is 1. */
static int ii_sequence_id(ii_state *s, unsigned base, size_t *index)
{
    size_t n = 0;
    int digits = 0;
    for (;; ++s->p) {
        char c = ii_peek(s, 0);
        unsigned digit;
        if (xxd_digit(c)) digit = (unsigned)(c - '0');
        else if (base == 36 && c >= 'A' && c <= 'Z') digit = (unsigned)(c - 'A' + 10);
        else break;
        n = n * base + digit;
        if (n > XXDEMANGLE_MAX_INPUT) return 0;
        digits = 1;
    }
    *index = digits ? n + 1 : 0;
    return ii_accept(s, "_");
}

/* [n] digits */
static int ii_integer(ii_state *s, long long *value)
{
    int negative = ii_accept(s, "n");
    long long n = 0;
    if (!xxd_digit(ii_peek(s, 0))) return 0;
    while (xxd_digit(ii_peek(s, 0))) {
        int digit = *s->p++ - '0';
        if (n > (INT64_MAX - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    *value = negative ? -n : n;
    return 1;
}

/* The digits themselves, for values of any size. */
static const char *ii_digits(ii_state *s)
{
    const char *start;
    int negative = ii_accept(s, "n");
    start = s->p;
    while (xxd_digit(ii_peek(s, 0))) ++s->p;
    if (s->p == start) return NULL;
    return xi_join(s->a, negative ? "-" : "", xi_copy(s->a, start, (size_t)(s->p - start)), "");
}

static const char *ii_source(ii_state *s)
{
    size_t length;
    const char *start;
    if (!xxd_length(&s->p, s->end, &length)) return NULL;
    start = s->p;
    s->p += length;
    return xi_copy(s->a, start, length);
}

static ii_node *ii_source_name(ii_state *s)
{
    const char *text = ii_source(s);
    if (!text) return NULL;
    return ii_text(s, xxd_itanium_source_name(text));
}

/* ---- Names ---- */

/* After "S", except "St": a name or type seen before, or a standard class. */
static ii_node *ii_substitution(ii_state *s)
{
    size_t i;
    if (!ii_accept(s, "S")) return NULL;
    for (i = 0; i < sizeof(ii_abbreviations) / sizeof(ii_abbreviations[0]); ++i) {
        if (ii_peek(s, 0) == ii_abbreviations[i].code) {
            ii_node *node = ii_new(s, II_ABBREVIATION, NULL, NULL);
            ++s->p;
            if (node) node->number = (int)i;
            /* A constructor needs the name of the class itself. */
            if (node && (ii_peek(s, 0) == 'C' || (ii_peek(s, 0) == 'D' && xxd_digit(ii_peek(s, 1))))) node->flags = 1;
            return node;
        }
    }
    if (!ii_sequence_id(s, 36, &i) || i >= s->sub_count) return NULL;
    return s->subs[i];
}

/* T_, T0_, TL1__, TL1_0_ */
static ii_node *ii_parameter(ii_state *s)
{
    size_t index, level = 0;
    ii_node *node;
    if (!ii_accept(s, "T")) return NULL;
    if (ii_accept(s, "L")) {
        if (!ii_sequence_id(s, 10, &level)) return NULL;
        level = 1;
    }
    if (!ii_sequence_id(s, 10, &index)) return NULL;
    node = ii_new(s, II_PARAMETER, NULL, NULL);
    if (node) {
        node->number = level ? -1 : (int)index;
        node->text = "";
    }
    return node;
}

/* Declared template parameters, of a lambda or in front of an argument: they
 * add nothing to the text. */
static int ii_declarations(ii_state *s)
{
    while (ii_peek(s, 0) == 'T') {
        char c = ii_peek(s, 1);
        if (!xi_step(s->a)) return 0;
        if (c == 'y') s->p += 2;
        else if (c == 'p') s->p += 2;
        else if (c == 'n') {
            s->p += 2;
            if (!ii_type(s)) return 0;
        } else if (c == 't') {
            s->p += 2;
            if (!xi_enter(s->a)) return 0;
            c = (char)ii_declarations(s);
            xi_leave(s->a);
            if (!c || !ii_accept(s, "E")) return 0;
        } else if (c == 'k') { /* Constrained by a concept. */
            s->p += 2;
            if (!ii_name_of(s, NULL)) return 0;
        } else break;
    }
    return 1;
}

/* A bare v stands for an empty parameter list. Only the last parameter can be z. */
static int ii_parameters(ii_state *s, ii_node *list, const char *stop)
{
    int ended = 0;
    if (!list) return 0;
    while (s->p < s->end && !strchr(stop, *s->p)) {
        /* Reference qualifier of a function type: RE, OE. */
        if (*stop == 'E' && (ii_has(s, "RE") || ii_has(s, "OE"))) break;
        if (ended) return 0;
        if (ii_accept(s, "v")) {
            if (list->count) return 0;
            ended = 1;
        } else {
            ended = *s->p == 'z';
            if (!ii_append(s, list, ii_type(s))) return 0;
        }
    }
    return ended || list->count > 0;
}

static ii_node *ii_unnamed(ii_state *s)
{
    size_t index;
    ii_node *node;
    if (ii_accept(s, "Ut")) {
        if (!ii_sequence_id(s, 10, &index)) return NULL;
        node = ii_new(s, II_UNNAMED, NULL, NULL);
    } else if (ii_accept(s, "Ul")) {
        node = ii_new(s, II_LAMBDA, NULL, NULL);
        if (!node || !ii_declarations(s) || !ii_parameters(s, node, "E") || !ii_accept(s, "E") || !ii_sequence_id(s, 10, &index)) return NULL;
    } else return NULL;
    if (node) node->number = (int)index + 1;
    return node;
}

static ii_node *ii_operator_name(ii_state *s, ii_name *facts)
{
    size_t i;
    ii_node *node;
    if (ii_accept(s, "cv")) {
        if (facts) facts->no_result = 1;
        return ii_wrap(s, II_CONVERSION, ii_type(s));
    }
    if (ii_accept(s, "li")) {
        const char *text = ii_source(s);
        node = ii_text(s, text);
        if (node) node->kind = II_LITERAL;
        return node;
    }
    for (i = 0; i < sizeof(ii_operators) / sizeof(ii_operators[0]); ++i) {
        if (!ii_accept(s, ii_operators[i].code)) continue;
        node = ii_new(s, II_OPERATOR, NULL, NULL);
        if (node) {
            node->number = (int)i;
            node->text = ii_operators[i].text;
        }
        return node;
    }
    return NULL;
}

/* One component with its ABI tags. scope is what precedes it, or NULL. */
static ii_node *ii_component(ii_state *s, ii_name *facts, ii_node *scope)
{
    ii_node *node = NULL;
    char c;
    int is_friend = scope && ii_accept(s, "F");
    ii_accept(s, "L"); /* Internal linkage. */
    c = ii_peek(s, 0);
    if (facts) facts->no_result = 0;
    if (xxd_digit(c)) node = ii_source_name(s);
    else if (c == 'U') node = ii_unnamed(s);
    else if (ii_accept(s, "DC")) {
        node = ii_new(s, II_BINDING, NULL, NULL);
        do {
            if (!ii_append(s, node, ii_source_name(s))) return NULL;
        } while (!ii_accept(s, "E"));
    } else if (scope && (c == 'C' || c == 'D') && (xxd_digit(ii_peek(s, 1)) || ii_has(s, "CI"))) {
        int inherited = c == 'C' && ii_peek(s, 1) == 'I';
        s->p += inherited ? 2 : 1;
        node = ii_new(s, c == 'C' ? II_CONSTRUCTOR : II_DESTRUCTOR, scope, NULL);
        if (!node || !xxd_digit(ii_peek(s, 0))) return NULL;
        node->number = *s->p++ - '0';
        if (node->number > 5 || (c == 'C' && !node->number)) return NULL;
        if (inherited && !ii_type(s)) return NULL;
        if (facts) facts->no_result = 1;
    } else node = ii_operator_name(s, facts);
    while (node && ii_accept(s, "B")) {
        node = ii_wrap(s, II_TAG, node);
        if (node) {
            node->text = ii_source(s);
            if (!node->text) return NULL;
        }
    }
    return is_friend ? ii_wrap(s, II_FRIEND, node) : node;
}

static ii_node *ii_nested(ii_state *s, ii_name *facts)
{
    ii_node *so_far = NULL;
    int qualifiers = 0, parts = 0;
    xxdemangle_ref_qualifier ref = XXDEMANGLE_REF_NONE;
    if (ii_accept(s, "H")) {
        if (facts) facts->explicit_object = 1;
    } else {
        if (ii_accept(s, "r")) qualifiers |= XXDEMANGLE_RESTRICT;
        if (ii_accept(s, "V")) qualifiers |= XXDEMANGLE_VOLATILE;
        if (ii_accept(s, "K")) qualifiers |= XXDEMANGLE_CONST;
        if (ii_accept(s, "R")) ref = XXDEMANGLE_REF_LVALUE;
        else if (ii_accept(s, "O")) ref = XXDEMANGLE_REF_RVALUE;
    }
    if (facts) {
        facts->qualifiers = qualifiers;
        facts->ref = ref;
    }
    while (!ii_accept(s, "E")) {
        char c = ii_peek(s, 0);
        if (!c || ++parts > (int)XI_MAX_PARTS || !xi_step(s->a)) return NULL;
        if (c == 'I') {
            ii_node *arguments;
            if (!so_far || so_far->kind == II_TEMPLATE) return NULL;
            arguments = ii_arguments(s, facts != NULL);
            so_far = arguments ? ii_new(s, II_TEMPLATE, so_far, arguments) : NULL;
            if (facts) facts->ends_with_arguments = 1;
        } else {
            if (facts) facts->ends_with_arguments = 0;
            if (c == 'T' && !so_far) so_far = ii_parameter(s);
            else if (!so_far && (ii_has(s, "Dt") || ii_has(s, "DT"))) {
                /* The type adds itself to the substitutions. */
                so_far = ii_type(s);
                if (!so_far) return NULL;
                continue;
            } else if (c == 'S' && !so_far) {
                if (ii_accept(s, "St")) so_far = ii_text(s, "std");
                else so_far = ii_substitution(s);
                if (!so_far) return NULL;
                continue;
            } else {
                ii_node *part = ii_component(s, facts, so_far);
                so_far = part && so_far ? ii_new(s, II_NESTED, so_far, part) : part;
            }
        }
        if (!so_far) return NULL;
        ii_accept(s, "M"); /* Initializer of a data member. */
        /* The complete name is no candidate of its own. */
        if (ii_peek(s, 0) != 'E' && !ii_subst(s, so_far)) return NULL;
    }
    return so_far;
}

/* "_" digit or "__" digits "_": which of several equal names; not shown. */
static int ii_discriminator(ii_state *s)
{
    if (ii_has(s, "__")) {
        s->p += 2;
        while (xxd_digit(ii_peek(s, 0))) ++s->p;
        return ii_accept(s, "_");
    }
    if (ii_peek(s, 0) == '_' && xxd_digit(ii_peek(s, 1))) {
        ++s->p;
        while (xxd_digit(ii_peek(s, 0))) ++s->p;
    }
    return 1;
}

static ii_node *ii_local(ii_state *s, ii_name *facts)
{
    ii_node *function = ii_encoding(s), *entity;
    size_t unused;
    if (!function || !ii_accept(s, "E")) return NULL;
    if (ii_accept(s, "s")) entity = ii_text(s, "string literal");
    else {
        if (ii_accept(s, "d")) { /* In a default argument. */
            if (!ii_sequence_id(s, 10, &unused)) return NULL;
        }
        entity = ii_name_of(s, facts);
    }
    if (!entity || !ii_discriminator(s)) return NULL;
    return ii_new(s, II_LOCAL, function, entity);
}

/* A whole name. facts is NULL when the name is a type. */
static ii_node *ii_name_body(ii_state *s, ii_name *facts)
{
    ii_node *node;
    int substituted = 0;
    if (ii_accept(s, "N")) return ii_nested(s, facts);
    if (ii_accept(s, "Z")) return ii_local(s, facts);
    if (ii_accept(s, "St")) {
        ii_node *scope = ii_text(s, "std"), *part = scope ? ii_component(s, facts, scope) : NULL;
        node = part ? ii_new(s, II_NESTED, scope, part) : NULL;
    } else if (ii_peek(s, 0) == 'S') {
        node = ii_substitution(s);
        substituted = 1;
    } else node = ii_component(s, facts, NULL);
    if (!node) return NULL;
    if (ii_peek(s, 0) == 'I') {
        ii_node *arguments;
        if (!substituted && !ii_subst(s, node)) return NULL;
        arguments = ii_arguments(s, facts != NULL);
        if (facts) facts->ends_with_arguments = 1;
        return arguments ? ii_new(s, II_TEMPLATE, node, arguments) : NULL;
    }
    return substituted ? NULL : node;
}

static ii_node *ii_name_of(ii_state *s, ii_name *facts)
{
    ii_node *node;
    if (!xi_enter(s->a)) return NULL;
    node = ii_name_body(s, facts);
    xi_leave(s->a);
    return node;
}

static ii_node *ii_argument(ii_state *s)
{
    ii_node *node;
    if (ii_accept(s, "X")) {
        node = ii_expression(s);
        return node && ii_accept(s, "E") ? node : NULL;
    }
    if (ii_peek(s, 0) == 'L') return ii_expression(s);
    if (ii_accept(s, "J")) {
        node = ii_new(s, II_PACK, NULL, NULL);
        if (!xi_enter(s->a)) return NULL;
        while (node && !ii_accept(s, "E")) {
            if (!ii_append(s, node, ii_argument(s))) node = NULL;
        }
        xi_leave(s->a);
        return node;
    }
    if (ii_peek(s, 0) == 'T' && ii_peek(s, 1) && strchr("yptnk", ii_peek(s, 1))) {
        /* A declared parameter in front of its argument. */
        if (!ii_declarations(s) || ii_peek(s, 0) == 'T') return ii_peek(s, 0) == 'T' ? ii_type(s) : NULL;
        return ii_argument(s);
    }
    return ii_type(s);
}

/* I argument... E. bind: T_ in the signature refers to this list. */
static ii_node *ii_arguments(ii_state *s, int bind)
{
    ii_node *list;
    if (!ii_accept(s, "I")) return NULL;
    list = ii_new(s, II_ARGUMENTS, NULL, NULL);
    while (list && !ii_accept(s, "E")) {
        if (ii_accept(s, "Q")) { /* Constraint of a template template argument. */
            if (!ii_expression(s) || !ii_accept(s, "E")) return NULL;
            break;
        }
        if (!ii_append(s, list, ii_argument(s))) return NULL;
    }
    if (bind && list) s->arguments = list;
    return list;
}

/* ---- Types ---- */

static ii_node *ii_function_type(ii_state *s, int qualifiers)
{
    ii_node *node = ii_new(s, II_FUNCTION, NULL, NULL);
    if (!node) return NULL;
    node->number = qualifiers;
    if (ii_accept(s, "Do")) node->flags = 1;
    else if (ii_accept(s, "DO")) {
        if (!ii_expression(s) || !ii_accept(s, "E")) return NULL;
    } else if (ii_accept(s, "Dw")) {
        while (!ii_accept(s, "E"))
            if (!ii_type(s)) return NULL;
    }
    ii_accept(s, "Dx");
    if (!ii_accept(s, "F")) return NULL;
    ii_accept(s, "Y");
    node->a = ii_type(s);
    if (!node->a || !ii_parameters(s, node, "E")) return NULL;
    if (ii_accept(s, "R")) node->ref = XXDEMANGLE_REF_LVALUE;
    else if (ii_accept(s, "O")) node->ref = XXDEMANGLE_REF_RVALUE;
    return ii_accept(s, "E") ? node : NULL;
}

static int ii_is_function(const ii_state *s)
{
    return ii_has(s, "F") || ii_has(s, "Do") || ii_has(s, "DO") || ii_has(s, "Dw") || ii_has(s, "Dx");
}

static ii_node *ii_builtin_type(ii_state *s)
{
    size_t i;
    /* Longest codes first: they stand at the end. */
    for (i = sizeof(ii_builtins) / sizeof(ii_builtins[0]); i > 0; --i) {
        if (ii_accept(s, ii_builtins[i - 1].code)) {
            ii_node *node = ii_new(s, II_BUILTIN, NULL, NULL);
            if (node) node->number = (int)(i - 1);
            return node;
        }
    }
    return NULL;
}

/* _FloatN, _BitInt and the like: known by text only. */
static ii_node *ii_sized_type(ii_state *s)
{
    ii_node *node;
    const char *digits, *before, *after = "";
    char c = ii_peek(s, 1);
    s->p += 2;
    if (c != 'F' && !xxd_digit(ii_peek(s, 0))) {
        ii_node *size = ii_expression(s);
        if (!size || !ii_accept(s, "_")) return NULL;
        return ii_sequence(s, c == 'B' ? "_BitInt(" : "unsigned _BitInt(", size, NULL, NULL, ")");
    }
    digits = ii_digits(s);
    if (!digits) return NULL;
    if (c == 'F') {
        before = "_Float";
        if (ii_accept(s, "x")) after = "x";
        else if (ii_accept(s, "b")) {
            before = "std::bfloat";
            after = "_t";
        } else if (!ii_accept(s, "_")) return NULL;
    } else {
        if (!ii_accept(s, "_")) return NULL;
        before = c == 'B' ? "_BitInt(" : "unsigned _BitInt(";
        after = ")";
    }
    node = ii_text(s, xi_join(s->a, before, digits, after));
    if (node && c == 'F') node->flags = 1; /* A floating type. */
    return node ? ii_sequence(s, "", node, NULL, NULL, "") : NULL;
}

static ii_node *ii_vector_type(ii_state *s)
{
    ii_node *size, *node;
    s->p += 2;
    if (xxd_digit(ii_peek(s, 0))) size = ii_text(s, ii_digits(s));
    else {
        ii_accept(s, "_");
        size = ii_expression(s);
    }
    if (!size || !ii_accept(s, "_")) return NULL;
    node = ii_accept(s, "p") ? ii_text(s, "__pixel") : ii_type(s);
    return ii_sequence(s, "", node, " __vector(", size, ")");
}

static ii_node *ii_array_type(ii_state *s)
{
    ii_node *size = NULL, *element;
    ++s->p;
    if (xxd_digit(ii_peek(s, 0))) size = ii_text(s, ii_digits(s));
    else if (ii_peek(s, 0) != '_') size = ii_expression(s);
    if ((!size && ii_peek(s, 0) != '_') || !ii_accept(s, "_")) return NULL;
    element = ii_type(s);
    return element ? ii_new(s, II_ARRAY, element, size) : NULL;
}

/* add is cleared for types that later references do not count. */
static ii_node *ii_type_body(ii_state *s, int *add)
{
    ii_node *node;
    char c = ii_peek(s, 0), next = ii_peek(s, 1);
    int qualifiers = 0;
    if (c == 'r' || c == 'V' || c == 'K') {
        if (ii_accept(s, "r")) qualifiers |= XXDEMANGLE_RESTRICT;
        if (ii_accept(s, "V")) qualifiers |= XXDEMANGLE_VOLATILE;
        if (ii_accept(s, "K")) qualifiers |= XXDEMANGLE_CONST;
        if (ii_is_function(s)) return ii_function_type(s, qualifiers);
        node = ii_wrap(s, II_QUALIFIED, ii_type(s));
        if (node) node->number = qualifiers;
        return node;
    }
    if (ii_is_function(s)) return ii_function_type(s, 0);
    if (c != 'D' || (next != 'F' && next != 'B' && next != 'U')) {
        node = ii_builtin_type(s);
        if (node) {
            *add = 0;
            return node;
        }
    } else {
        *add = 0;
        return ii_sized_type(s);
    }
    switch (c) {
        case 'P':
        case 'R':
        case 'O': ++s->p; return ii_wrap(s, c == 'P' ? II_POINTER : c == 'R' ? II_REFERENCE : II_RVALUE, ii_type(s));
        case 'C':
        case 'G':
            ++s->p;
            node = ii_wrap(s, II_SUFFIXED, ii_type(s));
            if (node) node->text = c == 'C' ? " _Complex" : " _Imaginary";
            return node;
        case 'A': return ii_array_type(s);
        case 'M': {
            ii_node *owner, *member;
            ++s->p;
            owner = ii_type(s);
            member = owner ? ii_type(s) : NULL;
            return member ? ii_new(s, II_MEMBER, owner, member) : NULL;
        }
        case 'T':
            if (next == 's' || next == 'u' || next == 'e') {
                s->p += 2;
                node = ii_wrap(s, II_ELABORATED, ii_name_of(s, NULL));
                if (node) node->number = next;
                return node;
            }
            node = ii_parameter(s);
            if (node && ii_peek(s, 0) == 'I') {
                ii_node *arguments;
                if (!ii_subst(s, node)) return NULL;
                arguments = ii_arguments(s, 0);
                node = arguments ? ii_new(s, II_TEMPLATE, node, arguments) : NULL;
            }
            return node;
        case 'S':
            if (next == 't') break;
            node = ii_substitution(s);
            if (node && ii_peek(s, 0) == 'I') {
                ii_node *arguments = ii_arguments(s, 0);
                return arguments ? ii_new(s, II_TEMPLATE, node, arguments) : NULL;
            }
            *add = 0;
            return node;
        case 'u': {
            const char *text;
            ++s->p;
            text = ii_source(s);
            node = ii_text(s, text);
            if (node && ii_peek(s, 0) == 'I') {
                ii_node *arguments = ii_arguments(s, 0);
                node = arguments ? ii_new(s, II_TEMPLATE, node, arguments) : NULL;
            }
            return node ? ii_sequence(s, "", node, NULL, NULL, "") : NULL;
        }
        case 'U': {
            const char *text;
            if (next == 't' || next == 'l') break;
            ++s->p;
            text = ii_source(s);
            if (!text || (ii_peek(s, 0) == 'I' && !ii_arguments(s, 0))) return NULL;
            node = ii_wrap(s, II_VENDOR, ii_type(s));
            if (node) node->text = text;
            return node;
        }
        case 'D':
            if (next == 'p') {
                s->p += 2;
                return ii_wrap(s, II_EXPANSION, ii_type(s));
            }
            if (next == 't' || next == 'T') {
                s->p += 2;
                node = ii_expression(s);
                if (!node || !ii_accept(s, "E")) return NULL;
                return ii_sequence(s, "decltype (", node, NULL, NULL, ")");
            }
            if (next == 'v') return ii_vector_type(s);
            return NULL;
        default: break;
    }
    return ii_name_of(s, NULL);
}

static ii_node *ii_type(ii_state *s)
{
    ii_node *node;
    int add = 1;
    if (!xi_enter(s->a)) return NULL;
    node = ii_type_body(s, &add);
    if (node && add && !ii_subst(s, node)) node = NULL;
    xi_leave(s->a);
    return node;
}

/* ---- Expressions: only their text matters ---- */

/* c++filt encloses every operand that is not a plain name. */
static ii_node *ii_operand(ii_state *s, ii_node *node)
{
    if (!node) return NULL;
    if (node->kind == II_TEXT || node->kind == II_NESTED || node->flags) return node;
    node = ii_sequence(s, "(", node, NULL, NULL, ")");
    if (node) node->flags = 1;
    return node;
}

static ii_node *ii_expression_list(ii_state *s, const char *stop)
{
    ii_node *list = ii_new(s, II_LIST, NULL, NULL);
    while (list && !ii_accept(s, stop))
        if (!ii_append(s, list, ii_expression(s))) return NULL;
    return list;
}

static ii_node *ii_literal(ii_state *s)
{
    ii_node *type;
    const char *text;
    const ii_builtin *builtin;
    if (!ii_accept(s, "L")) return NULL;
    if (ii_accept(s, "_Z") || ii_accept(s, "Z")) {
        ii_node *symbol = ii_encoding(s);
        return symbol && ii_accept(s, "E") ? symbol : NULL;
    }
    type = ii_type(s);
    if (!type) return NULL;
    builtin = type->kind == II_BUILTIN ? &ii_builtins[type->number] : NULL;
    if (builtin && builtin->kind == XXDEMANGLE_TYPE_NULLPTR) {
        ii_digits(s);
        return ii_accept(s, "E") ? ii_text(s, "nullptr") : NULL;
    }
    if (ii_accept(s, "E")) return ii_sequence(s, "(", type, NULL, NULL, ")");
    if (builtin && (builtin->kind == XXDEMANGLE_TYPE_FLOAT || builtin->kind == XXDEMANGLE_TYPE_DOUBLE || builtin->kind == XXDEMANGLE_TYPE_LONG_DOUBLE ||
                    builtin->kind == XXDEMANGLE_TYPE_OTHER_FLOAT)) {
        /* The bytes in hexadecimal. */
        const char *start = s->p;
        while (xxd_digit(ii_peek(s, 0)) || (ii_peek(s, 0) >= 'a' && ii_peek(s, 0) <= 'f')) ++s->p;
        text = s->p > start ? xi_copy(s->a, start, (size_t)(s->p - start)) : NULL;
        if (!text || !ii_accept(s, "E")) return NULL;
        return ii_sequence(s, "(", type, ")[", ii_text(s, text), "]");
    }
    text = ii_digits(s);
    if (!text || !ii_accept(s, "E")) return NULL;
    if (builtin) {
        const char *ending = NULL;
        switch (*builtin->code) {
            case 'b':
                if (!strcmp(text, "0")) return ii_text(s, "false");
                if (!strcmp(text, "1")) return ii_text(s, "true");
                break;
            case 'i': ending = ""; break;
            case 'j': ending = "u"; break;
            case 'l': ending = "l"; break;
            case 'm': ending = "ul"; break;
            case 'x': ending = "ll"; break;
            case 'y': ending = "ull"; break;
            default: break;
        }
        if (ending) return ii_text(s, xi_join(s->a, text, ending, ""));
    }
    return ii_sequence(s, "(", type, ")", ii_text(s, text), "");
}

/* A name inside an expression, with template arguments. */
static ii_node *ii_plain_name(ii_state *s)
{
    ii_node *node;
    if (ii_accept(s, "dn")) node = ii_sequence(s, "~", xxd_digit(ii_peek(s, 0)) ? ii_source_name(s) : ii_type(s), NULL, NULL, "");
    else if (xxd_digit(ii_peek(s, 0))) node = ii_source_name(s);
    else {
        ii_accept(s, "on");
        node = ii_operator_name(s, NULL);
    }
    if (node && ii_peek(s, 0) == 'I') {
        ii_node *arguments = ii_arguments(s, 0);
        node = arguments ? ii_new(s, II_TEMPLATE, node, arguments) : NULL;
    }
    return node;
}

/* After "sr". */
static ii_node *ii_scoped_name(ii_state *s)
{
    ii_node *scope, *part;
    int levels = 0;
    if (ii_has(s, "N")) {
        s->saw_nested_scope = 1;
        if (s->nested_scope) levels = ii_accept(s, "N");
    }
    if (xxd_digit(ii_peek(s, 0))) {
        scope = ii_plain_name(s);
        levels = 1;
    } else scope = ii_type(s);
    if (levels) {
        while (scope && !ii_accept(s, "E")) {
            if (!xi_step(s->a)) return NULL;
            part = ii_plain_name(s);
            scope = part ? ii_new(s, II_NESTED, scope, part) : NULL;
        }
    }
    part = scope ? ii_plain_name(s) : NULL;
    return part ? ii_new(s, II_NESTED, scope, part) : NULL;
}

/* fp_, fp0_, fpT, fL0p_ */
static ii_node *ii_function_parameter(ii_state *s)
{
    size_t index;
    char text[32];
    if (ii_accept(s, "fpT")) return ii_text(s, "this");
    if (ii_accept(s, "fL")) {
        while (xxd_digit(ii_peek(s, 0))) ++s->p;
        if (!ii_accept(s, "p")) return NULL;
    } else if (!ii_accept(s, "fp")) return NULL;
    while (ii_peek(s, 0) == 'r' || ii_peek(s, 0) == 'V' || ii_peek(s, 0) == 'K') ++s->p;
    if (!ii_sequence_id(s, 10, &index)) return NULL;
    snprintf(text, sizeof(text), "{parm#%u}", (unsigned)index + 1);
    return ii_text(s, xi_copy(s->a, text, strlen(text)));
}

static const ii_operator *ii_find_operator(ii_state *s)
{
    size_t i;
    for (i = 0; i < sizeof(ii_operators) / sizeof(ii_operators[0]); ++i)
        if (ii_has(s, ii_operators[i].code)) return &ii_operators[i];
    return NULL;
}

/* fl, fr, fL, fR: (... + x), (x + ... + y) */
static ii_node *ii_fold(ii_state *s)
{
    char form = ii_peek(s, 1);
    const ii_operator *op;
    ii_node *first, *second;
    s->p += 2;
    op = ii_find_operator(s);
    if (!op) return NULL;
    s->p += 2;
    first = ii_operand(s, ii_expression(s));
    if (!first) return NULL;
    if (form == 'l') return ii_sequence(s, xi_join(s->a, "(...", op->text, ""), first, NULL, NULL, ")");
    if (form == 'r') return ii_sequence(s, "(", first, NULL, NULL, xi_join(s->a, op->text, "...)", ""));
    second = ii_operand(s, ii_expression(s));
    return ii_sequence(s, "(", first, xi_join(s->a, op->text, "...", op->text), second, ")");
}

static ii_node *ii_new_expression(ii_state *s)
{
    int is_array = ii_has(s, "na");
    ii_node *placement, *type, *arguments = NULL, *result;
    s->p += 2;
    placement = ii_expression_list(s, "_");
    type = placement ? ii_type(s) : NULL;
    if (!type) return NULL;
    if (ii_accept(s, "pi")) {
        arguments = ii_expression_list(s, "E");
        if (!arguments) return NULL;
    } else if (!ii_accept(s, "E")) return NULL;
    result = placement->count ? ii_sequence(s, is_array ? "new[] (" : "new (", placement, ") ", type, "") :
                                ii_sequence(s, is_array ? "new[] " : "new ", type, NULL, NULL, "");
    return arguments ? ii_sequence(s, "", result, "(", arguments, ")") : result;
}

/* requires { ... } */
static ii_node *ii_requires(ii_state *s)
{
    ii_node *list = ii_new(s, II_SEQUENCE, NULL, NULL), *parameters = NULL;
    if (ii_accept(s, "rQ")) {
        parameters = ii_new(s, II_LIST, NULL, NULL);
        if (!ii_parameters(s, parameters, "_") || !ii_accept(s, "_")) return NULL;
        list = ii_sequence(s, "requires(", parameters, NULL, NULL, ") {");
    } else {
        s->p += 2;
        if (!ii_append(s, list, ii_text(s, "requires {"))) return NULL;
    }
    while (!ii_accept(s, "E")) {
        ii_node *item;
        const char *before = " ";
        if (ii_accept(s, "X")) {
            item = ii_expression(s);
            if (ii_accept(s, "N")) before = " ";
            if (item && ii_accept(s, "R")) item = ii_sequence(s, "{", item, "} -> ", ii_type(s), "");
        } else if (ii_accept(s, "T")) {
            before = " typename ";
            item = ii_type(s);
        } else if (ii_accept(s, "Q")) {
            before = " requires ";
            item = ii_expression(s);
        } else return NULL;
        if (!list || !item || !ii_append(s, list, ii_sequence(s, before, item, NULL, NULL, ";"))) return NULL;
    }
    return ii_append(s, list, ii_text(s, " }")) ? list : NULL;
}

static ii_node *ii_operator_expression(ii_state *s)
{
    const ii_operator *op = ii_find_operator(s);
    ii_node *left, *right;
    if (!op) return NULL;
    s->p += 2;
    switch (op->use) {
        case II_UNARY: {
            /* &foo of a function is written without its parameters. */
            left = ii_expression(s);
            if (left && left->kind == II_ENCODING && !strcmp(op->text, "&")) return ii_sequence(s, "&", left, NULL, NULL, "");
            return ii_sequence(s, op->text, ii_operand(s, left), NULL, NULL, "");
        }
        case II_POSTFIX:
            if (ii_accept(s, "_")) return ii_sequence(s, op->text, ii_operand(s, ii_expression(s)), NULL, NULL, "");
            return ii_sequence(s, "", ii_operand(s, ii_expression(s)), NULL, NULL, op->text);
        case II_BINARY:
        case II_ASSIGNMENT:
            left = ii_operand(s, ii_expression(s));
            right = left ? ii_operand(s, ii_expression(s)) : NULL;
            if (!right) return NULL;
            /* ">" must not look like the end of the arguments. */
            if (!strcmp(op->text, ">")) return ii_sequence(s, "(", left, op->text, right, ")");
            return ii_sequence(s, "", left, op->text, right, "");
        default: return NULL;
    }
}

static ii_node *ii_expression_body(ii_state *s)
{
    char c = ii_peek(s, 0), next = ii_peek(s, 1);
    ii_node *node, *second;
    static const struct {
        const char *code, *before;
        int type;
    } wrappers[] = {{"st", "sizeof (", 1}, {"sz", "sizeof (", 0},   {"at", "alignof (", 1},     {"az", "alignof (", 0},
                    {"ti", "typeid (", 1}, {"te", "typeid (", 0},   {"nx", "noexcept (", 0},    {"on", NULL, 0},
                    {"tr", NULL, 0},       {"tw", "throw (", 0},    {"sZ", "sizeof...(", 0},    {"dl", "delete (", 0},
                    {"da", "delete[] (", 0}};
    static const struct {
        const char *code, *before;
    } casts[] = {{"dc", "dynamic_cast<"}, {"sc", "static_cast<"}, {"cc", "const_cast<"}, {"rc", "reinterpret_cast<"}};
    size_t i;
    if (c == 'L') return ii_literal(s);
    if (c == 'T') return ii_parameter(s);
    if (xxd_digit(c)) return ii_plain_name(s);
    if (c == 'f') return next == 'p' || (next == 'L' && xxd_digit(ii_peek(s, 2))) ? ii_function_parameter(s) : next && strchr("lrLR", next) ? ii_fold(s) : NULL;
    if (ii_accept(s, "gs")) {
        if (ii_has(s, "nw") || ii_has(s, "na")) node = ii_new_expression(s);
        else if (ii_accept(s, "sr")) node = ii_scoped_name(s);
        else node = ii_plain_name(s);
        return ii_sequence(s, "::", node, NULL, NULL, "");
    }
    for (i = 0; i < sizeof(casts) / sizeof(casts[0]); ++i) {
        if (!ii_accept(s, casts[i].code)) continue;
        node = ii_type(s);
        second = node ? ii_expression(s) : NULL;
        return second ? ii_sequence(s, casts[i].before, node, ">(", second, ")") : NULL;
    }
    for (i = 0; i < sizeof(wrappers) / sizeof(wrappers[0]); ++i) {
        if (!wrappers[i].before || !ii_accept(s, wrappers[i].code)) continue;
        return ii_sequence(s, wrappers[i].before, wrappers[i].type ? ii_type(s) : ii_expression(s), NULL, NULL, ")");
    }
    if (ii_accept(s, "tr")) return ii_text(s, "throw");
    if (ii_accept(s, "sr")) return ii_scoped_name(s);
    if (ii_has(s, "on") || ii_has(s, "dn")) return ii_plain_name(s);
    if (ii_has(s, "nw") || ii_has(s, "na")) return ii_new_expression(s);
    if (ii_accept(s, "sp")) return ii_wrap(s, II_EXPANSION, ii_expression(s));
    if (ii_accept(s, "sP")) {
        node = ii_new(s, II_LIST, NULL, NULL);
        while (node && !ii_accept(s, "E"))
            if (!ii_append(s, node, ii_argument(s))) return NULL;
        return ii_sequence(s, "sizeof...(", node, NULL, NULL, ")");
    }
    if (ii_accept(s, "cv")) {
        node = ii_type(s);
        if (!node) return NULL;
        if (ii_accept(s, "_")) return ii_sequence(s, "(", node, ")(", ii_expression_list(s, "E"), ")");
        return ii_sequence(s, "(", node, ")", ii_operand(s, ii_expression(s)), "");
    }
    if (ii_accept(s, "cl") || ii_accept(s, "cp")) {
        node = ii_operand(s, ii_expression(s));
        return node ? ii_sequence(s, "", node, "(", ii_expression_list(s, "E"), ")") : NULL;
    }
    if (ii_accept(s, "tl")) {
        node = ii_type(s);
        return node ? ii_sequence(s, "", node, "{", ii_expression_list(s, "E"), "}") : NULL;
    }
    if (ii_accept(s, "il")) return ii_sequence(s, "{", ii_expression_list(s, "E"), NULL, NULL, "}");
    if (ii_accept(s, "di")) {
        node = ii_source_name(s);
        return node ? ii_sequence(s, ".", node, "=", ii_expression(s), "") : NULL;
    }
    if (ii_accept(s, "dt") || ii_has(s, "pt")) {
        int arrow = ii_accept(s, "pt");
        node = ii_operand(s, ii_expression(s));
        return node ? ii_sequence(s, "", node, arrow ? "->" : ".", ii_operand(s, ii_expression(s)), "") : NULL;
    }
    if (ii_accept(s, "ds")) {
        node = ii_operand(s, ii_expression(s));
        return node ? ii_sequence(s, "", node, ".*", ii_operand(s, ii_expression(s)), "") : NULL;
    }
    if (ii_accept(s, "ix")) {
        node = ii_operand(s, ii_expression(s));
        return node ? ii_sequence(s, "", node, "[", ii_expression(s), "]") : NULL;
    }
    if (ii_accept(s, "qu")) {
        node = ii_operand(s, ii_expression(s));
        second = node ? ii_operand(s, ii_expression(s)) : NULL;
        node = second ? ii_sequence(s, "", node, "?", second, "") : NULL;
        return node ? ii_sequence(s, "", node, " : ", ii_operand(s, ii_expression(s)), "") : NULL;
    }
    if (ii_has(s, "rq") || ii_has(s, "rQ")) return ii_requires(s);
    if (ii_accept(s, "u")) {
        node = ii_source_name(s);
        if (!node) return NULL;
        second = ii_new(s, II_LIST, NULL, NULL);
        while (second && !ii_accept(s, "E"))
            if (!ii_append(s, second, ii_argument(s))) return NULL;
        return ii_sequence(s, "", node, "(", second, ")");
    }
    return ii_operator_expression(s);
}

static ii_node *ii_expression(ii_state *s)
{
    ii_node *node;
    if (!xi_enter(s->a)) return NULL;
    node = ii_expression_body(s);
    xi_leave(s->a);
    return node;
}

/* ---- Symbols ---- */

/* h offset _ | v offset _ vcall-offset _ */
static int ii_call_offset(ii_state *s, long long *fixed, long long *in_vtable)
{
    if (ii_accept(s, "h")) return ii_integer(s, fixed) && ii_accept(s, "_");
    return ii_accept(s, "v") && ii_integer(s, fixed) && ii_accept(s, "_") && ii_integer(s, in_vtable) && ii_accept(s, "_");
}

static ii_node *ii_special_name(ii_state *s)
{
    static const struct {
        const char *code;
        ii_special special;
        char operand; /* t type, n name, e encoding */
    } forms[] = {{"TV", II_VTABLE, 't'},      {"TT", II_VTT, 't'},         {"TI", II_TYPEINFO, 't'},   {"TS", II_TYPEINFO_NAME, 't'}, {"TC", II_CONSTRUCTION, 'c'},
                 {"Tc", II_THUNK_COVARIANT, 'e'}, {"Th", II_THUNK_THIS, 'e'}, {"Tv", II_THUNK_VIRTUAL, 'e'}, {"GV", II_GUARD, 'n'},     {"TW", II_TLS_WRAPPER, 'n'},
                 {"TH", II_TLS_INIT, 'n'},    {"GR", II_TEMPORARY, 'n'},   {"TA", II_TEMPLATE_OBJECT, 'a'}, {"GTt", II_TRANSACTION, 'e'}, {"GTn", II_NO_TRANSACTION, 'e'}};
    size_t i, unused;
    ii_node *node;
    for (i = 0; i < sizeof(forms) / sizeof(forms[0]); ++i)
        if (ii_accept(s, forms[i].code)) break;
    if (i == sizeof(forms) / sizeof(forms[0])) return NULL;
    node = ii_new(s, II_SPECIAL, NULL, NULL);
    if (!node) return NULL;
    node->number = (int)forms[i].special;
    node->offsets = (long long *)xi_new(s->a, 4 * sizeof(*node->offsets));
    if (!node->offsets) return NULL;
    switch (forms[i].special) {
        case II_THUNK_THIS:
        case II_THUNK_VIRTUAL:
            --s->p; /* The letter belongs to the offset. */
            if (!ii_call_offset(s, &node->offsets[0], &node->offsets[1])) return NULL;
            break;
        case II_THUNK_COVARIANT:
            if (!ii_call_offset(s, &node->offsets[0], &node->offsets[1]) || !ii_call_offset(s, &node->offsets[2], &node->offsets[3])) return NULL;
            break;
        case II_CONSTRUCTION:
            node->a = ii_type(s);
            if (!node->a || !ii_integer(s, &node->offsets[0]) || !ii_accept(s, "_")) return NULL;
            node->b = ii_type(s);
            return node->b ? node : NULL;
        default: break;
    }
    switch (forms[i].operand) {
        case 't': node->a = ii_type(s); break;
        case 'a': node->a = ii_argument(s); break;
        case 'e': node->a = ii_encoding(s); break;
        default: {
            ii_name facts = {0};
            node->a = ii_name_of(s, &facts);
            break;
        }
    }
    if (forms[i].special == II_TEMPORARY && s->p < s->end && !ii_sequence_id(s, 36, &unused)) return NULL;
    return node->a ? node : NULL;
}

static int ii_at_end(const ii_state *s)
{
    char c = ii_peek(s, 0);
    return !c || c == 'E' || c == '.' || c == '@';
}

static ii_node *ii_encoding_body(ii_state *s)
{
    ii_name facts = {0};
    ii_node *node, *name;
    if (ii_peek(s, 0) == 'G' || ii_peek(s, 0) == 'T') return ii_special_name(s);
    s->arguments = NULL;
    name = ii_name_of(s, &facts);
    node = name ? ii_new(s, II_ENCODING, name, NULL) : NULL;
    if (!node) return NULL;
    node->arguments = s->arguments;
    if (ii_at_end(s)) return node;
    node->flags = facts.explicit_object ? 3 : 1;
    node->number = facts.qualifiers;
    node->ref = facts.ref;
    if (ii_accept(s, "Ua9enable_if") && !ii_arguments(s, 0)) return NULL;
    if (facts.ends_with_arguments && !facts.no_result) {
        node->b = ii_type(s);
        if (!node->b) return NULL;
    }
    if (!ii_parameters(s, node, "E.@Q")) return NULL;
    if (ii_accept(s, "Q") && !ii_expression(s)) return NULL;
    return node;
}

static ii_node *ii_encoding(ii_state *s)
{
    ii_node *saved = s->arguments, *node;
    if (!xi_enter(s->a)) return NULL;
    node = ii_encoding_body(s);
    s->arguments = saved;
    xi_leave(s->a);
    return node;
}

/* ---- Text ---- */

/* Follow template parameters and take the selected element of a pack. What a
 * parameter stands for has packs of its own, which are not the selected one:
 * the caller restores pack_index when it is done with the result. */
static ii_node *ii_resolve(ii_state *s, ii_node *node)
{
    while (node && node->kind == II_PARAMETER && s->meaning && node->number >= 0 && xi_step(s->a)) {
        ii_node *next = ii_item(s, s->meaning, node->number);
        if (next && next->kind == II_PACK && s->pack_index >= 0) next = ii_item(s, next, s->pack_index);
        if (!next || next == node) return node;
        s->pack_index = -1;
        node = next;
    }
    return node;
}

/* The same for a look ahead. */
static ii_node *ii_look(ii_state *s, ii_node *node)
{
    int saved = s->pack_index;
    node = ii_resolve(s, node);
    s->pack_index = saved;
    return node;
}

/* The pack that an expansion runs over. */
static ii_node *ii_find_pack(ii_state *s, ii_node *node)
{
    ii_node *found = NULL;
    ii_cell *cell;
    if (!node || node->kind == II_EXPANSION || node->kind == II_ENCODING || !xi_enter(s->a)) return NULL;
    if (node->kind == II_PARAMETER) {
        ii_node *item = s->meaning && node->number >= 0 ? ii_item(s, s->meaning, node->number) : NULL;
        if (item && item->kind == II_PACK) found = item;
    } else {
        found = ii_find_pack(s, node->a);
        if (!found) found = ii_find_pack(s, node->b);
        for (cell = node->first; cell && !found; cell = cell->next) found = ii_find_pack(s, cell->node);
    }
    xi_leave(s->a);
    return found;
}

static void ii_put_qualifiers(ii_state *s, int qualifiers, xxdemangle_ref_qualifier ref)
{
    if (qualifiers & XXDEMANGLE_CONST) xi_put(s->a, " const");
    if (qualifiers & XXDEMANGLE_VOLATILE) xi_put(s->a, " volatile");
    if (qualifiers & XXDEMANGLE_RESTRICT) xi_put(s->a, " __restrict");
    if (ref) xi_put(s->a, ref == XXDEMANGLE_REF_LVALUE ? " &" : " &&");
}

/* Items with commas between those that have any text. */
static void ii_put_list(ii_state *s, const ii_node *list)
{
    const ii_cell *cell;
    size_t before = s->a->used;
    int comma = 0;
    for (cell = list->first; cell && !xi_failed(s->a); cell = cell->next) {
        size_t start;
        if (comma) xi_put(s->a, ", ");
        start = s->a->used;
        ii_put(s, cell->node);
        if (s->a->used == start && comma) s->a->used -= 2;
        else comma = s->a->used > before;
    }
}

static void ii_put_expansion(ii_state *s, ii_node *node)
{
    ii_node *pack = ii_find_pack(s, node->a);
    int saved = s->pack_index, i;
    if (!pack) {
        ii_put(s, node->a);
        xi_put(s->a, "...");
        return;
    }
    for (i = 0; i < pack->count && !xi_failed(s->a); ++i) {
        if (i) xi_put(s->a, ", ");
        s->pack_index = i;
        ii_put(s, node->a);
    }
    s->pack_index = saved;
}

static void ii_put_parameters(ii_state *s, const ii_node *node)
{
    xi_put_char(s->a, '(');
    ii_put_list(s, node);
    xi_put_char(s->a, ')');
}

/* The class name without scope and arguments, for its constructor. */
static const char *ii_class_base(ii_state *s, ii_node *node)
{
    while (node && xi_step(s->a)) {
        switch (node->kind) {
            case II_NESTED:
            case II_LOCAL: node = node->b; break;
            case II_TEMPLATE:
            case II_TAG:
            case II_FRIEND:
            case II_ELABORATED: node = node->a; break;
            case II_PARAMETER: {
                ii_node *next = ii_look(s, node);
                if (next == node) return NULL;
                node = next;
                break;
            }
            case II_ABBREVIATION: return ii_abbreviations[node->number].base;
            case II_TEXT: return node->text;
            default: return NULL;
        }
    }
    return NULL;
}

static void ii_put_encoding(ii_state *s, ii_node *node)
{
    ii_node *meaning = s->meaning;
    int in_lambda = s->in_lambda, pack_index = s->pack_index;
    s->meaning = node->arguments;
    s->in_lambda = 0;
    s->pack_index = -1;
    ii_put(s, node->a);
    if (node->flags) {
        ii_put_parameters(s, node);
        ii_put_qualifiers(s, node->number, node->ref);
    }
    s->meaning = meaning;
    s->in_lambda = in_lambda;
    s->pack_index = pack_index;
}

static void ii_put_operator(ii_state *s, const char *text)
{
    xi_put(s->a, xxd_alpha(*text) ? "operator " : "operator");
    xi_put(s->a, text);
}

/* Everything that is written in one piece. */
static void ii_put_name(ii_state *s, ii_node *node)
{
    char number[32];
    switch (node->kind) {
        case II_TEXT: xi_put(s->a, node->text); break;
        case II_NESTED:
        case II_LOCAL:
            ii_put(s, node->a);
            xi_put(s->a, "::");
            ii_put(s, node->b);
            break;
        case II_TEMPLATE:
            ii_put(s, node->a);
            if (s->a->used && s->a->base[s->a->used - 1] == '<') xi_put_char(s->a, ' ');
            ii_put(s, node->b);
            break;
        case II_ARGUMENTS:
            xi_put_char(s->a, '<');
            ii_put_list(s, node);
            xi_put_char(s->a, '>');
            break;
        case II_PACK:
        case II_LIST: ii_put_list(s, node); break;
        case II_EXPANSION: ii_put_expansion(s, node); break;
        case II_PARAMETER:
            if (node->number < 0) xi_put(s->a, "auto");
            else {
                snprintf(number, sizeof(number), s->in_lambda ? "auto:%d" : "T%d", node->number + 1);
                xi_put(s->a, number);
            }
            break;
        case II_CONSTRUCTOR:
        case II_DESTRUCTOR: {
            const char *base = ii_class_base(s, node->a);
            if (node->kind == II_DESTRUCTOR) xi_put_char(s->a, '~');
            if (base) xi_put(s->a, base);
            else ii_put(s, node->a->kind == II_NESTED || node->a->kind == II_LOCAL ? node->a->b : node->a);
            break;
        }
        case II_CONVERSION:
            xi_put(s->a, "operator ");
            ii_put(s, node->a);
            break;
        case II_OPERATOR: ii_put_operator(s, node->text); break;
        case II_LITERAL:
            xi_put(s->a, "operator\"\" ");
            xi_put(s->a, node->text);
            break;
        case II_UNNAMED:
            snprintf(number, sizeof(number), "{unnamed type#%d}", node->number);
            xi_put(s->a, number);
            break;
        case II_LAMBDA: {
            ii_node *meaning = s->meaning;
            int in_lambda = s->in_lambda;
            s->meaning = NULL;
            s->in_lambda = 1;
            xi_put(s->a, "{lambda");
            ii_put_parameters(s, node);
            snprintf(number, sizeof(number), "#%d}", node->number);
            xi_put(s->a, number);
            s->meaning = meaning;
            s->in_lambda = in_lambda;
            break;
        }
        case II_BINDING:
            xi_put_char(s->a, '[');
            ii_put_list(s, node);
            xi_put_char(s->a, ']');
            break;
        case II_TAG:
            ii_put(s, node->a);
            xi_put(s->a, "[abi:");
            xi_put(s->a, node->text);
            xi_put_char(s->a, ']');
            break;
        case II_FRIEND: ii_put(s, node->a); break;
        case II_ABBREVIATION:
            xi_put(s->a, "std::");
            xi_put(s->a, node->flags ? ii_abbreviations[node->number].full : ii_abbreviations[node->number].name);
            break;
        case II_BUILTIN: xi_put(s->a, ii_builtins[node->number].text); break;
        case II_ELABORATED: ii_put(s, node->a); break;
        case II_SEQUENCE: {
            const ii_cell *cell;
            for (cell = node->first; cell && !xi_failed(s->a); cell = cell->next) ii_put(s, cell->node);
            break;
        }
        case II_ENCODING: ii_put_encoding(s, node); break;
        case II_SPECIAL: ii_put(s, node->a); break;
        default: break;
    }
}

static int ii_is_reference(const ii_node *node)
{
    return node->kind == II_REFERENCE || node->kind == II_RVALUE;
}

/* References to references become one. */
static ii_kind ii_collapse(ii_state *s, ii_node *node, ii_node **target)
{
    ii_kind kind = node->kind;
    *target = ii_resolve(s, node->a);
    while (kind != II_POINTER && *target) {
        int saved = s->pack_index;
        ii_node *inner = *target;
        while (inner && inner->kind == II_QUALIFIED && !(inner->number & XXDEMANGLE_RESTRICT)) inner = ii_resolve(s, inner->a);
        if (!inner || !ii_is_reference(inner)) {
            s->pack_index = saved;
            break;
        }
        if (inner->kind == II_REFERENCE) kind = II_REFERENCE;
        *target = ii_resolve(s, inner->a);
    }
    return kind;
}

/* What a type is once its qualifiers are set aside. */
static ii_node *ii_unqualified(ii_state *s, ii_node *node)
{
    int saved = s->pack_index;
    node = ii_resolve(s, node);
    while (node && (node->kind == II_QUALIFIED || node->kind == II_VENDOR)) node = ii_resolve(s, node->a);
    s->pack_index = saved;
    return node;
}

/* Declarations are written around their (absent) name: left, then right. */
static void ii_put_left(ii_state *s, ii_node *node)
{
    ii_node *target, *inner;
    ii_kind kind;
    int saved = s->pack_index;
    if (!xi_enter(s->a)) return;
    node = ii_resolve(s, node);
    if (!node) goto done;
    switch (node->kind) {
        case II_POINTER:
        case II_REFERENCE:
        case II_RVALUE:
            kind = ii_collapse(s, node, &target);
            inner = ii_unqualified(s, target);
            ii_put_left(s, target);
            if (inner && inner->kind == II_ARRAY) xi_put(s->a, " (");
            else if (inner && inner->kind == II_FUNCTION) xi_put_char(s->a, '(');
            xi_put(s->a, kind == II_POINTER ? "*" : kind == II_REFERENCE ? "&" : "&&");
            break;
        case II_MEMBER:
            inner = ii_unqualified(s, node->b);
            ii_put_left(s, node->b);
            if (inner && inner->kind == II_FUNCTION) xi_put_char(s->a, '(');
            else xi_put(s->a, inner && inner->kind == II_ARRAY ? " (" : " ");
            ii_put(s, node->a);
            xi_put(s->a, "::*");
            break;
        case II_QUALIFIED:
            target = ii_resolve(s, node->a);
            ii_put_left(s, target);
            /* A reference has none, and equal ones are not repeated. */
            if (target && !ii_is_reference(target)) ii_put_qualifiers(s, target->kind == II_QUALIFIED ? node->number & ~target->number : node->number, XXDEMANGLE_REF_NONE);
            break;
        case II_VENDOR:
            ii_put_left(s, node->a);
            xi_put_char(s->a, ' ');
            xi_put(s->a, node->text);
            break;
        case II_ARRAY: ii_put_left(s, node->a); break;
        case II_FUNCTION:
            ii_put_left(s, node->a);
            xi_put_char(s->a, ' ');
            break;
        case II_SUFFIXED:
            ii_put(s, node->a);
            xi_put(s->a, node->text);
            break;
        default: ii_put_name(s, node); break;
    }
done:
    s->pack_index = saved;
    xi_leave(s->a);
}

static void ii_put_right(ii_state *s, ii_node *node)
{
    ii_node *target;
    int saved = s->pack_index;
    if (!xi_enter(s->a)) return;
    node = ii_resolve(s, node);
    if (!node) goto done;
    switch (node->kind) {
        case II_POINTER:
        case II_REFERENCE:
        case II_RVALUE:
        case II_MEMBER: {
            ii_node *inner;
            if (node->kind == II_MEMBER) target = node->b;
            else ii_collapse(s, node, &target);
            inner = ii_unqualified(s, target);
            if (inner && (inner->kind == II_ARRAY || inner->kind == II_FUNCTION)) xi_put_char(s->a, ')');
            ii_put_right(s, target);
            break;
        }
        case II_QUALIFIED:
        case II_VENDOR: ii_put_right(s, node->a); break;
        case II_ARRAY:
            if (!s->a->used || s->a->base[s->a->used - 1] != ']') xi_put_char(s->a, ' ');
            xi_put_char(s->a, '[');
            if (node->b) ii_put(s, node->b);
            xi_put_char(s->a, ']');
            ii_put_right(s, node->a);
            break;
        case II_FUNCTION:
            ii_put_parameters(s, node);
            ii_put_qualifiers(s, node->number, node->ref);
            if (node->flags) xi_put(s->a, " noexcept");
            ii_put_right(s, node->a);
            break;
        default: break;
    }
done:
    s->pack_index = saved;
    xi_leave(s->a);
}

static void ii_put(ii_state *s, ii_node *node)
{
    ii_put_left(s, node);
    ii_put_right(s, node);
}

static const char *ii_text_of(ii_state *s, ii_node *node)
{
    size_t begin = xi_begin(s->a);
    ii_put(s, node);
    return xi_end(s->a, begin);
}

/* ---- Public types ---- */

static const xxdemangle_type *ii_public(ii_state *s, ii_node *node);

/* The types of a parameter list, with packs written out. */
static int ii_public_list(ii_state *s, const ii_node *list, const xxdemangle_type *const **types, size_t *count, int *complete, int *variadic)
{
    const ii_cell *cell;
    xi_list *last = NULL;
    *count = 0;
    *complete = 1;
    for (cell = list->first; cell; cell = cell->next) {
        ii_node *item = cell->node, *pack = NULL;
        int saved = s->pack_index, repeat = 1, i;
        if (item->kind == II_EXPANSION) {
            pack = ii_find_pack(s, item->a);
            if (pack) item = item->a;
            else *complete = 0;
        } else if (saved < 0 && ii_look(s, item) && ii_look(s, item)->kind == II_PACK) pack = ii_look(s, item);
        if (pack) repeat = pack->count;
        for (i = 0; i < repeat; ++i) {
            xi_list *entry = (xi_list *)xi_new(s->a, sizeof(*entry));
            if (!entry) return 0;
            if (pack) s->pack_index = i;
            entry->type = ii_public(s, item);
            s->pack_index = saved;
            if (!entry->type || entry->type->kind == XXDEMANGLE_TYPE_VOID || *variadic) return 0;
            if (entry->type->kind == XXDEMANGLE_TYPE_VARIADIC) *variadic = 1;
            entry->next = last;
            last = entry;
            ++*count;
        }
    }
    *types = xi_type_array(s->a, last, *count);
    if (!*types) return 0;
    if (*complete) *complete = xi_types_known(*types, *count);
    return 1;
}

static xxdemangle_type_kind ii_class_kind(ii_state *s, ii_node *node)
{
    while (node && xi_step(s->a)) {
        switch (node->kind) {
            case II_NESTED:
            case II_LOCAL: node = node->b; break;
            case II_TAG: node = node->a; break;
            case II_TEMPLATE: return XXDEMANGLE_TYPE_RECORD;
            case II_ABBREVIATION:
            case II_LAMBDA: return XXDEMANGLE_TYPE_CLASS;
            case II_ELABORATED: return node->number == 'e' ? XXDEMANGLE_TYPE_ENUM : node->number == 'u' ? XXDEMANGLE_TYPE_UNION : XXDEMANGLE_TYPE_RECORD;
            case II_TEXT:
            case II_UNNAMED: return XXDEMANGLE_TYPE_NAMED;
            default: return XXDEMANGLE_TYPE_UNKNOWN;
        }
    }
    return XXDEMANGLE_TYPE_UNKNOWN;
}

static int ii_public_function(ii_state *s, ii_node *node, xxdemangle_type *type)
{
    int variadic = 0;
    type->target = ii_public(s, node->a);
    type->function_qualifiers = (unsigned)node->number;
    type->ref_qualifier = node->ref;
    type->is_noexcept = node->flags;
    return type->target && ii_public_list(s, node, &type->parameters, &type->parameter_count, &type->parameters_complete, &variadic);
}

/* A qualified array is an array of qualified elements. */
static int ii_public_qualified(ii_state *s, ii_node *node, xxdemangle_type *type)
{
    ii_node *inner = ii_look(s, node->a);
    const xxdemangle_type *plain;
    if (inner && inner->kind == II_ARRAY) {
        ii_node *element = ii_wrap(s, II_QUALIFIED, inner->a), *array = element ? ii_new(s, II_ARRAY, element, inner->b) : NULL;
        if (!array) return 0;
        element->number = node->number;
        plain = ii_public(s, array);
    } else plain = ii_public(s, node->a);
    if (!plain) return 0;
    *type = *plain;
    if (node->kind == II_QUALIFIED && type->kind != XXDEMANGLE_TYPE_ARRAY && type->kind != XXDEMANGLE_TYPE_REFERENCE &&
        type->kind != XXDEMANGLE_TYPE_RVALUE_REFERENCE)
        type->qualifiers |= (unsigned)node->number;
    return 1;
}

static int ii_public_body(ii_state *s, ii_node *node, xxdemangle_type *type)
{
    ii_node *target;
    ii_kind kind;
    switch (node->kind) {
        case II_BUILTIN: {
            const ii_builtin *builtin = &ii_builtins[node->number];
            type->kind = builtin->kind;
            type->bits = builtin->bits;
            type->sign = builtin->sign;
            /* These follow the platform, which only this mode states. */
            if (s->mode == XXDEMANGLE_MODE_GCC_WIN) {
                if (type->kind == XXDEMANGLE_TYPE_INTEGER && !type->bits) type->bits = 32;
                if (type->kind == XXDEMANGLE_TYPE_WCHAR) {
                    type->bits = 16;
                    type->sign = XXDEMANGLE_SIGN_UNSIGNED;
                }
            }
            return 1;
        }
        case II_POINTER:
        case II_REFERENCE:
        case II_RVALUE:
            kind = ii_collapse(s, node, &target);
            type->kind = kind == II_POINTER ? XXDEMANGLE_TYPE_POINTER : kind == II_REFERENCE ? XXDEMANGLE_TYPE_REFERENCE : XXDEMANGLE_TYPE_RVALUE_REFERENCE;
            type->target = target ? ii_public(s, target) : NULL;
            return type->target != NULL;
        case II_MEMBER:
            type->kind = XXDEMANGLE_TYPE_MEMBER_POINTER;
            type->owner = ii_public(s, node->a);
            type->target = type->owner ? ii_public(s, node->b) : NULL;
            return type->target != NULL;
        case II_ARRAY:
            type->kind = XXDEMANGLE_TYPE_ARRAY;
            target = node->b ? ii_look(s, node->b) : NULL;
            if (target && target->kind == II_TEXT && xxd_digit(*target->text)) type->count = strtoull(target->text, NULL, 10);
            type->target = ii_public(s, node->a);
            return type->target != NULL;
        case II_FUNCTION: type->kind = XXDEMANGLE_TYPE_FUNCTION; return ii_public_function(s, node, type);
        case II_QUALIFIED:
        case II_VENDOR: return ii_public_qualified(s, node, type);
        case II_SUFFIXED: type->kind = XXDEMANGLE_TYPE_OTHER_FLOAT; return 1;
        case II_SEQUENCE:
            if (node->first && node->first->node->kind == II_TEXT && node->first->node->flags) {
                type->kind = XXDEMANGLE_TYPE_OTHER_FLOAT;
            }
            return 1;
        default:
            type->kind = ii_class_kind(s, node);
            if (type->kind != XXDEMANGLE_TYPE_UNKNOWN) type->name = ii_text_of(s, node);
            return 1;
    }
}

static const xxdemangle_type *ii_public(ii_state *s, ii_node *node)
{
    xi_type *type = NULL;
    int saved = s->pack_index;
    node = ii_resolve(s, node);
    /* Shared nodes are converted once, unless a pack gives them another meaning. */
    if (node && node->type && node->type_arguments == s->meaning && s->pack_index < 0) type = node->type;
    else if (node && xi_enter(s->a)) {
        int selected = s->pack_index;
        type = xi_new_type(s->a, XXDEMANGLE_TYPE_UNKNOWN);
        if (type && !ii_public_body(s, node, &type->pub)) type = NULL;
        s->pack_index = selected;
        if (type) type->pub.text = ii_text_of(s, node);
        if (type && !type->pub.text) type = NULL;
        if (type && selected < 0) {
            node->type = type;
            node->type_arguments = s->meaning;
        }
        xi_leave(s->a);
    }
    s->pack_index = saved;
    return type ? &type->pub : NULL;
}

/* ---- Public names ---- */

static xi_part *ii_new_part(ii_state *s, const char *text, const char *base, xxdemangle_scope_kind kind)
{
    xi_part *part = (xi_part *)xi_new(s->a, sizeof(*part));
    if (!part || !text || !base) return NULL;
    part->pub.text = text;
    part->pub.base = base;
    part->pub.kind = kind;
    return part;
}

/* The components of a name, innermost first. */
static xi_part *ii_parts(ii_state *s, ii_node *node)
{
    xi_part *part = NULL, *last;
    const char *text;
    if (!node || !xi_enter(s->a)) return NULL;
    switch (node->kind) {
        case II_NESTED:
        case II_LOCAL:
            part = ii_parts(s, node->b);
            if (!part) break;
            for (last = part; last->next; last = last->next)
                if (!xi_step(s->a)) break;
            if (node->kind == II_NESTED) last->next = ii_parts(s, node->a);
            else {
                /* Keep the enclosing scopes separate from the function. */
                xi_part *function = NULL;
                ii_node *name = node->a->kind == II_ENCODING ? node->a->a : node->a;
                ii_node *meaning = s->meaning;
                s->meaning = node->a->arguments;
                if (name->kind != II_SPECIAL) function = ii_parts(s, name);
                s->meaning = meaning;
                if (function && node->a->kind == II_ENCODING) {
                    ii_node unqualified = {0}, encoding = *node->a;
                    unqualified.kind = II_TEXT;
                    unqualified.text = function->pub.text;
                    encoding.a = &unqualified;
                    function->pub.text = ii_text_of(s, &encoding);
                    function->pub.kind = XXDEMANGLE_SCOPE_FUNCTION;
                    last->next = function->pub.text ? function : NULL;
                } else {
                    text = ii_text_of(s, node->a);
                    last->next = ii_new_part(s, text, text, XXDEMANGLE_SCOPE_FUNCTION);
                }
            }
            if (!last->next) part = NULL;
            break;
        case II_TEMPLATE:
            part = ii_parts(s, node->a);
            text = part ? ii_text_of(s, node->b) : NULL;
            if (!text) {
                part = NULL;
                break;
            }
            part->pub.text = xi_join(s->a, part->pub.text, part->pub.text[strlen(part->pub.text) - !!*part->pub.text] == '<' ? " " : "", text);
            part->pub.kind = XXDEMANGLE_SCOPE_CLASS;
            if (!part->pub.text) part = NULL;
            break;
        case II_TAG:
            part = ii_parts(s, node->a);
            text = part ? xi_join(s->a, "[abi:", node->text, "]") : NULL;
            if (text) part->pub.text = xi_join(s->a, part->pub.text, text, "");
            if (!text || !part->pub.text) part = NULL;
            break;
        case II_FRIEND: part = ii_parts(s, node->a); break;
        case II_ABBREVIATION: {
            const ii_abbreviation *entry = &ii_abbreviations[node->number];
            part = ii_new_part(s, node->flags ? entry->full : entry->name, node->flags ? entry->base : entry->name, XXDEMANGLE_SCOPE_CLASS);
            if (part) part->next = ii_new_part(s, "std", "std", XXDEMANGLE_SCOPE_NAMESPACE);
            break;
        }
        default:
            if (ii_look(s, node) != node) {
                part = ii_parts(s, ii_look(s, node));
                break;
            }
            text = ii_text_of(s, node);
            part = ii_new_part(s, text, text, node->kind == II_TEXT ? XXDEMANGLE_SCOPE_NOT_STATED : XXDEMANGLE_SCOPE_CLASS);
            if (part && (!strcmp(text, "std") || !strcmp(text, "(anonymous namespace)"))) part->pub.kind = XXDEMANGLE_SCOPE_NAMESPACE;
            break;
    }
    xi_leave(s->a);
    return part;
}

/* Around a namespace there are only namespaces. */
static void ii_scope_kinds(xi_part *leaf)
{
    xi_part *part;
    int known = 0;
    leaf->pub.kind = XXDEMANGLE_SCOPE_NOT_STATED;
    for (part = leaf->next; part && part->pub.kind != XXDEMANGLE_SCOPE_FUNCTION; part = part->next) {
        if (part->pub.kind == XXDEMANGLE_SCOPE_NAMESPACE) known = 1;
        else if (known && part->pub.kind == XXDEMANGLE_SCOPE_NOT_STATED) part->pub.kind = XXDEMANGLE_SCOPE_NAMESPACE;
    }
}

/* Can the number of operands prove that an operator is a member? */
static xxdemangle_answer ii_operator_is_member(const xxdemangle_info *info, unsigned operands)
{
    size_t count = info->parameter_count;
    if (!info->parameters_complete) return XXDEMANGLE_NOT_STATED;
    switch (operands) {
        case II_ONE: return count == 0 ? XXDEMANGLE_YES : XXDEMANGLE_NO;
        case II_TWO: return count == 1 ? XXDEMANGLE_YES : XXDEMANGLE_NO;
        case II_CREMENT:
            /* The int of the postfix form. */
            if (count != 1) return count ? XXDEMANGLE_NO : XXDEMANGLE_YES;
            return info->parameters[0]->kind == XXDEMANGLE_TYPE_INTEGER ? XXDEMANGLE_YES : XXDEMANGLE_NO;
        default: return count == 0 ? XXDEMANGLE_YES : count == 2 ? XXDEMANGLE_NO : XXDEMANGLE_NOT_STATED;
    }
}

static void ii_classify_function(xxdemangle_info *info, const ii_node *leaf, xi_part *scope, int is_friend)
{
    static const xxdemangle_variant variants[] = {XXDEMANGLE_VARIANT_DELETING, XXDEMANGLE_VARIANT_COMPLETE, XXDEMANGLE_VARIANT_BASE,
                                                  XXDEMANGLE_VARIANT_ALLOCATING, XXDEMANGLE_VARIANT_UNIFIED, XXDEMANGLE_VARIANT_COMDAT};
    xxdemangle_answer member = XXDEMANGLE_NOT_STATED;
    xxdemangle_scope_kind around = scope ? scope->pub.kind : XXDEMANGLE_SCOPE_NAMESPACE;
    info->kind = XXDEMANGLE_SYMBOL_OTHER;
    if (leaf->kind == II_CONSTRUCTOR || leaf->kind == II_DESTRUCTOR) {
        info->kind = leaf->kind == II_CONSTRUCTOR ? XXDEMANGLE_SYMBOL_CONSTRUCTOR : XXDEMANGLE_SYMBOL_DESTRUCTOR;
        info->variant = variants[leaf->number];
        member = XXDEMANGLE_YES;
    } else if (leaf->kind == II_CONVERSION) {
        info->kind = XXDEMANGLE_SYMBOL_CONVERSION;
        member = XXDEMANGLE_YES;
    } else if (leaf->kind == II_LITERAL) {
        info->kind = XXDEMANGLE_SYMBOL_OPERATOR;
        member = XXDEMANGLE_NO;
        around = XXDEMANGLE_SCOPE_NAMESPACE;
    } else if (leaf->kind == II_OPERATOR) {
        unsigned operands = ii_operators[leaf->number].operands;
        info->kind = XXDEMANGLE_SYMBOL_OPERATOR;
        if (operands == II_STATIC) {
            member = XXDEMANGLE_NO;
            if (scope && around == XXDEMANGLE_SCOPE_NOT_STATED) around = XXDEMANGLE_SCOPE_CLASS;
        } else if (operands == II_MEMBER_ONLY) member = XXDEMANGLE_YES;
        /* Calls and subscripts are members, but C++23 allows static ones. */
        else if (strcmp(leaf->text, "()") && strcmp(leaf->text, "[]")) member = ii_operator_is_member(info, operands);
        else if (around == XXDEMANGLE_SCOPE_NOT_STATED) around = XXDEMANGLE_SCOPE_CLASS;
        if (member == XXDEMANGLE_NO && around == XXDEMANGLE_SCOPE_NOT_STATED) around = XXDEMANGLE_SCOPE_NAMESPACE;
    }
    if (info->qualifiers || info->ref_qualifier) member = XXDEMANGLE_YES;
    if (info->is_explicit_object) {
        member = XXDEMANGLE_NO;
        around = XXDEMANGLE_SCOPE_CLASS;
    } else if (is_friend || around == XXDEMANGLE_SCOPE_NAMESPACE || around == XXDEMANGLE_SCOPE_FUNCTION) member = XXDEMANGLE_NO;
    else if (member == XXDEMANGLE_YES) around = XXDEMANGLE_SCOPE_CLASS;
    if (scope) scope->pub.kind = around;
    info->has_this = member;
    if (member != XXDEMANGLE_NOT_STATED && around != XXDEMANGLE_SCOPE_CLASS) info->is_virtual = XXDEMANGLE_NO;
    if (info->kind != XXDEMANGLE_SYMBOL_OTHER) return;
    if (member == XXDEMANGLE_YES) info->kind = XXDEMANGLE_SYMBOL_MEMBER_FUNCTION;
    else if (member == XXDEMANGLE_NOT_STATED) info->kind = XXDEMANGLE_SYMBOL_SCOPED_FUNCTION;
    else info->kind = info->is_explicit_object ? XXDEMANGLE_SYMBOL_MEMBER_FUNCTION : XXDEMANGLE_SYMBOL_FUNCTION;
}

static int ii_read_encoding(ii_state *s, xxdemangle_info *info, ii_node *node)
{
    ii_node *leaf = node->a;
    xi_part *parts;
    int is_friend = 0, is_string;
    s->meaning = node->arguments;
    /* A template can wrap the whole qualified name. Following only the right
     * side of a scope already skips any template arguments of its owner. */
    while (leaf->kind == II_NESTED || leaf->kind == II_LOCAL || leaf->kind == II_TEMPLATE || leaf->kind == II_TAG || leaf->kind == II_FRIEND) {
        if (leaf->kind == II_TEMPLATE) info->is_template = 1;
        if (leaf->kind == II_FRIEND) is_friend = 1;
        leaf = leaf->kind == II_NESTED || leaf->kind == II_LOCAL ? leaf->b : leaf->a;
    }
    parts = ii_parts(s, node->a);
    if (!parts) return 0;
    ii_scope_kinds(parts);
    is_string = node->a->kind == II_LOCAL && leaf->kind == II_TEXT && !strcmp(leaf->text, "string literal");
    if (leaf->kind == II_OPERATOR) info->operator_name = leaf->text;
    if (leaf->kind == II_LITERAL) {
        info->operator_name = xi_join(s->a, "\"\" ", leaf->text, "");
        if (!info->operator_name) return 0;
    }
    if (leaf->kind == II_CONVERSION) {
        info->type = info->result = ii_public(s, leaf->a);
        if (!info->type) return 0;
    }
    if (node->flags) {
        info->has_parameters = 1;
        info->qualifiers = (unsigned)node->number;
        info->ref_qualifier = node->ref;
        info->is_explicit_object = node->flags == 3;
        if (node->b) {
            info->result = ii_public(s, node->b);
            if (!info->result) return 0;
        }
        if (!ii_public_list(s, node, &info->parameters, &info->parameter_count, &info->parameters_complete, &info->is_variadic)) return 0;
        ii_classify_function(info, leaf, parts->next, is_friend);
    } else if (is_string) info->kind = XXDEMANGLE_SYMBOL_STRING_LITERAL;
    else if (leaf->kind != II_TEXT && leaf->kind != II_BINDING) {
        /* A constructor or operator without parameters: only inside other names. */
        ii_classify_function(info, leaf, parts->next, is_friend);
    } else if (parts->next && parts->next->pub.kind == XXDEMANGLE_SCOPE_FUNCTION) info->kind = XXDEMANGLE_SYMBOL_LOCAL_STATIC;
    else info->kind = parts->next && parts->next->pub.kind == XXDEMANGLE_SCOPE_CLASS ? XXDEMANGLE_SYMBOL_STATIC_DATA_MEMBER : XXDEMANGLE_SYMBOL_DATA;
    return xi_set_names(s->a, info, parts);
}

static int ii_read_special(ii_state *s, xxdemangle_info *info, ii_node *node)
{
    static const struct {
        const char *name;
        xxdemangle_symbol_kind kind;
    } table[] = {{"vtable", XXDEMANGLE_SYMBOL_VTABLE},
                 {"VTT", XXDEMANGLE_SYMBOL_VTT},
                 {"typeinfo", XXDEMANGLE_SYMBOL_TYPEINFO},
                 {"typeinfo name", XXDEMANGLE_SYMBOL_TYPEINFO_NAME},
                 {"construction vtable", XXDEMANGLE_SYMBOL_CONSTRUCTION_VTABLE},
                 {"", XXDEMANGLE_SYMBOL_THUNK},
                 {"", XXDEMANGLE_SYMBOL_THUNK},
                 {"", XXDEMANGLE_SYMBOL_THUNK},
                 {"guard variable", XXDEMANGLE_SYMBOL_GUARD},
                 {"TLS wrapper", XXDEMANGLE_SYMBOL_TLS_WRAPPER},
                 {"TLS init", XXDEMANGLE_SYMBOL_TLS_INIT},
                 {"reference temporary", XXDEMANGLE_SYMBOL_REFERENCE_TEMPORARY},
                 {"template parameter object", XXDEMANGLE_SYMBOL_OTHER},
                 {"transaction clone", XXDEMANGLE_SYMBOL_OTHER},
                 {"non-transaction clone", XXDEMANGLE_SYMBOL_OTHER}};
    xi_part *leaf, *owner = NULL;
    ii_special special = (ii_special)node->number;
    if (table[special].kind == XXDEMANGLE_SYMBOL_THUNK) {
        /* A thunk to a thunk is not a name compilers write. */
        if (node->a->kind != II_ENCODING || !ii_read_encoding(s, info, node->a) || !info->has_parameters) return 0;
        info->function_kind = info->kind == XXDEMANGLE_SYMBOL_SCOPED_FUNCTION ? XXDEMANGLE_SYMBOL_MEMBER_FUNCTION : info->kind;
        info->kind = XXDEMANGLE_SYMBOL_THUNK;
        info->thunk = special == II_THUNK_COVARIANT ? XXDEMANGLE_THUNK_COVARIANT : special == II_THUNK_THIS ? XXDEMANGLE_THUNK_THIS : XXDEMANGLE_THUNK_VIRTUAL_THIS;
        info->has_this = info->is_virtual = XXDEMANGLE_YES;
        if (info->part_count > 1) {
            info->scope_kind = XXDEMANGLE_SCOPE_CLASS;
            ((xxdemangle_part *)info->parts)[info->part_count - 2].kind = XXDEMANGLE_SCOPE_CLASS;
        }
        info->this_offset = node->offsets[0];
        info->vcall_offset = node->offsets[1];
        info->result_offset = node->offsets[2];
        info->result_vcall_offset = node->offsets[3];
        return 1;
    }
    leaf = ii_new_part(s, table[special].name, table[special].name, XXDEMANGLE_SCOPE_NOT_STATED);
    if (!leaf) return 0;
    if (special <= II_CONSTRUCTION) {
        xxdemangle_type_kind kind;
        info->type = ii_public(s, node->a);
        if (!info->type) return 0;
        kind = info->type->kind;
        if (info->type->name && !info->type->qualifiers) {
            owner = ii_parts(s, node->a);
            if (!owner) return 0;
            /* Only classes have vtables. */
            owner->pub.kind = special < II_TYPEINFO || special == II_CONSTRUCTION || kind == XXDEMANGLE_TYPE_RECORD || kind == XXDEMANGLE_TYPE_CLASS ?
                                  XXDEMANGLE_SCOPE_CLASS :
                                  XXDEMANGLE_SCOPE_NOT_STATED;
        }
        if (node->b) {
            info->target = ii_text_of(s, node->b);
            if (!info->target) return 0;
            info->this_offset = node->offsets[0];
        }
    } else {
        info->target = ii_text_of(s, node->a);
        if (!info->target) return 0;
        if (special < II_TEMPLATE_OBJECT) {
            owner = ii_parts(s, node->a);
            owner = owner ? owner->next : NULL;
        }
    }
    leaf->next = owner;
    ii_scope_kinds(leaf);
    info->kind = table[special].kind;
    return xi_set_names(s->a, info, leaf);
}

static ii_node *ii_parse(ii_state *s, const char *start, int nested_scope)
{
    ii_node *node;
    s->p = start;
    s->sub_count = 0;
    s->arguments = NULL;
    s->nested_scope = nested_scope;
    node = ii_encoding(s);
    return node && (s->p == s->end || *s->p == '.' || *s->p == '@') ? node : NULL;
}

int xi_itanium(xi_arena *a, xxdemangle_info *info, xxdemangle_mode mode)
{
    ii_state s;
    ii_node *node;
    const char *start, *after;
    int ok, doubtful = 0;
    memset(&s, 0, sizeof(s));
    s.a = a;
    s.mode = mode;
    s.pack_index = -1;
    s.p = info->symbol;
    s.end = info->symbol + strlen(info->symbol);
    ii_accept(&s, "CXX$");
    if (mode == XXDEMANGLE_MODE_GCC_WIN && ii_accept(&s, "@")) info->call = XXDEMANGLE_CALL_FASTCALL;
    if (!ii_accept(&s, "_Z") && !ii_accept(&s, "__Z")) return 0;
    start = s.p;
    node = ii_parse(&s, start, 0);
    after = s.p;
    if (s.saw_nested_scope && !xi_failed(a)) {
        /* GCC writes a complete type after "sr", whose parts count as
         * substitutions. Clang writes "srN" and a list of plain names, which
         * do not. The name does not tell who made it, so try both. */
        ii_node *other = ii_parse(&s, start, 1);
        if (node && other) {
            const char *first = ii_text_of(&s, node), *second = ii_text_of(&s, other);
            if (!first || !second) return 0;
            doubtful = s.p != after || strcmp(first, second) != 0;
        } else if (other) {
            node = other;
            after = s.p;
        }
    }
    if (!node) return 0;
    if (after < s.end) {
        info->suffix = after;
        if (mode == XXDEMANGLE_MODE_GCC_WIN && *after == '@' && xxd_digit(after[1]) && !info->call) info->call = XXDEMANGLE_CALL_STDCALL;
    }
    ok = node->kind == II_SPECIAL ? ii_read_special(&s, info, node) : ii_read_encoding(&s, info, node);
    if (doubtful) info->parameters_complete = 0;
    return ok;
}
