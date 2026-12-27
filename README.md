# xxdemangle

A C11 library and CLI for demangling C++, Rust, D, Swift, and other symbols.
Unsupported symbols are returned unchanged.

Run `xxdemangle_cli _Z3foov`. See the [build instructions](docs/BUILD.md) and
[public API](include/xxdemangle/xxdemangle.h). License: [MIT](LICENSE).

## Structured names

`xxdemangle_info_parse` and `xxdemangle_info_alloc` take a Microsoft or Itanium
C++ name apart instead of printing it. They read the mangled name itself; the
demangling functions and their output are not involved.

```c
xxdemangle_info *info;
char id[XXDEMANGLE_MAX_IDENTIFIER + 1];
if (xxdemangle_info_alloc("?area@Shape@@UEBAHXZ", XXDEMANGLE_MODE_AUTO, &info) == XXDEMANGLE_STATUS_OK) {
    /* info->kind == XXDEMANGLE_SYMBOL_MEMBER_FUNCTION, scope "Shape", name "area",
     * public, virtual, const, __cdecl, result int, no parameters */
    xxdemangle_identifier(info, 0, id, sizeof(id), NULL); /* Shape__area */
    xxdemangle_free(info);
}
```

The result has the kind (function, constructor and its variant, operator,
vtable, RTTI record, guard, thunk with its offsets, string literal, dynamic
initializer, ...), scope and name as text and as `parts`, the parameters and the
result as `xxdemangle_type` trees, and the qualifiers. It is one block: free it
once, or let `xxdemangle_info_parse` build it in a buffer of yours.

A field states what the name states and nothing else:

| | Microsoft | Itanium |
| --- | --- | --- |
| Access, virtual, static, calling convention | stated | not stated |
| Result type | stated, except for constructors and destructors | templates and conversions only |
| Member or namespace function | stated | `SCOPED_FUNCTION`, unless qualifiers, a constructor or the like prove a member |
| Type of a variable | stated | not stated |
| `class`, `struct`, `union`, `enum` | stated | `NAMED`, or `RECORD` for a template |
| Size of `long` | 32 bits | not stated, except in mode `gcc-win` |

- `parameters` are the declared ones. `this` (see `has_this`), a hidden pointer
  for a returned structure, and the hidden arguments of constructors with
  virtual bases do not appear.
- `parameters_complete` is 0 when a type was not understood (kind `UNKNOWN`, for
  example a vector type) or when a name has two readings: GCC and Clang number
  their substitutions differently after `sr`.
- `this_offset` of a thunk is what it adds to `this`, for both schemes.
- An RTTI name string of the Microsoft ABI (`.?AVShape@@`) can be passed as it
  is; put `_ZTS` in front of an Itanium one (`5Shape`).
- Damaged names return `UNRECOGNIZED` or `LIMIT_REACHED`. Nesting, work and
  memory for one name are bounded.

`xxdemangle_identifier` makes a C identifier: `Shape__ctor`, `Shape__dtor`,
`Shape__operator_add`, `Shape__vtable`. Overloads get the same one; the option
`XXDEMANGLE_IDENTIFIER_PARAMETERS` appends the parameter types and
`XXDEMANGLE_IDENTIFIER_HASH` a hash of the mangled name.
