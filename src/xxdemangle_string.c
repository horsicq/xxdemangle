/* Copyright (c) 2026 hors<horsicq@gmail.com> */

#include "xxdemangle_internal.h"

#undef malloc
#undef calloc
#undef realloc
#if defined(_MSC_VER)
static __declspec(thread) int allocation_failed;
#else
static _Thread_local int allocation_failed;
#endif

void *xxd_malloc(size_t size)
{
    void *result = malloc(size);
    if (!result && size) allocation_failed = 1;
    return result;
}
void *xxd_calloc(size_t count, size_t size)
{
    void *result = calloc(count, size);
    if (!result && count && size) allocation_failed = 1;
    return result;
}
void *xxd_realloc(void *memory, size_t size)
{
    void *result = realloc(memory, size);
    if (!result && size) allocation_failed = 1;
    return result;
}
void xxd_reset_allocation_error(void)
{
    allocation_failed = 0;
}
int xxd_allocation_error(void)
{
    return allocation_failed;
}

char *xxd_strndup(const char *text, size_t length)
{
    char *result;
    if (length > XXD_MAX_OUTPUT) return NULL;
    result = (char *)xxd_malloc(length + 1);
    if (result) {
        memcpy(result, text, length);
        result[length] = 0;
    }
    return result;
}

char *xxd_strdup(const char *text)
{
    return xxd_strndup(text, strlen(text));
}

int xxd_append_n(xxd_buffer *buffer, const char *text, size_t length)
{
    size_t needed, capacity;
    char *data;
    if (buffer->failed) return 0;
    if (!text && length) {
        buffer->failed = 1;
        return 0;
    }
    if (length > XXD_MAX_OUTPUT - buffer->length) {
        buffer->failed = 1;
        return 0;
    }
    needed = buffer->length + length + 1;
    if (needed > buffer->capacity) {
        capacity = buffer->capacity ? buffer->capacity : 64;
        while (capacity < needed) capacity *= 2;
        data = (char *)xxd_realloc(buffer->data, capacity);
        if (!data) {
            buffer->failed = 1;
            return 0;
        }
        buffer->data = data;
        buffer->capacity = capacity;
    }
    if (length) memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = 0;
    return 1;
}

int xxd_append(xxd_buffer *buffer, const char *text)
{
    if (!text) {
        buffer->failed = 1;
        return 0;
    }
    return xxd_append_n(buffer, text, strlen(text));
}
int xxd_char(xxd_buffer *buffer, char ch)
{
    return xxd_append_n(buffer, &ch, 1);
}
void xxd_dispose(xxd_buffer *buffer)
{
    free(buffer->data);
    memset(buffer, 0, sizeof(*buffer));
}
char *xxd_take(xxd_buffer *buffer)
{
    char *result;
    if (buffer->failed) {
        xxd_dispose(buffer);
        return NULL;
    }
    result = buffer->data ? buffer->data : xxd_strdup("");
    memset(buffer, 0, sizeof(*buffer));
    return result;
}
int xxd_starts(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}
int xxd_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}
int xxd_alpha(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
int xxd_length(const char **cursor, const char *end, size_t *value)
{
    const char *p = *cursor;
    size_t n = 0;
    if (p >= end || !xxd_digit(*p)) return 0;
    while (p < end && xxd_digit(*p)) {
        unsigned digit = (unsigned)(*p++ - '0');
        if (n > (XXD_MAX_INPUT - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    if (!n || n > (size_t)(end - p)) return 0;
    *cursor = p;
    *value = n;
    return 1;
}
