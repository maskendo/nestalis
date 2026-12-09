# Nestalis in a web browser (a first test)

A small window with the real nesting engine, built with Qt for WebAssembly: open a DXF (or the
example), choose the sheet and the copies, nest, look at the sheets and download them as SVG.
Everything runs on the visitor's computer; the drawing is not sent anywhere.

This is a test of the way to `app.nestalis.com`, not the full program: the desktop window
(`apps/gui`) is not built for the web yet.

## Build

You need Emscripten and a Qt 6 built for WebAssembly (with the same Qt 6 for the desktop, as
"host" Qt, for moc and rcc).

```sh
# the engine alone, to compare its speed with the desktop (run with node)
emcmake cmake -S . -B build-wasm -DNESTALIS_BUILD_GUI=OFF -DNESTALIS_BUILD_TESTS=OFF -DNESTALIS_BUILD_SHARED=OFF
cmake --build build-wasm --target nestbench
node build-wasm/nestbench.js examples/cad_parts.dxf 4 1000 600 20 1

# the window for the browser
<qt-wasm>/bin/qt-cmake -S apps/web -B build-web -G Ninja
cmake --build build-web
```

The page is `build-web/nestalis_web.html`, with `nestalis_web.js`, `nestalis_web.wasm` and
`qtloader.js` beside it. A browser does not load WebAssembly from a file opened by double click:
serve the folder (for example `python3 -m http.server` in it) and open
`http://localhost:8000/nestalis_web.html`. Add `?demo` to nest the example at once.

## Notes

- Built without threads: the engine uses one core (`usableThreads` in `NestingSolver.cpp`).
  Threads in the browser need the server to send the headers
  `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`.
- `main_shim.c`: with Emscripten 3.1.6 and clang 15 (Ubuntu 24.04's packages), a
  `main (int argc, char **argv)` is not called by the page; this small "main" passes the call on.
