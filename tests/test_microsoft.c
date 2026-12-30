/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void check(const char *symbol, xxdemangle_mode mode, const char *expected) {
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (status != XXDEMANGLE_STATUS_OK || !result || strcmp(result, expected)) {
        fprintf(stderr, "%s: got %s (%s), expected %s\n", symbol, result ? result : "NULL",
                xxdemangle_status_name(status), expected);
        ++failures;
    }
    xxdemangle_free(result);
}
static void raw(const char *symbol, xxdemangle_mode mode) {
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (status != XXDEMANGLE_STATUS_UNRECOGNIZED || !result || strcmp(result, symbol)) {
        fprintf(stderr, "Failed raw fallback: %s (%s)\n", symbol, result ? result : "NULL");
        ++failures;
    }
    xxdemangle_free(result);
}
int main(void) {
    check("?foo@@YAHH@Z", XXDEMANGLE_MODE_MSVC, "int __cdecl foo(int)");
    check("?foo@@YAHH@Z", XXDEMANGLE_MODE_MSVC64, "int __fastcall foo(int)");
    check("?foo@@YAHH@Z", XXDEMANGLE_MODE_MSVCARM32, "int __cdecl foo(int)");
    check("?foo@@YAHH@Z", XXDEMANGLE_MODE_MSVCARM64, "int __cdecl foo(int)");
    check("?func3@@YGHH@Z", XXDEMANGLE_MODE_MSVC32, "int __stdcall func3(int)");
    check("?func2@@YIHH@Z", XXDEMANGLE_MODE_MSVC32, "int __fastcall func2(int)");
    check("?bar@ns@@YAXPEBD@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl ns::bar(char const *)");
    check("??0class1@@AAE@H@Z", XXDEMANGLE_MODE_MSVC32, "private: __thiscall class1::class1(int)");
    check("??1class1@@AAE@XZ", XXDEMANGLE_MODE_MSVC32, "private: __thiscall class1::~class1(void)");
    check("??0class1@@QEAA@AEBV0@@Z", XXDEMANGLE_MODE_MSVC64,
          "public: __fastcall class1::class1(class class1 const &)");
    check("??Hclass1@@AAE?AV0@ABV0@@Z", XXDEMANGLE_MODE_MSVC32,
          "private: class class1 __thiscall class1::operator+(class class1 const "
          "&)");
    check("?size@Box@@QBEHXZ", XXDEMANGLE_MODE_MSVC32, "public: int __thiscall Box::size(void) const");
    check("?Magic@?A0xDD97941@__sancov@@3_KB", XXDEMANGLE_MODE_AUTO,
          "unsigned __int64 const __sancov::`anonymous namespace'::Magic");
    check("??R<lambda_1>@?1??g@@YAHXZ@QEBA@XZ", XXDEMANGLE_MODE_AUTO,
          "public: __cdecl `int __cdecl g(void)'::`2'::<lambda_1>::operator()(void) const");
    check("?Magic@?A0xdaDAb7@@3HB", XXDEMANGLE_MODE_MSVC, "int const `anonymous namespace'::Magic");
    check("?Magic@?A0xdadab7@@3HB", XXDEMANGLE_MODE_MSVC, "int const `anonymous namespace'::Magic");
    check("??R<lambda_27>@?0??h@@YAXXZ@QAE@H@Z", XXDEMANGLE_MODE_MSVC32,
          "public: __thiscall `void __cdecl h(void)'::`1'::<lambda_27>::operator()(int)");
    check("??R<lambda_1>@?1??g@@YAHXZ@QEBAHXZ", XXDEMANGLE_MODE_MSVC,
          "public: int __cdecl `int __cdecl g(void)'::`2'::<lambda_1>::operator()(void) const");
    check("??RFunctor@@QEBAHXZ", XXDEMANGLE_MODE_MSVC, "public: int __cdecl Functor::operator()(void) const");
    raw("?Magic@?A0x@@3HB", XXDEMANGLE_MODE_MSVC);
    raw("?Magic@?A0xAbG@@3HB", XXDEMANGLE_MODE_MSVC);
    raw("?f@Functor@@QEBA@XZ", XXDEMANGLE_MODE_MSVC);
    raw("??R<lambda_1>@?1??g@@YAHXZ@QEBA@X", XXDEMANGLE_MODE_MSVC);
    check("??BThing@@QAEHXZ", XXDEMANGLE_MODE_MSVC32, "public: __thiscall Thing::operator int(void)");
    check("?ReadData@?$class3@H$01@@QAEXXZ", XXDEMANGLE_MODE_MSVC32,
          "public: void __thiscall class3<int, 2>::ReadData(void)");
    check("?ReadData@?$class4@H$0?CHAP@@@QAEXXZ", XXDEMANGLE_MODE_MSVC32,
          "public: void __thiscall class4<int, -9999>::ReadData(void)");
    check("?value@ns@@3HA", XXDEMANGLE_MODE_MSVC, "int ns::value");
    check("?value@class1@@0HA", XXDEMANGLE_MODE_MSVC, "private: static int class1::value");
    check("?p@@3PEAHEA", XXDEMANGLE_MODE_MSVC64, "int *p");
    check("?f@@YAXPEBQEAHPECREAHPEDSEAH@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl f(int * const *, int * volatile *, int * const volatile *)");
    check("?f@@YAXAEBQEAH0@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int * const &, int * const &)");
    check("?f@@YAXPAH0@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int *, int *)");
    check("?f@@YAXPAHPAHPAD1@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int *, int *, char *, int *)");
    check("??0?$tuple@$$V@std@@QEAA@AEBV01@@Z", XXDEMANGLE_MODE_AUTO,
          "public: __cdecl std::tuple<>::tuple<>(class std::tuple<> const &)");
    check("??1?$U@$$BY0A@D@@QEAA@XZ", XXDEMANGLE_MODE_AUTO,
          "public: __cdecl U<char [0]>::~U<char [0]>(void)");
    check("??$f@$$V@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<>(void)");
    check("??$f@H$$VD@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<int, char>(void)");
    check("??$f@H$$$VD@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<int, char>(void)");
    check("??$f@H$SD@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<int, char>(void)");
    check("??$f@H$$ZD@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<int, char>(void)");
    check("??$f@$$BY1A@2D@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<char [0][3]>(void)");
    check("??$f@$$BY02H@@YAXXZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f<int [3]>(void)");
    raw("??$f@$$V", XXDEMANGLE_MODE_MSVC);
    raw("??$f@$$B@@YAXXZ", XXDEMANGLE_MODE_MSVC);
    raw("??$f@$$BY0A@@@YAXXZ", XXDEMANGLE_MODE_MSVC);
    raw("??$f@$$BYA@D@@YAXXZ", XXDEMANGLE_MODE_MSVC);
    check("??0?$Box@H@@QAE@XZ", XXDEMANGLE_MODE_MSVC32, "public: __thiscall Box<int>::Box(void)");
    check("?f@@YAXP6AHH@Z@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int (__cdecl *)(int))");
    /* C++17 function types: clang++ --target=x86_64-pc-windows-msvc. */
    check("?q@@YAXP6AXH@_E@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl q(void (__cdecl *)(int) noexcept)");
    check("?q@@YAXP6AXH@_E@Z", XXDEMANGLE_MODE_AUTO, "void __cdecl q(void (__cdecl *)(int) noexcept)");
    check("?q@@YAXP6AXH@_E@Z", XXDEMANGLE_MODE_MSVC64, "void __fastcall q(void (__fastcall *)(int) noexcept)");
    check("?throwing@@YAXP6AXH@Z@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl throwing(void (__cdecl *)(int))");
    check("?empty@@YAXP6AXX_E@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl empty(void (__cdecl *)(void) noexcept)");
    check("?variadic@@YAXP6AXHZ_E@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl variadic(void (__cdecl *)(int, ...) noexcept)");
    check("?member@@YAXP8A@@EGBAXH@_E@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl member(void (__cdecl A::*)(int) const & noexcept)");
    check("?reference@@YAXA6AXH@_E@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl reference(void (__cdecl &)(int) noexcept)");
    check("?repeated@@YAXP6AXH@_E0@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl repeated(void (__cdecl *)(int) noexcept, void (__cdecl *)(int) noexcept)");
    check("?mixed@@YAXP6AXH@ZP6AXH@_E@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl mixed(void (__cdecl *)(int), void (__cdecl *)(int) noexcept)");
    check("?f@@YAXPAY02H@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int (*)[3])");
    check("?f@@YAX$$QAH@Z", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int &&)");
    check("??$invoke@P6AXPEAX@ZAEAPEAX@wistd@@YAX$$QEAP6AXPEAX@ZAEAPEAX@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl wistd::invoke<void (__cdecl *)(void *), void *&>(void (__cdecl *&&)(void *), void *&)");
    check("??$invoke@P6AXPEAX@ZAEAPEAX@wistd@@YAX$$REAP6AXPEAX@ZAEAPEAX@Z", XXDEMANGLE_MODE_MSVC,
          "void __cdecl wistd::invoke<void (__cdecl *)(void *), void *&>(void (__cdecl *&& volatile)(void *), void *&)");
    check("?f@@YAXHZZ", XXDEMANGLE_MODE_MSVC, "void __cdecl f(int, ...)");
    check("??$MyTemplateFunction@VClass1@@@Class1@@QAEXPAV0@@Z", XXDEMANGLE_MODE_MSVC,
          "public: void __thiscall Class1::MyTemplateFunction<class Class1>(class Class1 *)");
    check("?Delegate@Platform@@YAPE$AAVString@Platform@@_NPE$AAVObject@3@@Z", XXDEMANGLE_MODE_MSVC,
          "class Platform::String ^__cdecl Platform::Delegate(bool, class Platform::Object ^)");
    check("?Delegate@Platform@@YAPEAVString@Platform@@_NPEAVObject@3@@Z", XXDEMANGLE_MODE_MSVC,
          "class Platform::String *__cdecl Platform::Delegate(bool, class Object::Object *)");
    check("??_7class1@@6B@", XXDEMANGLE_MODE_MSVC, "const class1::`vftable'");
    check("??_8class1@@7B@", XXDEMANGLE_MODE_MSVC, "const class1::`vbtable'");
    check("??_R0?AVThing@@@8", XXDEMANGLE_MODE_MSVC,
          "class Thing `RTTI Type Descriptor'");
    check("??__Ecin@std@@YAXXZ", XXDEMANGLE_MODE_AUTO,
          "void __cdecl std::`dynamic initializer for 'cin''(void)");
    check("??__Fcin@std@@YAXXZ", XXDEMANGLE_MODE_AUTO,
          "void __cdecl std::`dynamic atexit destructor for 'cin''(void)");
    check("??_R1A@?0A@EA@bad_cast@std@@8", XXDEMANGLE_MODE_AUTO,
          "std::bad_cast::`RTTI Base Class Descriptor at (0,-1,0,64)'");
    check("??_R2bad_cast@std@@8", XXDEMANGLE_MODE_AUTO,
          "std::bad_cast::`RTTI Base Class Array'");
    check("??_R3bad_cast@std@@8", XXDEMANGLE_MODE_AUTO,
          "std::bad_cast::`RTTI Class Hierarchy Descriptor'");
    check("??_R4bad_cast@std@@6B@", XXDEMANGLE_MODE_AUTO,
          "const std::bad_cast::`RTTI Complete Object Locator'");
    check("??_FA@@QEAAXXZ", XXDEMANGLE_MODE_AUTO,
          "public: void __cdecl A::`default constructor closure'(void)");
    check("??_DA@@QEAAXXZ", XXDEMANGLE_MODE_AUTO,
          "public: void __cdecl A::`vbase destructor'(void)");
    check("??__Ex@@YAXXZ", XXDEMANGLE_MODE_MSVC,
          "void __cdecl `dynamic initializer for 'x''(void)");
    check("??__E?a@A@ns@@2UWidget@2@A@@YAXXZ", XXDEMANGLE_MODE_MSVC,
          "void __cdecl `dynamic initializer for 'public: static struct ns::Widget ns::A::a''(void)");
    check("??__F?a@A@ns@@2UWidget@2@A@@YAXXZ", XXDEMANGLE_MODE_MSVC,
          "void __cdecl `dynamic atexit destructor for 'public: static struct ns::Widget ns::A::a''(void)");
    check("??_R1C@?2A@BA@Thing@@8", XXDEMANGLE_MODE_MSVC,
          "Thing::`RTTI Base Class Descriptor at (2,-3,0,16)'");
    check("??_R1A@PPPPPPPP@A@EA@Thing@@8", XXDEMANGLE_MODE_MSVC,
          "Thing::`RTTI Base Class Descriptor at (0,-1,0,64)'");
    check("??_R4C@@6BBase@@@", XXDEMANGLE_MODE_MSVC,
          "const C::`RTTI Complete Object Locator'{for `Base'}");
    check("??_OA@@QEAAXXZ", XXDEMANGLE_MODE_MSVC, "public: void __cdecl A::`copy constructor closure'(void)");
    check("??_TA@@QEAAXXZ", XXDEMANGLE_MODE_MSVC, "public: void __cdecl A::`local vftable constructor closure'(void)");
    raw("??__E@@YAXXZ", XXDEMANGLE_MODE_MSVC);
    raw("??__F?x@@3HA@YAXXZ", XXDEMANGLE_MODE_MSVC);
    raw("??_R1A@?0A@Thing@@8", XXDEMANGLE_MODE_MSVC);
    raw("??_R1BAAAAAAAA@?0A@EA@Thing@@8", XXDEMANGLE_MODE_MSVC);
    raw("??_R2Thing@@", XXDEMANGLE_MODE_MSVC);
    raw("??_R3Thing@@8x", XXDEMANGLE_MODE_MSVC);
    raw("??_R4Thing@@6", XXDEMANGLE_MODE_MSVC);
    check("?__abi_Release@?QObject@Platform@@__CFEWiFiWCNComboActivationFactory@View@NetworkUX@@W7E$AAAKXZ",
          XXDEMANGLE_MODE_MSVC,
          "[thunk]:public: virtual unsigned long __cdecl NetworkUX::View::"
          "__CFEWiFiWCNComboActivationFactory::[Platform::Object]::__abi_Release`adjustor{8}'(void)");
    check(".?AV?$_CancellationTokenCallback@Vlambda_1@?1??_RegisterCancellation@_Task_impl_base@details@"
          "Concurrency@@QEAAXV?$weak_ptr@U_Task_impl_base@details@Concurrency@@@std@@@Z@@details@Concurrency@@",
          XXDEMANGLE_MODE_MSVC,
          "class Concurrency::details::_CancellationTokenCallback<class `public: void __cdecl Concurrency::details::"
          "_Task_impl_base::_RegisterCancellation(class std::weak_ptr<struct Concurrency::details::"
          "_Task_impl_base>)'::`2'::lambda_1>");
    check("?_tlgEvent@?M@??ReportStopActivity@?$ActivityBase@VNetworkFlyoutLogging@@$00$0A@$04$0A@"
          "U_TlgReflectorTag_Param0IsProviderType@@@wil@@AEAAXJ@Z@4Uunnamed-type-_tlgEvent@?M@??123@AEAAXJ@Z@B",
          XXDEMANGLE_MODE_MSVC,
          "struct `private: void __cdecl wil::ActivityBase<class NetworkFlyoutLogging, 1, 0, 5, 0, struct "
          "_TlgReflectorTag_Param0IsProviderType>::ReportStopActivity(long)'::`12'::unnamed-type-_tlgEvent const "
          "`private: void __cdecl wil::ActivityBase<class NetworkFlyoutLogging, 1, 0, 5, 0, struct "
          "_TlgReflectorTag_Param0IsProviderType>::ReportStopActivity(long)'::`12'::_tlgEvent");

    check("@XXFUNC1$qv", XXDEMANGLE_MODE_BORLAND32, "XXFUNC1()");
    check("@TYPE_UINT$qui", XXDEMANGLE_MODE_BORLAND32, "TYPE_UINT(unsigned int)");
    check("@qualify$qxiut1", XXDEMANGLE_MODE_BORLAND32, "qualify(int const, unsigned int const)");
    check("@TYPE_VARARGS$qve", XXDEMANGLE_MODE_BORLAND32, "TYPE_VARARGS(...)");
    check("@func2$qqri", XXDEMANGLE_MODE_BORLAND32, "__fastcall func2(int)");
    check("@func3$qqsi", XXDEMANGLE_MODE_BORLAND32, "__stdcall func3(int)");
    check("@class1@$bctr$qv", XXDEMANGLE_MODE_BORLAND32, "class1::class1()");
    check("@class1@$bdtr$qv", XXDEMANGLE_MODE_BORLAND32, "class1::~class1()");
    check("@%Box$i%@$bctr$qv", XXDEMANGLE_MODE_BORLAND32, "Box<int>::Box()");
    check("@class1@$badd$qrx6class1", XXDEMANGLE_MODE_BORLAND32, "class1::operator+(class1 const &)");
    check("@class1@func_repeat$qpiiit1oopo", XXDEMANGLE_MODE_BORLAND32,
          "class1::func_repeat(int *, int, int, int *, bool, bool, bool *)");
    check("@class1@func_names2a$qrx6class1t1t1r6class16class1p6class1t6", XXDEMANGLE_MODE_BORLAND32,
          "class1::func_names2a(class1 const &, class1 const &, class1 const &, "
          "class1 &, class1, class1 *, class1 *)");
    check("@ns1@ns2@value", XXDEMANGLE_MODE_BORLAND32, "ns1::ns2::value");
    check("@%class3$ii$i2$%@ReadData$qv", XXDEMANGLE_MODE_BORLAND32, "class3<int, 2>::ReadData()");
    check("@%class4$ii$i-9999$%@ReadData$qv", XXDEMANGLE_MODE_BORLAND32, "class4<int, -9999>::ReadData()");
    check("@tst_func1$qixpxa3$f", XXDEMANGLE_MODE_BORLAND32, "tst_func1(int, float const (* const)[3])");
    check("@WeirdFunction3_a$qpqv$pv", XXDEMANGLE_MODE_BORLAND32, "WeirdFunction3_a(void *(*)())");

    check("W?XXFUNC1$n()i", XXDEMANGLE_MODE_WATCOM, "int XXFUNC1()");
    check("W?func1$n(i)i", XXDEMANGLE_MODE_WATCOM, "int func1(int)");
    check("W?func1$n(v)i", XXDEMANGLE_MODE_WATCOM, "int func1(void)");
    check("W?func1$n(ie)i", XXDEMANGLE_MODE_WATCOM, "int func1(int, ...)");
    check("W?$ct:class1$n()_", XXDEMANGLE_MODE_WATCOM, "class1::class1()");
    check("W?$dt:class1$n()_", XXDEMANGLE_MODE_WATCOM, "class1::~class1()");
    check("W?$aa:class1$n(rnx$0$)$0$", XXDEMANGLE_MODE_WATCOM, "class1 class1::operator=(const class1 &)");
    check("W?ReadData$:class3$::1ni02zn()v", XXDEMANGLE_MODE_WATCOM, "void class3<int, 2>::ReadData()");
    check("W?ReadData$:class4$::1ni09ofyn()v", XXDEMANGLE_MODE_WATCOM, "void class4<int, -9999>::ReadData()");
    check("W?value1$:ns2$:ns1$na", XXDEMANGLE_MODE_WATCOM, "char ns1::ns2::value1");
    check("W?__value_1$n[][16]i", XXDEMANGLE_MODE_WATCOM, "int __value_1[][16]");
    check("W?WeirdFunction3_a$n(pn()pnv)v", XXDEMANGLE_MODE_WATCOM, "void WeirdFunction3_a(void *(*)())");
    check("W?ptr$pfni", XXDEMANGLE_MODE_WATCOM, "int __far *ptr");
    check("W?PM_POINTERCONST$n(xpni)v", XXDEMANGLE_MODE_WATCOM, "void PM_POINTERCONST(int * const)");
    check("W?PM_POINTERVOLATILE$n(ypni)v", XXDEMANGLE_MODE_WATCOM, "void PM_POINTERVOLATILE(int * volatile)");
    check("W?PM_POINTERCONSTVOLATILE$n(xypni)v", XXDEMANGLE_MODE_WATCOM,
          "void PM_POINTERCONSTVOLATILE(int * const volatile)");

    raw("?foo@@YAHH@Zjunk", XXDEMANGLE_MODE_MSVC);
    raw("?f@@YAXPAH9@Z", XXDEMANGLE_MODE_MSVC);
    raw("?f@@YAXP6AHH@Z", XXDEMANGLE_MODE_MSVC);
    raw("?q@@YAXP6AXH@_F@Z", XXDEMANGLE_MODE_MSVC);
    raw("?q@@YAXP6AXH@_@Z", XXDEMANGLE_MODE_MSVC);
    raw("?q@@YAXP6AXH@_E@", XXDEMANGLE_MODE_MSVC);
    raw("?q@@YAXP6AXH@_E@Zjunk", XXDEMANGLE_MODE_MSVC);
    raw("?f@@YAXPAY99H@Z", XXDEMANGLE_MODE_MSVC);
    raw("@bad$q!", XXDEMANGLE_MODE_BORLAND32);
    raw("@ns@value@", XXDEMANGLE_MODE_BORLAND32);
    raw("@bad$qug", XXDEMANGLE_MODE_BORLAND32);
    raw("@bad$qu6intbox", XXDEMANGLE_MODE_BORLAND32);
    raw("@bad$qpiit9", XXDEMANGLE_MODE_BORLAND32);
    raw("@bad$qpqv", XXDEMANGLE_MODE_BORLAND32);
    raw("W?func$n(i)iJUNK", XXDEMANGLE_MODE_WATCOM);
    raw("W?func$n(9)i", XXDEMANGLE_MODE_WATCOM);
    raw("W?func$n(iv)i", XXDEMANGLE_MODE_WATCOM);
    raw("W?$ctn()_", XXDEMANGLE_MODE_WATCOM);
    raw("W?bad$n[123i", XXDEMANGLE_MODE_WATCOM);
    {
        char deep[1024];
        unsigned i;
        strcpy(deep, "?f@@YAX");
        for (i = 0; i < 200; ++i)
            strcat(deep, "PA");
        strcat(deep, "H@Z");
        raw(deep, XXDEMANGLE_MODE_MSVC);
        strcpy(deep, "@f$q");
        for (i = 0; i < 200; ++i)
            strcat(deep, "p");
        strcat(deep, "i");
        raw(deep, XXDEMANGLE_MODE_BORLAND32);
        strcpy(deep, "W?f$n(");
        for (i = 0; i < 200; ++i)
            strcat(deep, "pn");
        strcat(deep, "i)v");
        raw(deep, XXDEMANGLE_MODE_WATCOM);
    }
    return failures ? 1 : 0;
}
