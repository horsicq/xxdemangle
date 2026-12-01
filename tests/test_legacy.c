/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void check(const char *symbol, xxdemangle_mode mode, const char *expected)
{
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (status != XXDEMANGLE_STATUS_OK || !result || strcmp(result, expected)) {
        fprintf(stderr, "%s: got %s (%s), expected %s\n", symbol, result ? result : "NULL",
            xxdemangle_status_name(status), expected); ++failures;
    }
    xxdemangle_free(result);
}
static void raw(const char *symbol, xxdemangle_mode mode)
{
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (status != XXDEMANGLE_STATUS_UNRECOGNIZED || !result || strcmp(result, symbol)) {
        fprintf(stderr, "Failed raw fallback: %s\n", symbol); ++failures;
    }
    xxdemangle_free(result);
}
int main(void)
{
    check("foo__Fi", XXDEMANGLE_MODE_GNU_V2, "foo(int)");
    check("foo__FPCi", XXDEMANGLE_MODE_GNU_V2, "foo(int const *)");
    check("foo__FUi", XXDEMANGLE_MODE_GNU_V2, "foo(unsigned int)");
    check("foo__FiT0", XXDEMANGLE_MODE_GNU_V2, "foo(int, int)");
    check("foo__FiT1", XXDEMANGLE_MODE_GNU_V2, "foo(int, int)");
    check("foo__FiN20", XXDEMANGLE_MODE_GNU_V2, "foo(int, int, int)");
    check("foo__C3BarFi", XXDEMANGLE_MODE_GNU_V2, "Bar::foo(int) const");
    check("foo__Q22ns3BarFv", XXDEMANGLE_MODE_GNU_V2, "ns::Bar::foo(void)");
    check("__3BarFv", XXDEMANGLE_MODE_GNU_V2, "Bar::Bar(void)");
    check("_$_3Bar", XXDEMANGLE_MODE_GNU_V2, "Bar::~Bar(void)");
    check("__pl__3BarFi", XXDEMANGLE_MODE_GNU_V2, "Bar::operator+(int)");
    check("__ct__3FooFv", XXDEMANGLE_MODE_GNU_V2, "Foo::Foo(void)");
    check("__dt__3FooFv", XXDEMANGLE_MODE_GNU_V2, "Foo::~Foo(void)");
    check("__ct__t3Box1ZQ22ns4ItemFv", XXDEMANGLE_MODE_GNU_V2, "Box<ns::Item>::Box(void)");
    check("__dt__Q22nbt3Box1ZQ22ns4ItemFv", XXDEMANGLE_MODE_GNU_V2, "nb::Box<ns::Item>::~Box(void)");
    check("Q2_1X1Y", XXDEMANGLE_MODE_GNU_V2, "X::Y");
    check("X__12T5__pt__3_1x", XXDEMANGLE_MODE_AUTO, "T5<x>::X");
    check("count__3Bar", XXDEMANGLE_MODE_GNU_V2, "Bar::count");
    check("bar__3Fooi", XXDEMANGLE_MODE_GNU_V2, "Foo::bar(int)");
    check("bar__3FooFv", XXDEMANGLE_MODE_GNU_V2, "Foo::bar(void)");
    check("__opPi__3BarFv", XXDEMANGLE_MODE_GNU_V2, "Bar::operator int *(void)");
    check("_GLOBAL_$I$foo", XXDEMANGLE_MODE_GNU_V2, "global constructors keyed to foo");
    check("_GLOBAL_.D.foo", XXDEMANGLE_MODE_GNU_V2, "global destructors keyed to foo");
    check("__vt_3Bar", XXDEMANGLE_MODE_GNU_V2, "Bar virtual table");
    check("__ti3Bar", XXDEMANGLE_MODE_GNU_V2, "Bar type_info node");
    check("_3Bar$count", XXDEMANGLE_MODE_GNU_V2, "Bar::count");
    check("foo__Ft3Vec1Zi", XXDEMANGLE_MODE_GNU_V2, "foo(Vec<int>)");
    check("__pl__F8IteratorXTi_l", XXDEMANGLE_MODE_GNU_V2, "operator+(Iterator<int>, long)");
    check("__dt__11T5__pt__2_iFv", XXDEMANGLE_MODE_AUTO, "T5<int>::~T5(void)");
    check("__ct__21T5__pt__11_PFiPPdPv_iFi", XXDEMANGLE_MODE_AUTO,
          "T5<int (*)(int, double * *, void *)>::T5(int)");
    check("foo__Xi", XXDEMANGLE_MODE_TRU64, "foo(int)");
    check("__1cDfoo6Fi_i_", XXDEMANGLE_MODE_SUN, "int foo(int)");
    check("__1cDfoo6F_v_", XXDEMANGLE_MODE_SUN, "void foo(void)");
    check("_ada_pkg__proc", XXDEMANGLE_MODE_GNAT, "pkg.proc");
    check("pkg__proc__2", XXDEMANGLE_MODE_GNAT, "pkg.proc");
    check("pkg__Oadd", XXDEMANGLE_MODE_GNAT, "pkg.\"+\"");
    check("pkg___elabb", XXDEMANGLE_MODE_GNAT, "pkg'Elab_Body");
    check("pkgSR", XXDEMANGLE_MODE_GNAT, "pkg'Read");
    check("camlModule__name_123", XXDEMANGLE_MODE_OCAML, "Module.name");
    check("camlModule__$2b_10", XXDEMANGLE_MODE_OCAML, "Module.+");
    check("GHCziBase_zp_closure", XXDEMANGLE_MODE_HASKELL, "GHC.Base_+_closure");
    check("Z3T", XXDEMANGLE_MODE_HASKELL, "(,,)");
    check("Z2H", XXDEMANGLE_MODE_HASKELL, "(#,#)");
    check("z1f600U", XXDEMANGLE_MODE_HASKELL, "\xf0\x9f\x98\x80");
    check("main\xc2\xb7" "main", XXDEMANGLE_MODE_GO, "main.main");
    check("pkg\xe2\x88\x95" "sub%2fname", XXDEMANGLE_MODE_GO, "pkg/sub/name");
    raw("foo__F!", XXDEMANGLE_MODE_GNU_V2);
    raw("foo__FiT9", XXDEMANGLE_MODE_GNU_V2);
    raw("foo__Fvi", XXDEMANGLE_MODE_GNU_V2);
    raw("foo__Fiv", XXDEMANGLE_MODE_GNU_V2);
    raw("__vt_3Barjunk", XXDEMANGLE_MODE_GNU_V2);
    /* Radare's IBM XL corpus requires this encoded non-symbol to be rejected. */
    raw("findBasename_28_char_20_const_2a__29_", XXDEMANGLE_MODE_GNU_V2);
    raw("__1cDfoo6FPi_i_", XXDEMANGLE_MODE_SUN);
    raw("__1cDfoo6Fvi_i_", XXDEMANGLE_MODE_SUN);
    raw("__1cDfoo6Fi_i_junk", XXDEMANGLE_MODE_SUN);
    raw("_ada_Pkg", XXDEMANGLE_MODE_GNAT);
    raw("camlFoo__$00", XXDEMANGLE_MODE_OCAML);
    raw("Z99999999999999999T", XXDEMANGLE_MODE_HASKELL);
    raw("z110000U", XXDEMANGLE_MODE_HASKELL);
    raw("z0d800U", XXDEMANGLE_MODE_HASKELL);
    raw("pkg%00name", XXDEMANGLE_MODE_GO);
    return failures ? 1 : 0;
}
