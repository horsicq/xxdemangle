/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t state = UINT32_C(0x1395edab);
static uint32_t next_random(void)
{
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return state;
}

static int exercise(const char *symbol, xxdemangle_mode mode)
{
    char *result = NULL;
    xxdemangle_status status = xxdemangle_alloc(symbol, mode, &result);
    if (!result || (status != XXDEMANGLE_STATUS_OK && status != XXDEMANGLE_STATUS_UNRECOGNIZED) ||
        strlen(result) > 1048576 || (status == XXDEMANGLE_STATUS_UNRECOGNIZED && strcmp(result, symbol))) {
        fprintf(stderr, "Invalid result for mode %u, input %s\n", (unsigned)mode, symbol);
        xxdemangle_free(result); return 1;
    }
    xxdemangle_free(result); return 0;
}

int main(void)
{
    static const char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_$?.@:%+-";
    static const char *const seeds[] = {
        "_ZN3foo3barIiEEvT_", "?foo@Bar@@QEAAHH@Z", "@foo$qi", "W?foo$n(i)i",
        "_RNvC3foo3bar", "_ZN3foo17h0123456789abcdefE", "_D4test3fooFZi",
        "$s4main3fooyyF", "foo__FPCi", "__1cDfoo6Fi_i_", "_ada_pkg__proc",
        "camlModule__name_123", "GHCziBase_zp_closure", "main%2efoo",
        "_OBJC_CLASS_$_Widget", "EXAMPLE$_$SUMOFSQUARES$LONGINT$$LONGINT"
    };
    char input[512];
    unsigned iteration, mode;
    for (iteration = 0; iteration < 12000; ++iteration) {
        size_t i, length;
        mode = next_random() % (XXDEMANGLE_MODE_PASCAL + 1);
        if (iteration & 1) {
            const char *seed = seeds[next_random() % (sizeof(seeds) / sizeof(seeds[0]))];
            strcpy(input, seed); length = strlen(input);
            for (i = 0; i < 1 + iteration % 4; ++i)
                input[next_random() % length] = alphabet[next_random() % (sizeof(alphabet) - 1)];
            if (!(iteration % 7)) input[next_random() % length] = 0;
        } else {
            length = next_random() % 256;
            for (i = 0; i < length; ++i) input[i] = alphabet[next_random() % (sizeof(alphabet) - 1)];
            input[length] = 0;
        }
        if (exercise(input, (xxdemangle_mode)mode)) return 1;
    }
    for (mode = 0; mode <= XXDEMANGLE_MODE_PASCAL; ++mode) {
        size_t i;
        for (i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i)
            if (exercise(seeds[i], (xxdemangle_mode)mode)) return 1;
        if (exercise("", (xxdemangle_mode)mode)) return 1;
        if (exercise("9999999999999999999999999999999999999999", (xxdemangle_mode)mode)) return 1;
    }
    strcpy(input, "_Z3foo"); memset(input + 6, 'P', 300); input[306] = 'i'; input[307] = 0;
    if (exercise(input, XXDEMANGLE_MODE_GNU_V3)) return 1;
    strcpy(input, "_D3foo"); memset(input + 6, 'P', 300); input[306] = 'i'; input[307] = 0;
    if (exercise(input, XXDEMANGLE_MODE_DLANG)) return 1;
    strcpy(input, "foo__F"); memset(input + 6, 'P', 300); input[306] = 'i'; input[307] = 0;
    if (exercise(input, XXDEMANGLE_MODE_GNU_V2)) return 1;
    puts("Checked 12000 deterministic malformed/mutated inputs plus cross-family and depth cases.");
    return 0;
}
