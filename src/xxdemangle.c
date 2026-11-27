/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle_internal.h"

static const char *const mode_names[] = {
    "Unknown",           "Automatic", "MSVC++",     "MSVC++ 32",  "MSVC++ 64",   "MSVC++ ARM32", "MSVC++ ARM64", "GNU V2", "GNU V3", "GNU C++ for Windows",
    "GNU C++ for MacOS", "Java",      "Borland 32", "Borland 64", "Watcom",      "Rust",         "GNAT",         "DLANG",  "Swift",  "Go",
    "Haskell",           "OCaml",     "Tru64 C++",  "SunPro C++", "Objective-C", "Pascal"};

const char *xxdemangle_version(void)
{
    return "0.1.0";
}
const char *xxdemangle_mode_name(xxdemangle_mode mode)
{
    return (unsigned)mode < sizeof(mode_names) / sizeof(mode_names[0]) ? mode_names[mode] : "Unknown";
}
const char *xxdemangle_status_name(xxdemangle_status status)
{
    switch (status) {
        case XXDEMANGLE_STATUS_OK: return "OK";
        case XXDEMANGLE_STATUS_UNRECOGNIZED: return "Unrecognized encoding";
        case XXDEMANGLE_STATUS_BUFFER_TOO_SMALL: return "Buffer too small";
        case XXDEMANGLE_STATUS_INVALID_ARGUMENT: return "Invalid argument";
        case XXDEMANGLE_STATUS_OUT_OF_MEMORY: return "Out of memory";
        case XXDEMANGLE_STATUS_LIMIT_REACHED: return "Resource limit reached";
        default: return "Unknown status";
    }
}

static int all_digits(const char *text)
{
    if (!*text) return 0;
    while (*text) {
        if (!xxd_digit(*text++)) return 0;
    }
    return 1;
}

xxdemangle_mode xxdemangle_detect_mode(const char *symbol)
{
    const char *p, *tail;
    size_t length = 0;
    if (!symbol) return XXDEMANGLE_MODE_UNKNOWN;
    while (length <= XXD_MAX_INPUT && symbol[length]) ++length;
    if (!length || length > XXD_MAX_INPUT) return XXDEMANGLE_MODE_UNKNOWN;
    if (xxd_starts(symbol, "_OBJC_") || xxd_starts(symbol, "_i_") || xxd_starts(symbol, "_c_") || ((symbol[0] == '-' || symbol[0] == '+') && symbol[1] == '['))
        return XXDEMANGLE_MODE_OBJC;
    if ((strstr(symbol, "$_$") || strstr(symbol, "_$$_")) && strchr(symbol, '$')) return XXDEMANGLE_MODE_PASCAL;
    if ((symbol[0] == '?' || xxd_starts(symbol, ".?")) && strchr(symbol, '@')) return XXDEMANGLE_MODE_MSVC;
    if (xxd_starts(symbol, "W?")) return XXDEMANGLE_MODE_WATCOM;
    if (xxd_starts(symbol, "@_Z")) return XXDEMANGLE_MODE_GCC_WIN;
    if (symbol[0] == '@' && (strstr(symbol, "$q") || strstr(symbol, "$b"))) return XXDEMANGLE_MODE_BORLAND32;
    if (xxd_starts(symbol, "_R") || xxd_starts(symbol, "__R") || xxd_starts(symbol, "R")) {
        p = symbol + (symbol[0] == 'R' ? 1 : (symbol[1] == 'R' ? 2 : 3));
        if (*p == 'C' || *p == 'N' || *p == 'I' || *p == 'M' || *p == 'X' || *p == 'Y') return XXDEMANGLE_MODE_RUST;
    }
    if (xxd_starts(symbol, "_ZN") || xxd_starts(symbol, "__ZN")) {
        tail = strstr(symbol, "17h");
        if (tail && strlen(tail) >= 20 && tail[19] == 'E') {
            size_t i;
            for (i = 3; i < 19; ++i)
                if (!xxd_digit(tail[i]) && !(tail[i] >= 'a' && tail[i] <= 'f')) break;
            if (i == 19) return XXDEMANGLE_MODE_RUST;
        }
    }
    if (xxd_starts(symbol, "CXX$_Z")) return XXDEMANGLE_MODE_GNU_V3;
    if (xxd_starts(symbol, "_Z")) {
        tail = strrchr(symbol, '@');
        return tail && all_digits(tail + 1) ? XXDEMANGLE_MODE_GCC_WIN : XXDEMANGLE_MODE_GNU_V3;
    }
    if (xxd_starts(symbol, "__Z")) return XXDEMANGLE_MODE_GCC_MAC;
    if (xxd_starts(symbol, "_D") && (xxd_digit(symbol[2]) || !strcmp(symbol, "_Dmain") || xxd_starts(symbol + 2, "__T") || xxd_starts(symbol + 2, "__U")))
        return XXDEMANGLE_MODE_DLANG;
    if (xxd_starts(symbol, "$s") || xxd_starts(symbol, "_$s") || xxd_starts(symbol, "$S") || xxd_starts(symbol, "_$S") || (symbol[0] == 's' && xxd_digit(symbol[1])) ||
        xxd_starts(symbol, "_TtCs"))
        return XXDEMANGLE_MODE_SWIFT;
    if (xxd_starts(symbol, "_ada_")) return XXDEMANGLE_MODE_GNAT;
    if (xxd_starts(symbol, "caml") && symbol[4] >= 'A' && symbol[4] <= 'Z') return XXDEMANGLE_MODE_OCAML;
    if (xxd_starts(symbol, "__1c")) return XXDEMANGLE_MODE_SUN;
    p = strstr(symbol, "__X");
    if (p && p > symbol) return XXDEMANGLE_MODE_TRU64;
    if (xxd_starts(symbol, "__vt_") || xxd_starts(symbol, "__ct__") || xxd_starts(symbol, "__dt__") || xxd_starts(symbol, "_vt$") || xxd_starts(symbol, "_vt.") ||
        xxd_starts(symbol, "_$_") || xxd_starts(symbol, "_._") || xxd_starts(symbol, "__ti") || xxd_starts(symbol, "__tf") || xxd_starts(symbol, "_GLOBAL_$I$") ||
        xxd_starts(symbol, "_GLOBAL_$D$") || xxd_starts(symbol, "_GLOBAL_.I.") || xxd_starts(symbol, "_GLOBAL_.D."))
        return XXDEMANGLE_MODE_GNU_V2;
    p = strstr(symbol, "__");
    if (p && (p[2] == 'F' || p[2] == 'Q' || p[2] == 'C' || p[2] == 't' || xxd_digit(p[2]))) return XXDEMANGLE_MODE_GNU_V2;
    if (strstr(symbol, "zi") && (strstr(symbol, "_closure") || strstr(symbol, "_info") || strstr(symbol, "_entry"))) return XXDEMANGLE_MODE_HASKELL;
    if (xxd_starts(symbol, "main.") || xxd_starts(symbol, "runtime.") || xxd_starts(symbol, "go.") || strstr(symbol, "\xc2\xb7") || strstr(symbol, "\xe2\x88\x95"))
        return XXDEMANGLE_MODE_GO;
    return XXDEMANGLE_MODE_UNKNOWN;
}

static char *dispatch(const char *symbol, xxdemangle_mode mode)
{
    switch (mode) {
        case XXDEMANGLE_MODE_MSVC:
        case XXDEMANGLE_MODE_MSVC32:
        case XXDEMANGLE_MODE_MSVC64:
        case XXDEMANGLE_MODE_MSVCARM32:
        case XXDEMANGLE_MODE_MSVCARM64: return xxd_msvc(symbol, mode);
        case XXDEMANGLE_MODE_GNU_V3:
        case XXDEMANGLE_MODE_GCC_WIN:
        case XXDEMANGLE_MODE_GCC_MAC:
        case XXDEMANGLE_MODE_BORLAND64: return xxd_itanium(symbol, mode);
        case XXDEMANGLE_MODE_JAVA: return xxd_starts(symbol, "_Z") || xxd_starts(symbol, "__Z") ? xxd_itanium(symbol, mode) : xxd_java(symbol);
        case XXDEMANGLE_MODE_BORLAND32: return xxd_borland(symbol);
        case XXDEMANGLE_MODE_WATCOM: return xxd_watcom(symbol);
        case XXDEMANGLE_MODE_RUST: return xxd_rust(symbol);
        case XXDEMANGLE_MODE_GNAT: return xxd_gnat(symbol);
        case XXDEMANGLE_MODE_DLANG: return xxd_dlang(symbol);
        case XXDEMANGLE_MODE_SWIFT: return xxd_swift(symbol);
        case XXDEMANGLE_MODE_GO: return xxd_go(symbol);
        case XXDEMANGLE_MODE_HASKELL: return xxd_haskell(symbol);
        case XXDEMANGLE_MODE_OCAML: return xxd_ocaml(symbol);
        case XXDEMANGLE_MODE_GNU_V2: return xxd_gnu2(symbol, 0);
        case XXDEMANGLE_MODE_TRU64: return xxd_gnu2(symbol, 1);
        case XXDEMANGLE_MODE_SUN: return xxd_sun(symbol);
        case XXDEMANGLE_MODE_OBJC: return xxd_objc(symbol);
        case XXDEMANGLE_MODE_PASCAL: return xxd_pascal(symbol);
        default: return NULL;
    }
}

xxdemangle_status xxdemangle_alloc(const char *symbol, xxdemangle_mode mode, char **output)
{
    size_t length = 0;
    char *result;
    if (!output) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    *output = NULL;
    if (!symbol || (unsigned)mode > XXDEMANGLE_MODE_PASCAL) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    while (length <= XXD_MAX_INPUT && symbol[length]) ++length;
    if (length > XXD_MAX_INPUT) return XXDEMANGLE_STATUS_LIMIT_REACHED;
    if (mode == XXDEMANGLE_MODE_AUTO) mode = xxdemangle_detect_mode(symbol);
    xxd_reset_allocation_error();
    result = dispatch(symbol, mode);
    if (xxd_allocation_error()) {
        free(result);
        return XXDEMANGLE_STATUS_OUT_OF_MEMORY;
    }
    if (result) {
        *output = result;
        return XXDEMANGLE_STATUS_OK;
    }
    *output = xxd_strndup(symbol, length);
    return *output ? XXDEMANGLE_STATUS_UNRECOGNIZED : XXDEMANGLE_STATUS_OUT_OF_MEMORY;
}

xxdemangle_status xxdemangle_demangle(const char *symbol, xxdemangle_mode mode, char *output, size_t capacity, size_t *required_size)
{
    char *result = NULL;
    size_t needed;
    xxdemangle_status status;
    if (required_size) *required_size = 0;
    if (!output && capacity) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    status = xxdemangle_alloc(symbol, mode, &result);
    if (!result) return status;
    needed = strlen(result) + 1;
    if (required_size) *required_size = needed;
    if (output) {
        if (capacity < needed) status = XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
        else memmove(output, result, needed);
    }
    free(result);
    return status;
}

void xxdemangle_free(void *memory)
{
    free(memory);
}
