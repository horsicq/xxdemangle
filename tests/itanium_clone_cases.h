/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#ifndef XXDEMANGLE_ITANIUM_CLONE_CASES_H
#define XXDEMANGLE_ITANIUM_CLONE_CASES_H

/* A dot begins an opaque suffix in the structured API. Preserve all of it,
 * including vendor spellings and chained suffixes, in the text API too. */
static const struct {
    const char *symbol, *text, *suffix, *name;
    xxdemangle_mode mode;
} clone_cases[] = {
    {"_Z1fi", "f(int)", "", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.constprop.0", "f(int) [clone .constprop.0]", ".constprop.0", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.isra.0", "f(int) [clone .isra.0]", ".isra.0", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.cold", "f(int) [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fv.cold.1", "f() [clone .cold.1]", ".cold.1", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.part.123", "f(int) [clone .part.123]", ".part.123", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.isra.12.constprop.345.cold", "f(int) [clone .isra.12.constprop.345.cold]", ".isra.12.constprop.345.cold", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.llvm.0123ABCDEF", "f(int) [clone .llvm.0123ABCDEF]", ".llvm.0123ABCDEF", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.vendor_7", "f(int) [clone .vendor_7]", ".vendor_7", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.constprop", "f(int) [clone .constprop]", ".constprop", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi.", "f(int) [clone .]", ".", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fi..", "f(int) [clone ..]", "..", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1x.cold", "x [clone .cold]", ".cold", "x", XXDEMANGLE_MODE_GNU_V3},
    {"_Z3a.bi.cold", "a.b(int) [clone .cold]", ".cold", "a.b", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fu3x.y.cold", "f(x.y) [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_Z1fPFivE.isra.0", "f(int (*)()) [clone .isra.0]", ".isra.0", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_ZNK1A1fEv.cold", "A::f() const [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GNU_V3},
    {"_ZZ1fvE1x.constprop.0", "f()::x [clone .constprop.0]", ".constprop.0", "x", XXDEMANGLE_MODE_GNU_V3},
    {"_ZTV1A.cold", "vtable for A [clone .cold]", ".cold", "vtable", XXDEMANGLE_MODE_GNU_V3},
    {"_ZThn8_N1A1fEv.isra.0", "non-virtual thunk to A::f() [clone .isra.0]", ".isra.0", "f", XXDEMANGLE_MODE_GNU_V3},
    {"CXX$_Z1fi.cold", "f(int) [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GNU_V3},
    {"__Z1fi.cold", "f(int) [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GCC_MAC},
    {"_Z1fi.cold", "f(int) [clone .cold]", ".cold", "f", XXDEMANGLE_MODE_GCC_WIN},
    {"@_Z1fi@4.cold", "__fastcall f(int) [clone .cold]", "@4.cold", "f", XXDEMANGLE_MODE_GCC_WIN}
};

/* A suffix cannot repair an incomplete encoding, and an arbitrary non-dot
 * tail must not be discarded to recover a plausible function name. */
static const char *const invalid_clone_cases[] = {
    "_Z1fi_cold", "_Z1fi$constprop.0", "_Z1fiE.cold", "_Z1fi/cold", "_Z1fi constprop.0",
    "_Z.cold", "_Z1fP.cold", "_Z1fPFiv.coldE", "_Z1fiv.cold", "_Z1fzi.cold", "_Z1fPFvziE.cold"
};

#endif
