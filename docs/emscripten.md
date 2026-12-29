---
icon: simple/webassembly
---

# Emscripten (WebAssembly)

@page emscripten Emscripten (WebAssembly)
@details
@auisourcemarker
Emscripten is a compiler that converts C and C++ code into WebAssembly, allowing it to run efficiently in web browsers.
It emulates a POSIX operating system and supports the C standard library. Now Emscripten can also be used for non-web
applications due to new technologies like WebAssembly System Interface (WASI) and runtimes.

!!! bug "Early Access Feature"

    At the moment, support of WebAssembly in AUI Framework is in early stage and lacks a lot of features.

## Build for the browser

Activate an Emscripten SDK, then configure the AUI checkout with its CMake toolchain.

```sh
emcmake cmake -S . -B build-web -G Ninja -DAUI_BUILD_EXAMPLES=TRUE
cmake --build build-web --target aui.example.button1
```

Serve the generated HTML, JavaScript and WebAssembly together over HTTP. From the build directory
you can start a local server for the files in `bin`.

```sh
python3 -m http.server 8000 --directory bin
```
