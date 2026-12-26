# Third-party components

Nestalis is under the MIT licence (file `LICENSE`). It uses these components, each under its own licence:

| Component | What for | Licence | Where |
|---|---|---|---|
| [Qt](https://www.qt.io) 5.15 / 6 (Core, Gui, Widgets, Network) | The interface (desktop and web) | LGPL v3 | Linked; not in this repository |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Polygon operations (offsets, unions, NFP) | Boost Software License 1.0 | Downloaded when building (CMake FetchContent) |
| [pugixml](https://github.com/zeux/pugixml) | Reading SVG (XML) | MIT | Downloaded when building (CMake FetchContent) |
| [Inter](https://rsms.me/inter/) | Interface typeface (outside Windows) | SIL Open Font License 1.1 | `apps/gui/theme/Inter-LICENSE.txt` |
| [Noto Sans CJK SC](https://github.com/notofonts/noto-cjk) (a subset) | Chinese characters in the web version (a browser has no system fonts for them) | SIL Open Font License 1.1 | `apps/web/fonts/` (with `OFL.txt`) |
| [Emscripten](https://emscripten.org) (its runtime: libc, libc++, the JavaScript glue) | The web version (WebAssembly) | MIT / University of Illinois NCSA | Part of the web build; not in this repository |
| [Preact](https://preactjs.com) and [@preact/signals](https://github.com/preactjs/signals) | The web interface (`apps/webui`) | MIT | npm, bundled into the web site when it is built |
| [Inter](https://rsms.me/inter/) via [@fontsource-variable/inter](https://fontsource.org) | Typeface of the web interface | SIL Open Font License 1.1 | npm, bundled into the web site when it is built |
| [opentype.js](https://opentype.js.org) | Texts turned into parts (web interface) | MIT | npm, bundled into the web site when it is built |
| Inter, Oswald, Bebas Neue, Roboto Slab, Pacifico and Saira Stencil One | Typefaces for texts turned into parts (web interface) | SIL Open Font License 1.1 (see `apps/webui/public/fonts/LICENSES.txt`) | `apps/webui/public/fonts` |
| [Vite](https://vite.dev) and [TypeScript](https://www.typescriptlang.org) | Building the web interface (not in the site) | MIT / Apache 2.0 | npm, when building |
| [GoogleTest](https://github.com/google/googletest) | Tests (not in the program) | BSD 3-Clause | Downloaded when building the tests |
| [llama.cpp](https://github.com/ggml-org/llama.cpp) and [ggml](https://github.com/ggml-org/ggml) | Running the AI model that reads manuals, on the processor | MIT | Downloaded when building (CMake FetchContent), linked statically |
| [zlib](https://zlib.net) | Reading compressed PDFs | zlib licence | The system's (Linux) or Qt's own copy (Windows, web) |

**AI models** are not part of Nestalis: each user downloads the one they choose, from its makers' page on Hugging Face, under its own licence (Qwen3.5, SmolLM3 and Gemma 4: Apache 2.0; Phi-4-mini: MIT). See `docs/AI.md`.

### llama.cpp licence

```
MIT License

Copyright (c) 2023-2026 The ggml authors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Qt and the LGPL

- **Linux (AppImage):** Qt is inside the AppImage as shared libraries, which can be replaced by others. The AppImage carries `LICENSE`, this file and the copyright and licence notices of Qt and of the other libraries it includes, in `usr/share/doc/nestalis/`.
- **Windows (`Nestalis.exe`):** Qt is linked statically so that the program is a single file. The LGPL v3 allows static linking when whoever receives the program can link it again against another version of Qt: since all of Nestalis's code is free and is in this repository with the instructions to build it (README, «Download and build»), anyone can build it with their own Qt, modified or not.
- **Web (`Nestalis-web.zip`, `Nestalis-web.html`):** Qt is linked statically into the WebAssembly program, as on Windows and on the same terms: the code and the instructions to build it with any Qt are in this repository (`apps/web/README.md`). The site carries `LICENSE.txt` and this file next to `index.html`, and *Help › About › Licences of the components* shows it in the program.
- Qt's source code is at <https://download.qt.io/archive/qt/>.
- **Whoever distributes the program** (a release, a download page) should put `LICENSE` and this file next to `Nestalis.exe` (for example in the same `.zip`), as the AppImage does inside.

## System libraries

The Windows executable links the MinGW-w64 runtime (libstdc++ and libgcc, under the *GCC Runtime Library Exception*; winpthreads, MIT/BSD licence). The AppImage also includes the libraries Qt needs that not every desktop has (for example ICU, HarfBuzz, libpng or zlib), each under its own free licence.
