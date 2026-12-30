/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "itanium_namespace_cases.h"
#include "itanium_clone_cases.h"

static int failures;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (0)

static int same(const char *a, const char *b)
{
    return a && b ? !strcmp(a, b) : a == b;
}

static xxdemangle_info *take(const char *symbol)
{
    xxdemangle_info *info = NULL;
    xxdemangle_status status = xxdemangle_info_alloc(symbol, XXDEMANGLE_MODE_AUTO, &info);
    if (status != XXDEMANGLE_STATUS_OK) {
        fprintf(stderr, "%s: %s\n", symbol, xxdemangle_status_name(status));
        ++failures;
    }
    return info;
}

/* The texts of a parameter list with "; " between them, "-" without a list. */
static const char *list(const xxdemangle_info *info)
{
    static char text[1024];
    size_t i;
    if (!info->has_parameters) return "-";
    *text = 0;
    for (i = 0; i < info->parameter_count; ++i) {
        if (i) strcat(text, "; ");
        strcat(text, info->parameters[i]->text);
    }
    return text;
}

typedef struct name_case {
    const char *symbol;
    xxdemangle_symbol_kind kind;
    const char *scope, *name, *result, *parameters, *target, *identifier;
} name_case;

#define F XXDEMANGLE_SYMBOL_FUNCTION
#define S XXDEMANGLE_SYMBOL_SCOPED_FUNCTION
#define M XXDEMANGLE_SYMBOL_MEMBER_FUNCTION
#define K(kind) XXDEMANGLE_SYMBOL_##kind

static const name_case names[] = {
    /* Microsoft functions. */
    {"?area@Shape@@UEBAHXZ", M, "Shape", "area", "int", "", NULL, "Shape__area"},
    {"?make@Shape@ns@@SAPEAV12@HN@Z", K(STATIC_MEMBER_FUNCTION), "ns::Shape", "make", "class ns::Shape *", "int; double", NULL, "ns__Shape__make"},
    {"?f@@YAXXZ", F, "", "f", "void", "", NULL, "f"},
    {"?q@@YAXP6AXH@_E@Z", F, "", "q", "void", "void (__cdecl *)(int) noexcept", NULL, "q"},
    {"?throwing@@YAXP6AXH@Z@Z", F, "", "throwing", "void", "void (__cdecl *)(int)", NULL, "throwing"},
    {"?printf@@YAHPEBDZZ", F, "", "printf", "int", "char const *; ...", NULL, "printf"},
    {"?f@?A0x12345678@@YAXXZ", F, "`anonymous namespace'", "f", "void", "", NULL, "anon__f"},
    {"??$max@H@@YAHHH@Z", F, "", "max<int>", "int", "int; int", NULL, "max_int"},
    {"??0Shape@@QEAA@AEBV0@@Z", K(CONSTRUCTOR), "Shape", "Shape", NULL, "class Shape const &", NULL, "Shape__ctor"},
    {"??1Shape@@UEAA@XZ", K(DESTRUCTOR), "Shape", "~Shape", NULL, "", NULL, "Shape__dtor"},
    {"??0?$Box@H@@QAE@XZ", K(CONSTRUCTOR), "Box<int>", "Box", NULL, "", NULL, "Box_int__ctor"},
    {"??HA@@QEBA?AV0@AEBV0@@Z", K(OPERATOR), "A", "operator+", "class A", "class A const &", NULL, "A__operator_add"},
    {"??2@YAPEAX_K@Z", K(OPERATOR), "", "operator new", "void *", "unsigned __int64", NULL, "operator_new"},
    {"??BA@@QEBA_NXZ", K(CONVERSION), "A", "operator bool", "bool", "", NULL, "A__operator_bool"},
    /* Microsoft data and records. */
    {"?x@@3HA", K(DATA), "", "x", NULL, "-", NULL, "x"},
    {"?x@A@@2HA", K(STATIC_DATA_MEMBER), "A", "x", NULL, "-", NULL, "A__x"},
    {"??_7D@@6B@", K(VTABLE), "D", "`vftable'", NULL, "-", NULL, "D__vtable"},
    {"??_7D@@6BB@@@", K(VTABLE), "D", "`vftable'", NULL, "-", "B", "D__vtable__for_B"},
    {"??_8D@@7B@", K(VBTABLE), "D", "`vbtable'", NULL, "-", NULL, "D__vbtable"},
    {"??_R0?AVShape@@@8", K(TYPEINFO), "Shape", "`RTTI Type Descriptor'", NULL, "-", NULL, "Shape__typeinfo"},
    {"??_R1A@?0A@EA@Base@@8", K(RTTI_BASE_DESCRIPTOR), "Base", "`RTTI Base Class Descriptor at (0,-1,0,64)'", NULL, "-", NULL, "Base__rtti_base_0_m1_0_64"},
    {"??_R2D@@8", K(RTTI_BASE_ARRAY), "D", "`RTTI Base Class Array'", NULL, "-", NULL, "D__rtti_base_array"},
    {"??_R3D@@8", K(RTTI_HIERARCHY), "D", "`RTTI Class Hierarchy Descriptor'", NULL, "-", NULL, "D__rtti_hierarchy"},
    {"??_R4D@@6B@", K(RTTI_LOCATOR), "D", "`RTTI Complete Object Locator'", NULL, "-", NULL, "D__rtti_locator"},
    {".?AVShape@ns@@", K(TYPEINFO_NAME), "ns::Shape", "`RTTI Type Descriptor Name'", NULL, "-", NULL, "ns__Shape__typeinfo_name"},
    {"??__Ex@@YAXXZ", K(DYNAMIC_INITIALIZER), "", "`dynamic initializer for 'x''", "void", "", "x", "dynamic_init__x"},
    {"??__Fx@@YAXXZ", K(DYNAMIC_DESTRUCTOR), "", "`dynamic atexit destructor for 'x''", "void", "", "x", "dynamic_fini__x"},
    {"??_C@_05CJBACGMB@hello@", K(STRING_LITERAL), "", "hello", NULL, "-", NULL, "str_hello"},
    {"??@0123456789abcdef0123456789abcdef@", K(OTHER), "", "??@0123456789abcdef0123456789abcdef@", NULL, "-", NULL, "_0123456789abcdef0123456789abcdef"},
    /* Itanium functions. */
    {"_Z1fv", F, "", "f", NULL, "", NULL, "f"},
    {"_Z1fPVKiS0_", F, "", "f", NULL, "int const volatile*; int const volatile*", NULL, "f"},
    {"_Z1fPDoFvvES0_", F, "", "f", NULL, "void (*)() noexcept; void (*)() noexcept", NULL, "f"},
    {"_Z1gM3FooKDoFvvES1_", F, "", "g", NULL, "void (Foo::*)() const noexcept; void (Foo::*)() const noexcept", NULL, "g"},
    {"_ZN5Shape4areaEi", S, "Shape", "area", NULL, "int", NULL, "Shape__area"},
    {"_ZNK5Shape4areaEv", M, "Shape", "area", NULL, "", NULL, "Shape__area"},
    {"_ZN5ShapeC1ERKS_", K(CONSTRUCTOR), "Shape", "Shape", NULL, "Shape const&", NULL, "Shape__ctor"},
    {"_ZN5ShapeC2Ev", K(CONSTRUCTOR), "Shape", "Shape", NULL, "", NULL, "Shape__ctor_base"},
    {"_ZN5ShapeD0Ev", K(DESTRUCTOR), "Shape", "~Shape", NULL, "", NULL, "Shape__deleting_dtor"},
    {"_Z3maxIiET_S0_S0_", F, "", "max<int>", "int", "int; int", NULL, "max_int"},
    {"_ZplRK1AS1_", K(OPERATOR), "", "operator+", NULL, "A const&; A const&", NULL, "operator_add"},
    {"_ZNK1AcvbEv", K(CONVERSION), "A", "operator bool", "bool", "", NULL, "A__operator_bool"},
    {"_ZN12_GLOBAL__N_11fEv", F, "(anonymous namespace)", "f", NULL, "", NULL, "anon__f"},
    {"_Z1fIJidEEvDpT_", F, "", "f<int, double>", "void", "int; double", NULL, "f_int_double"},
    {"_Z1hIJEEviDpRKT_", F, "", "h<>", "void", "int", NULL, "h"},
    /* The elements of a pack inside an element of a pack. */
    {"_Z1fIJ1VIJidEE1WEEvDpRT_", F, "", "f<V<int, double>, W>", "void", "V<int, double>&; W&", NULL, "f_V_int_double_W"},
    /* A parameter that a constraint precedes, and a trailing requirement. */
    {"_Z1fITk8integraliEvT_", F, "", "f<int>", "void", "int", NULL, "f_int"},
    {"_Z5twiceIiQ8integralIT_EES0_S0_", F, "", "twice<int>", "int", "int", NULL, "twice_int"},
    /* Itanium data and records. */
    {"_ZN2ns1xE", K(DATA), "ns", "x", NULL, "-", NULL, "ns__x"},
    {"_ZZ1fvE1s", K(LOCAL_STATIC), "f()", "s", NULL, "-", NULL, "f__s"},
    {"_ZTV5Shape", K(VTABLE), "Shape", "vtable", NULL, "-", NULL, "Shape__vtable"},
    {"_ZTT5Shape", K(VTT), "Shape", "VTT", NULL, "-", NULL, "Shape__vtt"},
    {"_ZTI5Shape", K(TYPEINFO), "Shape", "typeinfo", NULL, "-", NULL, "Shape__typeinfo"},
    {"_ZTS5Shape", K(TYPEINFO_NAME), "Shape", "typeinfo name", NULL, "-", NULL, "Shape__typeinfo_name"},
    {"_ZGVZ1fvE1s", K(GUARD), "f()", "guard variable", NULL, "-", "f()::s", "guard__f___s"},
    {"_ZTW1x", K(TLS_WRAPPER), "", "TLS wrapper", NULL, "-", "x", "tls_wrapper__x"},
    {"_ZTH1x", K(TLS_INIT), "", "TLS init", NULL, "-", "x", "tls_init__x"},
    {"_ZGR1x_", K(REFERENCE_TEMPORARY), "", "reference temporary", NULL, "-", "x", "temporary__x"}};

static void check_names(void)
{
    size_t i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        const name_case *n = &names[i];
        char identifier[XXDEMANGLE_MAX_IDENTIFIER + 1];
        xxdemangle_info *info = take(n->symbol);
        const char *result;
        if (!info) continue;
        result = info->result ? info->result->text : NULL;
        CHECK(xxdemangle_identifier(info, 0, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
        if (info->kind != n->kind || !same(info->scope, n->scope) || !same(info->name, n->name) || !same(result, n->result) || !same(list(info), n->parameters) ||
            !same(info->target, n->target) || !same(identifier, n->identifier) || !same(info->symbol, n->symbol) || (info->has_parameters && !info->parameters_complete)) {
            fprintf(stderr, "%s: %s, scope \"%s\", name \"%s\", result \"%s\", parameters \"%s\", target \"%s\", identifier %s\n", n->symbol,
                    xxdemangle_symbol_kind_name(info->kind), info->scope, info->name, result ? result : "(none)", list(info), info->target ? info->target : "(none)",
                    identifier);
            ++failures;
        }
        xxdemangle_free(info);
    }
}

static void check_microsoft(void)
{
    xxdemangle_info *info = take("?area@Shape@@UEBAHXZ");
    if (info) {
        CHECK(info->scheme == XXDEMANGLE_SCHEME_MSVC && info->access == XXDEMANGLE_ACCESS_PUBLIC && info->is_virtual == XXDEMANGLE_YES);
        CHECK(info->has_this == XXDEMANGLE_YES && info->qualifiers == XXDEMANGLE_CONST && info->call == XXDEMANGLE_CALL_CDECL);
        CHECK(info->scope_kind == XXDEMANGLE_SCOPE_CLASS && info->part_count == 2 && same(info->qualified_name, "Shape::area"));
        CHECK(info->result && info->result->kind == XXDEMANGLE_TYPE_INTEGER && info->result->bits == 32 && info->result->sign == XXDEMANGLE_SIGN_SIGNED);
    }
    xxdemangle_free(info);
    info = take("?g@A@@IAGXXZ");
    if (info) CHECK(info->access == XXDEMANGLE_ACCESS_PROTECTED && info->is_virtual == XXDEMANGLE_NO && info->call == XXDEMANGLE_CALL_STDCALL);
    xxdemangle_free(info);
    info = take("?h@A@@AEHBAXXZ");
    if (info) CHECK(info->access == XXDEMANGLE_ACCESS_PRIVATE && info->ref_qualifier == XXDEMANGLE_REF_RVALUE && info->qualifiers == XXDEMANGLE_CONST);
    xxdemangle_free(info);
    /* A thunk that moves this back by 8, a vtordisp thunk and a vcall thunk. */
    info = take("??_EShape@@W7EAAPEAXI@Z");
    if (info) {
        CHECK(info->kind == K(THUNK) && info->function_kind == K(DESTRUCTOR) && info->variant == XXDEMANGLE_VARIANT_VECTOR_DELETING);
        CHECK(info->thunk == XXDEMANGLE_THUNK_THIS && info->this_offset == -8);
    }
    xxdemangle_free(info);
    info = take("?f@C@@$4PPPPPPPM@A@EAAXXZ");
    if (info) CHECK(info->thunk == XXDEMANGLE_THUNK_VIRTUAL_THIS && info->vcall_offset == -4 && info->this_offset == 0 && info->function_kind == M);
    xxdemangle_free(info);
    info = take("??_9A@@$BBI@AA");
    if (info) CHECK(info->kind == K(THUNK) && info->thunk == XXDEMANGLE_THUNK_VCALL && info->vcall_offset == 24);
    xxdemangle_free(info);
    info = take("??_R1A@?0A@EA@Base@@8");
    if (info) CHECK(info->rtti[0] == 0 && info->rtti[1] == -1 && info->rtti[2] == 0 && info->rtti[3] == 64);
    xxdemangle_free(info);
    info = take("??_C@_1M@LACCCNMM@?$AAh?$AAe?$AAl?$AAl?$AAo?$AA@");
    if (info) CHECK(info->literal_char_bytes == 2 && info->literal_bytes == 12 && same(info->name, "hello"));
    xxdemangle_free(info);
    /* const int *p, and int *const p. */
    info = take("?p@@3PEBHEB");
    if (info && info->type && info->type->target) CHECK(info->type->qualifiers == 0 && info->type->target->qualifiers == XXDEMANGLE_CONST);
    else CHECK(!"type");
    xxdemangle_free(info);
    info = take("?p@@3QEAHEA");
    if (info && info->type && info->type->target) CHECK(info->type->qualifiers == XXDEMANGLE_CONST && info->type->target->qualifiers == 0 && info->type->bits == 64);
    else CHECK(!"type");
    xxdemangle_free(info);
    {
        const char *symbols[] = {"?throwing@@YAXP6AXH@Z@Z", "?q@@YAXP6AXH@_E@Z"};
        size_t i;
        for (i = 0; i < sizeof(symbols) / sizeof(symbols[0]); ++i) {
            info = take(symbols[i]);
            if (info && info->parameter_count == 1 && info->parameters[0]->target) {
                const xxdemangle_type *pointer = info->parameters[0], *function = pointer->target;
                CHECK(pointer->kind == XXDEMANGLE_TYPE_POINTER && function->kind == XXDEMANGLE_TYPE_FUNCTION);
                CHECK(function->is_noexcept == (int)i && function->parameter_count == 1 && function->parameters_complete);
                CHECK(function->parameters[0]->kind == XXDEMANGLE_TYPE_INTEGER && function->parameters[0]->bits == 32);
            } else CHECK(!"function pointer parameter");
            xxdemangle_free(info);
        }
    }
}

static void check_itanium_variants(void)
{
    static const struct {
        const char *code;
        xxdemangle_variant variant;
    } cases[] = {
        {"C1", XXDEMANGLE_VARIANT_COMPLETE}, {"C2", XXDEMANGLE_VARIANT_BASE},
        {"C3", XXDEMANGLE_VARIANT_ALLOCATING}, {"C4", XXDEMANGLE_VARIANT_UNIFIED},
        {"C5", XXDEMANGLE_VARIANT_COMDAT}, {"D0", XXDEMANGLE_VARIANT_DELETING},
        {"D1", XXDEMANGLE_VARIANT_COMPLETE}, {"D2", XXDEMANGLE_VARIANT_BASE},
        {"D4", XXDEMANGLE_VARIANT_UNIFIED}, {"D5", XXDEMANGLE_VARIANT_COMDAT}
    };
    static const char *const invalid[] = {
        "_ZN3VecIiEC0Ev", "_ZN3VecIiEC6Ev", "_ZN3VecIiED6Ev",
        "_ZC5v", "_ZD5v", "_ZNC5Ev", "_ZND5Ev", "_ZN3VecIiEC5", "_ZN3VecIiED5"
    };
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char symbol[32];
        int destructor = cases[i].code[0] == 'D';
        xxdemangle_info *info;
        snprintf(symbol, sizeof(symbol), "_ZN3VecIiE%sEv", cases[i].code);
        info = take(symbol);
        if (info) {
            CHECK(info->kind == (destructor ? K(DESTRUCTOR) : K(CONSTRUCTOR)));
            CHECK(info->variant == cases[i].variant && same(info->scope, "Vec<int>"));
            CHECK(same(info->name, destructor ? "~Vec" : "Vec"));
            CHECK(same(info->qualified_name, destructor ? "Vec<int>::~Vec" : "Vec<int>::Vec"));
            CHECK(!info->result && info->has_parameters && info->parameters_complete && info->parameter_count == 0);
        }
        xxdemangle_free(info);
    }
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        xxdemangle_info *info = NULL;
        CHECK(xxdemangle_info_alloc(invalid[i], XXDEMANGLE_MODE_GNU_V3, &info) == XXDEMANGLE_STATUS_UNRECOGNIZED && !info);
        xxdemangle_free(info);
    }
}

static void check_itanium_clones(void)
{
    size_t i;
    unsigned automatic;
    for (i = 0; i < sizeof(clone_cases) / sizeof(clone_cases[0]); ++i) {
        for (automatic = 0; automatic < 2; ++automatic) {
            xxdemangle_info *info = NULL;
            xxdemangle_mode mode = automatic ? XXDEMANGLE_MODE_AUTO : clone_cases[i].mode;
            xxdemangle_status status = xxdemangle_info_alloc(clone_cases[i].symbol, mode, &info);
            if (status != XXDEMANGLE_STATUS_OK || !info || !same(info->suffix, clone_cases[i].suffix) || !same(info->name, clone_cases[i].name))
                fprintf(stderr, "%s (%s): status %d, name '%s', suffix '%s'\n", clone_cases[i].symbol, xxdemangle_mode_name(mode), status,
                        info ? info->name : "(null)", info ? info->suffix : "(null)");
            CHECK(status == XXDEMANGLE_STATUS_OK);
            CHECK(info != NULL);
            if (info) {
                CHECK(same(info->suffix, clone_cases[i].suffix));
                CHECK(same(info->name, clone_cases[i].name));
            }
            xxdemangle_free(info);
        }
    }
    for (i = 0; i < sizeof(invalid_clone_cases) / sizeof(invalid_clone_cases[0]); ++i) {
        for (automatic = 0; automatic < 2; ++automatic) {
            xxdemangle_info *info = NULL;
            CHECK(xxdemangle_info_alloc(invalid_clone_cases[i], automatic ? XXDEMANGLE_MODE_AUTO : XXDEMANGLE_MODE_GNU_V3, &info) == XXDEMANGLE_STATUS_UNRECOGNIZED && !info);
            xxdemangle_free(info);
        }
    }
}

static void check_itanium(void)
{
    static const char *const invalid_parameters[] = {"_Z3foovi", "_Z3fooiv", "_Z3foozi", "_Z3foozz", "_Z1fPFvziE", "_Z1fPFvviE"};
    size_t i;
    xxdemangle_info *info = take("_ZN5Shape4areaEi");
    if (info) {
        CHECK(info->scheme == XXDEMANGLE_SCHEME_ITANIUM && info->access == XXDEMANGLE_ACCESS_NOT_STATED && info->is_virtual == XXDEMANGLE_NOT_STATED);
        CHECK(info->has_this == XXDEMANGLE_NOT_STATED && info->scope_kind == XXDEMANGLE_SCOPE_NOT_STATED && !info->result);
    }
    xxdemangle_free(info);
    for (i = 0; i < sizeof(namespace_cases) / sizeof(namespace_cases[0]); ++i) {
        size_t part;
        char expected[128];
        const namespace_case *c = &namespace_cases[i];
        info = take(c->symbol);
        if (!info) continue;
        snprintf(expected, sizeof(expected), "%s::f", c->scope);
        if (!same(info->scope, c->scope) || !same(info->qualified_name, expected)) {
            fprintf(stderr, "%s: scope %s qualified %s expected %s\n", c->symbol, info->scope, info->qualified_name, expected);
            ++failures;
        }
        CHECK(same(info->name, "f") && info->has_parameters && info->parameters_complete && info->parameter_count == 0);
        for (part = 0; part < info->part_count; ++part)
            if (same(info->parts[part].text, "(anonymous namespace)")) CHECK(info->parts[part].kind == XXDEMANGLE_SCOPE_NAMESPACE);
        xxdemangle_free(info);
    }
    info = take("_Z1fB12_GLOBAL__N_1v");
    if (info) CHECK(same(info->name, "f[abi:_GLOBAL__N_1]"));
    xxdemangle_free(info);
    info = take("_Z1fu12_GLOBAL__N_1");
    if (info) CHECK(same(list(info), "_GLOBAL__N_1"));
    xxdemangle_free(info);
    info = take("_ZNKO5Shape4areaEv");
    if (info) CHECK(info->has_this == XXDEMANGLE_YES && info->qualifiers == XXDEMANGLE_CONST && info->ref_qualifier == XXDEMANGLE_REF_RVALUE);
    xxdemangle_free(info);
    info = take("_ZSt16__ostream_insertIcSt11char_traitsIcEERSt13basic_ostreamIT_T0_ES6_PKS3_x");
    if (info) {
        CHECK(same(info->scope, "std") && same(info->name, "__ostream_insert<char, std::char_traits<char>>"));
        CHECK(info->is_template);
        CHECK(info->result && info->parameters_complete && info->parameter_count == 3);
    }
    xxdemangle_free(info);
    info = take("_ZNSo9_M_insertIxEERSoT_");
    if (info) {
        CHECK(same(info->scope, "std::ostream") && same(info->name, "_M_insert<long long>"));
        CHECK(info->is_template);
        CHECK(info->result && info->parameters_complete && info->parameter_count == 1);
    }
    xxdemangle_free(info);
    info = take("_ZNK3VecIiE4sizeEv");
    if (info) {
        CHECK(same(info->scope, "Vec<int>") && same(info->name, "size"));
        CHECK(!info->is_template);
    }
    xxdemangle_free(info);
    info = take("_ZThn8_N1C1fEv");
    if (info) CHECK(info->kind == K(THUNK) && info->thunk == XXDEMANGLE_THUNK_THIS && info->this_offset == -8 && same(info->qualified_name, "C::f"));
    xxdemangle_free(info);
    info = take("_ZTv0_n24_N1C1fEv");
    if (info) CHECK(info->thunk == XXDEMANGLE_THUNK_VIRTUAL_THIS && info->this_offset == 0 && info->vcall_offset == -24);
    xxdemangle_free(info);
    info = take("_ZTchn8_h16_N1C1fEv");
    if (info) CHECK(info->thunk == XXDEMANGLE_THUNK_COVARIANT && info->this_offset == -8 && info->result_offset == 16);
    xxdemangle_free(info);
    info = take("_ZTC1D8_1B");
    if (info) CHECK(info->kind == K(CONSTRUCTION_VTABLE) && info->this_offset == 8 && same(info->target, "B"));
    xxdemangle_free(info);
    info = take("_Z1fi.constprop.0");
    if (info) CHECK(same(info->suffix, ".constprop.0") && same(info->name, "f"));
    xxdemangle_free(info);
    info = take("_Z3foov");
    if (info) CHECK(info->has_parameters && info->parameters_complete && !info->parameter_count && !info->is_variadic);
    xxdemangle_free(info);
    info = take("_Z3fooiz");
    if (info) CHECK(info->parameters_complete && info->is_variadic && same(list(info), "int; ..."));
    xxdemangle_free(info);
    info = take("_Z1fPFvizE");
    if (info) CHECK(info->parameters_complete && !info->is_variadic && same(list(info), "void (*)(int, ...)"));
    xxdemangle_free(info);
    info = take("_Z1iIJRiRKiiEEvDpOT_");
    if (info) {
        CHECK(info->parameters_complete && info->parameter_count == 3 && same(list(info), "int&; int const&; int&&"));
        if (info->parameter_count == 3) {
            CHECK(info->parameters[0]->kind == XXDEMANGLE_TYPE_REFERENCE);
            CHECK(info->parameters[1]->kind == XXDEMANGLE_TYPE_REFERENCE);
            CHECK(info->parameters[2]->kind == XXDEMANGLE_TYPE_RVALUE_REFERENCE);
        }
    }
    xxdemangle_free(info);
    for (i = 0; i < sizeof(invalid_parameters) / sizeof(invalid_parameters[0]); ++i) {
        CHECK(xxdemangle_info_alloc(invalid_parameters[i], XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_UNRECOGNIZED && !info);
        xxdemangle_free(info);
    }
    /* Names that GCC and Clang write differently after "sr". */
    xxdemangle_free(take("_ZNSt6chrono13duration_castINS_8durationIhSt5ratioILx1ELx1EEEExS3_EENSt9enable_ifIXsrNS_13__is_durationIT_EE5valueES7_E4typeERKNS1_IT0_T1_EE"));
    /* A type that is not understood. */
    info = take("_Z1fDv4_ii");
    if (info) CHECK(info->parameter_count == 2 && !info->parameters_complete && info->parameters[0]->kind == XXDEMANGLE_TYPE_UNKNOWN);
    xxdemangle_free(info);
    info = take("_Z1fPDv4_i");
    if (info) CHECK(info->parameter_count == 1 && !info->parameters_complete && info->parameters[0]->kind == XXDEMANGLE_TYPE_POINTER &&
                    info->parameters[0]->target && info->parameters[0]->target->kind == XXDEMANGLE_TYPE_UNKNOWN);
    xxdemangle_free(info);
    info = take("_Z1fPFvDv4_iE");
    if (info) CHECK(info->parameter_count == 1 && !info->parameters_complete && info->parameters[0]->target &&
                    info->parameters[0]->target->kind == XXDEMANGLE_TYPE_FUNCTION && !info->parameters[0]->target->parameters_complete);
    xxdemangle_free(info);
}

typedef struct type_case {
    const char *symbol; /* A function with this one parameter. */
    xxdemangle_type_kind kind;
    unsigned bits;
    xxdemangle_sign sign;
    const char *text;
} type_case;

#define T(kind) XXDEMANGLE_TYPE_##kind
#define NOT_STATED XXDEMANGLE_SIGN_NOT_STATED
#define SIGNED XXDEMANGLE_SIGN_SIGNED
#define UNSIGNED XXDEMANGLE_SIGN_UNSIGNED

static const type_case types[] = {{"?f@@YAX_N@Z", T(BOOL), 8, NOT_STATED, "bool"},
                                  {"?f@@YAXD@Z", T(CHAR), 8, NOT_STATED, "char"},
                                  {"?f@@YAXC@Z", T(CHAR), 8, SIGNED, "signed char"},
                                  {"?f@@YAXE@Z", T(CHAR), 8, UNSIGNED, "unsigned char"},
                                  {"?f@@YAXF@Z", T(INTEGER), 16, SIGNED, "short"},
                                  {"?f@@YAXI@Z", T(INTEGER), 32, UNSIGNED, "unsigned int"},
                                  {"?f@@YAXJ@Z", T(INTEGER), 32, SIGNED, "long"},
                                  {"?f@@YAX_K@Z", T(INTEGER), 64, UNSIGNED, "unsigned __int64"},
                                  {"?f@@YAXM@Z", T(FLOAT), 32, NOT_STATED, "float"},
                                  {"?f@@YAXN@Z", T(DOUBLE), 64, NOT_STATED, "double"},
                                  {"?f@@YAXO@Z", T(LONG_DOUBLE), 64, NOT_STATED, "long double"},
                                  {"?f@@YAX_Q@Z", T(CHAR8), 8, UNSIGNED, "char8_t"},
                                  {"?f@@YAX$$T@Z", T(NULLPTR), 0, NOT_STATED, "std::nullptr_t"},
                                  {"?f@@YAXW4E@@@Z", T(ENUM), 0, NOT_STATED, "enum E"},
                                  {"?f@@YAXVA@@@Z", T(CLASS), 0, NOT_STATED, "class A"},
                                  {"?f@@YAXUA@@@Z", T(STRUCT), 0, NOT_STATED, "struct A"},
                                  {"?f@@YAXTA@@@Z", T(UNION), 0, NOT_STATED, "union A"},
                                  {"?f@@YAXPAH@Z", T(POINTER), 32, NOT_STATED, "int *"},
                                  {"?f@@YAXPEAH@Z", T(POINTER), 64, NOT_STATED, "int *"},
                                  {"?f@@YAXAEAH@Z", T(REFERENCE), 64, NOT_STATED, "int &"},
                                  {"?f@@YAX$$QEAH@Z", T(RVALUE_REFERENCE), 64, NOT_STATED, "int &&"},
                                  {"_Z1fb", T(BOOL), 8, NOT_STATED, "bool"},
                                  {"_Z1fh", T(CHAR), 8, UNSIGNED, "unsigned char"},
                                  {"_Z1ft", T(INTEGER), 16, UNSIGNED, "unsigned short"},
                                  {"_Z1fl", T(INTEGER), 0, SIGNED, "long"},
                                  {"_Z1fy", T(INTEGER), 64, UNSIGNED, "unsigned long long"},
                                  {"_Z1fn", T(INTEGER), 128, SIGNED, "__int128"},
                                  {"_Z1fe", T(LONG_DOUBLE), 0, NOT_STATED, "long double"},
                                  {"_Z1fDF16_", T(OTHER_FLOAT), 0, NOT_STATED, "_Float16"},
                                  {"_Z1f1A", T(NAMED), 0, NOT_STATED, "A"},
                                  {"_Z1f1AIiE", T(RECORD), 0, NOT_STATED, "A<int>"},
                                  {"_Z1fTe1E", T(ENUM), 0, NOT_STATED, "E"},
                                  {"_Z1fPKc", T(POINTER), 0, NOT_STATED, "char const*"},
                                  {"_Z1fOi", T(RVALUE_REFERENCE), 0, NOT_STATED, "int&&"}};

static void check_types(void)
{
    static const char *const callbacks[] = {"?f@@YAXP6AHPEAXH@Z@Z", "_Z1fPFiPviE"};
    static const char *const members[] = {"?f@@YAXP8A@@EBAHH@Z@Z", "_Z1fM1AKFiiE"};
    static const char *const arrays[] = {"?f@@YAXAEAY03H@Z", "_Z1fRA4_i"};
    size_t i;
    for (i = 0; i < sizeof(types) / sizeof(types[0]); ++i) {
        const type_case *c = &types[i];
        xxdemangle_info *info = take(c->symbol);
        const xxdemangle_type *t = info && info->parameter_count == 1 ? info->parameters[0] : NULL;
        if (!t || t->kind != c->kind || t->sign != c->sign || !same(t->text, c->text) || (t->bits != c->bits && c->kind != T(OTHER_FLOAT))) {
            fprintf(stderr, "%s: type %s, %u bits, sign %d, %s\n", c->symbol, t ? t->text : "(none)", t ? t->bits : 0, t ? (int)t->sign : 0,
                    t ? xxdemangle_type_kind_name(t->kind) : "");
            ++failures;
        }
        xxdemangle_free(info);
    }
    for (i = 0; i < 2; ++i) {
        xxdemangle_info *info = take(callbacks[i]);
        const xxdemangle_type *t = info ? info->parameters[0] : NULL;
        CHECK(t && t->kind == T(POINTER) && t->target->kind == T(FUNCTION));
        if (t && t->target->kind == T(FUNCTION)) {
            t = t->target;
            CHECK(t->parameter_count == 2 && t->parameters_complete && t->parameters[0]->kind == T(POINTER) && t->parameters[0]->target->kind == T(VOID));
            CHECK(t->target && t->target->kind == T(INTEGER) && t->call == (i ? XXDEMANGLE_CALL_NOT_STATED : XXDEMANGLE_CALL_CDECL));
        }
        xxdemangle_free(info);
        info = take(members[i]);
        t = info ? info->parameters[0] : NULL;
        CHECK(t && t->kind == T(MEMBER_POINTER) && same(t->owner->name, "A") && t->target->kind == T(FUNCTION) && t->target->function_qualifiers == XXDEMANGLE_CONST);
        xxdemangle_free(info);
        info = take(arrays[i]);
        t = info ? info->parameters[0] : NULL;
        CHECK(t && t->kind == T(REFERENCE) && t->target->kind == T(ARRAY) && t->target->count == 4 && t->target->target->kind == T(INTEGER));
        xxdemangle_free(info);
    }
}

static void check_arguments(void)
{
    static const char symbol[] = "?make@Shape@ns@@SAPEAV12@HN@Z";
    union {
        double align;
        void *pointer;
        char bytes[8192];
    } block;
    xxdemangle_info *allocated = (xxdemangle_info *)1;
    const xxdemangle_info *info = (const xxdemangle_info *)1;
    char text[64] = "untouched";
    size_t need = 0, length = 0, offset;
    CHECK(xxdemangle_info_parse(symbol, XXDEMANGLE_MODE_AUTO, NULL, 0, &need, &info) == XXDEMANGLE_STATUS_OK && !info);
    CHECK(need > sizeof(xxdemangle_info) && need < sizeof(block));
    for (offset = 0; offset < 9 && need + 9 < sizeof(block); ++offset) {
        /* Any alignment, the exact size, and nothing written behind it. */
        block.bytes[offset + need] = 0x5a;
        CHECK(xxdemangle_info_parse(symbol, XXDEMANGLE_MODE_MSVC, block.bytes + offset, need, NULL, &info) == XXDEMANGLE_STATUS_OK && info);
        CHECK(block.bytes[offset + need] == 0x5a);
        if (info) CHECK(same(info->qualified_name, "ns::Shape::make") && (uintptr_t)info % sizeof(void *) == 0);
        CHECK(xxdemangle_info_parse(symbol, XXDEMANGLE_MODE_MSVC, block.bytes + offset, need / 2, &length, &info) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL);
        CHECK(length == need && !info);
    }
    CHECK(xxdemangle_info_parse(NULL, XXDEMANGLE_MODE_AUTO, block.bytes, sizeof(block), &need, &info) == XXDEMANGLE_STATUS_INVALID_ARGUMENT && !info && !need);
    CHECK(xxdemangle_info_parse(symbol, XXDEMANGLE_MODE_AUTO, NULL, 1, NULL, &info) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(xxdemangle_info_parse(symbol, XXDEMANGLE_MODE_AUTO, block.bytes, sizeof(block), NULL, NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(xxdemangle_info_alloc(symbol, (xxdemangle_mode)-1, &allocated) == XXDEMANGLE_STATUS_INVALID_ARGUMENT && !allocated);
    CHECK(xxdemangle_info_alloc(symbol, XXDEMANGLE_MODE_AUTO, NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    /* Another scheme, no C++ name, another language. */
    CHECK(xxdemangle_info_alloc(symbol, XXDEMANGLE_MODE_GNU_V3, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED && !allocated);
    CHECK(xxdemangle_info_alloc("_Z1fv", XXDEMANGLE_MODE_MSVC, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED && !allocated);
    CHECK(xxdemangle_info_alloc("plain", XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED && !allocated);
    CHECK(xxdemangle_info_alloc("", XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED && !allocated);
    CHECK(xxdemangle_info_alloc("_RNvC6_123foo3bar", XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED && !allocated);
    CHECK(xxdemangle_identifier(NULL, 0, text, sizeof(text), &length) == XXDEMANGLE_STATUS_INVALID_ARGUMENT && !length);
    allocated = take(symbol);
    if (allocated) {
        CHECK(xxdemangle_identifier(allocated, 4, text, sizeof(text), NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
        CHECK(xxdemangle_identifier(allocated, 0, NULL, 1, NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
        CHECK(xxdemangle_identifier(allocated, 0, NULL, 0, &length) == XXDEMANGLE_STATUS_OK && length == sizeof("ns__Shape__make"));
        CHECK(xxdemangle_identifier(allocated, 0, text, length - 1, &length) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL && !strcmp(text, "untouched"));
        CHECK(xxdemangle_identifier(allocated, XXDEMANGLE_IDENTIFIER_PARAMETERS, text, sizeof(text), NULL) == XXDEMANGLE_STATUS_OK);
        CHECK(!strcmp(text, "ns__Shape__make__int_double"));
        CHECK(xxdemangle_identifier(allocated, XXDEMANGLE_IDENTIFIER_HASH, text, length + 10, NULL) == XXDEMANGLE_STATUS_OK);
        CHECK(!strncmp(text, "ns__Shape__make_h", 17) && strlen(text) == 25);
    }
    xxdemangle_free(allocated);
}

static void check_identifiers(void)
{
    static const struct {
        const char *symbol, *text;
    } cases[] = {{"?int@@YAXXZ", "int_"}, {"_Z4mainv", "main_"}, {"??RA@@QEAAHH@Z", "A__operator_call"}, {"_ZN1AixEi", "A__operator_index"}, {"_ZN1ApLEi", "A__operator_add_assign"},
                 {"_Z7_Atomicv", "_Atomic_"}, {"_Z5_Boolv", "_Bool_"}, {"_Z7_BitIntv", "_BitInt_"},
                 {"_Zli3_kme", "operator_literal_km"}, {"_ZdaPv", "operator_delete_array"}, {"_Z3\303\251tv", "xc3xa9t"}, {"_Z1fILin3EEvv", "f_m3"}};
    char identifier[XXDEMANGLE_MAX_IDENTIFIER + 1], long_name[600];
    xxdemangle_info *info;
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        info = take(cases[i].symbol);
        if (!info) continue;
        CHECK(xxdemangle_identifier(info, 0, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
        if (strcmp(identifier, cases[i].text)) {
            fprintf(stderr, "%s: identifier %s\n", cases[i].symbol, identifier);
            ++failures;
        }
        xxdemangle_free(info);
    }
    /* Cut, with a hash of the whole name. */
    strcpy(long_name, "_Z500");
    memset(long_name + 5, 'a', 500);
    strcpy(long_name + 505, "v");
    info = take(long_name);
    if (info) {
        CHECK(xxdemangle_identifier(info, 0, identifier, sizeof(identifier), &i) == XXDEMANGLE_STATUS_OK && i == sizeof(identifier));
        CHECK(strlen(identifier) == XXDEMANGLE_MAX_IDENTIFIER && !strncmp(identifier + 190, "_h", 2));
    }
    xxdemangle_free(info);
}

static void check_local_identifiers(void)
{
    static const struct {
        const char *symbol, *scope, *identifier;
        size_t parts;
    } cases[] = {
        {"_ZZ1fvE1x", "f()", "f__x", 2},
        {"_ZZN1X1fEiE1x", "X::f(int)", "X__f__x", 3},
        {"_ZZN1Y1fEiE1x", "Y::f(int)", "Y__f__x", 3},
        {"_ZZN1X1N1fEiE1x", "X::N::f(int)", "X__N__f__x", 4},
        {"_ZZNK1X1C1fEvE1x", "X::C::f() const", "X__C__f__x", 4},
        {"_ZZN1X1CclEiE1x", "X::C::operator()(int)", "X__C__operator_call__x", 4},
        {"_ZZN1X1CC1EvE1x", "X::C::C()", "X__C__C__x", 4},
        {"_ZZN1X1CD1EvE1x", "X::C::~C()", "X__C__dtor_C__x", 4},
        {"_ZZN1X3BoxIiE1fEvE1x", "X::Box<int>::f()", "X__Box_int__f__x", 4},
        {"_ZZN1X1tIiEEiT_E1x", "X::t<int>(int)", "X__t__x", 3},
        {"_ZZN12_GLOBAL__N_11fEvE1x", "(anonymous namespace)::f()", "anon__f__x", 3},
        {"_ZZZN1X5localEvEN1L1fEvE1x", "X::local()::L::f()", "X__local__L__f__x", 5}
    };
    static const unsigned flags[] = {0, XXDEMANGLE_IDENTIFIER_PARAMETERS};
    size_t i, j;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        xxdemangle_info *info = take(cases[i].symbol);
        char identifier[XXDEMANGLE_MAX_IDENTIFIER + 1];
        if (!info) continue;
        CHECK(info->kind == XXDEMANGLE_SYMBOL_LOCAL_STATIC && info->is_local && !info->has_parameters);
        CHECK(same(info->scope, cases[i].scope) && same(info->name, "x"));
        CHECK(info->part_count == cases[i].parts && info->scope_kind == XXDEMANGLE_SCOPE_FUNCTION);
        for (j = 0; j < sizeof(flags) / sizeof(flags[0]); ++j) {
            CHECK(xxdemangle_identifier(info, flags[j], identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
            if (strcmp(identifier, cases[i].identifier)) {
                fprintf(stderr, "%s (flags %u): identifier %s, expected %s\n", cases[i].symbol, flags[j], identifier, cases[i].identifier);
                ++failures;
            }
        }
        xxdemangle_free(info);
    }
}

/* Any answer is fine here, as long as it comes soon and is consistent. */
static void survive(const char *symbol)
{
    static const xxdemangle_mode modes[] = {XXDEMANGLE_MODE_AUTO, XXDEMANGLE_MODE_MSVC, XXDEMANGLE_MODE_GNU_V3, XXDEMANGLE_MODE_GCC_WIN};
    size_t i;
    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        xxdemangle_info *info = NULL;
        xxdemangle_status status = xxdemangle_info_alloc(symbol, modes[i], &info);
        CHECK((status == XXDEMANGLE_STATUS_OK) == (info != NULL));
        CHECK(status == XXDEMANGLE_STATUS_OK || status == XXDEMANGLE_STATUS_UNRECOGNIZED || status == XXDEMANGLE_STATUS_LIMIT_REACHED);
        if (info) CHECK(xxdemangle_identifier(info, 3, NULL, 0, NULL) == XXDEMANGLE_STATUS_OK);
        xxdemangle_free(info);
    }
}

static void repeat(const char *before, const char *middle, size_t count, const char *after)
{
    size_t length = strlen(middle), i;
    char *text = (char *)malloc(strlen(before) + length * count + strlen(after) + 1), *out = text;
    CHECK(text != NULL);
    if (!text) return;
    out += sprintf(out, "%s", before);
    for (i = 0; i < count; ++i, out += length) memcpy(out, middle, length);
    strcpy(out, after);
    survive(text);
    free(text);
}

static void check_damaged(void)
{
    static const char *const recursive[] = {"_Z1fIT_EvT_", "_Z1fIJT_EEvDpT_", "_Z1fIiET_IT_E", "_ZcvT_IiE", "_ZN1AcvT_IT_EEv", "_Z1fIXT_EEvv", "_Z1fS_", "_ZT_", "_Z", "?", "??", "??_", "??_R1",
                                            "?f@@YAX0@Z", "?f@@YA", "??0@@QEAA@XZ", "??B@@QEBA", "?$", "??$@", ".?A", "??_C@_0", "?f@@$4", "??__E??__E??__E"};
    size_t i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        char text[128];
        size_t length = strlen(names[i].symbol), n;
        for (n = 0; n < length; ++n) {
            /* Cut short, and with one letter gone. */
            memcpy(text, names[i].symbol, n);
            text[n] = 0;
            survive(text);
            strcpy(text + n, names[i].symbol + n + 1);
            survive(text);
        }
    }
    for (i = 0; i < sizeof(recursive) / sizeof(recursive[0]); ++i) survive(recursive[i]);
    repeat("_Z1f", "P", 50000, "i");
    repeat("_Z1f", "1AI", 20000, "i");
    repeat("_ZN", "1A", 20000, "1fEv");
    repeat("_Z", "Z", 50000, "");
    repeat("_Z1fIX", "ng", 30000, "T_EEvv");
    repeat("_Z1fI1AIiiEEv", "1AIS_S_E", 5000, "");
    repeat("_Z1fDp", "Dp", 20000, "T_");
    repeat("?f@@YAX", "PEA", 20000, "H@Z");
    repeat("?f@@YAXV?$A@", "V?$A@", 15000, "H@@@@@Z");
    repeat("?f@", "a@", 30000, "@YAXXZ");
    repeat("?f@", "?1??f@", 10000, "@YAXXZ");
    repeat("??__E", "??__E", 10000, "x@@YAXXZ");
    /* Each type holds the previous one twice: the text would double each time. */
    {
        char text[1024], digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        int n = sprintf(text, "_Z1f1AIiiE"), k;
        for (k = 0; k < 34; ++k) {
            /* S_ is A, S0_ is A<int, int>, and so on. */
            n += sprintf(text + n, "S_IS%c_S%c_E", digits[k], digits[k]);
        }
        survive(text);
        CHECK(xxdemangle_info_alloc(text, XXDEMANGLE_MODE_GNU_V3, &(xxdemangle_info *){NULL}) != XXDEMANGLE_STATUS_OK);
        n = sprintf(text, "?f@@YAXU?$A@HH@@");
        for (k = 0; k < 9; ++k) n += sprintf(text + n, "U?$A@U1@U1@@@");
        strcpy(text + n, "@Z");
        survive(text);
    }
}

static void check_kind_names(void)
{
    int i;
    for (i = -1; i < 40; ++i) {
        CHECK(xxdemangle_symbol_kind_name((xxdemangle_symbol_kind)i) != NULL);
        CHECK(xxdemangle_type_kind_name((xxdemangle_type_kind)i) != NULL);
        CHECK(xxdemangle_variant_name((xxdemangle_variant)i) != NULL);
        CHECK(xxdemangle_call_name((xxdemangle_call)i) != NULL);
    }
    CHECK(!strcmp(xxdemangle_call_name(XXDEMANGLE_CALL_THISCALL), "__thiscall") && !*xxdemangle_call_name(XXDEMANGLE_CALL_NOT_STATED));
}

int main(void)
{
    check_names();
    check_microsoft();
    check_itanium_variants();
    check_itanium_clones();
    check_itanium();
    check_types();
    check_arguments();
    check_identifiers();
    check_local_identifiers();
    check_damaged();
    check_kind_names();
    return failures != 0;
}
