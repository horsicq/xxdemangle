/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const mode_ids[] = {
    "unknown", "auto", "msvc", "msvc32", "msvc64", "msvcarm32", "msvcarm64",
    "gnu-v2", "gnu-v3", "gcc-win", "gcc-mac", "java", "borland32", "borland64",
    "watcom", "rust", "gnat", "dlang", "swift", "go", "haskell", "ocaml", "tru64", "sun",
    "objc", "pascal"
};

static void usage(const char *program)
{
    fprintf(stderr, "Usage: %s [--mode MODE] [--] [SYMBOL ...]\n"
        "Demangle arguments, or one symbol per input line. Default mode: auto.\n"
        "Use --list-modes to show available modes.\n", program);
}

static int print_symbol(const char *symbol, xxdemangle_mode mode)
{
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (!result) {
        fprintf(stderr, "xxdemangle: %s\n", xxdemangle_status_name(status)); return 1;
    }
    if (puts(result) == EOF) { xxdemangle_free(result); return 1; }
    xxdemangle_free(result); return 0;
}

int main(int argc, char **argv)
{
    xxdemangle_mode mode = XXDEMANGLE_MODE_AUTO;
    int i = 1, result = 0;
    while (i < argc) {
        if (!strcmp(argv[i], "--")) { ++i; break; }
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(argv[0]); return 0; }
        if (!strcmp(argv[i], "--version")) { puts(xxdemangle_version()); return 0; }
        if (!strcmp(argv[i], "--list-modes")) {
            size_t n;
            for (n = 1; n < sizeof(mode_ids) / sizeof(mode_ids[0]); ++n)
                printf("%-12s %s\n", mode_ids[n], xxdemangle_mode_name((xxdemangle_mode)n));
            return 0;
        }
        if (!strcmp(argv[i], "--mode") || !strcmp(argv[i], "-m")) {
            size_t n;
            if (++i >= argc) { usage(argv[0]); return 2; }
            for (n = 0; n < sizeof(mode_ids) / sizeof(mode_ids[0]); ++n)
                if (!strcmp(argv[i], mode_ids[n])) break;
            if (n == sizeof(mode_ids) / sizeof(mode_ids[0])) {
                fprintf(stderr, "xxdemangle: unknown mode '%s'\n", argv[i]); return 2;
            }
            mode = (xxdemangle_mode)n; ++i; continue;
        }
        if (argv[i][0] == '-') { usage(argv[0]); return 2; }
        break;
    }
    if (i < argc) {
        for (; i < argc; ++i) result |= print_symbol(argv[i], mode);
    } else {
        char *line = (char *)malloc(65539);
        if (!line) return 1;
        while (fgets(line, 65539, stdin)) {
            size_t length = strlen(line);
            if (length && line[length - 1] == '\n') line[--length] = 0;
            else if (length > 65536) {
                int ch;
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                fprintf(stderr, "xxdemangle: input line exceeds 65536 bytes\n"); result = 1; continue;
            }
            if (length && line[length - 1] == '\r') line[--length] = 0;
            result |= print_symbol(line, mode);
        }
        if (ferror(stdin)) result = 1;
        free(line);
    }
    return result;
}
