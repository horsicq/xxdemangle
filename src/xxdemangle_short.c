/* Copyright (c) 2026 hors<horsicq@gmail.com>
 * SPDX-License-Identifier: MIT */
#include "xxdemangle_internal.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* Demangled text with the names of the standard library as a program writes
 * them: std::vector<int, std::allocator<int>> is std::vector<int>. Only an
 * argument that is the library's own default is left out. */

enum { SHORT_DEPTH = 64, SHORT_ARGUMENTS = 64, SHORT_LIMIT = 65536 };

typedef struct piece {
    char *data;
    size_t size, room;
} piece;
typedef struct shortener {
    const char *at;
    bool failed; /* The text is not understood: it stays as it is. */
    bool no_memory;
} shortener;

static void add(shortener *s, piece *o, const char *text, size_t size)
{
    if (s->failed || s->no_memory) return;
    if (o->size + size + 1 > o->room) {
        const size_t room = 2 * (o->size + size) + 32;
        char *grown = realloc(o->data, room);
        if (!grown) {
            s->no_memory = true;
            return;
        }
        o->data = grown;
        o->room = room;
    }
    if (size) memcpy(o->data + o->size, text, size);
    o->data[o->size += size] = 0;
}
static void say(shortener *s, piece *o, const char *text) { add(s, o, text, strlen(text)); }
static bool starts_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || c == '~' || (c & 0x80); }
static bool in_word(char c) { return (starts_word(c) && c != '~') || (c >= '0' && c <= '9'); }
static size_t word_size(const char *p)
{
    size_t n = 1;
    while (in_word(p[n])) ++n;
    return n;
}
static bool is_word(const char *p, size_t size, const char *word) { return strlen(word) == size && !memcmp(p, word, size); }

/* One argument is `head`<`inner`>. */
static bool is_made_of(const char *argument, const char *head, const char *inner)
{
    const size_t a = strlen(head), b = strlen(inner);
    return strlen(argument) == a + b + 2 && !memcmp(argument, head, a) && argument[a] == '<' && !memcmp(argument + a + 1, inner, b) && argument[a + 1 + b] == '>';
}
/* std::allocator<std::pair<K const, V>>, in either order of the const. */
static bool is_pair_allocator(const char *argument, const char *key, const char *value)
{
    static const char head[] = "std::allocator<std::pair<";
    const size_t k = strlen(key), v = strlen(value), h = sizeof(head) - 1;
    if (strlen(argument) != h + k + 6 + 2 + v + 2 || memcmp(argument, head, h)) return false;
    argument += h;
    if (!(!memcmp(argument, key, k) && !memcmp(argument + k, " const", 6)) && !(!memcmp(argument, "const ", 6) && !memcmp(argument + 6, key, k))) return false;
    argument += k + 6;
    return !memcmp(argument, ", ", 2) && !memcmp(argument + 2, value, v) && !strcmp(argument + 2 + v, ">>");
}
/* How many of the arguments a program has to write. */
static size_t needed(const char *name, char *const *a, size_t count)
{
    static const struct {
        const char *name, *defaults[3]; /* Each a template of the first argument; "=" the allocator of its pairs. */
        unsigned kept;
    } known[] = {
        {"vector", {"std::allocator"}, 1}, {"deque", {"std::allocator"}, 1}, {"list", {"std::allocator"}, 1}, {"forward_list", {"std::allocator"}, 1},
        {"set", {"std::less", "std::allocator"}, 1}, {"multiset", {"std::less", "std::allocator"}, 1}, {"map", {"std::less", "="}, 2}, {"multimap", {"std::less", "="}, 2},
        {"unordered_set", {"std::hash", "std::equal_to", "std::allocator"}, 1}, {"unordered_multiset", {"std::hash", "std::equal_to", "std::allocator"}, 1},
        {"unordered_map", {"std::hash", "std::equal_to", "="}, 2}, {"unordered_multimap", {"std::hash", "std::equal_to", "="}, 2},
        {"basic_string", {"std::char_traits", "std::allocator"}, 1}, {"basic_string_view", {"std::char_traits"}, 1},
        {"unique_ptr", {"std::default_delete"}, 1}, {"queue", {"std::deque"}, 1}, {"stack", {"std::deque"}, 1}, {"priority_queue", {"std::vector", "std::less"}, 1},
        {"basic_ios", {"std::char_traits"}, 1}, {"basic_streambuf", {"std::char_traits"}, 1}, {"basic_istream", {"std::char_traits"}, 1}, {"basic_ostream", {"std::char_traits"}, 1},
        {"basic_iostream", {"std::char_traits"}, 1}, {"basic_filebuf", {"std::char_traits"}, 1}, {"basic_ifstream", {"std::char_traits"}, 1}, {"basic_ofstream", {"std::char_traits"}, 1},
        {"basic_fstream", {"std::char_traits"}, 1}, {"basic_stringbuf", {"std::char_traits", "std::allocator"}, 1}, {"basic_istringstream", {"std::char_traits", "std::allocator"}, 1},
        {"basic_ostringstream", {"std::char_traits", "std::allocator"}, 1}, {"basic_stringstream", {"std::char_traits", "std::allocator"}, 1}};
    for (size_t i = 0; i < sizeof(known) / sizeof(*known); ++i) {
        if (strcmp(known[i].name, name)) continue;
        size_t kept = count;
        while (kept > known[i].kept) {
            const size_t which = kept - known[i].kept - 1;
            const char *d = which < 3 ? known[i].defaults[which] : NULL;
            if (!d || !(d[0] == '=' ? is_pair_allocator(a[kept - 1], a[0], a[1]) : is_made_of(a[kept - 1], d, a[0]))) break;
            --kept;
        }
        return kept;
    }
    return count;
}
/* std::basic_string<char> is std::string. */
static bool known_alias(const char *name, const char *argument, char *alias, size_t size)
{
    static const struct {
        const char *type, *prefix;
    } letters[] = {{"char", ""}, {"wchar_t", "w"}, {"char8_t", "u8"}, {"char16_t", "u16"}, {"char32_t", "u32"}};
    if (strncmp(name, "basic_", 6)) return false;
    const bool text = !strcmp(name, "basic_string") || !strcmp(name, "basic_string_view");
    for (size_t i = 0; i < sizeof(letters) / sizeof(*letters); ++i)
        if (!strcmp(letters[i].type, argument) && (text || i < 2) && strlen(name) + 8 < size) {
            strcpy(alias, letters[i].prefix);
            strcat(alias, name + 6);
            return true;
        }
    return false;
}
static void part(shortener *s, piece *o, const char *stops, unsigned depth);
/* A name with its scopes, and what stands in its angle brackets. */
static void name(shortener *s, piece *o, unsigned depth)
{
    const char *const start = s->at;
    piece scope = {0};
    s->at += word_size(s->at);
    while (s->at[0] == ':' && s->at[1] == ':' && starts_word(s->at[2]) && !is_word(s->at + 2, word_size(s->at + 2), "operator")) s->at += 2 + word_size(s->at + 2);
    if (strncmp(start, "std::", 5) || s->at < start + 5) add(s, o, start, (size_t)(s->at - start));
    else {
        /* The library's inline namespaces are no part of what a program writes. */
        const char *rest = start + 5;
        const size_t n = word_size(rest);
        if (rest[n] == ':' && (is_word(rest, n, "__cxx11") || is_word(rest, n, "__1") || is_word(rest, n, "__ndk1"))) rest += n + 2;
        say(s, &scope, "std::");
        add(s, &scope, rest, (size_t)(s->at - rest));
    }
    if (*s->at == '<') {
        piece arguments[SHORT_ARGUMENTS];
        char *texts[SHORT_ARGUMENTS], alias[32];
        size_t count = 0, kept;
        memset(arguments, 0, sizeof(arguments));
        ++s->at;
        while (!s->failed && !s->no_memory && *s->at != '>') {
            if (count == SHORT_ARGUMENTS || !*s->at) {
                s->failed = true;
                break;
            }
            piece *a = arguments + count++;
            say(s, a, "");
            part(s, a, ",>", depth + 1);
            while (a->size && a->data[a->size - 1] == ' ') a->data[--a->size] = 0;
            if (*s->at == ',')
                for (++s->at; *s->at == ' ';) ++s->at;
        }
        if (!s->failed && !s->no_memory) {
            ++s->at;
            for (size_t i = 0; i < count; ++i) texts[i] = arguments[i].data;
            kept = scope.size && !strchr(scope.data + 5, ':') ? needed(scope.data + 5, texts, count) : count;
            if (kept == 1 && scope.size && known_alias(scope.data + 5, texts[0], alias, sizeof(alias))) say(s, o, "std::"), say(s, o, alias);
            else {
                if (scope.size) add(s, o, scope.data, scope.size);
                say(s, o, "<");
                for (size_t i = 0; i < kept; ++i) {
                    if (i) say(s, o, ", ");
                    add(s, o, arguments[i].data, arguments[i].size);
                }
                say(s, o, ">");
            }
        }
        for (size_t i = 0; i < count; ++i) free(arguments[i].data);
    } else if (scope.size) add(s, o, scope.data, scope.size);
    free(scope.data);
}
static void copy_to(shortener *s, piece *o, char end)
{
    const char *stop = strchr(s->at + 1, end);
    if (!stop) s->failed = true;
    else add(s, o, s->at, (size_t)(stop + 1 - s->at)), s->at = stop + 1;
}
static void part(shortener *s, piece *o, const char *stops, unsigned depth)
{
    static const char *const operators[] = {"<=>", "<<=", ">>=", "->*", "<<", ">>", "<=", ">=", "->", "()", "[]", "<", ">", ","};
    if (depth > SHORT_DEPTH) s->failed = true;
    while (!s->failed && !s->no_memory) {
        const char c = *s->at;
        if (!c) {
            if (*stops) s->failed = true;
            return;
        }
        if (strchr(stops, c)) return;
        /* A function type of Microsoft's x86: int __cdecl(int), or int (__cdecl)(int). */
        if (depth && !strncmp(s->at, "(__cdecl)(", 10)) {
            s->at += 9;
            continue;
        }
        if (depth && !strncmp(s->at, "__cdecl(", 8)) {
            s->at += 7;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') {
            const char end[2] = {(char)(c == '(' ? ')' : c == '[' ? ']' : '}'), 0};
            add(s, o, s->at++, 1);
            part(s, o, end, depth + 1);
            if (!s->failed && !s->no_memory) add(s, o, s->at++, 1);
        } else if (c == '`' || c == '\'' || c == '"') copy_to(s, o, c == '`' ? '\'' : c);
        else if (c == '<') { /* <lambda_1>: a name of its own. */
            unsigned open = 0;
            const char *p = s->at;
            do {
                if (*p == '<') ++open;
                else if (*p == '>') --open;
                else if (!*p) s->failed = true;
            } while (!s->failed && (++p, open));
            if (!s->failed) add(s, o, s->at, (size_t)(p - s->at)), s->at = p;
        } else if (starts_word(c)) {
            const size_t n = word_size(s->at);
            if (s->at[n] == ' ' && (is_word(s->at, n, "class") || is_word(s->at, n, "struct") || is_word(s->at, n, "union") || is_word(s->at, n, "enum"))) s->at += n + 1;
            else if (is_word(s->at, n, "operator")) {
                add(s, o, s->at, n);
                s->at += n;
                for (size_t i = 0; i < sizeof(operators) / sizeof(*operators); ++i)
                    if (!strncmp(s->at, operators[i], strlen(operators[i]))) {
                        say(s, o, operators[i]);
                        s->at += strlen(operators[i]);
                        break;
                    }
            } else name(s, o, depth);
        } else if (c >= '0' && c <= '9') {
            const size_t n = word_size(s->at);
            add(s, o, s->at, n);
            s->at += n;
        } else add(s, o, s->at++, 1);
    }
}
xxdemangle_status xxdemangle_short_name(const char *text, char *output, size_t capacity, size_t *required_size)
{
    shortener s = {0};
    piece o = {0};
    const char *result = text;
    if (!text || (!output && capacity)) return XXDEMANGLE_STATUS_INVALID_ARGUMENT;
    if (strlen(text) > SHORT_LIMIT) return XXDEMANGLE_STATUS_LIMIT_REACHED;
    s.at = text;
    say(&s, &o, "");
    part(&s, &o, "", 0);
    if (s.no_memory) {
        free(o.data);
        return XXDEMANGLE_STATUS_OUT_OF_MEMORY;
    }
    if (!s.failed) result = o.data;
    const size_t size = strlen(result) + 1;
    if (required_size) *required_size = size;
    if (size <= capacity) memmove(output, result, size);
    free(o.data);
    return size <= capacity || !capacity ? XXDEMANGLE_STATUS_OK : XXDEMANGLE_STATUS_BUFFER_TOO_SMALL;
}
