# Nestalis in a web browser

The whole program (the same window as on the desktop) built with Qt for WebAssembly. Everything
runs in the visitor's browser: the drawings are never sent anywhere.

## Build

Qt for WebAssembly is built once from Ubuntu 24.04's packages (no other downloads), with a small
fix of ours (see `qt/`):

```sh
sudo apt install emscripten qt6-base-dev qt6-base-dev-tools dpkg-dev cmake ninja-build
# deb-src must be enabled in /etc/apt/sources.list.d/ubuntu.sources ("Types: deb deb-src")
sh apps/web/qt/build-qt-wasm.sh ~/qt-wasm-work ~/qt-wasm        # about an hour

export EMSDK=~/qt-wasm-work/emsdk
~/qt-wasm/bin/qt-cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DNESTALIS_BUILD_TESTS=OFF -DNESTALIS_BUILD_SHARED=OFF
cmake --build build-web --target nestalis_gui
```

The page is `build-web/apps/gui/`: `Nestalis.html`, `Nestalis.js`, `Nestalis.wasm`, `qtloader.js`
and `nestalis-logo.png`. Put these five files on any web server (they are static files). Serve
`.wasm` as `application/wasm` and compressed (gzip or brotli): about 30 MB become about 10.

To try it on your computer: `python3 -m http.server` in that folder, then open
`http://localhost:8000/Nestalis.html`.

## How the browser differs from the desktop

- **Opening a file** is the browser's own file picker; **saving** (projects, programs, PDF,
  DXF…) goes to the browser's downloads (`apps/gui/FileDialogs.cpp`: on the desktop the same
  calls are Qt's usual windows).
- **Send** downloads the programs, to take them to the machine. The connection window offers
  only the virtual machine: a web page cannot reach a folder, a cable or the network.
- **Settings** are kept by the browser (localStorage), and Nestalis's own files (own parts,
  stock, job log, the copy to recover the work) in its database (IndexedDB): they are there the
  next time the page opens. Closing the tab with changes not saved asks first.
- **No local AI model** (several GB): an AI server can still be connected.
- **One core**: nesting runs without threads (the page stays alive: it lets the browser redraw
  now and then). Threads would need the server to send `Cross-Origin-Opener-Policy: same-origin`
  and `Cross-Origin-Embedder-Policy: require-corp`, and Qt built with them.
- **Changing the language** opens the page again in the new language.

## The fix to Qt 6.4.2 (`qt/qtbase-6.4.2-wasm-nested-dialogs.patch`)

Windows that wait for an answer (`exec()`), one inside another (a question or a menu inside the
postprocessors window), froze the page:

- the clicks and keys were handled straight from the browser's event, where a second wait is not
  possible: they now go through Qt's event loop, so each window waits in turn;
- Qt decided it could wait by counting every queued event, also those only an outer loop may
  deliver (`deleteLater()` from before the window opened): it looped for ever without waiting.
  It now decides as on the desktop.

Newer Qt versions (6.5 and later) handle this themselves.

## Checks

`tests/web/` has the walk-through used in a headless Chrome (load, open a DXF with the picker,
nest, save and send as downloads, nested windows, accents, reopen the page).
