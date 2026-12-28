/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#include <xxdemangle/xxdemangle.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if EXPECT_STATIC
#ifndef XXDEMANGLE_STATIC
#error Static targets must propagate XXDEMANGLE_STATIC
#endif
#else
#ifdef XXDEMANGLE_STATIC
#error Shared targets must not propagate XXDEMANGLE_STATIC
#endif
#endif

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "consumer:%d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(void)
{
    char text[128], *allocated = NULL;
    size_t size = 0;
    void *buffer;
    const xxdemangle_info *parsed = NULL;
    xxdemangle_info *info = NULL;
    CHECK(xxdemangle_version() && *xxdemangle_version());
    CHECK(xxdemangle_mode_name(XXDEMANGLE_MODE_GNU_V3) != NULL);
    CHECK(xxdemangle_status_name(XXDEMANGLE_STATUS_OK) != NULL);
    CHECK(xxdemangle_detect_mode("_Z3foov") == XXDEMANGLE_MODE_GNU_V3);
    CHECK(xxdemangle_demangle("_Z3foov", XXDEMANGLE_MODE_AUTO, text, sizeof(text), &size) == XXDEMANGLE_STATUS_OK);
    CHECK(!strcmp(text, "foo()") && size == strlen(text) + 1);
    CHECK(xxdemangle_alloc("_ZN3VecIiEC5Ev", XXDEMANGLE_MODE_AUTO, &allocated) == XXDEMANGLE_STATUS_OK);
    CHECK(allocated && !strcmp(allocated, "Vec<int>::Vec()"));
    xxdemangle_free(allocated);
    CHECK(xxdemangle_info_parse("_ZN3FooC1Ev", XXDEMANGLE_MODE_AUTO, NULL, 0, &size, &parsed) == XXDEMANGLE_STATUS_OK);
    CHECK(size >= sizeof(*parsed) && !parsed);
    buffer = malloc(size);
    CHECK(buffer != NULL);
    CHECK(xxdemangle_info_parse("_ZN3FooC1Ev", XXDEMANGLE_MODE_AUTO, buffer, size, NULL, &parsed) == XXDEMANGLE_STATUS_OK);
    CHECK(parsed && parsed->kind == XXDEMANGLE_SYMBOL_CONSTRUCTOR && parsed->variant == XXDEMANGLE_VARIANT_COMPLETE);
    CHECK(xxdemangle_identifier(parsed, 0, text, sizeof(text), NULL) == XXDEMANGLE_STATUS_OK);
    CHECK(!strcmp(text, "Foo__ctor"));
    free(buffer);
    CHECK(xxdemangle_info_alloc("_ZN3FooD5Ev", XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_OK);
    CHECK(info && info->kind == XXDEMANGLE_SYMBOL_DESTRUCTOR && info->variant == XXDEMANGLE_VARIANT_COMDAT);
    xxdemangle_free(info);
    CHECK(xxdemangle_symbol_kind_name(XXDEMANGLE_SYMBOL_CONSTRUCTOR) != NULL);
    CHECK(xxdemangle_type_kind_name(XXDEMANGLE_TYPE_INTEGER) != NULL);
    CHECK(xxdemangle_variant_name(XXDEMANGLE_VARIANT_COMDAT) != NULL);
    CHECK(xxdemangle_call_name(XXDEMANGLE_CALL_CDECL) != NULL);
    puts("installed consumer: all 14 public API functions passed");
    return 0;
}
