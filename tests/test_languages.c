/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct language_case {
    xxdemangle_mode mode;
    const char *symbol;
    const char *expected;
} language_case;

static int check(const language_case *c)
{
    char *actual = NULL;
    xxdemangle_status status = xxdemangle_alloc(c->symbol, c->mode, &actual);
    xxdemangle_status expected_status = c->expected ? XXDEMANGLE_STATUS_OK : XXDEMANGLE_STATUS_UNRECOGNIZED;
    const char *expected = c->expected ? c->expected : c->symbol;
    int ok = status == expected_status && actual && !strcmp(actual, expected);
    if (!ok) fprintf(stderr, "%s: expected [%s] (%d), got [%s] (%d)\n", c->symbol, expected, (int)expected_status, actual ? actual : "NULL", (int)status);
    xxdemangle_free(actual);
    return ok;
}

int main(void)
{
    static const language_case cases[] = {
        {XXDEMANGLE_MODE_RUST, "_ZN4test4main17h0123456789abcdefE", "test::main"},
        {XXDEMANGLE_MODE_RUST, "__ZN4test4main17h0123456789abcdefE", "test::main"},
        {XXDEMANGLE_MODE_RUST, "_ZN4test4main17h0123456789abcdefE.llvm.1234ABCD", "test::main"},
        {XXDEMANGLE_MODE_AUTO, "_ZN4test4main17h0123456789abcdefE.0", "test::main.0"},
        {XXDEMANGLE_MODE_RUST, "_ZN8test..io4main17h0123456789abcdefE.0", "test::io::main.0"},
        {XXDEMANGLE_MODE_RUST, "_ZN4test4main17h0123456789abcdefE.", NULL},
        {XXDEMANGLE_MODE_RUST, "_ZN4test4main17h0123456789abcdefEv", NULL},
        {XXDEMANGLE_MODE_RUST, "_ZN4test11_$LT$u8$GT$17h0123456789abcdefE", "test::<u8>"},
        {XXDEMANGLE_MODE_AUTO, "_ZN4test10_$LT$_$GT$17h0123456789abcdefE", "test::<_>"},
        {XXDEMANGLE_MODE_RUST, "_ZN4test8a..b$C$c17h0123456789abcdefE", "test::a::b,c"},
        {XXDEMANGLE_MODE_RUST, "_ZN4test6$u20$x17h0123456789abcdefE", "test:: x"},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test4main", "test::main"},
        {XXDEMANGLE_MODE_RUST, "__RNvC4test4main", "test::main"},
        {XXDEMANGLE_MODE_AUTO, "RNvC4test4main", "test::main"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooiE", "test::foo::<isize>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooRlE", "test::foo::<&i32>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooAhj5_E", "test::foo::<[u8; 5]>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooTlmEE", "test::foo::<(i32, u32)>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooKj2a_E", "test::foo::<42>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooFllEuE", "test::foo::<fn(i32, i32)>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooFG_RL0_lEuE", "test::foo::<for<'a> fn(&'a i32)>"},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooB2_E", "test::foo::<test>"},
        {XXDEMANGLE_MODE_RUST, "_RNCNvC4test4main0", "test::main::{closure#0}"},
        {XXDEMANGLE_MODE_RUST, "_RNvMC4testl3foo", "<i32>::foo"},
        {XXDEMANGLE_MODE_RUST, "_RCu9bcher_kva", "b\xc3\xbc" "cher"},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test4mainC3abc", "test::main"},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test4main.0", "test::main.0"},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test4main.llvm.1234ABCD", "test::main"},
        {XXDEMANGLE_MODE_RUST, "_RIC0Ke616263_E", "::<{*\"abc\"}>"},
        {XXDEMANGLE_MODE_RUST, "_RMC0WmRm1_m9_", "<u32 is 1..=9>"},
        {XXDEMANGLE_MODE_RUST, "_RMNvCsiksvdpJ6Jnj_14splat_mangling4mainINtB0_4TypeFwThmEEuE",
         "<splat_mangling::main::Type<fn(#[splat] (u8, u32))>>"},
        {XXDEMANGLE_MODE_RUST, "_ZN4test4mainE", NULL},
        {XXDEMANGLE_MODE_RUST, "_ZN4test4main17h0123456789abcdegE", NULL},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test99main", NULL},
        {XXDEMANGLE_MODE_RUST, "_RINvC4test3fooBz_E", NULL},
        {XXDEMANGLE_MODE_RUST, "_RNvC4test4main!", NULL},
        {XXDEMANGLE_MODE_RUST, "_RCu99bcher_kva", NULL},
        {XXDEMANGLE_MODE_DLANG, "_Dmain", "D main"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFiZi", "test.foo(int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFZv", "test.foo()"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFNaNbNiKiZAa", "test.foo(ref int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFAaG4iHAaiZb", "test.foo(char[], int[4], int[char[]])"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFDFZiZv", "test.foo(int delegate())"},
        {XXDEMANGLE_MODE_DLANG, "_D4test__T3fooTiZFiZi", "test.foo!(int)(int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test10__T3fooTiZFiZi", "test.foo!(int)(int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test__T3fooVii42ZFiZi", "test.foo!(42)(int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test__T3fooVbi1ZFZv", "test.foo!(true)()"},
        {XXDEMANGLE_MODE_DLANG, "_D4test__T3fooVAaa2_6162ZFZv", "test.foo!(\"ab\")()"},
        {XXDEMANGLE_MODE_DLANG, "_D4test__T3fooVAaa2_61ZFZv", NULL},
        {XXDEMANGLE_MODE_DLANG, "_D4test3Foo6__ctorMFZv", "test.Foo.this()"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3Foo6__vtblZ", "vtable for test.Foo"},
        {XXDEMANGLE_MODE_DLANG, "_D3fooQeFZv", "foo.foo()"},
        {XXDEMANGLE_MODE_DLANG, "_D3foo1fFiQbZv", "foo.f(int, int)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFxiOyiZi", "test.foo(const(int), shared(immutable(int)))"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFAaYv", "test.foo(char[], ...)"},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFiZiJUNK", NULL},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooF", NULL},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFGiZv", NULL},
        {XXDEMANGLE_MODE_DLANG, "_D99999999999999999999999999x", NULL},
        {XXDEMANGLE_MODE_DLANG, "_D4test3fooFQzZv", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyF", "main.foo() -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "_$s4main3fooyyF", "main.foo() -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "$S4main3fooyyF", "main.foo() -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyS2iF", "main.foo(Swift.Int) -> Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3foo1xS2iF", "main.foo(x: Swift.Int) -> Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyYaKF", "main.foo() async throws -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyxxlF", "main.foo<A>(A) -> A"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3foo1xSays5Int32VGF", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooV", "main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooCMa", "type metadata accessor for main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooVMn", "nominal type descriptor for main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooVWV", "value witness table for main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooCfd", "main.Foo.deinit"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooCfD", "main.Foo.__deallocating_deinit"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooCACycfC", "main.Foo.__allocating_init() -> main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooC1xACSi_tcfC", "main.Foo.__allocating_init(x: Swift.Int) -> main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main5valueSivg", "main.value.getter : Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main5valueSivp", "main.value : Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main5valueSivpZ", "static main.value : Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyFTo", "@objc main.foo() -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyFTj", "dispatch thunk of main.foo() -> ()"},
        {XXDEMANGLE_MODE_SWIFT, "$sSaySiGD", "[Swift.Int]"},
        {XXDEMANGLE_MODE_SWIFT, "$sSDySSSiGD", "[Swift.String : Swift.Int]"},
        {XXDEMANGLE_MODE_SWIFT, "$sSiSgD", "Swift.Int?"},
        {XXDEMANGLE_MODE_SWIFT, "$sSi_SStD", "(Swift.Int, Swift.String)"},
        {XXDEMANGLE_MODE_SWIFT, "$sSiSicD", "(Swift.Int) -> Swift.Int"},
        {XXDEMANGLE_MODE_SWIFT, "$sSiSicSgD", "((Swift.Int) -> Swift.Int)?"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooV3barACvg", "main.Foo.bar.getter : main.Foo"},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3FooVmD", "main.Foo.Type"},
        {XXDEMANGLE_MODE_SWIFT, "_TtCs12_SwiftObject", "Swift._SwiftObject"},
        {XXDEMANGLE_MODE_AUTO, "_TtCs7_NSZone", "Swift._NSZone"},
        {XXDEMANGLE_MODE_SWIFT,
         "_$s13PasswordCheck11ContentViewV4bodyQrvg7SwiftUI05TupleD0VyAE0D0PAEE7paddingyQrAE4EdgeO3SetV_"
         "12CoreGraphics7CGFloatVSgtFQOyAE4TextV_Qo__AiEEAJyQrAN_ARtFQOyAiEE14textFieldStyleyQrqd__AE0oqR0"
         "Rd__lFQOyAE06SecureQ0VyATG_AE013RoundedBorderoqR0VQo__Qo_AiEE5alert11isPresented7contentQrAE7Binding"
         "VySbG_AE5AlertVyXEtFQOyAE6ButtonVyAiEE12cornerRadius_11antialiasedQrAQ_SbtFQOyAiEE15foregroundColoryQr"
         "AE5ColorVSgFQOyAiEE10background_20ignoresSafeAreaEdgesQrqd___ANtAE05ShapeR0Rd__lFQOyAU_A17_Qo__Qo__"
         "Qo_G_Qo_tGyXEfU_yycfU_",
         "closure #1 () -> () in closure #1 () -> SwiftUI.TupleView<(<<opaque return type of (extension in "
         "SwiftUI):SwiftUI.View.padding(SwiftUI.Edge.Set, CoreGraphics.CGFloat?) -> some>>.0, <<opaque return "
         "type of (extension in SwiftUI):SwiftUI.View.padding(SwiftUI.Edge.Set, CoreGraphics.CGFloat?) -> "
         "some>>.0, <<opaque return type of (extension in SwiftUI):SwiftUI.View.alert(isPresented: "
         "SwiftUI.Binding<Swift.Bool>, content: () -> SwiftUI.Alert) -> some>>.0)> in "
         "PasswordCheck.ContentView.body.getter : some"},
        {XXDEMANGLE_MODE_SWIFT, "_$s10HomeWallet0A13DeeplinkModelV10launchIDFASSSgvM",
         "HomeWallet.HomeDeeplinkModel.launchIDFA.modify : Swift.String?"},
        {XXDEMANGLE_MODE_SWIFT, "_$s10HomeWallet0A12FileProviderC013getContentsOfC04with4type10Foundation4DataVSgSS_SStF",
         "HomeWallet.HomeFileProvider.getContentsOfFile(with: Swift.String, type: Swift.String) -> Foundation.Data?"},
        {XXDEMANGLE_MODE_SWIFT, "_$s10HomeWallet0A13DeeplinkModelV6pageIdSSSgvpfi",
         "variable initialization expression of HomeWallet.HomeDeeplinkModel.pageId : Swift.String?"},
        {XXDEMANGLE_MODE_SWIFT, "_$s10CartFacade0aB13ModalItemViewC14moreItemsLabelSo7UILabelCSgvgTq",
         "method descriptor for CartFacade.CartFacadeModalItemView.moreItemsLabel.getter : __C.UILabel?"},
        {XXDEMANGLE_MODE_SWIFT, "$s9CryptoKit4P384O12KeyAgreementO07PrivateD0V20compactRepresentableAGSb_tcfC",
         "CryptoKit.P384.KeyAgreement.PrivateKey.init(compactRepresentable: Swift.Bool) -> CryptoKit.P384.KeyAgreement.PrivateKey"},
        {XXDEMANGLE_MODE_SWIFT,
         "s16IOSSecuritySuiteAAC16amIRuntimeHooked13dyldAllowList14detectionClass8selector02isJ6MethodSbSaySSG_"
         "yXlXp10ObjectiveC8SelectorVSbtFZ",
         "static IOSSecuritySuite.IOSSecuritySuite.amIRuntimeHooked(dyldAllowList: [Swift.String], detectionClass: "
         "AnyObject.Type, selector: ObjectiveC.Selector, isClassMethod: Swift.Bool) -> Swift.Bool"},
        {XXDEMANGLE_MODE_SWIFT, "s16IOSSecuritySuite11FailedCheckO30restrictedDirectoriesWriteableyA2CmFWC",
         "enum case for IOSSecuritySuite.FailedCheck.restrictedDirectoriesWriteable(IOSSecuritySuite.FailedCheck.Type) "
         "-> IOSSecuritySuite.FailedCheck"},
        {XXDEMANGLE_MODE_SWIFT, "s16IOSSecuritySuiteAAC14denySymbolHook_2at10imageSlideySS_SPySo11mach_headerVGSitFZ",
         "static IOSSecuritySuite.IOSSecuritySuite.denySymbolHook(_: Swift.String, at: Swift.UnsafePointer<__C.mach_header>, imageSlide: Swift.Int) -> ()"},
        {XXDEMANGLE_MODE_OBJC, "_OBJC_CLASS_$_Widget", "class Widget"},
        {XXDEMANGLE_MODE_OBJC, "-[Widget setValue:]", "public int Widget::setValue(int)"},
        {XXDEMANGLE_MODE_PASCAL, "EXAMPLE$_$SUMOFSQUARES$LONGINT$$LONGINT",
         "unit example sumofsquares(longint)longint"},
        {XXDEMANGLE_MODE_PASCAL, "EXAMPLE_$$_RESET", "unit example reset()"},
        {XXDEMANGLE_MODE_AUTO, "EXAMPLE$_$RESET", "unit example reset()"},
        {XXDEMANGLE_MODE_PASCAL, "EXAMPLE_$$_VALUE$$LONGINT", "unit example value()longint"},
        {XXDEMANGLE_MODE_PASCAL, "EXAMPLE_$$_", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3foo", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyFJUNK", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$s4main3fooyyFuu", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$sSiS999999999iD", NULL},
        {XXDEMANGLE_MODE_SWIFT, "$sA999999999AD", NULL},
        {XXDEMANGLE_MODE_SWIFT, "_T4main3foo", NULL}
    };
    size_t i;
    int ok = 1;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) if (!check(&cases[i])) ok = 0;
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
