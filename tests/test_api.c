/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (0)

static void detection(const char *symbol, xxdemangle_mode mode)
{
    CHECK(xxdemangle_detect_mode(symbol) == mode);
}

int main(void)
{
    char buffer[128] = "untouched", overlap[128] = "_Z3foov";
    char *allocated = (char *)1, *long_symbol;
    size_t needed = 0;
    unsigned m;
    CHECK(!strcmp(xxdemangle_version(), "0.1.0"));
    CHECK(xxdemangle_demangle("_Z3foov", XXDEMANGLE_MODE_AUTO, NULL, 0, &needed) == XXDEMANGLE_STATUS_OK);
    CHECK(needed == sizeof("foo()"));
    CHECK(xxdemangle_demangle("_Z3foov", XXDEMANGLE_MODE_AUTO, buffer, 3, &needed) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL);
    CHECK(!strcmp(buffer, "untouched"));
    CHECK(needed == sizeof("foo()"));
    CHECK(xxdemangle_demangle(overlap, XXDEMANGLE_MODE_AUTO, overlap, sizeof(overlap), &needed) == XXDEMANGLE_STATUS_OK);
    CHECK(!strcmp(overlap, "foo()"));
    strcpy(overlap, "plain");
    CHECK(xxdemangle_demangle(overlap, XXDEMANGLE_MODE_AUTO, overlap + 1, 5, &needed) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL);
    CHECK(needed == sizeof("plain") && !strcmp(overlap, "plain"));
    CHECK(xxdemangle_demangle(overlap, XXDEMANGLE_MODE_AUTO, overlap + 1, 6, &needed) == XXDEMANGLE_STATUS_UNRECOGNIZED);
    CHECK(!strcmp(overlap + 1, "plain"));
    CHECK(xxdemangle_demangle(overlap + 1, XXDEMANGLE_MODE_AUTO, overlap, 6, NULL) == XXDEMANGLE_STATUS_UNRECOGNIZED);
    CHECK(!strcmp(overlap, "plain"));
    CHECK(xxdemangle_demangle("plain", XXDEMANGLE_MODE_AUTO, buffer, sizeof(buffer), NULL) == XXDEMANGLE_STATUS_UNRECOGNIZED);
    CHECK(!strcmp(buffer, "plain"));
    CHECK(xxdemangle_demangle("plain", XXDEMANGLE_MODE_UNKNOWN, NULL, 0, &needed) == XXDEMANGLE_STATUS_UNRECOGNIZED);
    CHECK(needed == sizeof("plain"));
    CHECK(xxdemangle_demangle(NULL, XXDEMANGLE_MODE_AUTO, buffer, sizeof(buffer), &needed) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(needed == 0);
    CHECK(xxdemangle_demangle("x", XXDEMANGLE_MODE_AUTO, NULL, 1, NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(xxdemangle_alloc("x", (xxdemangle_mode)-1, &allocated) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(allocated == NULL);
    CHECK(xxdemangle_alloc(NULL, XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(xxdemangle_alloc("x", XXDEMANGLE_MODE_AUTO, NULL) == XXDEMANGLE_STATUS_INVALID_ARGUMENT);
    CHECK(xxdemangle_alloc("", XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED);
    CHECK(allocated && !*allocated); xxdemangle_free(allocated);
    xxdemangle_free(NULL);
    detection(NULL, XXDEMANGLE_MODE_UNKNOWN);
    detection("", XXDEMANGLE_MODE_UNKNOWN);
    detection("plain", XXDEMANGLE_MODE_UNKNOWN);
    detection("?foo@@YAHH@Z", XXDEMANGLE_MODE_MSVC);
    detection("W?foo$n(i)v", XXDEMANGLE_MODE_WATCOM);
    detection("@foo$qi", XXDEMANGLE_MODE_BORLAND32);
    detection("_Z3foov", XXDEMANGLE_MODE_GNU_V3);
    detection("__Z3foov", XXDEMANGLE_MODE_GCC_MAC);
    detection("@_Z3fooi@4", XXDEMANGLE_MODE_GCC_WIN);
    detection("_Z3fooi@4", XXDEMANGLE_MODE_GCC_WIN);
    detection("CXX$_Z3foov", XXDEMANGLE_MODE_GNU_V3);
    detection("_ZN3foo17h0123456789abcdefE", XXDEMANGLE_MODE_RUST);
    detection("_ZN17has_long_function4main17h0123456789abcdefE", XXDEMANGLE_MODE_RUST);
    detection("__ZN3foo17h0123456789abcdefE.llvm.123", XXDEMANGLE_MODE_RUST);
    detection("_ZN3foo17h0123456789abcdefEv", XXDEMANGLE_MODE_GNU_V3);
    CHECK(xxdemangle_demangle("_ZN17has_long_function4main17h0123456789abcdefE", XXDEMANGLE_MODE_AUTO,
                              buffer, sizeof(buffer), NULL) == XXDEMANGLE_STATUS_OK);
    CHECK(!strcmp(buffer, "has_long_function::main"));
    CHECK(xxdemangle_demangle("_ZN3foo17h0123456789abcdefEv", XXDEMANGLE_MODE_AUTO,
                              buffer, sizeof(buffer), NULL) == XXDEMANGLE_STATUS_OK);
    CHECK(!strcmp(buffer, "foo::h0123456789abcdef()"));
    detection("_RNvC3foo3bar", XXDEMANGLE_MODE_RUST);
    detection("_D4test3fooFZi", XXDEMANGLE_MODE_DLANG);
    detection("_Dmain", XXDEMANGLE_MODE_DLANG);
    detection("$s4main3fooyyF", XXDEMANGLE_MODE_SWIFT);
    detection("_ada_pkg__proc", XXDEMANGLE_MODE_GNAT);
    detection("camlModule__name_123", XXDEMANGLE_MODE_OCAML);
    detection("foo__Fi", XXDEMANGLE_MODE_GNU_V2);
    detection("foo__Xi", XXDEMANGLE_MODE_TRU64);
    detection("__1cDfoo6Fi_i_", XXDEMANGLE_MODE_SUN);
    detection("_OBJC_CLASS_$_Widget", XXDEMANGLE_MODE_OBJC);
    detection("EXAMPLE$_$SUMOFSQUARES$LONGINT$$LONGINT", XXDEMANGLE_MODE_PASCAL);
    detection("GHCziBase_map_closure", XXDEMANGLE_MODE_HASKELL);
    detection("main.main", XXDEMANGLE_MODE_GO);
    for (m = 0; m <= XXDEMANGLE_MODE_PASCAL; ++m) CHECK(*xxdemangle_mode_name((xxdemangle_mode)m));
    long_symbol = (char *)malloc(65538);
    CHECK(long_symbol != NULL);
    if (long_symbol) {
        memset(long_symbol, 'a', 65537); long_symbol[65537] = 0;
        CHECK(xxdemangle_alloc(long_symbol, XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_LIMIT_REACHED);
        CHECK(allocated == NULL);
        long_symbol[65536] = 0;
        CHECK(xxdemangle_alloc(long_symbol, XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_UNRECOGNIZED);
        CHECK(allocated && strlen(allocated) == 65536);
        xxdemangle_free(allocated); free(long_symbol);
    }
    return failures ? 1 : 0;
}
