/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#include <xxdemangle/xxdemangle.h>
#include <string.h>

#ifndef XXDEMANGLE_STATIC
#error The plugin must link a static xxdemangle target
#endif
#ifdef _WIN32
__declspec(dllexport)
#elif defined(__GNUC__)
__attribute__((visibility("default")))
#endif
int xxdemangle_plugin_test(void)
{
    char *text = NULL;
    xxdemangle_status status = xxdemangle_alloc("_Z1fi", XXDEMANGLE_MODE_AUTO, &text);
    int failed = status != XXDEMANGLE_STATUS_OK || !text || strcmp(text, "f(int)");
    xxdemangle_free(text);
    return failed;
}
