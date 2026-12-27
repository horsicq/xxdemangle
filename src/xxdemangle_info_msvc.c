/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Structured reader of Microsoft C++ names. Names and argument lists keep
 * separate tables of ten entries each, to which the digits 0-9 refer back;
 * template argument lists start with empty tables of their own. */
#include "xxdemangle_info.h"

#define MI_TABLE 10u

typedef struct mi_tables {
    xi_part *names[MI_TABLE];
    unsigned name_count;
    /* C++/CLI and C++/CX number every spelled name, repeated ones included. */
    xi_part *spelled[MI_TABLE];
    unsigned spelled_count;
    const xxdemangle_type *args[MI_TABLE];
    unsigned arg_count;
    int managed;
} mi_tables;

typedef struct mi_state {
    xi_arena *a;
    const char *p, *end;
    mi_tables t;
} mi_state;

/* What the unqualified name says about the symbol. */
typedef struct mi_leaf {
    xxdemangle_symbol_kind kind;
    xxdemangle_variant variant;
    const char *name; /* Without template arguments; NULL until the class or type is known. */
    const char *operator_name;
    const char *arguments; /* "<int>" or "". */
    int is_template;
} mi_leaf;

typedef struct mi_code {
    const char *code;
    xxdemangle_symbol_kind kind;
    xxdemangle_variant variant;
    const char *name;
} mi_code;

/* A name that starts with "operator" also gives operator_name. */
static const mi_code mi_codes[] = {
    {"0", XXDEMANGLE_SYMBOL_CONSTRUCTOR, XXDEMANGLE_VARIANT_PLAIN, NULL},
    {"1", XXDEMANGLE_SYMBOL_DESTRUCTOR, XXDEMANGLE_VARIANT_PLAIN, NULL},
    {"2", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator new"},
    {"3", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator delete"},
    {"4", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator="},
    {"5", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator>>"},
    {"6", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator<<"},
    {"7", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator!"},
    {"8", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator=="},
    {"9", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator!="},
    {"A", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator[]"},
    {"B", XXDEMANGLE_SYMBOL_CONVERSION, XXDEMANGLE_VARIANT_NONE, NULL},
    {"C", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator->"},
    {"D", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator*"},
    {"E", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator++"},
    {"F", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator--"},
    {"G", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator-"},
    {"H", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator+"},
    {"I", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator&"},
    {"J", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator->*"},
    {"K", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator/"},
    {"L", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator%"},
    {"M", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator<"},
    {"N", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator<="},
    {"O", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator>"},
    {"P", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator>="},
    {"Q", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator,"},
    {"R", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator()"},
    {"S", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator~"},
    {"T", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator^"},
    {"U", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator|"},
    {"V", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator&&"},
    {"W", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator||"},
    {"X", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator*="},
    {"Y", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator+="},
    {"Z", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator-="},
    {"_0", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator/="},
    {"_1", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator%="},
    {"_2", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator>>="},
    {"_3", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator<<="},
    {"_4", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator&="},
    {"_5", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator|="},
    {"_6", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator^="},
    {"_B", XXDEMANGLE_SYMBOL_GUARD, XXDEMANGLE_VARIANT_NONE, "`local static guard'"},
    {"_D", XXDEMANGLE_SYMBOL_DESTRUCTOR, XXDEMANGLE_VARIANT_VIRTUAL_BASE, "`vbase destructor'"},
    {"_E", XXDEMANGLE_SYMBOL_DESTRUCTOR, XXDEMANGLE_VARIANT_VECTOR_DELETING, "`vector deleting destructor'"},
    {"_F", XXDEMANGLE_SYMBOL_CONSTRUCTOR, XXDEMANGLE_VARIANT_DEFAULT_CLOSURE, "`default constructor closure'"},
    {"_G", XXDEMANGLE_SYMBOL_DESTRUCTOR, XXDEMANGLE_VARIANT_SCALAR_DELETING, "`scalar deleting destructor'"},
    {"_H", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`vector constructor iterator'"},
    {"_I", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`vector destructor iterator'"},
    {"_J", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`vector vbase constructor iterator'"},
    {"_L", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`eh vector constructor iterator'"},
    {"_M", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`eh vector destructor iterator'"},
    {"_N", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`eh vector vbase constructor iterator'"},
    {"_O", XXDEMANGLE_SYMBOL_CONSTRUCTOR, XXDEMANGLE_VARIANT_COPY_CLOSURE, "`copy constructor closure'"},
    {"_T", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`local vftable constructor closure'"},
    {"_U", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator new[]"},
    {"_V", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator delete[]"},
    {"_X", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`placement delete closure'"},
    {"_Y", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`placement delete[] closure'"},
    {"__A", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`managed vector constructor iterator'"},
    {"__B", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`managed vector destructor iterator'"},
    {"__C", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`eh vector copy constructor iterator'"},
    {"__D", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`eh vector vbase copy constructor iterator'"},
    {"__G", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`vector copy constructor iterator'"},
    {"__H", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`vector vbase copy constructor iterator'"},
    {"__I", XXDEMANGLE_SYMBOL_HELPER, XXDEMANGLE_VARIANT_NONE, "`managed vector vbase copy constructor iterator'"},
    {"__J", XXDEMANGLE_SYMBOL_GUARD, XXDEMANGLE_VARIANT_NONE, "`local static thread guard'"},
    {"__L", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator co_await"},
    {"__M", XXDEMANGLE_SYMBOL_OPERATOR, XXDEMANGLE_VARIANT_NONE, "operator<=>"}};

static xi_type *mi_type(mi_state *s);
static xi_part *mi_scoped(mi_state *s);
static int mi_symbol(mi_state *s, xxdemangle_info *info);
static const char *mi_text(xi_arena *a, const xxdemangle_type *type);
static const char *mi_declaration(xi_arena *a, const xxdemangle_info *info);

static int mi_has(const mi_state *s, const char *code)
{
    size_t n = strlen(code);
    return (size_t)(s->end - s->p) >= n && !memcmp(s->p, code, n);
}

static int mi_accept(mi_state *s, const char *code)
{
    if (!mi_has(s, code)) return 0;
    s->p += strlen(code);
    return 1;
}

static char mi_peek(const mi_state *s)
{
    return s->p < s->end ? *s->p : '\0';
}

/* [?] (digit | hex digits A-P @); the digit d means d+1. */
static int mi_number(mi_state *s, long long *value)
{
    uint64_t n = 0;
    int negative = mi_accept(s, "?");
    if (xxd_digit(mi_peek(s))) n = (uint64_t)(*s->p++ - '0') + 1;
    else {
        const char *start = s->p;
        while (mi_peek(s) >= 'A' && mi_peek(s) <= 'P') {
            if (n >> 60) return 0;
            n = n * 16 + (uint64_t)(*s->p++ - 'A');
        }
        if (s->p == start || !mi_accept(s, "@")) return 0;
    }
    /* Unsigned 64-bit values keep their bits. */
    if (negative) n = 0 - n;
    memcpy(value, &n, sizeof(n));
    return 1;
}

/* Offsets are 32-bit values, negative ones written as large numbers. */
static int mi_offset(mi_state *s, long long *value)
{
    if (!mi_number(s, value)) return 0;
    if (*value > INT32_MAX && *value <= UINT32_MAX) *value -= (long long)UINT32_MAX + 1;
    return 1;
}

static xi_part *mi_part(mi_state *s, const char *text, const char *base, xxdemangle_scope_kind kind)
{
    xi_part *part = (xi_part *)xi_new(s->a, sizeof(*part));
    if (!part || !text || !base) return NULL;
    part->pub.text = text;
    part->pub.base = base;
    part->pub.kind = kind;
    return part;
}

static void mi_remember(mi_state *s, xi_part *part)
{
    unsigned i;
    if (s->t.spelled_count < MI_TABLE) s->t.spelled[s->t.spelled_count++] = part;
    for (i = 0; i < s->t.name_count; ++i)
        if (!strcmp(s->t.names[i]->pub.text, part->pub.text)) return;
    if (i < MI_TABLE) s->t.names[s->t.name_count++] = part;
}

/* ---- Text of types ---- */

static void mi_put_qualifiers(xi_arena *a, unsigned qualifiers)
{
    if (qualifiers & XXDEMANGLE_CONST) xi_put(a, " const");
    if (qualifiers & XXDEMANGLE_VOLATILE) xi_put(a, " volatile");
    if (qualifiers & XXDEMANGLE_UNALIGNED) xi_put(a, " __unaligned");
    if (qualifiers & XXDEMANGLE_RESTRICT) xi_put(a, " __restrict");
}

static void mi_put_function_qualifiers(xi_arena *a, unsigned qualifiers, xxdemangle_ref_qualifier ref, int is_noexcept)
{
    mi_put_qualifiers(a, qualifiers);
    if (ref) xi_put(a, ref == XXDEMANGLE_REF_LVALUE ? " &" : " &&");
    if (is_noexcept) xi_put(a, " noexcept");
}

static void mi_put_parameters(xi_arena *a, const xxdemangle_type *const *types, size_t count)
{
    size_t i;
    xi_put_char(a, '(');
    if (!count) xi_put(a, "void");
    for (i = 0; i < count; ++i) {
        if (i) xi_put(a, ", ");
        xi_put(a, types[i]->text ? types[i]->text : "?");
    }
    xi_put_char(a, ')');
}

static int mi_is_pointer(const xxdemangle_type *type)
{
    return type->kind == XXDEMANGLE_TYPE_POINTER || type->kind == XXDEMANGLE_TYPE_REFERENCE || type->kind == XXDEMANGLE_TYPE_RVALUE_REFERENCE ||
           type->kind == XXDEMANGLE_TYPE_MEMBER_POINTER;
}

/* A declaration is written around its name: left, name, right. */
static void mi_put_left(xi_arena *a, size_t begin, const xxdemangle_type *type)
{
    if (!type || !xi_step(a)) return;
    if (mi_is_pointer(type)) {
        const xxdemangle_type *target = type->target;
        if (target->kind == XXDEMANGLE_TYPE_FUNCTION) {
            mi_put_left(a, begin, target->target);
            if (target->target) xi_put_char(a, ' ');
            xi_put_char(a, '(');
            xi_put(a, xxdemangle_call_name(target->call));
            xi_put_char(a, ' ');
        } else {
            mi_put_left(a, begin, target);
            if (target->kind == XXDEMANGLE_TYPE_ARRAY) xi_put(a, " (");
            else if (xi_last(a, begin) != '*' && xi_last(a, begin) != '&') xi_put_char(a, ' ');
        }
        if (type->owner) {
            xi_put(a, type->owner->name);
            xi_put(a, "::");
        }
        if (((const xi_type *)type)->managed) xi_put_char(a, ((const xi_type *)type)->managed);
        else xi_put(a, type->kind == XXDEMANGLE_TYPE_REFERENCE ? "&" : type->kind == XXDEMANGLE_TYPE_RVALUE_REFERENCE ? "&&" : "*");
        mi_put_qualifiers(a, type->qualifiers);
    } else if (type->kind == XXDEMANGLE_TYPE_FUNCTION) {
        mi_put_left(a, begin, type->target);
        if (type->target) xi_put_char(a, ' ');
        xi_put(a, xxdemangle_call_name(type->call));
    } else if (type->kind == XXDEMANGLE_TYPE_ARRAY) mi_put_left(a, begin, type->target);
    else {
        switch (type->kind) {
            case XXDEMANGLE_TYPE_CLASS: xi_put(a, "class "); break;
            case XXDEMANGLE_TYPE_STRUCT: xi_put(a, "struct "); break;
            case XXDEMANGLE_TYPE_UNION: xi_put(a, "union "); break;
            case XXDEMANGLE_TYPE_ENUM: xi_put(a, "enum "); break;
            default: break;
        }
        xi_put(a, type->name ? type->name : ((const xi_type *)type)->spelling);
        mi_put_qualifiers(a, type->qualifiers);
    }
}

static void mi_put_right(xi_arena *a, const xxdemangle_type *type)
{
    while (type && xi_step(a)) {
        if (mi_is_pointer(type)) {
            type = type->target;
            if (type->kind == XXDEMANGLE_TYPE_FUNCTION || type->kind == XXDEMANGLE_TYPE_ARRAY) xi_put_char(a, ')');
        } else if (type->kind == XXDEMANGLE_TYPE_ARRAY) {
            xi_put_char(a, '[');
            if (type->count) xi_put_number(a, (long long)type->count);
            xi_put_char(a, ']');
            type = type->target;
        } else if (type->kind == XXDEMANGLE_TYPE_FUNCTION) {
            mi_put_parameters(a, type->parameters, type->parameter_count);
            mi_put_function_qualifiers(a, type->function_qualifiers, type->ref_qualifier, type->is_noexcept);
            type = type->target;
        } else return;
    }
}

/* Set the text of a type and of those it is made of. Called once the type is
 * final. */
static const char *mi_text(xi_arena *a, const xxdemangle_type *type)
{
    xi_type *t = (xi_type *)type;
    size_t begin;
    const char *text;
    if (!t) return NULL;
    if (t->done) return t->pub.text;
    if (!xi_enter(a)) return NULL;
    if (t->pub.target) mi_text(a, t->pub.target);
    if (t->pub.owner) mi_text(a, t->pub.owner);
    begin = xi_begin(a);
    mi_put_left(a, begin, type);
    if (type->kind == XXDEMANGLE_TYPE_ARRAY) xi_put_char(a, ' ');
    mi_put_right(a, type);
    text = xi_end(a, begin);
    t->pub.text = text ? text : "";
    t->done = 1;
    xi_leave(a);
    return text;
}

/* ---- Types ---- */

static unsigned mi_extended(mi_state *s, unsigned *bits)
{
    unsigned qualifiers = 0;
    for (;; ++s->p) {
        char c = mi_peek(s);
        if (c == 'E') *bits = 64;
        else if (c == 'F') qualifiers |= XXDEMANGLE_UNALIGNED;
        else if (c == 'I') qualifiers |= XXDEMANGLE_RESTRICT;
        else return qualifiers;
    }
}

/* A-D: none, const, volatile, both. */
static int mi_cv(mi_state *s, char first, unsigned *qualifiers)
{
    char c = mi_peek(s);
    if (c < first || c > first + 3) return 0;
    *qualifiers |= (unsigned)(c - first);
    ++s->p;
    return 1;
}

static int mi_call(mi_state *s, xxdemangle_call *call)
{
    switch (mi_peek(s)) {
        case 'A':
        case 'B': *call = XXDEMANGLE_CALL_CDECL; break;
        case 'C':
        case 'D': *call = XXDEMANGLE_CALL_PASCAL; break;
        case 'E':
        case 'F': *call = XXDEMANGLE_CALL_THISCALL; break;
        case 'G':
        case 'H': *call = XXDEMANGLE_CALL_STDCALL; break;
        case 'I':
        case 'J': *call = XXDEMANGLE_CALL_FASTCALL; break;
        case 'M':
        case 'N': *call = XXDEMANGLE_CALL_CLRCALL; break;
        case 'O':
        case 'P': *call = XXDEMANGLE_CALL_EABI; break;
        case 'Q': *call = XXDEMANGLE_CALL_VECTORCALL; break;
        case 'S': *call = XXDEMANGLE_CALL_SWIFTCALL; break;
        case 'W': *call = XXDEMANGLE_CALL_SWIFTASYNCCALL; break;
        case 'w': *call = XXDEMANGLE_CALL_REGCALL; break;
        default: return 0;
    }
    ++s->p;
    return 1;
}

/* Parameters and exception specification: X | type... (@ | Z), then Z or _E. */
static int mi_parameters(mi_state *s, const xxdemangle_type *const **types, size_t *count, int *variadic, int *is_noexcept)
{
    xi_list *last = NULL;
    *count = 0;
    if (!mi_accept(s, "X")) {
        for (;;) {
            const xxdemangle_type *type;
            xi_list *item;
            if (!xi_step(s->a)) return 0;
            if (mi_accept(s, "@")) {
                if (!*count) return 0;
                break;
            }
            if (mi_accept(s, "Z")) {
                xi_type *dots = xi_new_type(s->a, XXDEMANGLE_TYPE_VARIADIC);
                if (!dots) return 0;
                dots->pub.text = "...";
                dots->done = 1;
                type = &dots->pub;
                *variadic = 1;
            } else if (xxd_digit(mi_peek(s))) {
                unsigned index = (unsigned)(*s->p++ - '0');
                if (index >= s->t.arg_count) return 0;
                type = s->t.args[index];
            } else {
                const char *start = s->p;
                type = (const xxdemangle_type *)mi_type(s);
                if (!type || type->kind == XXDEMANGLE_TYPE_VOID || !mi_text(s->a, type)) return 0;
                if (s->p - start > 1 && s->t.arg_count < MI_TABLE) s->t.args[s->t.arg_count++] = type;
            }
            item = (xi_list *)xi_new(s->a, sizeof(*item));
            if (!item) return 0;
            item->type = type;
            item->next = last;
            last = item;
            ++*count;
            if (*variadic) break;
        }
    }
    *types = xi_type_array(s->a, last, *count);
    if (!*types) return 0;
    if (mi_accept(s, "_E")) {
        *is_noexcept = 1;
        return 1;
    }
    return mi_accept(s, "Z");
}

/* The result; "@" means that there is none or that it is not stated. */
static int mi_result(mi_state *s, const xxdemangle_type **result)
{
    *result = NULL;
    if (mi_accept(s, "@")) return 1;
    *result = (const xxdemangle_type *)mi_type(s);
    return *result && mi_text(s->a, *result) != NULL;
}

static int mi_this_qualifiers(mi_state *s, unsigned *qualifiers, xxdemangle_ref_qualifier *ref)
{
    unsigned bits = 0;
    *qualifiers |= mi_extended(s, &bits);
    if (mi_accept(s, "$A")) s->t.managed = 1;
    if (mi_accept(s, "G")) *ref = XXDEMANGLE_REF_LVALUE;
    else if (mi_accept(s, "H")) *ref = XXDEMANGLE_REF_RVALUE;
    *qualifiers |= mi_extended(s, &bits);
    return mi_cv(s, 'A', qualifiers);
}

static xi_type *mi_function_type(mi_state *s, int member)
{
    xi_type *t = xi_new_type(s->a, XXDEMANGLE_TYPE_FUNCTION);
    int variadic = 0;
    if (!t) return NULL;
    if (member && !mi_this_qualifiers(s, &t->pub.function_qualifiers, &t->pub.ref_qualifier)) return NULL;
    if (!mi_call(s, &t->pub.call) || !mi_result(s, &t->pub.target) ||
        !mi_parameters(s, &t->pub.parameters, &t->pub.parameter_count, &variadic, &t->pub.is_noexcept))
        return NULL;
    t->pub.parameters_complete = xi_types_known(t->pub.parameters, t->pub.parameter_count);
    return t;
}

static xi_type *mi_class(mi_state *s, xxdemangle_type_kind kind)
{
    xi_part *name = mi_scoped(s);
    xi_type *t = name ? xi_new_type(s->a, kind) : NULL;
    if (!t) return NULL;
    t->part = name;
    t->pub.name = xi_qualified(s->a, name);
    return t->pub.name ? t : NULL;
}

/* After the pointer code: function, or qualified data. */
static xi_type *mi_pointer(mi_state *s, xxdemangle_type_kind kind, unsigned qualifiers)
{
    xi_type *t = xi_new_type(s->a, kind), *target;
    unsigned data = 0;
    if (!t) return NULL;
    t->pub.bits = 32;
    qualifiers |= mi_extended(s, &t->pub.bits);
    /* __unaligned speaks of the pointee. */
    data = qualifiers & XXDEMANGLE_UNALIGNED;
    t->pub.qualifiers = qualifiers & ~XXDEMANGLE_UNALIGNED;
    if (mi_accept(s, "$A")) t->managed = '^';
    else if (mi_accept(s, "$C")) t->managed = '%';
    if (t->managed) s->t.managed = 1;
    if (mi_accept(s, "6") || mi_accept(s, "7")) target = mi_function_type(s, 0);
    else if (mi_accept(s, "8") || mi_accept(s, "9")) {
        t->pub.owner = (const xxdemangle_type *)mi_class(s, XXDEMANGLE_TYPE_CLASS);
        if (!t->pub.owner) return NULL;
        target = mi_function_type(s, 1);
    } else {
        if (mi_cv(s, 'Q', &data)) {
            t->pub.owner = (const xxdemangle_type *)mi_class(s, XXDEMANGLE_TYPE_CLASS);
            if (!t->pub.owner) return NULL;
        } else if (!mi_cv(s, 'A', &data)) return NULL;
        mi_accept(s, "__Z");
        target = mi_type(s);
        if (target) {
            /* Qualifiers of an array are those of its elements. */
            xi_type *element = target;
            while (element->pub.kind == XXDEMANGLE_TYPE_ARRAY) element = (xi_type *)element->pub.target;
            element->pub.qualifiers |= data;
        }
    }
    if (!target) return NULL;
    if (t->pub.owner) {
        t->pub.kind = XXDEMANGLE_TYPE_MEMBER_POINTER;
        t->pub.bits = 0; /* One to four words, depending on the class. */
    }
    t->pub.target = &target->pub;
    return t;
}

static xi_type *mi_builtin(mi_state *s, xxdemangle_type_kind kind, unsigned bits, xxdemangle_sign sign, const char *text)
{
    xi_type *t = xi_new_type(s->a, kind);
    if (!t) return NULL;
    t->pub.bits = bits;
    t->pub.sign = sign;
    t->spelling = text;
    return t;
}

#define MI_NONE XXDEMANGLE_SIGN_NOT_STATED
#define MI_SIGNED XXDEMANGLE_SIGN_SIGNED
#define MI_UNSIGNED XXDEMANGLE_SIGN_UNSIGNED

static xi_type *mi_type_body(mi_state *s)
{
    char c;
    if (mi_accept(s, "$$")) {
        xi_type *t;
        unsigned qualifiers = 0;
        if (mi_accept(s, "T")) return mi_builtin(s, XXDEMANGLE_TYPE_NULLPTR, 0, MI_NONE, "std::nullptr_t");
        if (mi_accept(s, "Q")) return mi_pointer(s, XXDEMANGLE_TYPE_RVALUE_REFERENCE, 0);
        if (mi_accept(s, "R")) return mi_pointer(s, XXDEMANGLE_TYPE_RVALUE_REFERENCE, XXDEMANGLE_VOLATILE);
        if (mi_accept(s, "A6")) return mi_function_type(s, 0);
        if (mi_accept(s, "A8@@")) return mi_function_type(s, 1);
        if (mi_accept(s, "B")) return mi_type(s);
        if (!mi_accept(s, "C") || !mi_cv(s, 'A', &qualifiers)) return NULL;
        t = mi_type(s);
        if (t) t->pub.qualifiers |= qualifiers;
        return t;
    }
    if (mi_accept(s, "?<auto>@@")) return mi_builtin(s, XXDEMANGLE_TYPE_UNKNOWN, 0, MI_NONE, "auto");
    c = mi_peek(s);
    if (!c) return NULL;
    ++s->p;
    switch (c) {
        case 'A': return mi_pointer(s, XXDEMANGLE_TYPE_REFERENCE, 0);
        case 'B': return mi_pointer(s, XXDEMANGLE_TYPE_REFERENCE, XXDEMANGLE_VOLATILE);
        case 'P':
        case 'Q':
        case 'R':
        case 'S': return mi_pointer(s, XXDEMANGLE_TYPE_POINTER, (unsigned)(c - 'P'));
        case 'T': return mi_class(s, XXDEMANGLE_TYPE_UNION);
        case 'U': return mi_class(s, XXDEMANGLE_TYPE_STRUCT);
        case 'V': return mi_class(s, XXDEMANGLE_TYPE_CLASS);
        case 'W':
            if (mi_peek(s) < '0' || mi_peek(s) > '7') return NULL;
            ++s->p;
            return mi_class(s, XXDEMANGLE_TYPE_ENUM);
        case 'Y': {
            long long rank, count;
            xi_type *first = NULL, *last = NULL, *t;
            if (!mi_number(s, &rank) || rank < 1 || rank > 64) return NULL;
            while (rank--) {
                if (!mi_number(s, &count) || count < 0) return NULL;
                t = xi_new_type(s->a, XXDEMANGLE_TYPE_ARRAY);
                if (!t) return NULL;
                t->pub.count = (unsigned long long)count;
                if (last) last->pub.target = &t->pub;
                else first = t;
                last = t;
            }
            t = mi_type(s);
            if (!t) return NULL;
            last->pub.target = &t->pub;
            return first;
        }
        case 'X': return mi_builtin(s, XXDEMANGLE_TYPE_VOID, 0, MI_NONE, "void");
        case 'C': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR, 8, MI_SIGNED, "signed char");
        case 'D': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR, 8, MI_NONE, "char");
        case 'E': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR, 8, MI_UNSIGNED, "unsigned char");
        case 'F': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 16, MI_SIGNED, "short");
        case 'G': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 16, MI_UNSIGNED, "unsigned short");
        case 'H': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_SIGNED, "int");
        case 'I': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_UNSIGNED, "unsigned int");
        case 'J': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_SIGNED, "long");
        case 'K': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_UNSIGNED, "unsigned long");
        case 'M': return mi_builtin(s, XXDEMANGLE_TYPE_FLOAT, 32, MI_NONE, "float");
        case 'N': return mi_builtin(s, XXDEMANGLE_TYPE_DOUBLE, 64, MI_NONE, "double");
        case 'O': return mi_builtin(s, XXDEMANGLE_TYPE_LONG_DOUBLE, 64, MI_NONE, "long double");
        case '_': break;
        default: return NULL;
    }
    c = mi_peek(s);
    if (!c) return NULL;
    ++s->p;
    switch (c) {
        case 'D': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 8, MI_SIGNED, "__int8");
        case 'E': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 8, MI_UNSIGNED, "unsigned __int8");
        case 'F': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 16, MI_SIGNED, "__int16");
        case 'G': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 16, MI_UNSIGNED, "unsigned __int16");
        case 'H': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_SIGNED, "__int32");
        case 'I': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 32, MI_UNSIGNED, "unsigned __int32");
        case 'J': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 64, MI_SIGNED, "__int64");
        case 'K': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 64, MI_UNSIGNED, "unsigned __int64");
        case 'L': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 128, MI_SIGNED, "__int128");
        case 'M': return mi_builtin(s, XXDEMANGLE_TYPE_INTEGER, 128, MI_UNSIGNED, "unsigned __int128");
        case 'N': return mi_builtin(s, XXDEMANGLE_TYPE_BOOL, 8, MI_NONE, "bool");
        case 'P': return mi_builtin(s, XXDEMANGLE_TYPE_UNKNOWN, 0, MI_NONE, "auto");
        case 'Q': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR8, 8, MI_UNSIGNED, "char8_t");
        case 'S': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR16, 16, MI_UNSIGNED, "char16_t");
        case 'T': return mi_builtin(s, XXDEMANGLE_TYPE_UNKNOWN, 0, MI_NONE, "decltype(auto)");
        case 'U': return mi_builtin(s, XXDEMANGLE_TYPE_CHAR32, 32, MI_UNSIGNED, "char32_t");
        case 'W': return mi_builtin(s, XXDEMANGLE_TYPE_WCHAR, 16, MI_UNSIGNED, "wchar_t");
        default: return NULL;
    }
}

static xi_type *mi_type(mi_state *s)
{
    xi_type *t = NULL;
    unsigned qualifiers = 0;
    if (!xi_enter(s->a)) return NULL;
    if (!mi_accept(s, "?") || mi_cv(s, 'A', &qualifiers)) t = mi_type_body(s);
    if (t) t->pub.qualifiers |= qualifiers;
    xi_leave(s->a);
    return t;
}

/* ---- Names ---- */

static xxdemangle_info *mi_nested(mi_state *s)
{
    xxdemangle_info *info = (xxdemangle_info *)xi_new(s->a, sizeof(*info));
    if (!info) return NULL;
    info->scope = info->name = info->qualified_name = info->operator_name = info->suffix = "";
    return mi_symbol(s, info) ? info : NULL;
}

/* The value of a template argument, without its leading "$". */
static const char *mi_value(mi_state *s, int depth)
{
    long long numbers[3];
    const char *text = "";
    size_t begin;
    int count = 0, i;
    char kind = mi_peek(s);
    if (!kind || depth > 32 || !xi_step(s->a)) return NULL;
    ++s->p;
    switch (kind) {
        case '0': {
            int negative = mi_peek(s) == '?';
            if (!mi_number(s, &numbers[0])) return NULL;
            begin = xi_begin(s->a);
            if (negative) xi_put_number(s->a, numbers[0]);
            else {
                char digits[32];
                snprintf(digits, sizeof(digits), "%llu", (unsigned long long)numbers[0]);
                xi_put(s->a, digits);
            }
            return xi_end(s->a, begin);
        }
        case '1':
        case 'E': {
            xxdemangle_info *symbol;
            if (mi_accept(s, "@")) return "0"; /* Null pointer or null member. */
            symbol = mi_nested(s);
            text = symbol ? mi_declaration(s->a, symbol) : NULL;
            return text ? xi_join(s->a, kind == '1' ? "&" : "", text, "") : NULL;
        }
        case 'H':
        case 'I':
        case 'J': {
            xxdemangle_info *symbol = mi_nested(s);
            text = symbol ? mi_declaration(s->a, symbol) : NULL;
            if (!text) return NULL;
            count = kind - 'H' + 1;
            break;
        }
        case 'F': count = 2; break;
        case 'G': count = 3; break;
        case '2':
        case '3': {
            /* Object or array: the type, then its members or elements. */
            xi_type *type = mi_type(s);
            const char *body = "";
            text = type ? mi_text(s->a, &type->pub) : NULL;
            if (!text) return NULL;
            while (!mi_accept(s, "@")) {
                const char *member = "", *value;
                if (kind == '2') {
                    xi_type *member_type = mi_type(s);
                    member = member_type ? mi_text(s->a, &member_type->pub) : NULL;
                    if (!member) return NULL;
                    member = xi_join(s->a, *body ? "," : "", member, ":");
                } else if (*body) member = ",";
                value = mi_value(s, depth + 1);
                body = xi_join(s->a, body, member, value);
                if (!body) return NULL;
            }
            body = xi_join(s->a, "{", body, "}");
            return xi_join(s->a, text, body, "");
        }
        default: return NULL;
    }
    for (i = 0; i < count; ++i)
        if (!mi_offset(s, &numbers[i])) return NULL;
    begin = xi_begin(s->a);
    xi_put_char(s->a, '{');
    xi_put(s->a, text);
    for (i = 0; i < count; ++i) {
        if (i || *text) xi_put(s->a, ", ");
        xi_put_number(s->a, numbers[i]);
    }
    xi_put_char(s->a, '}');
    return xi_end(s->a, begin);
}

static const char *mi_template_argument(mi_state *s)
{
    xi_type *type;
    if (mi_accept(s, "$$Y")) {
        xi_part *name = mi_scoped(s);
        return name ? xi_qualified(s->a, name) : NULL;
    }
    if (mi_accept(s, "$M")) {
        if (!mi_type(s)) return NULL;
        return mi_value(s, 0);
    }
    if (mi_has(s, "$") && !mi_has(s, "$$")) {
        ++s->p;
        return mi_value(s, 0);
    }
    type = mi_type(s);
    return type ? mi_text(s->a, &type->pub) : NULL;
}

/* The arguments up to "@", as "<int, 5>". They share the table for digits
 * with the types of an argument list. */
static const char *mi_template_arguments(mi_state *s)
{
    xi_list *last = NULL, *item;
    const xxdemangle_type *const *types;
    size_t count = 0, i, begin;
    while (!mi_accept(s, "@")) {
        const char *start = s->p, *text;
        const xxdemangle_type *type;
        if (!xi_step(s->a)) return NULL;
        /* Empty pack, and the end of a pack. */
        if (mi_accept(s, "$$V") || mi_accept(s, "$$$V") || mi_accept(s, "$$Z") || mi_accept(s, "$S")) continue;
        if (xxd_digit(mi_peek(s))) {
            unsigned index = (unsigned)(*s->p++ - '0');
            if (index >= s->t.arg_count) return NULL;
            type = s->t.args[index];
        } else {
            xi_type *holder;
            text = mi_template_argument(s);
            holder = text ? xi_new_type(s->a, XXDEMANGLE_TYPE_UNKNOWN) : NULL;
            if (!holder) return NULL;
            holder->pub.text = text;
            type = &holder->pub;
            if (s->p - start > 1 && s->t.arg_count < MI_TABLE) s->t.args[s->t.arg_count++] = type;
        }
        item = (xi_list *)xi_new(s->a, sizeof(*item));
        if (!item) return NULL;
        item->type = type;
        item->next = last;
        last = item;
        ++count;
    }
    types = xi_type_array(s->a, last, count);
    if (!types) return NULL;
    begin = xi_begin(s->a);
    xi_put_char(s->a, '<');
    for (i = 0; i < count; ++i) {
        if (i) xi_put(s->a, ", ");
        xi_put(s->a, types[i]->text);
    }
    xi_put_char(s->a, '>');
    return xi_end(s->a, begin);
}

static xi_part *mi_simple(mi_state *s)
{
    const char *start = s->p, *text;
    while (s->p < s->end && *s->p != '@') {
        if ((unsigned char)*s->p <= ' ' || *s->p == '?') return NULL;
        ++s->p;
    }
    if (s->p == start || s->p == s->end) return NULL;
    text = xi_copy(s->a, start, (size_t)(s->p - start));
    ++s->p;
    return mi_part(s, text, text, XXDEMANGLE_SCOPE_NOT_STATED);
}

static int mi_operator(mi_state *s, mi_leaf *leaf)
{
    size_t i;
    /* Longer codes start with "_", so the order of the table does not matter. */
    for (i = 0; i < sizeof(mi_codes) / sizeof(mi_codes[0]); ++i) {
        if (!mi_accept(s, mi_codes[i].code)) continue;
        leaf->kind = mi_codes[i].kind;
        leaf->variant = mi_codes[i].variant;
        leaf->name = mi_codes[i].name;
        if (leaf->kind == XXDEMANGLE_SYMBOL_OPERATOR) {
            leaf->operator_name = leaf->name + 8;
            while (*leaf->operator_name == ' ') ++leaf->operator_name;
        }
        return 1;
    }
    if (mi_accept(s, "__K")) {
        xi_part *suffix = mi_simple(s);
        if (!suffix) return 0;
        leaf->kind = XXDEMANGLE_SYMBOL_OPERATOR;
        leaf->operator_name = xi_join(s->a, "\"\" ", suffix->pub.text, "");
        leaf->name = xi_join(s->a, "operator ", leaf->operator_name, "");
        return leaf->name != NULL;
    }
    return 0;
}

/* After "?$". leaf is NULL unless this is the name of a function or variable. */
static xi_part *mi_template(mi_state *s, mi_leaf *leaf)
{
    mi_tables saved = s->t;
    xi_part *name = NULL;
    const char *arguments, *base = NULL;
    memset(&s->t, 0, sizeof(s->t));
    if (leaf && mi_accept(s, "?")) {
        if (mi_operator(s, leaf)) base = leaf->name ? leaf->name : "";
    } else {
        name = mi_simple(s);
        if (name) {
            mi_remember(s, name);
            base = name->pub.text;
        }
    }
    arguments = base ? mi_template_arguments(s) : NULL;
    s->t = saved;
    if (!arguments) return NULL;
    if (leaf) {
        leaf->arguments = arguments;
        leaf->is_template = 1;
    }
    return mi_part(s, xi_join(s->a, base, arguments, ""), base, leaf ? XXDEMANGLE_SCOPE_NOT_STATED : XXDEMANGLE_SCOPE_CLASS);
}

/* "?" number "?" symbol: the enclosing function and the block in it. */
static xi_part *mi_local_scope(mi_state *s)
{
    long long block = 0;
    xxdemangle_info *function;
    const char *text;
    size_t begin;
    if (!mi_accept(s, "@") && !mi_number(s, &block)) return NULL;
    if (block < 0 || !mi_accept(s, "?")) return NULL;
    function = mi_nested(s);
    text = function ? mi_declaration(s->a, function) : NULL;
    if (!text) return NULL;
    begin = xi_begin(s->a);
    xi_put_char(s->a, '`');
    xi_put(s->a, text);
    xi_put(s->a, "'::`");
    xi_put_number(s->a, block);
    xi_put_char(s->a, '\'');
    return mi_part(s, xi_end(s->a, begin), function->name, XXDEMANGLE_SCOPE_FUNCTION);
}

/* "?" (digit | [B-P][A-P]* "@" | "@") "?": a block number, not a namespace. */
static int mi_is_local_scope(const mi_state *s)
{
    const char *p = s->p + 1;
    if (!mi_has(s, "?") || p == s->end) return 0;
    if (xxd_digit(*p) || *p == '@') ++p;
    else {
        if (*p < 'B' || *p > 'P') return 0;
        while (p < s->end && *p >= 'A' && *p <= 'P') ++p;
        if (p == s->end || *p++ != '@') return 0;
    }
    return p < s->end && *p == '?';
}

static xi_part *mi_component(mi_state *s)
{
    xi_part *part;
    if (xxd_digit(mi_peek(s))) {
        unsigned index = (unsigned)(*s->p++ - '0');
        if (index >= (s->t.managed ? s->t.spelled_count : s->t.name_count)) return NULL;
        part = s->t.managed ? s->t.spelled[index] : s->t.names[index];
        return mi_part(s, part->pub.text, part->pub.base, part->pub.kind);
    }
    if (mi_is_local_scope(s)) {
        ++s->p;
        return mi_local_scope(s);
    }
    if (mi_accept(s, "?$")) part = mi_template(s, NULL);
    else if (mi_accept(s, "?Q")) { /* Explicitly implemented interface. */
        xi_part *inner = mi_scoped(s);
        const char *text = inner ? xi_qualified(s->a, inner) : NULL;
        text = text ? xi_join(s->a, "[", text, "]") : NULL;
        part = text ? mi_part(s, text, text, XXDEMANGLE_SCOPE_CLASS) : NULL;
    } else if (mi_accept(s, "?A")) {
        while (s->p < s->end && *s->p != '@') ++s->p;
        if (!mi_accept(s, "@")) return NULL;
        part = mi_part(s, "`anonymous namespace'", "`anonymous namespace'", XXDEMANGLE_SCOPE_NAMESPACE);
    } else part = mi_simple(s);
    if (part) mi_remember(s, part);
    return part;
}

/* Enclosing scopes up to "@". */
static int mi_scopes(mi_state *s, xi_part **outer)
{
    xi_part **link = outer;
    unsigned count = 0;
    while (!mi_accept(s, "@")) {
        xi_part *part;
        if (++count > XI_MAX_DEPTH) return 0;
        part = mi_component(s);
        if (!part) return 0;
        *link = part;
        link = &part->next;
    }
    return 1;
}

/* A complete type or scope name. */
static xi_part *mi_scoped(mi_state *s)
{
    xi_part *leaf = NULL;
    if (!xi_enter(s->a)) return NULL;
    leaf = mi_component(s);
    if (leaf && !mi_scopes(s, &leaf->next)) leaf = NULL;
    xi_leave(s->a);
    return leaf;
}

/* ---- Symbols ---- */

/* The nearest scope is a class, or everything around is a namespace. */
static void mi_scope_kinds(xi_part *leaf, int in_class)
{
    xi_part *part;
    int known = !in_class;
    for (part = leaf->next; part; part = part->next) {
        if (part->pub.kind == XXDEMANGLE_SCOPE_FUNCTION) return;
        if (part->pub.kind == XXDEMANGLE_SCOPE_NAMESPACE) known = 1;
        if (part->pub.kind == XXDEMANGLE_SCOPE_NOT_STATED) {
            if (known) part->pub.kind = XXDEMANGLE_SCOPE_NAMESPACE;
            else if (part == leaf->next) part->pub.kind = XXDEMANGLE_SCOPE_CLASS;
        }
    }
}

/* Tables and records of a class: "Foo::`vftable'". */
static int mi_class_record(mi_state *s, xxdemangle_info *info, xxdemangle_symbol_kind kind, const char *name)
{
    xi_part *owner = mi_scoped(s);
    xi_part *leaf = owner ? mi_part(s, name, name, XXDEMANGLE_SCOPE_NOT_STATED) : NULL;
    if (!leaf) return 0;
    leaf->next = owner;
    mi_scope_kinds(leaf, 1);
    info->kind = kind;
    return xi_set_names(s->a, info, leaf);
}

/* Storage and the bases a table is for: 6B@, 6BBase@@@. */
static int mi_table_target(mi_state *s, xxdemangle_info *info)
{
    unsigned count = 0;
    if ((!mi_accept(s, "6") && !mi_accept(s, "7")) || !mi_cv(s, 'A', &info->qualifiers)) return 0;
    while (s->p < s->end && !mi_accept(s, "@")) {
        xi_part *base = mi_scoped(s);
        const char *text = base ? xi_qualified(s->a, base) : NULL;
        if (!text || ++count > XI_MAX_DEPTH) return 0;
        info->target = info->target ? xi_join(s->a, info->target, "'s `", text) : text;
        if (!info->target) return 0;
    }
    return 1;
}

static int mi_type_record(mi_state *s, xxdemangle_info *info, xxdemangle_symbol_kind kind, const char *name)
{
    xi_type *type = mi_type(s);
    xi_part *leaf = mi_part(s, name, name, XXDEMANGLE_SCOPE_NOT_STATED);
    if (!type || !mi_text(s->a, &type->pub) || !leaf) return 0;
    info->kind = kind;
    info->type = &type->pub;
    leaf->next = type->part;
    if (type->part && type->pub.kind != XXDEMANGLE_TYPE_ENUM) mi_scope_kinds(leaf, 1);
    return xi_set_names(s->a, info, leaf);
}

static int mi_string_literal(mi_state *s, xxdemangle_info *info)
{
    static const char marks[] = ",/\\:. \n\t'-";
    unsigned char bytes[256];
    size_t count = 0, i, begin;
    long long length;
    char width = mi_peek(s);
    xi_part *leaf;
    if (width != '0' && width != '1') return 0;
    ++s->p;
    if (!mi_number(s, &length) || length < 0) return 0;
    while (s->p < s->end && *s->p != '@') ++s->p; /* Checksum. */
    if (!mi_accept(s, "@")) return 0;
    while (s->p < s->end && *s->p != '@') {
        unsigned char value = (unsigned char)*s->p++;
        if (value == '?') {
            char c = mi_peek(s);
            if (!c) return 0;
            ++s->p;
            if (xxd_digit(c)) value = (unsigned char)marks[c - '0'];
            else if (xxd_alpha(c)) value = (unsigned char)(c + 0x80);
            else if (c == '$' && s->end - s->p >= 2 && s->p[0] >= 'A' && s->p[0] <= 'P' && s->p[1] >= 'A' && s->p[1] <= 'P') {
                value = (unsigned char)((s->p[0] - 'A') * 16 + s->p[1] - 'A');
                s->p += 2;
            } else return 0;
        }
        if (count == sizeof(bytes)) return 0;
        bytes[count++] = value;
    }
    if (!mi_accept(s, "@")) return 0;
    info->kind = XXDEMANGLE_SYMBOL_STRING_LITERAL;
    info->literal_char_bytes = width == '0' ? 1 : 2;
    info->literal_bytes = (unsigned long long)length;
    if (width == '1') count &= ~(size_t)1;
    begin = xi_begin(s->a);
    for (i = 0; i < count; i += info->literal_char_bytes) {
        /* Wide characters are written high byte first. */
        unsigned value = width == '0' ? bytes[i] : (unsigned)bytes[i] << 8 | bytes[i + 1];
        char text[16];
        if (!value && i + info->literal_char_bytes >= count) break; /* Terminator. */
        if (value == '\n') xi_put(s->a, "\\n");
        else if (value == '\t') xi_put(s->a, "\\t");
        else if (value == '\\') xi_put(s->a, "\\\\");
        else if (value >= ' ' && value < 127) xi_put_char(s->a, (char)value);
        else {
            snprintf(text, sizeof(text), width == '0' ? "\\x%02x" : "\\u%04x", value);
            xi_put(s->a, text);
        }
    }
    info->name = xi_end(s->a, begin);
    leaf = mi_part(s, info->name, info->name, XXDEMANGLE_SCOPE_NOT_STATED);
    return leaf && xi_set_names(s->a, info, leaf);
}

/* ??_9Foo@@$BA@AA: a jump through a vtable slot. */
static int mi_vcall(mi_state *s, xxdemangle_info *info)
{
    if (!mi_class_record(s, info, XXDEMANGLE_SYMBOL_THUNK, "`vcall'") || !mi_accept(s, "$B") || !mi_offset(s, &info->vcall_offset) || !mi_accept(s, "A") ||
        !mi_call(s, &info->call))
        return 0;
    info->function_kind = XXDEMANGLE_SYMBOL_MEMBER_FUNCTION;
    info->thunk = XXDEMANGLE_THUNK_VCALL;
    info->has_this = info->is_virtual = XXDEMANGLE_YES;
    return 1;
}

static int mi_base_descriptor(mi_state *s, xxdemangle_info *info)
{
    long long value;
    char name[128];
    int i;
    for (i = 0; i < 4; ++i) {
        if (!mi_offset(s, &value) || value > INT32_MAX || value < INT32_MIN) return 0;
        info->rtti[i] = (int)value;
    }
    snprintf(name, sizeof(name), "`RTTI Base Class Descriptor at (%d,%d,%d,%d)'", info->rtti[0], info->rtti[1], info->rtti[2], info->rtti[3]);
    return mi_class_record(s, info, XXDEMANGLE_SYMBOL_RTTI_BASE_DESCRIPTOR, xi_copy(s->a, name, strlen(name)));
}

/* ??__N: the object behind a template argument of class type. */
static int mi_template_object(mi_state *s, xxdemangle_info *info)
{
    const char *text = mi_value(s, 0);
    xi_part *leaf = text ? mi_part(s, text, text, XXDEMANGLE_SCOPE_NOT_STATED) : NULL;
    return leaf && mi_accept(s, "@") && xi_set_names(s->a, info, leaf);
}

/* ??id$initializer$@Foo@@2P6AXXZEA@@3P6AXXZEA: a table entry of the start code. */
static int mi_is_initializer_pointer(const mi_state *s)
{
    static const char mark[] = "$initializer$@";
    const char *at = mi_has(s, "?") ? (const char *)memchr(s->p, '@', (size_t)(s->end - s->p)) : NULL;
    return at && at - s->p > (ptrdiff_t)sizeof(mark) - 2 && !memcmp(at - (sizeof(mark) - 2), mark, sizeof(mark) - 1);
}

static int mi_initializer_pointer(mi_state *s, xxdemangle_info *info)
{
    unsigned bits = 0, qualifiers = 0;
    if (!mi_symbol(s, info) || !mi_accept(s, "@@3") || !mi_type(s)) return 0;
    mi_extended(s, &bits);
    info->kind = XXDEMANGLE_SYMBOL_DATA;
    info->access = XXDEMANGLE_ACCESS_NOT_STATED;
    return mi_cv(s, 'A', &qualifiers);
}

/* "?_" and "?__" forms with a layout of their own. -1: not one of them. */
static int mi_special(mi_state *s, xxdemangle_info *info)
{
    if (mi_accept(s, "?_R0")) return mi_type_record(s, info, XXDEMANGLE_SYMBOL_TYPEINFO, "`RTTI Type Descriptor'") && (mi_accept(s, "@"), mi_accept(s, "8"));
    if (mi_accept(s, "?_R1")) return mi_base_descriptor(s, info) && mi_accept(s, "8");
    if (mi_accept(s, "?_R2")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_RTTI_BASE_ARRAY, "`RTTI Base Class Array'") && mi_accept(s, "8");
    if (mi_accept(s, "?_R3")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_RTTI_HIERARCHY, "`RTTI Class Hierarchy Descriptor'") && mi_accept(s, "8");
    if (mi_accept(s, "?_R4")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_RTTI_LOCATOR, "`RTTI Complete Object Locator'") && mi_table_target(s, info);
    if (mi_accept(s, "?_7")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_VTABLE, "`vftable'") && mi_table_target(s, info);
    if (mi_accept(s, "?_8")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_VBTABLE, "`vbtable'") && mi_table_target(s, info);
    if (mi_accept(s, "?_S")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_VTABLE, "`local vftable'") && mi_table_target(s, info);
    if (mi_accept(s, "?_9")) return mi_vcall(s, info);
    if (mi_accept(s, "?_C@_")) return mi_string_literal(s, info);
    if (mi_accept(s, "?_K")) return mi_class_record(s, info, XXDEMANGLE_SYMBOL_OTHER, "`virtual displacement map'") && mi_accept(s, "8");
    if (mi_accept(s, "?__N")) return mi_template_object(s, info);
    if (mi_is_initializer_pointer(s)) return mi_initializer_pointer(s, info);
    return -1;
}

/* ??__E and ??__F: a variable by its name, or by its complete symbol. */
static xi_part *mi_dynamic(mi_state *s, xxdemangle_info *info, mi_leaf *leaf)
{
    xi_part *outer = NULL;
    xi_part *part;
    const char *shown, *text;
    int is_init = mi_accept(s, "?__E");
    if (!is_init && !mi_accept(s, "?__F")) return NULL;
    leaf->kind = is_init ? XXDEMANGLE_SYMBOL_DYNAMIC_INITIALIZER : XXDEMANGLE_SYMBOL_DYNAMIC_DESTRUCTOR;
    if (mi_has(s, "?") && !mi_has(s, "?$")) {
        xxdemangle_info *variable = mi_nested(s);
        shown = variable ? mi_declaration(s->a, variable) : NULL;
        if (!shown || !mi_accept(s, "@@")) return NULL;
        info->target = variable->qualified_name;
    } else {
        xi_part *name = mi_has(s, "?$") ? (s->p += 2, mi_template(s, leaf)) : mi_component(s);
        if (!name || !mi_scopes(s, &outer)) return NULL;
        (name)->next = outer;
        shown = name->pub.text;
        info->target = xi_qualified(s->a, name);
        leaf->is_template = 0;
    }
    text = xi_join(s->a, is_init ? "`dynamic initializer for '" : "`dynamic atexit destructor for '", shown, "''");
    part = mi_part(s, text, text, XXDEMANGLE_SCOPE_NOT_STATED);
    if (part) part->next = outer;
    leaf->name = text;
    leaf->arguments = "";
    return part;
}

/* Exception handling code split off a function: "dtor$0", "catch$1". */
static int mi_is_funclet(const char *name)
{
    static const char *const prefixes[] = {"dtor$", "catch$", "filt$", "fin$"};
    size_t i;
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i)
        if (xxd_starts(name, prefixes[i]) && xxd_digit(name[strlen(prefixes[i])])) return 1;
    return 0;
}

static xi_part *mi_symbol_name(mi_state *s, xxdemangle_info *info, mi_leaf *leaf)
{
    xi_part *part;
    xi_part *own;
    if (mi_has(s, "?__E") || mi_has(s, "?__F")) return mi_dynamic(s, info, leaf);
    if (mi_accept(s, "?$")) part = mi_template(s, leaf);
    else if (mi_accept(s, "?")) part = mi_operator(s, leaf) ? mi_part(s, leaf->name ? leaf->name : "", leaf->name ? leaf->name : "", XXDEMANGLE_SCOPE_NOT_STATED) : NULL;
    else part = mi_component(s);
    if (!part || part->pub.kind == XXDEMANGLE_SCOPE_FUNCTION) return NULL;
    own = part;
    /* Funclets are named after a complete symbol that was mangled on its own. */
    if (mi_is_funclet(own->pub.text)) {
        memset(&s->t, 0, sizeof(s->t));
        leaf->kind = XXDEMANGLE_SYMBOL_HELPER;
    }
    if (!mi_scopes(s, &own->next)) return NULL;
    if (leaf->variant == XXDEMANGLE_VARIANT_PLAIN) {
        const char *base;
        if (!own->next) return NULL;
        base = own->next->pub.base;
        if (leaf->kind == XXDEMANGLE_SYMBOL_DESTRUCTOR) base = xi_join(s->a, "~", base, "");
        if (!base) return NULL;
        own->pub.base = base;
        own->pub.text = xi_join(s->a, base, leaf->arguments, "");
        if (!own->pub.text) return NULL;
    }
    return own;
}

static int mi_data(mi_state *s, xxdemangle_info *info, xi_part *name, char storage)
{
    xi_type *type = mi_type(s), *element;
    unsigned qualifiers = 0, bits = 0;
    if (!type) return 0;
    qualifiers = mi_extended(s, &bits);
    if (!mi_cv(s, 'A', &qualifiers) && !(mi_cv(s, 'Q', &qualifiers) && mi_scoped(s))) return 0;
    /* For a pointer these repeat the qualifiers of the pointee. */
    element = type;
    if (mi_is_pointer(&type->pub)) {
        element = (xi_type *)type->pub.target;
        if (element->pub.kind == XXDEMANGLE_TYPE_FUNCTION) element = NULL;
    }
    while (element && element->pub.kind == XXDEMANGLE_TYPE_ARRAY) element = (xi_type *)element->pub.target;
    if (element) element->pub.qualifiers |= qualifiers;
    if (!mi_text(s->a, &type->pub)) return 0;
    info->type = &type->pub;
    if (info->kind == XXDEMANGLE_SYMBOL_GUARD || info->kind == XXDEMANGLE_SYMBOL_HELPER) return 1;
    if (storage <= '2') {
        info->kind = XXDEMANGLE_SYMBOL_STATIC_DATA_MEMBER;
        info->access = (xxdemangle_access)(XXDEMANGLE_ACCESS_PRIVATE + (storage - '0'));
        mi_scope_kinds(name, 1);
    } else {
        info->kind = storage == '3' ? XXDEMANGLE_SYMBOL_DATA : XXDEMANGLE_SYMBOL_LOCAL_STATIC;
        if (storage == '3') mi_scope_kinds(name, 0);
        /* Guards of the time before `local static guard'. */
        if (xxd_starts(name->pub.text, "$TSS") || (xxd_starts(name->pub.text, "$S") && xxd_digit(name->pub.text[2]))) info->kind = XXDEMANGLE_SYMBOL_GUARD;
    }
    return 1;
}

/* The function class: access, static, virtual, thunk. */
static int mi_function_class(mi_state *s, xxdemangle_info *info, char code)
{
    unsigned index = 0, form = 0; /* 0 normal, 1 static, 2 virtual, 3 thunk */
    if (code == '$') {
        int extended = mi_accept(s, "R");
        code = mi_peek(s);
        if (code < '0' || code > '5') return 0;
        ++s->p;
        info->access = (xxdemangle_access)(XXDEMANGLE_ACCESS_PRIVATE + (code - '0') / 2);
        if (extended && (!mi_offset(s, &info->vbptr_offset) || !mi_offset(s, &info->vbase_offset))) return 0;
        if (!mi_offset(s, &info->vcall_offset) || !mi_offset(s, &info->this_offset)) return 0;
        info->thunk = XXDEMANGLE_THUNK_VIRTUAL_THIS;
        form = 3;
    } else {
        if (code < 'A' || code > 'Z') return 0;
        index = (unsigned)(code - 'A');
        if (index >= 24) {
            info->has_this = info->is_virtual = XXDEMANGLE_NO;
            info->kind = XXDEMANGLE_SYMBOL_FUNCTION;
            return 1;
        }
        info->access = (xxdemangle_access)(XXDEMANGLE_ACCESS_PRIVATE + index / 8);
        form = index % 8 / 2;
        if (form == 3) {
            if (!mi_offset(s, &info->this_offset)) return 0;
            info->thunk = XXDEMANGLE_THUNK_THIS;
        }
    }
    info->this_offset = -info->this_offset;
    info->has_this = form == 1 ? XXDEMANGLE_NO : XXDEMANGLE_YES;
    info->is_virtual = form >= 2 ? XXDEMANGLE_YES : XXDEMANGLE_NO;
    info->kind = form == 1 ? XXDEMANGLE_SYMBOL_STATIC_MEMBER_FUNCTION : XXDEMANGLE_SYMBOL_MEMBER_FUNCTION;
    return 1;
}

static int mi_function(mi_state *s, xxdemangle_info *info, const mi_leaf *leaf, xi_part *name, char code)
{
    if (!mi_function_class(s, info, code)) return 0;
    mi_scope_kinds(name, info->access != XXDEMANGLE_ACCESS_NOT_STATED);
    if (info->has_this == XXDEMANGLE_YES && !mi_this_qualifiers(s, &info->qualifiers, &info->ref_qualifier)) return 0;
    if (!mi_call(s, &info->call) || !mi_result(s, &info->result) ||
        !mi_parameters(s, &info->parameters, &info->parameter_count, &info->is_variadic, &info->is_noexcept))
        return 0;
    info->has_parameters = 1;
    info->parameters_complete = xi_types_known(info->parameters, info->parameter_count);
    if (leaf->kind != XXDEMANGLE_SYMBOL_OTHER) info->kind = leaf->kind;
    if (leaf->kind == XXDEMANGLE_SYMBOL_CONVERSION) {
        const char *text = info->result ? info->result->text : "auto";
        info->type = info->result;
        name->pub.base = xi_join(s->a, "operator ", text, "");
        name->pub.text = leaf->is_template ? xi_join(s->a, "operator", leaf->arguments, xi_join(s->a, " ", text, "")) : name->pub.base;
        if (!name->pub.base || !name->pub.text) return 0;
    }
    if (info->thunk) {
        info->function_kind = info->kind;
        info->kind = XXDEMANGLE_SYMBOL_THUNK;
    }
    return 1;
}

/* A symbol after its first "?". Ends where the symbol ends; the caller looks
 * at what follows. */
static int mi_symbol_body(mi_state *s, xxdemangle_info *info)
{
    mi_leaf leaf = {XXDEMANGLE_SYMBOL_OTHER, XXDEMANGLE_VARIANT_NONE, NULL, "", "", 0};
    xi_part *name;
    char code;
    int special = mi_special(s, info);
    if (special >= 0) return special;
    name = mi_symbol_name(s, info, &leaf);
    if (!name) return 0;
    info->variant = leaf.variant;
    info->operator_name = leaf.operator_name;
    info->is_template = leaf.is_template;
    info->kind = leaf.kind;
    if (mi_accept(s, "$$J")) {
        if (!xxd_digit(mi_peek(s))) return 0;
        ++s->p;
        info->is_extern_c = 1;
    } else if (!mi_accept(s, "$$F")) mi_accept(s, "$$H");
    code = mi_peek(s);
    if (!code) return 0;
    ++s->p;
    if (code == '5') {
        long long number;
        if (leaf.kind != XXDEMANGLE_SYMBOL_GUARD || !mi_number(s, &number)) return 0;
    } else if (code == '9') {
        info->is_extern_c = 1;
        if (leaf.kind == XXDEMANGLE_SYMBOL_OTHER) info->kind = XXDEMANGLE_SYMBOL_FUNCTION;
        info->has_this = info->is_virtual = XXDEMANGLE_NO;
    } else if (code >= '0' && code <= '4') {
        if (leaf.kind != XXDEMANGLE_SYMBOL_OTHER && leaf.kind != XXDEMANGLE_SYMBOL_GUARD && leaf.kind != XXDEMANGLE_SYMBOL_HELPER) return 0;
        if (!mi_data(s, info, name, code)) return 0;
    } else if (leaf.kind == XXDEMANGLE_SYMBOL_GUARD || !mi_function(s, info, &leaf, name, code)) return 0;
    return xi_set_names(s->a, info, name);
}

static int mi_symbol(mi_state *s, xxdemangle_info *info)
{
    int ok;
    if (!xi_enter(s->a)) return 0;
    ok = mi_accept(s, "?") && mi_symbol_body(s, info);
    xi_leave(s->a);
    return ok;
}

/* The full declaration, as it appears inside other names. */
static const char *mi_declaration(xi_arena *a, const xxdemangle_info *info)
{
    size_t begin = xi_begin(a);
    if (info->thunk) xi_put(a, "[thunk]:");
    if (info->is_extern_c && info->has_parameters) xi_put(a, "extern \"C\" ");
    if (info->access) {
        static const char *const access[] = {"", "private: ", "protected: ", "public: "};
        xi_put(a, access[info->access]);
        if (info->has_this != XXDEMANGLE_YES) xi_put(a, "static ");
        if (info->is_virtual == XXDEMANGLE_YES) xi_put(a, "virtual ");
    }
    if (info->has_parameters) {
        const xxdemangle_type *result = info->function_kind == XXDEMANGLE_SYMBOL_CONVERSION || info->kind == XXDEMANGLE_SYMBOL_CONVERSION ? NULL : info->result;
        if (result) {
            mi_put_left(a, begin, result);
            xi_put_char(a, ' ');
        }
        xi_put(a, xxdemangle_call_name(info->call));
        xi_put_char(a, ' ');
        xi_put(a, info->qualified_name);
        mi_put_parameters(a, info->parameters, info->parameter_count);
        mi_put_function_qualifiers(a, info->qualifiers, info->ref_qualifier, info->is_noexcept);
        if (result) mi_put_right(a, result);
    } else if (info->type && info->kind != XXDEMANGLE_SYMBOL_TYPEINFO) {
        mi_put_left(a, begin, info->type);
        if (xi_last(a, begin) != '*' && xi_last(a, begin) != '&') xi_put_char(a, ' ');
        xi_put(a, info->qualified_name);
        mi_put_right(a, info->type);
    } else {
        if (info->thunk) {
            xi_put_char(a, ' ');
            xi_put(a, xxdemangle_call_name(info->call));
            xi_put_char(a, ' ');
        }
        if (info->qualifiers & XXDEMANGLE_CONST) xi_put(a, "const ");
        xi_put(a, info->qualified_name);
        if (info->target) {
            xi_put(a, "{for `");
            xi_put(a, info->target);
            xi_put(a, "'}");
        }
        if (info->thunk == XXDEMANGLE_THUNK_VCALL) {
            xi_put_char(a, '{');
            xi_put_number(a, info->vcall_offset);
            xi_put(a, ",{flat}}");
        }
    }
    return xi_end(a, begin);
}

/* A name over 4096 characters is replaced by its MD5: ??@<32 digits>@. A
 * locator keeps its code behind it: ??@<32 digits>@??_R4@. */
static int mi_hashed(mi_state *s, xxdemangle_info *info)
{
    const char *start = info->symbol;
    xi_part *leaf;
    int i;
    for (i = 0; i < 32; ++i, ++s->p)
        if (!xxd_digit(*s->p) && !(*s->p >= 'a' && *s->p <= 'f')) return 0;
    if (!mi_accept(s, "@")) return 0;
    info->kind = mi_accept(s, "??_R4@") ? XXDEMANGLE_SYMBOL_RTTI_LOCATOR : XXDEMANGLE_SYMBOL_OTHER;
    leaf = mi_part(s, start, start, XXDEMANGLE_SCOPE_NOT_STATED);
    return leaf && xi_set_names(s->a, info, leaf);
}

int xi_msvc(xi_arena *a, xxdemangle_info *info)
{
    mi_state s;
    memset(&s, 0, sizeof(s));
    s.a = a;
    s.p = info->symbol;
    s.end = info->symbol + strlen(info->symbol);
    if (mi_accept(&s, ".")) {
        /* The text inside a type descriptor. */
        return mi_has(&s, "?A") && mi_type_record(&s, info, XXDEMANGLE_SYMBOL_TYPEINFO_NAME, "`RTTI Type Descriptor Name'") && s.p == s.end;
    }
    if (mi_accept(&s, "??@")) return mi_hashed(&s, info) && s.p == s.end;
    return mi_symbol(&s, info) && s.p == s.end;
}
