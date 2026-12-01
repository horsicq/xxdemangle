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

static void usage(FILE *stream, const char *program)
{
    fprintf(stream, "Usage: %s [-m MODE | --mode MODE] [--] [SYMBOL ...]\n"
        "Demangle arguments, or one symbol per input line. Default mode: auto.\n"
        "  --list-modes  List available modes\n"
        "  --version     Show the version\n"
        "  -h, --help    Show this help\n", program);
}

static int print_symbol(const char *symbol, xxdemangle_mode mode)
{
    char *result = NULL;
    int failed;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (!result) {
        fprintf(stderr, "xxdemangle: %s\n", xxdemangle_status_name(status));
        return 1;
    }
    failed = puts(result) == EOF;
    xxdemangle_free(result);
    return failed;
}

static int print_stdin(xxdemangle_mode mode)
{
    /* A full symbol may have a trailing CR. One more byte marks overflow. */
    const size_t capacity = XXDEMANGLE_MAX_INPUT + 2;
    char *line = (char *)malloc(capacity);
    int ch, result = 0;
    if (!line) return 1;
    do {
        size_t length = 0;
        while ((ch = fgetc(stdin)) != EOF && ch != '\n') {
            if (length < capacity) line[length++] = (char)ch;
        }
        if (ch == EOF && (!length || ferror(stdin))) break;
        if (length && line[length - 1] == '\r') --length;
        if (length > XXDEMANGLE_MAX_INPUT) {
            fprintf(stderr, "xxdemangle: input line exceeds %u bytes\n", XXDEMANGLE_MAX_INPUT);
            result = 1;
        } else if (memchr(line, '\0', length)) {
            fputs("xxdemangle: input line contains a NUL byte\n", stderr);
            result = 1;
        } else {
            line[length] = '\0';
            result |= print_symbol(line, mode);
        }
    } while (ch != EOF);
    free(line);
    return result || ferror(stdin);
}

static int run(int argc, char **argv)
{
    xxdemangle_mode mode = XXDEMANGLE_MODE_AUTO;
    const size_t mode_count = sizeof(mode_ids) / sizeof(mode_ids[0]);
    int i = 1, result = 0;
    while (i < argc) {
        if (!strcmp(argv[i], "--")) { ++i; break; }
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(stdout, argv[0]); return 0; }
        if (!strcmp(argv[i], "--version")) { puts(xxdemangle_version()); return 0; }
        if (!strcmp(argv[i], "--list-modes")) {
            size_t n;
            for (n = 0; n < mode_count; ++n)
                printf("%-12s %s\n", mode_ids[n], xxdemangle_mode_name((xxdemangle_mode)n));
            return 0;
        }
        if (!strcmp(argv[i], "--mode") || !strcmp(argv[i], "-m")) {
            size_t n;
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            for (n = 0; n < mode_count; ++n)
                if (!strcmp(argv[i], mode_ids[n])) break;
            if (n == mode_count) {
                fprintf(stderr, "xxdemangle: unknown mode '%s'\n", argv[i]); return 2;
            }
            mode = (xxdemangle_mode)n; ++i; continue;
        }
        if (argv[i][0] == '-') { usage(stderr, argv[0]); return 2; }
        break;
    }
    if (i == argc) return print_stdin(mode);
    for (; i < argc; ++i) result |= print_symbol(argv[i], mode);
    return result;
}

int main(int argc, char **argv)
{
    int result = run(argc, argv);
    if (fflush(stdout) == EOF || ferror(stdout)) return 1;
    return result;
}
