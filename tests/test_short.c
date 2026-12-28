/* Copyright (c) 2026 hors<horsicq@gmail.com>
 * SPDX-License-Identifier: MIT */
#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void check(const char *text, const char *expected)
{
    char out[1024];
    size_t size = 0;
    if (xxdemangle_short_name(text, out, sizeof(out), &size) != XXDEMANGLE_STATUS_OK || strcmp(out, expected) || size != strlen(expected) + 1) {
        fprintf(stderr, "%s\n  is      %s\n  must be %s\n", text, out, expected);
        ++failures;
    }
}
int main(void)
{
    char small[4] = "abc";
    size_t size;
    check("std::vector<int, std::allocator<int>>", "std::vector<int>");
    check("class std::function<int __cdecl(int)>", "std::function<int (int)>");
    check("std::function<int (__cdecl)(int)>", "std::function<int (int)>");
    check("std::function<int (__cdecl*)(int)>", "std::function<int (__cdecl*)(int)>");
    check("int __cdecl f(int)", "int __cdecl f(int)");
    check("std::operator+<char>(char)", "std::operator+<char>(char)");
    check("class std::vector<int, class std::allocator<int>>", "std::vector<int>");
    check("class std::basic_string<char, struct std::char_traits<char>, class std::allocator<char>>", "std::string");
    check("std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>>", "std::string");
    check("std::__1::basic_string<wchar_t, std::__1::char_traits<wchar_t>, std::__1::allocator<wchar_t>>", "std::wstring");
    check("std::basic_string_view<char, std::char_traits<char>>", "std::string_view");
    check("std::map<int, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>>, std::less<int>, std::allocator<std::pair<int const, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>>>>>",
          "std::map<int, std::string>");
    check("class std::map<int, int, struct std::less<int>, class std::allocator<struct std::pair<int const, int>>>", "std::map<int, int>");
    check("std::unordered_map<int, int, std::hash<int>, std::equal_to<int>, std::allocator<std::pair<int const, int>>>", "std::unordered_map<int, int>");
    check("class std::unique_ptr<struct Shape, struct std::default_delete<struct Shape>>", "std::unique_ptr<Shape>");
    check("class std::vector<class std::vector<int, class std::allocator<int>>, class std::allocator<class std::vector<int, class std::allocator<int>>>>", "std::vector<std::vector<int>>");
    /* What a program chose itself stays. */
    check("std::vector<int, Pool<int>>", "std::vector<int, Pool<int>>");
    check("std::vector<int, std::allocator<long>>", "std::vector<int, std::allocator<long>>");
    check("std::map<int, int, std::greater<int>, std::allocator<std::pair<int const, int>>>", "std::map<int, int, std::greater<int>>");
    check("mine::vector<int, std::allocator<int>>", "mine::vector<int, std::allocator<int>>");
    check("std::pmr::vector<int, std::allocator<int>>", "std::pmr::vector<int, std::allocator<int>>");
    /* In a function's text. */
    check("void __cdecl f(class std::vector<int, class std::allocator<int>> &, int)", "void __cdecl f(std::vector<int> &, int)");
    check("std::vector<int, std::allocator<int>>::_M_realloc_insert(int*, int const&)", "std::vector<int>::_M_realloc_insert(int*, int const&)");
    check("bool operator<(A const&, std::vector<int, std::allocator<int>> const&)", "bool operator<(A const&, std::vector<int> const&)");
    check("std::ostream& operator<< <char>(int)", "std::ostream& operator<< <char>(int)");
    check("A::operator->() const", "A::operator->() const");
    check("std::function<int (int)>::operator()(int) const", "std::function<int (int)>::operator()(int) const");
    check("class <lambda_1a2b>::operator()(void)", "<lambda_1a2b>::operator()(void)");
    check("struct `anonymous namespace'::A", "`anonymous namespace'::A");
    check("f(int)::{lambda(int)#1}::operator()(int) const", "f(int)::{lambda(int)#1}::operator()(int) const");
    check("structure<classic>", "structure<classic>");
    /* Not understood: as it was. */
    check("class std::vector<int", "class std::vector<int");
    check("class a(", "class a(");
    check("", "");
    if (xxdemangle_short_name("class abcdef", small, sizeof(small), &size) != XXDEMANGLE_STATUS_BUFFER_TOO_SMALL || size != 7 || strcmp(small, "abc")) ++failures;
    if (xxdemangle_short_name(NULL, small, sizeof(small), NULL) != XXDEMANGLE_STATUS_INVALID_ARGUMENT) ++failures;
    return failures != 0;
}
