/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "itanium_namespace_cases.h"
#include "itanium_clone_cases.h"

typedef struct test_case {
    const char *symbol;
    const char *expected;
    xxdemangle_mode mode;
} test_case;

#define GNU(symbol, output) {symbol, output, XXDEMANGLE_MODE_GNU_V3}
static const test_case valid[] = {
    {"_Z1fDF16_", "f(_Float16)", XXDEMANGLE_MODE_AUTO},
    {"_Z1fDF16b", "f(std::bfloat16_t)", XXDEMANGLE_MODE_AUTO},
    {"_ZTIDF16_", "typeinfo for _Float16", XXDEMANGLE_MODE_AUTO},
    {"_ZTIDF32_", "typeinfo for _Float32", XXDEMANGLE_MODE_AUTO},
    GNU("_Z1fDF16_DF32_DF64_DF128_", "f(_Float16, _Float32, _Float64, _Float128)"),
    GNU("_Z1fDF64x", "f(_Float64x)"),
    GNU("_Z1fDF016_", "f(_Float16)"),
    GNU("_Z1fPDF16_S_", "f(_Float16*, _Float16*)"),
    GNU("_ZTIDF16b", "typeinfo for std::bfloat16_t"),
    GNU("_Z3foov", "foo()"),
    GNU("_Z3fooid", "foo(int, double)"),
    GNU("_Z3fooiz", "foo(int, ...)"),
    GNU("_Z1fPFvizE", "f(void (*)(int, ...))"),
    GNU("_Z3foo", "foo"),
    GNU("_ZL1fi", "f(int)"),
    GNU("_ZN1NL1fEi", "N::f(int)"),
    GNU("_ZGVZN1NL1fEiE1x", "guard variable for N::f(int)::x"),
    GNU("_ZGVZL1fiE1x", "guard variable for f(int)::x"),
    GNU("_ZL1x", "x"),
    GNU("_ZN1NL1xE", "N::x"),
    GNU("_ZL1fB5cxx11i", "f[abi:cxx11](int)"),
    GNU("_ZL1fIiEvT_", "void f<int>(int)"),
    GNU("_ZL1fPiS_", "f(int*, int*)"),
    GNU("_ZN1NL1fENS_1AERKS0_", "N::f(N::A, N::A const&)"),
    GNU("_ZN1NL2tfIiEET_S1_", "int N::tf<int>(int)"),
    GNU("_ZN1NL4pairERKNS_1AES2_", "N::pair(N::A const&, N::A const&)"),
    GNU("_ZN1NL6taggedB5scopeEi", "N::tagged[abi:scope](int)"),
    GNU("_ZStL1fi", "std::f(int)"),
    GNU("_ZZL1fiE1x", "f(int)::x"),
    GNU("_ZZ3foovEL1x", "foo()::x"),
    GNU("_ZGVZN1NL1fEiE1x_0", "guard variable for N::f(int)::x"),
    GNU("_ZL1Li", "L(int)"),
    GNU("_ZN1L1fEi", "L::f(int)"),
    {"_ZL1fi", "f(int)", XXDEMANGLE_MODE_AUTO},
    {"_ZN1NL1fEi", "N::f(int)", XXDEMANGLE_MODE_AUTO},
    {"_ZGVZN1NL1fEiE1x", "guard variable for N::f(int)::x", XXDEMANGLE_MODE_AUTO},
    {"__ZL1fi", "f(int)", XXDEMANGLE_MODE_GCC_MAC},
    {"_ZL1fi@4", "__stdcall f(int)", XXDEMANGLE_MODE_GCC_WIN},
    GNU("_ZN3Foo3barEv", "Foo::bar()"),
    GNU("_ZNK3Foo3barEi", "Foo::bar(int) const"),
    GNU("_ZNVK3Foo3barEv", "Foo::bar() const volatile"),
    GNU("_ZNR3Foo3barEv", "Foo::bar() &"),
    GNU("_ZNO3Foo3barEv", "Foo::bar() &&"),
    GNU("_ZN3FooC1Ev", "Foo::Foo()"),
    GNU("_ZN3FooC2Ei", "Foo::Foo(int)"),
    GNU("_ZN3FooC3Ev", "Foo::Foo()"),
    GNU("_ZN3FooC5Ei", "Foo::Foo(int)"),
    GNU("_ZN3FooD0Ev", "Foo::~Foo()"),
    GNU("_ZN3FooD1Ev", "Foo::~Foo()"),
    GNU("_ZN3FooD2Ev", "Foo::~Foo()"),
    GNU("_ZN3FooD5Ev", "Foo::~Foo()"),
    GNU("_ZN12_GLOBAL__N_14TestC1Ev", "(anonymous namespace)::Test::Test()"),
    GNU("_ZN12_GLOBAL__N_14TestD1Ev", "(anonymous namespace)::Test::~Test()"),
    GNU("_ZTIN12_GLOBAL__N_14TestE", "typeinfo for (anonymous namespace)::Test"),
    GNU("_ZN12_GLOBAL__N_11fENS_4TestE", "(anonymous namespace)::f((anonymous namespace)::Test)"),
    GNU("_Z1fB12_GLOBAL__N_1v", "f[abi:_GLOBAL__N_1]()"),
    GNU("_Z1fu12_GLOBAL__N_1", "f(_GLOBAL__N_1)"),
    GNU("_ZN3BoxIiEC1Ev", "Box<int>::Box()"),
    GNU("_ZN3BoxIiED1Ev", "Box<int>::~Box()"),
    GNU("_ZN3VecIiEC5Ev", "Vec<int>::Vec()"),
    GNU("_ZN3VecIiED5Ev", "Vec<int>::~Vec()"),
    GNU("_ZN2ns3VecIiEC5ERKS1_", "ns::Vec<int>::Vec(ns::Vec<int> const&)"),
    GNU("_ZN2ns3VecIiED5Ev", "ns::Vec<int>::~Vec()"),
    {"_ZN3VecIiEC5Ev", "Vec<int>::Vec()", XXDEMANGLE_MODE_AUTO},
    {"_ZN3VecIiED5Ev", "Vec<int>::~Vec()", XXDEMANGLE_MODE_AUTO},
    GNU("_ZNK3FoocvbEv", "Foo::operator bool() const"),
    GNU("_ZN3FooplEi", "Foo::operator+(int)"),
    GNU("_ZN3FooclEi", "Foo::operator()(int)"),
    GNU("_Znwmm", "operator new(unsigned long, unsigned long)"),
    GNU("_Z3fooB5cxx11v", "foo[abi:cxx11]()"),
    {"_ZN1A3fooB5cxx11IiEES_T_", "A A::foo[abi:cxx11]<int>(int)", XXDEMANGLE_MODE_AUTO},
    GNU("_Z3fooB5cxx11IiEvT_", "void foo[abi:cxx11]<int>(int)"),
    GNU("_ZN1A3fooB1xB1yIdEEvT_", "void A::foo[abi:x][abi:y]<double>(double)"),
    GNU("_ZN1AB1xIiE3fooEv", "A[abi:x]<int>::foo()"),
    GNU("_Z3fooB5cxx11ILi1EEvv", "void foo[abi:cxx11]<1>()"),
    GNU("_Z3fooIiEvT_", "void foo<int>(int)"),
    GNU("_Z1fIdEv3BoxIiET_", "void f<double>(Box<int>, double)"),
    GNU("_Z1gIdE3BoxIiET_", "Box<int> g<double>(double)"),
    GNU("_Z3fooILi42EEvv", "void foo<42>()"),
    GNU("_Z3fooILin42EEvv", "void foo<-42>()"),
    GNU("_Z3fooILb1EEvv", "void foo<true>()"),
    GNU("_Z3fooILb0EEvv", "void foo<false>()"),
    GNU("_Z3fooILj42EEvv", "void foo<42u>()"),
    GNU("_Z3fooILl42EEvv", "void foo<42l>()"),
    GNU("_Z3fooILx42EEvv", "void foo<42ll>()"),
    GNU("_Z3fooIJidEEvDpT_", "void foo<int, double>(int, double)"),
    GNU("_Z3fooIJicEEvDpRKT_", "void foo<int, char>(int const&, char const&)"),
    /* Forwarding packs: collapse each selected type without changing shared substitutions. */
    GNU("_Z1iIJRiRKiiEEvDpOT_", "void i<int&, int const&, int>(int&, int const&, int&&)"),
    GNU("_Z1iIJOiOKiRiRS1_iS1_EEvDpOT_", "void i<int&&, int const&&, int&, int const&, int, int const>(int&&, int const&&, int&, int const&, int&&, int const&&)"),
    GNU("_Z1lIJRiOiRKiOS2_iS2_EEvDpRT_", "void l<int&, int&&, int const&, int const&&, int, int const>(int&, int&, int const&, int const&, int&, int const&)"),
    GNU("_Z1iIJRA3_iOS0_RFvdEOS3_RPiEEvDpOT_", "void i<int (&) [3], int (&&) [3], void (&)(double), void (&&)(double), int*&>(int (&) [3], int (&&) [3], void (&)(double), void (&&)(double), int*&)"),
    GNU("_Z1rIJRiRKiiEEvDpOT_S5_", "void r<int&, int const&, int>(int&, int const&, int&&, int&, int const&, int&&)"),
    GNU("_Z1iIJEEvDpOT_", "void i<>()"),
    GNU("_Z1pIJiKiEEvDpPT_", "void p<int, int const>(int*, int const*)"),
    GNU("_Z1sIRiEvOT_", "void s<int&>(int&)"),
    GNU("_Z1sIOiEvOT_", "void s<int&&>(int&&)"),
    GNU("_Z1sIRKiEvOT_", "void s<int const&>(int const&)"),
    GNU("_Z1sIOKiEvOT_", "void s<int const&&>(int const&&)"),
    GNU("_Z3fooIJEEvDpT_", "void foo<>()"),
    GNU("_Z1hIJEEviDpRKT_", "void h<>(int)"),
    GNU("_Z1hIJEEvDpRKT_i", "void h<>(int)"),
    GNU("_Z3fooPKcS0_", "foo(char const*, char const*)"),
    GNU("_Z1fPVKiS0_", "f(int const volatile*, int const volatile*)"),
    GNU("_Z1gRKPVKiS2_", "g(int const volatile* const&, int const volatile* const&)"),
    GNU("_Z1fN3Foo3BarES0_", "f(Foo::Bar, Foo::Bar)"),
    GNU("_ZNSt6vectorIiSaIiEE3fooEv", "std::vector<int, std::allocator<int>>::foo()"),
    GNU("_Z3fooSs", "foo(std::string)"),
    GNU("_ZSt4moveIRiEONSt16remove_referenceIT_E4typeEOS2_", "std::remove_reference<int&>::type&& std::move<int&>(int&)"),
    GNU("_Z3fooPFidE", "foo(int (*)(double))"),
    GNU("_Z3fooPDoFidE", "foo(int (*)(double) noexcept)"),
    GNU("_Z1fPDoFvvES0_", "f(void (*)() noexcept, void (*)() noexcept)"),
    GNU("_Z1gM3FooKDoFvvES1_", "g(void (Foo::*)() const noexcept, void (Foo::*)() const noexcept)"),
    GNU("_Z3fooPKPFidE", "foo(int (* const*)(double))"),
    GNU("_Z3fooPA3_i", "foo(int (*) [3])"),
    GNU("_Z3fooRA3_i", "foo(int (&) [3])"),
    GNU("_Z3fooRKA3_i", "foo(int const (&) [3])"),
    GNU("_Z3fooM3Fooi", "foo(int Foo::*)"),
    GNU("_Z3fooM3FooFidE", "foo(int (Foo::*)(double))"),
    GNU("_Z1fM1CFvvRE", "f(void (C::*)() &)"),
    GNU("_Z1fM1CFvvOE", "f(void (C::*)() &&)"),
    GNU("_Z3fooDsDiDuDn", "foo(char16_t, char32_t, char8_t, decltype(nullptr))"),
    GNU("_ZTV3Foo", "vtable for Foo"),
    GNU("_ZTT3Foo", "VTT for Foo"),
    GNU("_ZTI3Foo", "typeinfo for Foo"),
    GNU("_ZTS3Foo", "typeinfo name for Foo"),
    GNU("_ZGVN3Foo3barE", "guard variable for Foo::bar"),
    GNU("_ZThn8_N3Foo3barEv", "non-virtual thunk to Foo::bar()"),
    GNU("_ZTv0_n24_N3Foo3barEv", "virtual thunk to Foo::bar()"),
    GNU("_ZTch0_h8_N3Foo3barEv", "covariant return thunk to Foo::bar()"),
    GNU("_ZTC3Foo0_3Bar", "construction vtable for Bar-in-Foo"),
    GNU("_ZGTt3foov", "transaction clone for foo()"),
    GNU("_ZTH3foo", "TLS init function for foo"),
    GNU("_ZTW3foo", "TLS wrapper function for foo"),
    GNU("_ZZ3foovE3bar", "foo()::bar"),
    GNU("_ZZ3foovE3bar_2", "foo()::bar"),
    GNU("_ZZ3foovE3bar__12_", "foo()::bar"),
    GNU("_ZZ3fooIJicEEvDpRKT_E1x", "foo<int, char>(int const&, char const&)::x"),
    GNU("_ZZ3foovENKUliE_clEi", "foo()::{lambda(int)#1}::operator()(int) const"),
    GNU("_Z3fooUt_", "foo({unnamed type#1})"),
    GNU("_Z3fooUt0_", "foo({unnamed type#2})"),
    GNU("CXX$_Z3foov", "foo()"),
    GNU("__Z3foov", "foo()"),
    {"__Z3foov", "foo()", XXDEMANGLE_MODE_GCC_MAC},
    {"_Z3fooi@4", "__stdcall foo(int)", XXDEMANGLE_MODE_GCC_WIN},
    {"_Z1fi@4.cold", "__stdcall f(int) [clone .cold]", XXDEMANGLE_MODE_GCC_WIN},
    {"@_Z3fooi@4", "__fastcall foo(int)", XXDEMANGLE_MODE_GCC_WIN},
    {"@_Z3fooi", "__fastcall foo(int)", XXDEMANGLE_MODE_GCC_WIN},
    {"_Z3foov", "foo()", XXDEMANGLE_MODE_BORLAND64},
    {"_Z1fi.cold", "f(int) [clone .cold]", XXDEMANGLE_MODE_BORLAND64},
    {"_Z1fi.cold", "f(int) [clone .cold]", XXDEMANGLE_MODE_JAVA},
    {"_ZN4java4lang6String6lengthEv", "java.lang.String.length()", XXDEMANGLE_MODE_JAVA},
    {"_Z3fooP6JArrayIiE", "foo(int[])", XXDEMANGLE_MODE_JAVA},
    {"_Z3fooP6JArrayIP6JArrayIiEE", "foo(int[][])", XXDEMANGLE_MODE_JAVA},
    {"nativeGreater(J[J[JJ)V", "void nativeGreater (long, long[], long[], long)", XXDEMANGLE_MODE_JAVA},
    {"nLoadSO(ZILjava/lang/String;)Z", "boolean nLoadSO (boolean, int, java.lang.String)", XXDEMANGLE_MODE_JAVA},
    {"arrays([[I[[Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Class;",
        "java.lang.Class arrays (int[][], java.lang.String[][], java.lang.Object[])", XXDEMANGLE_MODE_JAVA}
};

static const char *const invalid[] = {
    "_Z1fDF_", "_Z1fDF16", "_Z1fDF32b", "_Z1fDF16bS_", "_Z1fDF99999999999999999_",
    "plain_symbol", "_Z", "_Z0", "_Z99999999999999999999foo", "_Z3foovgarbage",
    "_Z3fooS_", "_Z3fooS9_", "_Z3fooT_", "_Z3fooP", "_Z3fooPA3i",
    "_ZN3Foo3barv", "_ZN3FooC0Ev", "_ZN3FooD3Ev", "_Z3foovi",
    "_ZN3FooC6Ev", "_ZN3FooD6Ev", "_ZN3FooC9Ev", "_ZN3FooD9Ev",
    "_ZC5v", "_ZD5v", "_ZNC5Ev", "_ZND5Ev",
    "_ZN3VecIiEC5", "_ZN3VecIiED5", "_ZN3VecIiEC5v", "_ZN3VecIiED5v",
    "_ZN3VecIiEC5Evjunk", "_ZN3VecIiED5Evjunk", "_ZN3VecIiEC5Evi", "_ZN3VecIiED5Evi",
    "_Z3fooiv", "_Z3foozi", "_Z3foozz", "_Z1fPFvziE", "_Z1fPFvviE",
    "_Z3fooBIiEvT_", "_Z3fooB5cxx11Ii", "_Z3fooB5cxx11B99xIiEvT_",
    "_Z3fooIiEvT9_", "_Z3fooILb2EEvv", "_Z3fooILd0000000000000000EEvv",
    "_Z3fooIXplLi1ELi2EEEvv", "_ZZ3foovE3bar__12", "_ZThn8N3Foo3barEv",
    "_Z3fooPFid", "_Z3fooPDo", "_Z3fooPDoi", "_Z3fooB999x", "_Z3foov@4", "CXX$plain",
    "_ZNSt2147483648ios_base4InitD1Ev",
    "_ZL", "_ZLL1fi", "_ZL0", "_ZL3fo", "_ZN1NLEi", "_ZN1NL1fi",
    "_ZLSt1fi", "_ZNLSt1fEv", "_ZN1NLSt1fEv", "_ZL1fS_",
    "_ZGVZN1NL1fEiE", "_ZL1fB999x", "_ZL99999999999999999999f"
};

static const char *const invalid_java[] = {
    "broken(V)V", "broken()Vx", "broken(Ljava/lang/String)V",
    "broken(Ljava.lang.String;)V", "broken([V)V", "broken(L;)V"
};

static int check(const char *symbol, const char *expected, xxdemangle_mode mode, xxdemangle_status wanted)
{
    char *text = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &text);
    int failed = status != wanted || !text || strcmp(text, expected);
    if (failed) fprintf(stderr, "%s: status %d, got '%s', expected '%s'\n", symbol,
        (int)status, text ? text : "(null)", expected);
    xxdemangle_free(text);
    return failed;
}

int main(void)
{
    size_t i;
    int failures = 0;
    char deeply_nested[1024];
    for (i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i)
        failures += check(valid[i].symbol, valid[i].expected, valid[i].mode, XXDEMANGLE_STATUS_OK);
    for (i = 0; i < sizeof(clone_cases) / sizeof(clone_cases[0]); ++i) {
        failures += check(clone_cases[i].symbol, clone_cases[i].text, clone_cases[i].mode, XXDEMANGLE_STATUS_OK);
        failures += check(clone_cases[i].symbol, clone_cases[i].text, XXDEMANGLE_MODE_AUTO, XXDEMANGLE_STATUS_OK);
    }
    for (i = 0; i < sizeof(invalid_clone_cases) / sizeof(invalid_clone_cases[0]); ++i) {
        failures += check(invalid_clone_cases[i], invalid_clone_cases[i], XXDEMANGLE_MODE_GNU_V3, XXDEMANGLE_STATUS_UNRECOGNIZED);
        failures += check(invalid_clone_cases[i], invalid_clone_cases[i], XXDEMANGLE_MODE_AUTO, XXDEMANGLE_STATUS_UNRECOGNIZED);
    }
    for (i = 0; i < sizeof(namespace_cases) / sizeof(namespace_cases[0]); ++i) {
        char expected[128];
        snprintf(expected, sizeof(expected), "%s::f()", namespace_cases[i].scope);
        failures += check(namespace_cases[i].symbol, expected, XXDEMANGLE_MODE_GNU_V3, XXDEMANGLE_STATUS_OK);
        failures += check(namespace_cases[i].symbol, expected, XXDEMANGLE_MODE_AUTO, XXDEMANGLE_STATUS_OK);
    }
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
        failures += check(invalid[i], invalid[i], XXDEMANGLE_MODE_GNU_V3, XXDEMANGLE_STATUS_UNRECOGNIZED);
    for (i = 0; i < sizeof(invalid_java) / sizeof(invalid_java[0]); ++i)
        failures += check(invalid_java[i], invalid_java[i], XXDEMANGLE_MODE_JAVA, XXDEMANGLE_STATUS_UNRECOGNIZED);
    memcpy(deeply_nested, "_Z3foo", 6);
    memset(deeply_nested + 6, 'P', sizeof(deeply_nested) - 8);
    deeply_nested[sizeof(deeply_nested) - 2] = 'i';
    deeply_nested[sizeof(deeply_nested) - 1] = 0;
    failures += check(deeply_nested, deeply_nested, XXDEMANGLE_MODE_GNU_V3, XXDEMANGLE_STATUS_UNRECOGNIZED);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
