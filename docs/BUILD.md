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

See the [README](../README.md) for usage.
