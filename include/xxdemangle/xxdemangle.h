/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#ifndef XXDEMANGLE_XXDEMANGLE_H
#define XXDEMANGLE_XXDEMANGLE_H

#include <stddef.h>

/* Maximum symbol length in bytes, excluding the terminating NUL. */
#define XXDEMANGLE_MAX_INPUT 65536u

#if defined(_WIN32) && !defined(XXDEMANGLE_STATIC)
#if defined(XXDEMANGLE_BUILDING_LIBRARY)
#define XXDEMANGLE_API __declspec(dllexport)
#else
#define XXDEMANGLE_API __declspec(dllimport)
#endif
#elif !defined(XXDEMANGLE_STATIC) && (defined(__GNUC__) || defined(__clang__))
#define XXDEMANGLE_API __attribute__((visibility("default")))
#else
#define XXDEMANGLE_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Values and modes follow XDemangle::MODE. */
typedef enum xxdemangle_mode {
    XXDEMANGLE_MODE_UNKNOWN = 0,
    XXDEMANGLE_MODE_AUTO,
    XXDEMANGLE_MODE_MSVC,
    XXDEMANGLE_MODE_MSVC32,
    XXDEMANGLE_MODE_MSVC64,
    XXDEMANGLE_MODE_MSVCARM32,
    XXDEMANGLE_MODE_MSVCARM64,
    XXDEMANGLE_MODE_GNU_V2,
    XXDEMANGLE_MODE_GNU_V3,
    XXDEMANGLE_MODE_GCC_WIN,
    XXDEMANGLE_MODE_GCC_MAC,
    XXDEMANGLE_MODE_JAVA,
    XXDEMANGLE_MODE_BORLAND32,
    XXDEMANGLE_MODE_BORLAND64,
    XXDEMANGLE_MODE_WATCOM,
    XXDEMANGLE_MODE_RUST,
    XXDEMANGLE_MODE_GNAT,
    XXDEMANGLE_MODE_DLANG,
    XXDEMANGLE_MODE_SWIFT,
    XXDEMANGLE_MODE_GO,
    XXDEMANGLE_MODE_HASKELL,
    XXDEMANGLE_MODE_OCAML,
    XXDEMANGLE_MODE_TRU64,
    XXDEMANGLE_MODE_SUN,
    XXDEMANGLE_MODE_OBJC,
    XXDEMANGLE_MODE_PASCAL
} xxdemangle_mode;

typedef enum xxdemangle_status {
    XXDEMANGLE_STATUS_OK = 0,
    XXDEMANGLE_STATUS_UNRECOGNIZED,
    XXDEMANGLE_STATUS_BUFFER_TOO_SMALL,
    XXDEMANGLE_STATUS_INVALID_ARGUMENT,
    XXDEMANGLE_STATUS_OUT_OF_MEMORY,
    XXDEMANGLE_STATUS_LIMIT_REACHED
} xxdemangle_status;

XXDEMANGLE_API const char *xxdemangle_version(void);
XXDEMANGLE_API const char *xxdemangle_mode_name(xxdemangle_mode mode);
XXDEMANGLE_API const char *xxdemangle_status_name(xxdemangle_status status);
/* Detection is heuristic. Use an explicit mode for ambiguous names. */
XXDEMANGLE_API xxdemangle_mode xxdemangle_detect_mode(const char *symbol);

/* Demangle a NUL-terminated UTF-8 symbol. required_size includes the NUL.
 * A NULL output with capacity 0 queries the size. An unrecognized or unsupported
 * encoding is copied unchanged and returns UNRECOGNIZED. No partial output is
 * written when capacity is too small. Input and output may overlap. Symbols
 * longer than 65536 bytes return LIMIT_REACHED. */
XXDEMANGLE_API xxdemangle_status xxdemangle_demangle(const char *symbol, xxdemangle_mode mode, char *output, size_t capacity, size_t *required_size);

/* The allocated form also copies unrecognized symbols. Release the returned
 * string with xxdemangle_free (including when using the Windows DLL).
 * On argument/limit/allocation failure, *output is NULL. */
XXDEMANGLE_API xxdemangle_status xxdemangle_alloc(const char *symbol, xxdemangle_mode mode, char **output);
XXDEMANGLE_API void xxdemangle_free(void *memory);

/* ---- Structured names ----
 *
 * Pieces of a Microsoft or Itanium C++ name, read from the mangled name itself.
 * A field states only what the name states; "not stated" is a normal answer. */

typedef enum xxdemangle_scheme {
    XXDEMANGLE_SCHEME_NONE = 0,
    XXDEMANGLE_SCHEME_MSVC,
    XXDEMANGLE_SCHEME_ITANIUM
} xxdemangle_scheme;

/* Answers to a yes/no question the mangling may leave open. */
typedef enum xxdemangle_answer {
    XXDEMANGLE_NOT_STATED = 0,
    XXDEMANGLE_NO,
    XXDEMANGLE_YES
} xxdemangle_answer;

typedef enum xxdemangle_symbol_kind {
    XXDEMANGLE_SYMBOL_OTHER = 0,              /* Recognized, but none of the kinds below; see name. */
    XXDEMANGLE_SYMBOL_FUNCTION,               /* Free function. */
    XXDEMANGLE_SYMBOL_SCOPED_FUNCTION,        /* Itanium: in a namespace, or a member (static or not); see has_this. */
    XXDEMANGLE_SYMBOL_MEMBER_FUNCTION,        /* Has this. */
    XXDEMANGLE_SYMBOL_STATIC_MEMBER_FUNCTION, /* Member without this. */
    XXDEMANGLE_SYMBOL_CONSTRUCTOR,            /* See variant. */
    XXDEMANGLE_SYMBOL_DESTRUCTOR,             /* See variant. */
    XXDEMANGLE_SYMBOL_OPERATOR,               /* See operator_name; free or member: see has_this. */
    XXDEMANGLE_SYMBOL_CONVERSION,             /* operator T; type is T. */
    XXDEMANGLE_SYMBOL_HELPER,                 /* Compiler-made function, such as an array constructor loop. */
    XXDEMANGLE_SYMBOL_DATA,                   /* Variable; type when stated. */
    XXDEMANGLE_SYMBOL_STATIC_DATA_MEMBER,
    XXDEMANGLE_SYMBOL_LOCAL_STATIC,           /* Static variable of a function. */
    XXDEMANGLE_SYMBOL_VTABLE,                 /* scope is the class; target the base it is for. */
    XXDEMANGLE_SYMBOL_VBTABLE,                /* MSVC table of virtual base offsets. */
    XXDEMANGLE_SYMBOL_VTT,                    /* Itanium table of vtables. */
    XXDEMANGLE_SYMBOL_CONSTRUCTION_VTABLE,    /* Itanium; target is the base, this_offset its place. */
    XXDEMANGLE_SYMBOL_TYPEINFO,               /* _ZTI, ??_R0; type is the described type. */
    XXDEMANGLE_SYMBOL_TYPEINFO_NAME,          /* _ZTS, and the text ".?AV..." of a type descriptor. */
    XXDEMANGLE_SYMBOL_RTTI_BASE_DESCRIPTOR,   /* ??_R1; see rtti. */
    XXDEMANGLE_SYMBOL_RTTI_BASE_ARRAY,        /* ??_R2 */
    XXDEMANGLE_SYMBOL_RTTI_HIERARCHY,         /* ??_R3 */
    XXDEMANGLE_SYMBOL_RTTI_LOCATOR,           /* ??_R4 */
    XXDEMANGLE_SYMBOL_GUARD,                  /* Guard of a static variable; target names it when stated. */
    XXDEMANGLE_SYMBOL_THUNK,                  /* Corrects this and/or the result; function_kind tells the target. */
    XXDEMANGLE_SYMBOL_STRING_LITERAL,         /* ??_C; name is the decoded text, which can be cut short. */
    XXDEMANGLE_SYMBOL_DYNAMIC_INITIALIZER,    /* ??__E; target is the variable. */
    XXDEMANGLE_SYMBOL_DYNAMIC_DESTRUCTOR,     /* ??__F; target is the variable. */
    XXDEMANGLE_SYMBOL_TLS_WRAPPER,            /* _ZTW; target is the variable. */
    XXDEMANGLE_SYMBOL_TLS_INIT,               /* _ZTH; target is the variable. */
    XXDEMANGLE_SYMBOL_REFERENCE_TEMPORARY     /* _ZGR; target is the reference. */
} xxdemangle_symbol_kind;

typedef enum xxdemangle_variant {
    XXDEMANGLE_VARIANT_NONE = 0,
    XXDEMANGLE_VARIANT_PLAIN,             /* MSVC ??0 and ??1. */
    XXDEMANGLE_VARIANT_COMPLETE,          /* C1, D1: complete object. */
    XXDEMANGLE_VARIANT_BASE,              /* C2, D2: base object; a class with virtual bases has a hidden VTT argument. */
    XXDEMANGLE_VARIANT_ALLOCATING,        /* C3 */
    XXDEMANGLE_VARIANT_DELETING,          /* D0: destroys and frees. */
    XXDEMANGLE_VARIANT_UNIFIED,           /* C4, D4: one body for several variants. */
    XXDEMANGLE_VARIANT_COMDAT,            /* C5, D5: section group, not code. */
    XXDEMANGLE_VARIANT_SCALAR_DELETING,   /* MSVC ??_G */
    XXDEMANGLE_VARIANT_VECTOR_DELETING,   /* MSVC ??_E */
    XXDEMANGLE_VARIANT_VIRTUAL_BASE,      /* MSVC ??_D: also destroys virtual bases. */
    XXDEMANGLE_VARIANT_DEFAULT_CLOSURE,   /* MSVC ??_F: calls a constructor that has default arguments. */
    XXDEMANGLE_VARIANT_COPY_CLOSURE       /* MSVC ??_O */
} xxdemangle_variant;

typedef enum xxdemangle_scope_kind {
    XXDEMANGLE_SCOPE_NOT_STATED = 0, /* Namespace or class. */
    XXDEMANGLE_SCOPE_NAMESPACE,
    XXDEMANGLE_SCOPE_CLASS, /* Class, struct or union. */
    XXDEMANGLE_SCOPE_FUNCTION
} xxdemangle_scope_kind;

typedef enum xxdemangle_access {
    XXDEMANGLE_ACCESS_NOT_STATED = 0,
    XXDEMANGLE_ACCESS_PRIVATE,
    XXDEMANGLE_ACCESS_PROTECTED,
    XXDEMANGLE_ACCESS_PUBLIC
} xxdemangle_access;

typedef enum xxdemangle_ref_qualifier {
    XXDEMANGLE_REF_NONE = 0,
    XXDEMANGLE_REF_LVALUE,
    XXDEMANGLE_REF_RVALUE
} xxdemangle_ref_qualifier;

/* As spelled in the name. MSVC writes CDECL for every ordinary x64, ARM and
 * ARM64 function, members included; there it means the platform convention. */
typedef enum xxdemangle_call {
    XXDEMANGLE_CALL_NOT_STATED = 0,
    XXDEMANGLE_CALL_CDECL,
    XXDEMANGLE_CALL_PASCAL,
    XXDEMANGLE_CALL_THISCALL,
    XXDEMANGLE_CALL_STDCALL,
    XXDEMANGLE_CALL_FASTCALL,
    XXDEMANGLE_CALL_CLRCALL,
    XXDEMANGLE_CALL_EABI,
    XXDEMANGLE_CALL_VECTORCALL,
    XXDEMANGLE_CALL_SWIFTCALL,
    XXDEMANGLE_CALL_SWIFTASYNCCALL,
    XXDEMANGLE_CALL_REGCALL
} xxdemangle_call;

/* Bits of the qualifier fields. */
#define XXDEMANGLE_CONST 1u
#define XXDEMANGLE_VOLATILE 2u
#define XXDEMANGLE_RESTRICT 4u
#define XXDEMANGLE_UNALIGNED 8u

typedef enum xxdemangle_type_kind {
    XXDEMANGLE_TYPE_UNKNOWN = 0, /* Not understood or not stated; text can still say more. */
    XXDEMANGLE_TYPE_VOID,
    XXDEMANGLE_TYPE_BOOL,
    XXDEMANGLE_TYPE_CHAR, /* char, signed char, unsigned char: see sign. */
    XXDEMANGLE_TYPE_CHAR8,
    XXDEMANGLE_TYPE_CHAR16,
    XXDEMANGLE_TYPE_CHAR32,
    XXDEMANGLE_TYPE_WCHAR,
    XXDEMANGLE_TYPE_INTEGER, /* bits is 0 only for an Itanium long. */
    XXDEMANGLE_TYPE_FLOAT,
    XXDEMANGLE_TYPE_DOUBLE,
    XXDEMANGLE_TYPE_LONG_DOUBLE, /* bits is 64 for MSVC, otherwise 0. */
    XXDEMANGLE_TYPE_OTHER_FLOAT, /* __float128, _Float16, decimal, complex, ... */
    XXDEMANGLE_TYPE_NULLPTR,
    XXDEMANGLE_TYPE_POINTER, /* target is the pointee; a function pointer points to FUNCTION. */
    XXDEMANGLE_TYPE_REFERENCE,
    XXDEMANGLE_TYPE_RVALUE_REFERENCE,
    XXDEMANGLE_TYPE_MEMBER_POINTER, /* target is the member type, owner the class. */
    XXDEMANGLE_TYPE_ARRAY,          /* target is the element. */
    XXDEMANGLE_TYPE_FUNCTION,       /* target is the result (or NULL), parameters the rest. */
    XXDEMANGLE_TYPE_ENUM,           /* The size is not stated: MSVC writes the same code for every size. */
    XXDEMANGLE_TYPE_CLASS,
    XXDEMANGLE_TYPE_STRUCT,
    XXDEMANGLE_TYPE_UNION,
    XXDEMANGLE_TYPE_RECORD, /* Itanium: class, struct or union. */
    XXDEMANGLE_TYPE_NAMED,  /* Itanium: class, struct, union or enum. */
    XXDEMANGLE_TYPE_VARIADIC /* "...", always the last parameter. */
} xxdemangle_type_kind;

typedef enum xxdemangle_sign {
    XXDEMANGLE_SIGN_NOT_STATED = 0,
    XXDEMANGLE_SIGN_SIGNED,
    XXDEMANGLE_SIGN_UNSIGNED
} xxdemangle_sign;

typedef struct xxdemangle_type {
    xxdemangle_type_kind kind;
    unsigned qualifiers; /* Of this type itself: the const in "int *const". */
    unsigned bits;       /* Width of the value or pointer; 0 when not stated. */
    xxdemangle_sign sign;
    const char *text;                    /* Readable, with qualifiers; never NULL. */
    const char *name;                    /* Class or enum with scope, without "class"; otherwise NULL. */
    const struct xxdemangle_type *target; /* See kind. */
    const struct xxdemangle_type *owner;
    unsigned long long count; /* Elements of an array; 0 when not stated. */
    /* FUNCTION only. */
    const struct xxdemangle_type *const *parameters;
    size_t parameter_count;
    int parameters_complete;
    xxdemangle_call call;
    unsigned function_qualifiers; /* Of a member function type. */
    xxdemangle_ref_qualifier ref_qualifier;
    int is_noexcept;
} xxdemangle_type;

/* One component of a qualified name. base has no template arguments. */
typedef struct xxdemangle_part {
    const char *text;
    const char *base;
    xxdemangle_scope_kind kind;
} xxdemangle_part;

typedef enum xxdemangle_thunk {
    XXDEMANGLE_THUNK_NONE = 0,
    XXDEMANGLE_THUNK_THIS,         /* Adds this_offset. */
    XXDEMANGLE_THUNK_VIRTUAL_THIS, /* Also adds an offset read from the object. */
    XXDEMANGLE_THUNK_COVARIANT,    /* Corrects the result, and possibly this. */
    XXDEMANGLE_THUNK_VCALL         /* MSVC: calls the slot at byte vcall_offset. */
} xxdemangle_thunk;

typedef struct xxdemangle_info {
    size_t size; /* Bytes of the whole result. */
    xxdemangle_scheme scheme;
    xxdemangle_symbol_kind kind;
    xxdemangle_symbol_kind function_kind; /* As kind; for a thunk, the kind of its target. */
    xxdemangle_variant variant;
    const char *symbol; /* The mangled name. */

    /* Names. No text field is NULL except target. */
    const char *scope;          /* "ns::Shape", or "". */
    const char *name;           /* "area", "Shape", "~Shape", "operator+", "`vftable'", ... */
    const char *qualified_name; /* scope and name. */
    const char *operator_name;  /* "+", "new[]", "\"\"_km"; "" if this is not an operator. */
    const char *target;         /* The other name a table, guard, thunk or initializer speaks of, or NULL. */
    const char *suffix;         /* What a compiler or linker appended: ".constprop.0", "@8". */
    const xxdemangle_part *parts; /* Outermost scope first, the unqualified name last. */
    size_t part_count;
    xxdemangle_scope_kind scope_kind; /* Of the innermost scope. */

    /* What surrounds the function. */
    xxdemangle_access access;
    xxdemangle_answer has_this; /* Is there a hidden this parameter? */
    xxdemangle_answer is_virtual;
    unsigned qualifiers; /* Of the member function, i.e. of *this. */
    xxdemangle_ref_qualifier ref_qualifier;
    xxdemangle_call call;
    int is_extern_c;       /* MSVC: declared extern "C" inside C++. */
    int is_noexcept;
    int is_template;       /* The unqualified name has template arguments. */
    int is_local;          /* Belongs to a function body. */
    int is_explicit_object; /* C++23 "this" parameter: it is the first of parameters. */

    /* Declared parameters, without this and without hidden result pointers. */
    int has_parameters; /* The name has a parameter list, possibly an empty one. */
    int is_variadic;
    int parameters_complete; /* The list is there and every type in it is known. */
    const xxdemangle_type *const *parameters;
    size_t parameter_count;
    const xxdemangle_type *result; /* NULL when not stated: Itanium non-templates, constructors. */
    const xxdemangle_type *type;   /* Of a variable, typeinfo or conversion operator; otherwise NULL. */

    /* Thunks. this_offset is what the thunk adds to this (negative: moves back). */
    xxdemangle_thunk thunk;
    long long this_offset;
    long long vcall_offset;    /* Itanium: place of the offset in the vtable. MSVC: vtordisp place, or the slot of a vcall. */
    long long result_offset;   /* Itanium covariant thunk. */
    long long result_vcall_offset;
    long long vbptr_offset;    /* MSVC vtordispex only. */
    long long vbase_offset;    /* MSVC vtordispex only. */
    int rtti[4];               /* ??_R1: member, vbtable and vbase displacement, attributes. */

    /* String literals. */
    unsigned literal_char_bytes; /* 1 or 2 (2 also for char32_t). */
    unsigned long long literal_bytes; /* Full length with the terminator. */
} xxdemangle_info;

/* Take a name apart. The result uses one block and can also refer to static
 * string literals. Never free individual fields.
 * Modes other than AUTO and the MSVC and GNU V3 families, and names of other
 * languages, return UNRECOGNIZED. Damaged names return UNRECOGNIZED or
 * LIMIT_REACHED. *info is NULL unless there is a result.
 *
 * xxdemangle_info_parse uses the caller's memory and no heap unless the buffer
 * is too small; then it returns BUFFER_TOO_SMALL and the sufficient size in
 * required_size (may be NULL). A NULL buffer with capacity 0 queries the size:
 * the status is OK then, and *info NULL.
 * xxdemangle_info_alloc allocates; release the result with xxdemangle_free. */
XXDEMANGLE_API xxdemangle_status xxdemangle_info_parse(const char *symbol, xxdemangle_mode mode, void *buffer, size_t capacity, size_t *required_size,
                                                       const xxdemangle_info **info);
XXDEMANGLE_API xxdemangle_status xxdemangle_info_alloc(const char *symbol, xxdemangle_mode mode, xxdemangle_info **info);

XXDEMANGLE_API const char *xxdemangle_symbol_kind_name(xxdemangle_symbol_kind kind);
XXDEMANGLE_API const char *xxdemangle_type_kind_name(xxdemangle_type_kind kind);
XXDEMANGLE_API const char *xxdemangle_variant_name(xxdemangle_variant variant);
XXDEMANGLE_API const char *xxdemangle_call_name(xxdemangle_call call); /* "__cdecl"; "" when not stated. */

/* Options of xxdemangle_identifier. */
#define XXDEMANGLE_IDENTIFIER_PARAMETERS 1u /* Append readable parameter types for overloads. */
#define XXDEMANGLE_IDENTIFIER_HASH 2u       /* Append a hash of the mangled name. */

/* Longest identifier written, excluding the terminating NUL. A longer one is
 * cut and ends in a hash of the mangled name. */
#define XXDEMANGLE_MAX_IDENTIFIER 200u

/* A C identifier such as Shape__area, Shape__ctor, Shape__operator_add. ASCII
 * only, never a C keyword. Function types in parameters retain declarator
 * groups and nested argument boundaries. HASH adds a discriminator, but readable
 * identifiers are not guaranteed globally unique.
 * Sizes and statuses as in xxdemangle_demangle. */
XXDEMANGLE_API xxdemangle_status xxdemangle_identifier(const xxdemangle_info *info, unsigned options, char *output, size_t capacity, size_t *required_size);

/* Demangled text (not a mangled name) as a program writes it: the arguments
 * that are the standard library's own defaults, its inline namespaces and
 * Microsoft's "class" and "struct" go, std::basic_string<char> is std::string.
 * Two types never get one text, but for the libraries' own versions of one
 * (std::__cxx11, std::__1). Text that is not understood is copied unchanged.
 * Sizes and statuses as in xxdemangle_demangle, never UNRECOGNIZED. */
XXDEMANGLE_API xxdemangle_status xxdemangle_short_name(const char *text, char *output, size_t capacity, size_t *required_size);

#ifdef __cplusplus
}
#endif
#endif
