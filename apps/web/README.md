# Nestalis in a web browser

The whole program (the same window as on the desktop) built with Qt for WebAssembly. Everything
runs in the visitor's browser: the drawings are never sent anywhere.

## Build (Qt 6.12, the official packages)

Two builds of the same program: one using every core of the processor (threads), one for pages
that cannot have threads. The page picks the right one by itself.

```sh
# Emscripten, the version Qt 6.12 is built with
git clone https://github.com/emscripten-core/emsdk && emsdk/emsdk install 5.0.5 && emsdk/emsdk activate 5.0.5
source emsdk/emsdk_env.sh
# Qt for WebAssembly, both kinds, and the desktop Qt of the same version (its tools)
pip install aqtinstall
aqt install-qt all_os wasm 6.12.1 wasm_multithread --autodesktop -O ~/Qt
aqt install-qt all_os wasm 6.12.1 wasm_singlethread -O ~/Qt

apps/web/build-web.sh site    # both builds, the single page, and the site
```

`build-web.sh` takes Qt from `~/Qt/6.12.1` (`QT_WASM=…` for another folder), builds in
`build-web/` (`BUILD_DIR=…`) and passes `NESTALIS_CMAKE_ARGS` to CMake (for example
`"-DNESTALIS_HOMEPAGE=https://… -DNESTALIS_DONATE_URL=https://…"`). The release workflow does
the same on GitHub.

<details><summary>The same by hand</summary>

```sh
common="-G Ninja -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=$HOME/Qt/6.12.1/gcc_64 -DBUILD_SHARED_LIBS=OFF \
        -DNESTALIS_BUILD_SHARED=OFF -DNESTALIS_BUILD_TESTS=OFF -DNESTALIS_GUI_CHECKS=OFF"
~/Qt/6.12.1/wasm_multithread/bin/qt-cmake -S . -B build-mt $common -DCMAKE_CXX_FLAGS=-pthread -DCMAKE_C_FLAGS=-pthread
~/Qt/6.12.1/wasm_singlethread/bin/qt-cmake -S . -B build-st $common
~/Qt/6.12.1/wasm_singlethread/bin/qt-cmake -S . -B build-single $common -DNESTALIS_WEB_SINGLE_FILE=ON
for b in build-mt build-st build-single; do cmake --build $b --target nestalis_gui; done
python3 apps/web/make-site.py --mt build-mt/apps/gui --st build-st/apps/gui --out site \
        --single build-single/apps/gui/Nestalis.js --single-out Nestalis-web.html
```

</details>

`site/` is the whole web site: static files for any web server, nothing to set up there
(`site/LEEME.txt` says how to upload it, e.g. to Hostinger; the settings for Apache / LiteSpeed,
nginx, Netlify and Cloudflare Pages are in it, for every core from the first visit). The program
goes as `Nestalis.wasm.gz` (13 MB instead of 40) and the page unpacks it itself
(`DecompressionStream`), so no server compression settings are needed. To try it:
`python3 site/serve.py`, then open `http://localhost:8000`.

**The single page** (`Nestalis-web.html`, opens with a double click, no server): the one-core
build with the program inside its JavaScript (`-DNESTALIS_WEB_SINGLE_FILE=ON`), and the page
around it; it has no service worker, so no threads and no installing.

## The site

- `index.html` — the page: Nestalis's colours and logo, the real progress of the download, the
  texts in the browser's language (es, en, de, fr, zh). It chooses the build: with threads when
  the page is *cross-origin isolated*, otherwise the one-core one.
- `sw.js` — the service worker: the program is kept by the browser (the second visit opens at
  once, also without the internet; a new version shows a notice to update), and it adds the two
  headers that give threads (`Cross-Origin-Opener-Policy`, `Cross-Origin-Embedder-Policy`) on
  servers that do not send them (GitHub Pages, `python -m http.server`…): the first visit then
  opens twice.
- `manifest.webmanifest`, `assets/` (the icons) — the installable app (Chrome, Edge: Help › Install Nestalis
  as an app): its own window and icon, and it opens the computer's `.nestalis`, `.dxf`, `.svg`
  and machine programs (file handlers). The icons are drawn by `make-icons.py`.
- `app/mt/`, `app/st/` — the two builds. Their addresses carry the version (`?v=…`), so the
  browser keeps them for good and a new version never mixes with the old one.

## How the browser differs from the desktop

- **Files** (`apps/gui/FileDialogs.cpp`; on the desktop the same calls are Qt's usual windows):
  - Chrome and Edge (File System Access): opening and saving use the computer's own windows, and
    **Save writes into the very file** opened or saved (also one dropped onto the page, or opened
    with the installed app). The browser remembers those files from one day to the next (the
    handles are kept in IndexedDB; it asks once for permission to write).
  - Firefox and Safari: the browser's file picker, and saving goes to the downloads.
  - The files opened or saved are also kept by the browser, so **Open recent** still works the next
    day (the 40 newest).
- **Send to the machine**: Chrome and Edge write the programs straight into the machine's folder,
  chosen once (the USB stick, its shared folder), as on the desktop. Firefox and Safari download
  them. The connection window offers only the virtual machine: a web page cannot reach a cable or
  the network.
- **Settings** are kept by the browser (localStorage), and Nestalis's own files (own parts,
  stock, job log, the copy to recover the work) in IndexedDB. Closing the tab with changes not
  saved asks first. Two tabs at once would write over each other: the second one says so first.
- **If threads fail** (a phone that cannot give that much shared memory, say), the page opens
  again on one core by itself; `?threads=0` in the address asks for one core.
- **Keys**: while Nestalis is open, its shortcuts are its own (Ctrl+S saves the project, not the
  page; F5 nests, it does not reload). Copy, cut and paste, the developer tools, full screen and
  the keys a browser never gives a page (Ctrl+W, Ctrl+N, Ctrl+T) stay the browser's.
- **No local AI model** (several GB): an AI server can still be connected.
- **Changing the language** opens the page again in the new language.

## Fixes around Qt

- Qt's keyboard focus: a click on a window that was already active left the keyboard nowhere
  (Escape, Enter, shortcuts stopped). The page gives it back (`index.html`).
- `qt/` — the patch for Qt 6.4.2 used before the official packages (windows inside windows that
  wait for an answer froze the page; Qt 6.5 and later handle it themselves). Kept to build with
  Ubuntu 24.04's own packages, without downloads (`qt/build-qt-wasm.sh`).

## Checks

`tests/web/walk.py` walks through the page in a headless Chrome: steps on the command line (click,
keys, typing, pictures, a file to the picker, a drop, a new tab, JavaScript). `FSA_STUB=1` makes
Chrome's file windows give files of the page's private storage, so what Save writes can be read
back; `NO_SW=1` blocks the service worker (the one-core build).
