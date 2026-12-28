/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Readable C identifiers for the names taken apart by xxdemangle_info. */
#include "xxdemangle_internal.h"

#define ID_HASH_LENGTH 10u /* "_h" and eight digits. */

typedef struct id_buffer {
    char text[XXDEMANGLE_MAX_IDENTIFIER + 1];
    size_t length;
    int cut;
} id_buffer;

static void id_put_n(id_buffer *b, const char *text, size_t length)
{
    size_t room = XXDEMANGLE_MAX_IDENTIFIER - b->length;
    if (length > room) {
        length = room;
        b->cut = 1;
    }
    memcpy(b->text + b->length, text, length);
    b->length += length;
    b->text[b->length] = 0;
}

static void id_put(id_buffer *b, const char *text)
{
    id_put_n(b, text, strlen(text));
}

static int id_is_word(char c)
{
    return xxd_alpha(c) || xxd_digit(c) || c == '_';
}

/* A separator, unless there is one already. */
static void id_gap(id_buffer *b, size_t start)
{
    if (b->length > start && b->text[b->length - 1] != '_') id_put(b, "_");
}

/* Any C++ text as identifier characters: "QList<int *>" gives QList_int_ptr. */
static void id_put_text_mode(id_buffer *b, const char *text, int declarator)
{
    static const struct {
        const char *text, *word;
    } words[] = {{"class ", ""},
                 {"struct ", ""},
                 {"union ", ""},
                 {"enum ", ""},
                 {"unsigned ", "u"},
                 {"(anonymous namespace)", "anon"},
                 {"`anonymous namespace'", "anon"},
                 {"__cdecl", ""},
                 {"::", "__"},
                 {"&&", "_rref"},
                 {"...", "_va"}};
    size_t start = b->length, i;
    char previous = 0;
    while (*text && !b->cut) {
        const char *word = NULL;
        size_t length = 1;
        char hex[8];
        int after_group = declarator && previous && strchr("(),<>[]", previous);
        if (id_is_word(*text) && id_is_word(previous)) {
            /* Inside a word: no replacement starts here. */
            previous = *text;
            id_put_n(b, text++, 1);
            continue;
        }
        for (i = 0; i < sizeof(words) / sizeof(words[0]) && !word; ++i) {
            if (!xxd_starts(text, words[i].text)) continue;
            word = words[i].word;
            length = strlen(words[i].text);
        }
        if (!word) {
            if (declarator && *text == '(') word = "_open";
            else if (declarator && *text == ')') word = "_close";
            else if (declarator && *text == ',') word = "_arg";
            else if (declarator && *text == '<') word = "_lt";
            else if (declarator && *text == '>') word = "_gt";
            else if (declarator && *text == '[') word = "_arr";
            else if (declarator && *text == ']') word = "_endarr";
            else if (*text == '*') word = "_ptr";
            else if (*text == '&') word = "_ref";
            else if (*text == '-' && xxd_digit(text[1])) word = "_m";
            else if ((unsigned char)*text >= 0x80) {
                snprintf(hex, sizeof(hex), "x%02x", (unsigned)(unsigned char)*text);
                word = hex;
            }
        }
        if (word) {
            if (after_group && *word && *word != '_') id_gap(b, start);
            if (*word == '_' && word[1] != '_' && b->length > start && b->text[b->length - 1] == '_') ++word;
            else if (*word == '_' && word[1] != '_' && b->length == start) ++word;
            id_put(b, word);
        } else if (id_is_word(*text)) {
            /* The end of "ptr" and the start of the next word. */
            if (previous == '*' || previous == '&' || after_group) id_gap(b, start);
            id_put_n(b, text, 1);
        } else id_gap(b, start);
        previous = text[length - 1];
        text += length;
    }
    while (b->length > start && b->text[b->length - 1] == '_' && !id_is_word(previous)) b->text[--b->length] = 0;
}

static void id_put_text(id_buffer *b, const char *text)
{
    id_put_text_mode(b, text, 0);
}

static void id_put_parameter_type(id_buffer *b, const xxdemangle_type *type)
{
    const xxdemangle_type *inner = type;
    unsigned depth;
    /* Keep non-function identifiers stable. Use the complete declarator text
     * for functions, including both pointer groups and nested argument lists. */
    for (depth = 0; inner && depth < XXD_MAX_DEPTH; ++depth) {
        if (inner->kind == XXDEMANGLE_TYPE_FUNCTION) {
            id_put(b, "fn_");
            id_put_text_mode(b, type->text, 1);
            return;
        }
        switch (inner->kind) {
            case XXDEMANGLE_TYPE_POINTER:
            case XXDEMANGLE_TYPE_REFERENCE:
            case XXDEMANGLE_TYPE_RVALUE_REFERENCE:
            case XXDEMANGLE_TYPE_MEMBER_POINTER:
            case XXDEMANGLE_TYPE_ARRAY: inner = inner->target; break;
            default: inner = NULL; break;
        }
    }
    if (inner) b->cut = 1; /* A caller-supplied cyclic or excessive type chain. */
    else id_put_text(b, type->text);
}

static void id_put_operator(id_buffer *b, const char *text)
{
    static const struct {
        const char *text, *word;
    } words[] = {{"=", "assign"},      {"+", "add"},           {"-", "sub"},          {"*", "mul"},         {"/", "div"},          {"%", "mod"},
                 {"^", "xor"},         {"&", "and"},           {"|", "or"},           {"~", "not"},         {"!", "lnot"},         {"<", "lt"},
                 {">", "gt"},          {"+=", "add_assign"},   {"-=", "sub_assign"},  {"*=", "mul_assign"}, {"/=", "div_assign"}, {"%=", "mod_assign"},
                 {"^=", "xor_assign"}, {"&=", "and_assign"},   {"|=", "or_assign"},   {"<<", "shl"},        {">>", "shr"},         {"<<=", "shl_assign"},
                 {">>=", "shr_assign"}, {"==", "eq"},          {"!=", "ne"},          {"<=", "le"},         {">=", "ge"},          {"<=>", "compare"},
                 {"&&", "land"},       {"||", "lor"},          {"++", "inc"},         {"--", "dec"},        {",", "comma"},        {"->*", "arrow_star"},
                 {"->", "arrow"},      {"()", "call"},         {"[]", "index"},       {"?", "select"},      {"new[]", "new_array"}, {"delete[]", "delete_array"}};
    size_t i;
    id_put(b, "operator_");
    for (i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        if (!strcmp(text, words[i].text)) {
            id_put(b, words[i].word);
            return;
        }
    }
    if (xxd_starts(text, "\"\" ")) {
        id_put(b, "literal");
        if (text[3] != '_') id_put(b, "_");
        text += 3;
    }
    id_put_text(b, text);
}

/* A name component. An operator can be the scope of something local. */
static void id_put_part(id_buffer *b, const char *text)
{
    if (xxd_starts(text, "operator") && text[8] && !id_is_word(text[8])) id_put_operator(b, text + (text[8] == ' ' ? 9 : 8));
    else if (*text == '~') {
        id_put(b, "dtor_");
        id_put_text(b, text + 1);
    } else id_put_text(b, text);
}

static void id_put_scopes(id_buffer *b, const xxdemangle_info *info)
{
    size_t i;
    for (i = 0; i + 1 < info->part_count; ++i) {
        const xxdemangle_part *part = &info->parts[i];
        id_put_part(b, part->kind == XXDEMANGLE_SCOPE_FUNCTION ? part->base : part->text);
        id_put(b, "__");
    }
}

static void id_put_number(id_buffer *b, long long value)
{
    char text[32];
    unsigned long long size = value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value;
    snprintf(text, sizeof(text), "_%s%llu", value < 0 ? "m" : "", size);
    id_put(b, text);
}

/* The last component of a function, whatever the thunk around it. */
static void id_put_function(id_buffer *b, const xxdemangle_info *info)
{
    static const char *const constructors[] = {"ctor",         "ctor", "ctor", "ctor_base", "ctor_allocating",      "ctor",             "ctor_unified",
                                               "ctor_section", "ctor", "ctor", "ctor",      "ctor_default_closure", "ctor_copy_closure"};
    static const char *const destructors[] = {"dtor",         "dtor",                 "dtor",                 "dtor_base",  "dtor", "deleting_dtor", "dtor_unified",
                                              "dtor_section", "scalar_deleting_dtor", "vector_deleting_dtor", "vbase_dtor", "dtor", "dtor"};
    unsigned variant = (unsigned)info->variant < sizeof(constructors) / sizeof(constructors[0]) ? (unsigned)info->variant : 0;
    switch (info->function_kind) {
        case XXDEMANGLE_SYMBOL_CONSTRUCTOR: id_put(b, constructors[variant]); break;
        case XXDEMANGLE_SYMBOL_DESTRUCTOR: id_put(b, destructors[variant]); break;
        case XXDEMANGLE_SYMBOL_OPERATOR: id_put_operator(b, info->operator_name); break;
        case XXDEMANGLE_SYMBOL_CONVERSION:
            id_put(b, "operator_");
            id_put_text(b, info->type ? info->type->text : "auto");
            break;
        default: id_put_text(b, info->name); break;
    }
}

static void id_put_target(id_buffer *b, const char *before, const xxdemangle_info *info)
{
    id_put(b, before);
    if (info->target) id_put_text(b, info->target);
}

static void id_put_symbol(id_buffer *b, const xxdemangle_info *info)
{
    static const struct {
        xxdemangle_symbol_kind kind;
        const char *word;
    } records[] = {{XXDEMANGLE_SYMBOL_VTABLE, "vtable"},
                   {XXDEMANGLE_SYMBOL_VBTABLE, "vbtable"},
                   {XXDEMANGLE_SYMBOL_VTT, "vtt"},
                   {XXDEMANGLE_SYMBOL_CONSTRUCTION_VTABLE, "construction_vtable"},
                   {XXDEMANGLE_SYMBOL_TYPEINFO, "typeinfo"},
                   {XXDEMANGLE_SYMBOL_TYPEINFO_NAME, "typeinfo_name"},
                   {XXDEMANGLE_SYMBOL_RTTI_BASE_DESCRIPTOR, "rtti_base"},
                   {XXDEMANGLE_SYMBOL_RTTI_BASE_ARRAY, "rtti_base_array"},
                   {XXDEMANGLE_SYMBOL_RTTI_HIERARCHY, "rtti_hierarchy"},
                   {XXDEMANGLE_SYMBOL_RTTI_LOCATOR, "rtti_locator"}};
    size_t i;
    for (i = 0; i < sizeof(records) / sizeof(records[0]); ++i) {
        if (records[i].kind != info->kind) continue;
        id_put_scopes(b, info);
        if (info->part_count < 2 && info->type) {
            id_put_text(b, info->type->text);
            id_put(b, "__");
        }
        id_put(b, records[i].word);
        if (info->target) id_put_target(b, "__for_", info);
        if (info->kind == XXDEMANGLE_SYMBOL_RTTI_BASE_DESCRIPTOR) {
            int n;
            for (n = 0; n < 4; ++n) id_put_number(b, info->rtti[n]);
        }
        return;
    }
    switch (info->kind) {
        case XXDEMANGLE_SYMBOL_STRING_LITERAL:
            if (info->part_count > 1) id_put_scopes(b, info);
            id_put(b, "str_");
            id_put_text(b, info->name);
            return;
        case XXDEMANGLE_SYMBOL_DYNAMIC_INITIALIZER: id_put_target(b, "dynamic_init__", info); return;
        case XXDEMANGLE_SYMBOL_DYNAMIC_DESTRUCTOR: id_put_target(b, "dynamic_fini__", info); return;
        case XXDEMANGLE_SYMBOL_TLS_WRAPPER: id_put_target(b, "tls_wrapper__", info); return;
        case XXDEMANGLE_SYMBOL_TLS_INIT: id_put_target(b, "tls_init__", info); return;
        case XXDEMANGLE_SYMBOL_REFERENCE_TEMPORARY: id_put_target(b, "temporary__", info); return;
        case XXDEMANGLE_SYMBOL_GUARD:
            if (info->target) {
                id_put_target(b, "guard__", info);
                return;
            }
            break;
        default: break;
    }
    id_put_scopes(b, info);
    id_put_function(b, info);
    if (info->thunk == XXDEMANGLE_THUNK_VCALL) id_put_number(b, info->vcall_offset);
    else if (info->thunk) {
        id_put(b, "__thunk");
        id_put_number(b, info->this_offset);
        if (info->thunk != XXDEMANGLE_THUNK_THIS) id_put_number(b, info->vcall_offset);
        if (info->result_offset || info->result_vcall_offset) {
            id_put_number(b, info->result_offset);
            id_put_number(b, info->result_vcall_offset);
        }
    }
}

static void id_put_parameters(id_buffer *b, const xxdemangle_info *info)
{
    size_t i;
    if (!info->has_parameters) return;
    id_put(b, "__");
    if (!info->parameter_count) id_put(b, "void");
    for (i = 0; i < info->parameter_count && !b->cut; ++i) {
        if (i) id_put(b, "_");
        id_put_parameter_type(b, info->parameters[i]);
    }
    if (info->qualifiers & XXDEMANGLE_CONST) id_put(b, "__const");
    if (info->qualifiers & XXDEMANGLE_VOLATILE) id_put(b, "__volatile");
    if (info->ref_qualifier) id_put(b, info->ref_qualifier == XXDEMANGLE_REF_LVALUE ? "__lvalue" : "__rvalue");
}

static int id_is_keyword(const char *text)
{
    static const char *const keywords[] = {
        "auto",     "break",   "case",    "char",   "const",    "continue",      "default",  "do",       "double",       "else",      "enum",     "extern",
        "float",    "for",     "goto",    "if",     "inline",   "int",           "long",     "register", "restrict",     "return",    "short",    "signed",
        "sizeof",   "static",  "struct",  "switch", "typedef",  "union",         "unsigned", "void",     "volatile",     "while",     "alignas",  "alignof",
        "bool",     "constexpr", "false", "nullptr", "static_assert", "thread_local", "true", "typeof",  "typeof_unqual", "asm",      "fortran",  "main",
        "_Alignas", "_Alignof", "_Atomic", "_BitInt", "_Bool", "_Complex", "_Decimal32", "_Decimal64", "_Decimal128", "_Generic", "_Imaginary",
        "_Noreturn", "_Static_assert", "_Thread_local"};
    size_t i;
    for (i = 0; i < sizeof(keywords) / sizeof(keywords[0]); ++i)
        if (!strcmp(text, keywords[i])) return 1;
    return 0;
}

static void id_put_hash(id_buffer *b, const char *symbol)
{
    uint32_t hash = UINT32_C(2166136261); /* FNV-1a */
    char text[ID_HASH_LENGTH + 1];
    for (; *symbol; ++symbol) hash = (hash ^ (unsigned char)*symbol) * UINT32_C(16777619);
    if (b->length > XXDEMANGLE_MAX_IDENTIFIER - ID_HASH_LENGTH) b->length = XXDEMANGLE_MAX_IDENTIFIER - ID_HASH_LENGTH;
    snprintf(text, sizeof(text), "_h%08x", (unsigned)hash);
    id_put(b, text);
}

xxdemangle_status xxdemangle_identifier(const xxdemangle_info *info, unsigned options, char *output, size_t capacity, size_t *required_size)
{
    id_buffer b, name;
    if (required_size) *required_size = 0;
    if (!info || (!output && capacity) || (options & ~(XXDEMANGLE_IDENTIFIER_PARAMETERS | XXDEMANGLE_IDENTIFIER_HASH))) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    memset(&b, 0, sizeof(b));
    id_put_symbol(&b, info);
    if (options & XXDEMANGLE_IDENTIFIER_PARAMETERS) id_put_parameters(&b, info);
    if (!b.length || xxd_digit(*b.text) || id_is_keyword(b.text)) {
        name = b;
        b.length = 0;
        if (!name.length || xxd_digit(*name.text)) id_put(&b, "_");
        id_put(&b, name.text);
        if (id_is_keyword(name.text)) id_put(&b, "_");
        b.cut |= name.cut;
    }
    if (b.cut || (options & XXDEMANGLE_IDENTIFIER_HASH)) id_put_hash(&b, info->symbol);
    if (required_size) *required_size = b.length + 1;
    if (!output) return XXDEMANGLE_STATUS_OK;
    if (capacity < b.length + 1) return XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
    memcpy(output, b.text, b.length + 1);
    return XXDEMANGLE_STATUS_OK;
}
