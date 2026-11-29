# Third-party components

Nestalis is under the MIT licence (file `LICENSE`). It uses these components, each under its own licence:

| Component | What for | Licence | Where |
|---|---|---|---|
| [Qt](https://www.qt.io) 5.15 / 6 (Core, Gui, Widgets, Network) | Desktop interface | LGPL v3 | Linked; not in this repository |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Polygon operations (offsets, unions, NFP) | Boost Software License 1.0 | Downloaded when building (CMake FetchContent) |
| [pugixml](https://github.com/zeux/pugixml) | Reading SVG (XML) | MIT | Downloaded when building (CMake FetchContent) |
| [Inter](https://rsms.me/inter/) | Interface typeface (outside Windows) | SIL Open Font License 1.1 | `apps/gui/theme/Inter-LICENSE.txt` |
| [GoogleTest](https://github.com/google/googletest) | Tests (not in the program) | BSD 3-Clause | Downloaded when building the tests |

## Qt and the LGPL

- **Linux (AppImage):** Qt is inside the AppImage as shared libraries, which can be replaced by others. The AppImage carries `LICENSE`, this file and the copyright and licence notices of Qt and of the other libraries it includes, in `usr/share/doc/nestalis/`.
- **Windows (`Nestalis.exe`):** Qt is linked statically so that the program is a single file. The LGPL v3 allows static linking when whoever receives the program can link it again against another version of Qt: since all of Nestalis's code is free and is in this repository with the instructions to build it (README, «Download and build»), anyone can build it with their own Qt, modified or not.
- Qt's source code is at <https://download.qt.io/archive/qt/>.
- **Whoever distributes the program** (a release, a download page) should put `LICENSE` and this file next to `Nestalis.exe` (for example in the same `.zip`), as the AppImage does inside.

## System libraries

The Windows executable links the MinGW-w64 runtime (libstdc++ and libgcc, under the *GCC Runtime Library Exception*; winpthreads, MIT/BSD licence). The AppImage also includes the libraries Qt needs that not every desktop has (for example ICU, HarfBuzz, libpng or zlib), each under its own free licence.
