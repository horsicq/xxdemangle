/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
/* Shared expectations for the text and structured APIs, including GCC's
 * legacy dot/dollar separators and ordinary names resembling its marker. */
typedef struct namespace_case {
    const char *symbol, *scope;
} namespace_case;
static const namespace_case namespace_cases[] = {
    {"_ZN12_GLOBAL__N_14Test1fEv", "(anonymous namespace)::Test"},
    {"_ZN12_GLOBAL__N_11fEv", "(anonymous namespace)"},
    {"_ZN10_GLOBAL__N1fEv", "(anonymous namespace)"},
    {"_ZN12_GLOBAL__N_21fEv", "(anonymous namespace)"},
    {"_ZN17_GLOBAL__N_1extra1fEv", "(anonymous namespace)"},
    {"_ZN2ns12_GLOBAL__N_11fEv", "ns::(anonymous namespace)"},
    {"_ZN12_GLOBAL_.N_11fEv", "(anonymous namespace)"},
    {"_ZN12_GLOBAL_$N_11fEv", "(anonymous namespace)"},
    {"_ZN12_GLOBAL_XN_11fEv", "_GLOBAL_XN_1"},
    {"_ZN12_GLOBAL_1N_11fEv", "_GLOBAL_1N_1"},
    {"_ZN12_GLOBAL__M_11fEv", "_GLOBAL__M_1"},
    {"_ZN12_GLOBAL__n_11fEv", "_GLOBAL__n_1"},
    {"_ZN8_GLOBAL_1fEv", "_GLOBAL_"},
    {"_ZN9_GLOBAL__1fEv", "_GLOBAL__"},
    {"_ZN14My_GLOBAL__N_11fEv", "My_GLOBAL__N_1"},
    {"_ZN8ordinary1fEv", "ordinary"}
};
