/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#ifdef _WIN32
__declspec(dllimport)
#endif
int xxdemangle_plugin_test(void);
int main(void) { return xxdemangle_plugin_test(); }
