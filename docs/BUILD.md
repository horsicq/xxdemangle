# Building xxdemangle

Requires CMake 3.20+ and a C11 compiler. No external libraries are needed.

Run from the `xxdemangle` directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The default standalone build includes a static library, `xxdemangle_cli`
and tests. Use `-DBUILD_SHARED_LIBS=ON` for a shared library, or
`-DXXDEMANGLE_BUILD_BOTH=ON` for both.
Link CMake applications with `xxdemangle::xxdemangle`.

Static targets default to `POSITION_INDEPENDENT_CODE=ON`, including the static
target created by `XXDEMANGLE_BUILD_BOTH`. This lets Linux shared libraries and
plugins embed the archive. The default does not change the global CMake setting.
An explicit `-DCMAKE_POSITION_INDEPENDENT_CODE=ON` or `OFF` is respected. A parent
project can also change the target's `POSITION_INDEPENDENT_CODE` property after
`add_subdirectory`. The static target is `xxdemangle` in the default build, or
`xxdemangle_static` when both variants are built with `BUILD_SHARED_LIBS=ON`.
Archives built with PIC disabled may fail to link into Linux shared objects.

## Shared CLI installations

On Linux and macOS, a standalone shared build gives the CLI a relative install
runtime path from `CMAKE_INSTALL_BINDIR` to `CMAKE_INSTALL_LIBDIR`. It uses
`$ORIGIN` on Linux and `@loader_path` on macOS, so a private install can be moved
as a whole, including when those directories are nested or contain spaces.

```sh
cmake -S . -B build-shared -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
  -DXXDEMANGLE_BUILD_PRIVATE_TESTS=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build-shared --config Release --parallel
cmake --install build-shared --prefix "$PWD/stage" --config Release
env -i "$PWD/stage/bin/xxdemangle_cli" _Z3foov
```

The final command prints `foo()`. The CLI uses the primary library target:
with `XXDEMANGLE_BUILD_BOTH=ON`, it needs runtime lookup only when
`BUILD_SHARED_LIBS=ON`.

An explicit `CMAKE_INSTALL_RPATH`, including an empty value, is preserved.
`CMAKE_SKIP_RPATH` and `CMAKE_SKIP_INSTALL_RPATH` disable the default. No default
is added when xxdemangle is included by a parent project, or when either install
directory is absolute or contains `..`. Such projects can set the CLI target's
`INSTALL_RPATH` property or configure the platform loader themselves. Custom
library install names may also require their own loader configuration. On Linux,
for example, `LD_LIBRARY_PATH="$PWD/stage/lib" "$PWD/stage/bin/xxdemangle_cli" _Z3foov`
supplies the library directory when the default runtime path has been disabled.

See the [README](../README.md) for usage.
