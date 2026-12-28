/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#include <xxdemangle/xxdemangle.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "identifier_function_cases.h"

static unsigned checks, failures, collisions;
static const char *current;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; if (failures <= 24) fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, current, #c); } } while (0)

static int valid_identifier(const char *text)
{
    size_t i;
    for (i = 0; text[i]; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (!(c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (i && c >= '0' && c <= '9'))) return 0;
    }
    return i > 0 && i <= XXDEMANGLE_MAX_IDENTIFIER;
}

static void buffers(const xxdemangle_info *info, unsigned flags, const char *expected)
{
    char storage[XXDEMANGLE_MAX_IDENTIFIER + 7], before[sizeof(storage)];
    size_t required = 0, repeated = 0, n = strlen(expected) + 1;
    CHECK(xxdemangle_identifier(info, flags, NULL, 0, &required) == XXDEMANGLE_STATUS_OK);
    CHECK(required == n && n <= XXDEMANGLE_MAX_IDENTIFIER + 1);
    memset(storage, 0x5a, sizeof(storage)); memcpy(before, storage, sizeof(storage));
    CHECK(xxdemangle_identifier(info, flags, storage + 2, 0, &repeated) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL);
    CHECK(repeated == required && !memcmp(storage, before, sizeof(storage)));
    CHECK(xxdemangle_identifier(info, flags, storage + 2, required - 1, &repeated) == XXDEMANGLE_STATUS_BUFFER_TOO_SMALL);
    CHECK(repeated == required && !memcmp(storage, before, sizeof(storage)));
    CHECK(xxdemangle_identifier(info, flags, storage + 2, required, &repeated) == XXDEMANGLE_STATUS_OK);
    CHECK(repeated == required && !strcmp(storage + 2, expected));
    CHECK(!memcmp(storage, before, 2));
    CHECK(!memcmp(storage + 2 + n, before + 2 + n, sizeof(storage) - 2 - n));
    CHECK(valid_identifier(expected));
}

static void parse_and_alloc(const char *symbol, xxdemangle_mode mode, const char *expected)
{
    const xxdemangle_info *parsed = NULL;
    size_t size = 0;
    void *memory;
    char identifier[XXDEMANGLE_MAX_IDENTIFIER + 1];
    CHECK(xxdemangle_info_parse(symbol, mode, NULL, 0, &size, &parsed) == XXDEMANGLE_STATUS_OK);
    CHECK(parsed == NULL && size >= sizeof(*parsed));
    memory = malloc(size);
    CHECK(memory != NULL);
    if (!memory) return;
    CHECK(xxdemangle_info_parse(symbol, mode, memory, size, NULL, &parsed) == XXDEMANGLE_STATUS_OK);
    if (parsed) {
        CHECK(xxdemangle_identifier(parsed, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
        CHECK(!strcmp(identifier, expected));
    } else CHECK(0);
    free(memory);
}

static void overloads(unsigned microsoft, unsigned automatic)
{
    enum { count = sizeof(function_cases) / sizeof(function_cases[0]) };
    char identifiers[count][XXDEMANGLE_MAX_IDENTIFIER + 1];
    size_t i, j;
    xxdemangle_mode mode = automatic ? XXDEMANGLE_MODE_AUTO : microsoft ? XXDEMANGLE_MODE_MSVC : XXDEMANGLE_MODE_GNU_V3;
    memset(identifiers, 0, sizeof(identifiers));
    for (i = 0; i < count; ++i) {
        const function_case *item = &function_cases[i];
        const char *symbol = microsoft ? item->msvc : item->itanium;
        xxdemangle_info *info = NULL;
        char plain[XXDEMANGLE_MAX_IDENTIFIER + 1], hashed[XXDEMANGLE_MAX_IDENTIFIER + 1];
        current = symbol;
        CHECK(xxdemangle_info_alloc(symbol, mode, &info) == XXDEMANGLE_STATUS_OK);
        if (!info) { CHECK(0); continue; }
        CHECK(info->has_parameters && info->parameters_complete);
        CHECK(info->parameter_count == (!strcmp(item->description, "outer list boundary") ? 2u : 1u));
        CHECK(xxdemangle_identifier(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifiers[i], sizeof(identifiers[i]), NULL) == XXDEMANGLE_STATUS_OK);
        if (item->function_type) CHECK(strstr(identifiers[i], "__fn_") != NULL);
        else {
            static const char *const stable[] = {"f__int_ptr", "f__void_ptr", "f__int_C__ptr"};
            CHECK(!strcmp(identifiers[i], stable[i]));
        }
        CHECK(xxdemangle_identifier(info, 0, plain, sizeof(plain), NULL) == XXDEMANGLE_STATUS_OK);
        CHECK(!strcmp(plain, "f"));
        CHECK(xxdemangle_identifier(info, XXDEMANGLE_IDENTIFIER_PARAMETERS | XXDEMANGLE_IDENTIFIER_HASH, hashed, sizeof(hashed), NULL) == XXDEMANGLE_STATUS_OK);
        CHECK(strlen(hashed) >= 10 && !strncmp(hashed + strlen(hashed) - 10, "_h", 2));
        buffers(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifiers[i]);
        buffers(info, XXDEMANGLE_IDENTIFIER_PARAMETERS | XXDEMANGLE_IDENTIFIER_HASH, hashed);
        parse_and_alloc(symbol, mode, identifiers[i]);
        for (j = 0; j < i; ++j) {
            if (!strcmp(identifiers[i], identifiers[j])) {
                ++collisions;
                if (collisions <= 12) fprintf(stderr, "collision: %s / %s -> %s\n", item->description, function_cases[j].description, identifiers[i]);
            }
            CHECK(strcmp(identifiers[i], identifiers[j]) != 0);
        }
        xxdemangle_free(info);
    }
}

static void exact_examples(void)
{
    static const struct { const char *symbol, *expected; } cases[] = {
        {"_Z3fooPi", "foo__int_ptr"},
        {"_Z3fooPFivE", "foo__fn_int_open_ptr_close_open_close"},
        {"_Z1fPv", "f__void_ptr"},
        {"_Z1fPFvvE", "f__fn_void_open_ptr_close_open_close"},
        {"_Z1fPFiiEd", "f__fn_int_open_ptr_close_open_int_close_double"},
        {"_Z1fPFiidE", "f__fn_int_open_ptr_close_open_int_arg_double_close"},
        {"_Z1fPPFiiE", "f__fn_int_open_ptr_ptr_close_open_int_close"},
        {"_Z1fPFPiiE", "f__fn_int_ptr_open_ptr_close_open_int_close"}
    };
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        xxdemangle_info *info = NULL;
        char identifier[XXDEMANGLE_MAX_IDENTIFIER + 1];
        current = cases[i].symbol;
        CHECK(xxdemangle_info_alloc(current, XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_OK);
        if (info) {
            CHECK(xxdemangle_identifier(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
            CHECK(!strcmp(identifier, cases[i].expected));
            xxdemangle_free(info);
        }
    }
}

static void length_boundaries(void)
{
    const char *suffix = "__fn_int_open_ptr_close_open_int_close";
    size_t lengths[] = {XXDEMANGLE_MAX_IDENTIFIER - strlen(suffix) - 1, XXDEMANGLE_MAX_IDENTIFIER - strlen(suffix),
                        XXDEMANGLE_MAX_IDENTIFIER - strlen(suffix) + 1, XXDEMANGLE_MAX_IDENTIFIER + 8};
    size_t i;
    for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i) {
        char symbol[512], identifier[XXDEMANGLE_MAX_IDENTIFIER + 1] = {0};
        xxdemangle_info *info = NULL;
        size_t begin = (size_t)snprintf(symbol, sizeof(symbol), "_Z%zu", lengths[i]);
        memset(symbol + begin, 'a', lengths[i]);
        strcpy(symbol + begin + lengths[i], "PFiiE");
        current = "identifier length boundary";
        CHECK(xxdemangle_info_alloc(symbol, XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_OK);
        if (!info) continue;
        CHECK(xxdemangle_identifier(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
        if (lengths[i] + strlen(suffix) <= XXDEMANGLE_MAX_IDENTIFIER) {
            CHECK(strlen(identifier) == lengths[i] + strlen(suffix));
            CHECK(!strcmp(identifier + lengths[i], suffix));
        } else {
            CHECK(strlen(identifier) == XXDEMANGLE_MAX_IDENTIFIER);
            CHECK(!strncmp(identifier + XXDEMANGLE_MAX_IDENTIFIER - 10, "_h", 2));
        }
        buffers(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier);
        xxdemangle_free(info);
    }
    {
        char symbol[96] = "_Z1f", identifier[XXDEMANGLE_MAX_IDENTIFIER + 1] = {0};
        xxdemangle_info *info = NULL;
        memset(symbol + 4, 'P', 60); strcpy(symbol + 64, "FivE");
        current = "deep function pointer chain";
        CHECK(xxdemangle_info_alloc(symbol, XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_OK);
        if (info) {
            CHECK(xxdemangle_identifier(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier, sizeof(identifier), NULL) == XXDEMANGLE_STATUS_OK);
            CHECK(strlen(identifier) == XXDEMANGLE_MAX_IDENTIFIER && !strncmp(identifier + XXDEMANGLE_MAX_IDENTIFIER - 10, "_h", 2));
            buffers(info, XXDEMANGLE_IDENTIFIER_PARAMETERS, identifier);
            xxdemangle_free(info);
        }
    }
}

int main(void)
{
    unsigned microsoft, automatic;
    exact_examples();
    for (microsoft = 0; microsoft < 2; ++microsoft)
        for (automatic = 0; automatic < 2; ++automatic) overloads(microsoft, automatic);
    length_boundaries();
    printf("function identifiers: %u checks, %u collisions, %u failures\n", checks, collisions, failures);
    return failures ? 1 : 0;
}
