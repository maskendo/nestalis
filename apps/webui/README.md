# Nestalis on the web: the new interface

A web interface made for the browser, from the phone to the workshop's big screen, on top of
the same nesting engine as the desktop program. The engine alone is compiled to WebAssembly
(`apps/webengine`) and works in a Web Worker, so the page never waits for it: the nesting can be
watched as it improves and stopped at any moment, keeping the best layout found.

Everything runs in the visitor's browser: the drawings are never sent anywhere. The job is kept
by the browser (IndexedDB) and can be saved as a file.

## What it does (first version)

- **Parts**: DXF and SVG drawings (button, drag and drop, or *Open with* in the installed app),
  rectangles and discs, quantities, names.
- **Sheet**: material, thickness, size, gap between parts and edge margin.
- **Nest**: turns (none, 180°, 90°, 15°) and how long to look for a better layout; on every core
  when the page is cross-origin isolated, on one core otherwise.
- **The sheet**: drag, wheel, pinch and double click; one tab per sheet; the reusable remnant;
  on a phone held upright a wide sheet is shown turned, to fill the screen.
- **Cutting**: speeds, pierce time, lead-in, kerf and machine cost; time, length and cost per
  sheet, and the cutting order drawn on the sheet.
- **By hand**: drag a part to another place (it goes to the nearest free spot), turn it, copy it,
  fill the room left with it, take it to another sheet, remove it; overlaps show in red.
- **Simulation**: the head goes over the sheet in the machine's order, from ×1 to ×100.
- **Machine**: the program for any of the built-in postprocessors (ISO, GRBL, LinuxCNC, Mach3,
  Hypertherm, Fanuc, Sinumerik, ESSI, EIA…), with its comments in the page's language, and each
  sheet as DXF or SVG.
- **Quote and documents**: the price part by part (material by weight, machine time, margin), and
  the shop sheet and the quote to print or save as PDF.
- **Each part**: its own turns, urgent, filler, mirror, duplicate; undo and redo for everything.
- Five languages (English, Spanish, German, French, Chinese), installable, works offline.

Three layouts from the same pieces: computer (parts, sheet and settings side by side), tablet (a
rail with the five steps and a panel over the sheet) and phone (the sheet, a card with the result
and the five steps at the bottom).

## Build

```sh
source emsdk/emsdk_env.sh                 # Emscripten 5.0.5 (see apps/web/README.md)
apps/webui/build.sh site-webui            # the engine (with and without threads) and the page
apps/webui/build.sh site-webui site       # the same, with the classic version under clasico/
```

`build.sh` needs Node.js 20 or later. It builds the engine in `build-web/engine-st` and
`build-web/engine-mt` (`BUILD_DIR=…`), copies it to `public/engine/`, builds the page with Vite and
puts the site together (`make-site.py`). The site is static: any web server will do, as for the
classic version (`.htaccess`, `_headers` and `nginx.conf.example` come with it; on GitHub Pages
the page's service worker gives itself the headers that let the engine use every core).

To work on the page: build the engine once (as above), then

```sh
cd apps/webui
npm install
npm run dev        # http://localhost:5173, reloads as the code changes
```

`scripts/engine-check.mjs` checks the engine in Node.js (reading, nesting, program);
`scripts/post-words.py` takes the postprocessors' names in every language from the desktop's
translations.

## How it is made

| | |
|---|---|
| `../webengine/NestalisEngine.cpp` | The engine's functions for JavaScript (Embind): `importFile`, `nest`, `cut`, `sheetPlan`, `sheetDxf`, `postprocessors`, and `layout…` (the desktop's `ManualLayout`, for placing parts by hand). Millimetres, shapes as `Float64Array`. |
| `src/engine/` | The worker that loads the engine (with threads when it can), and the page's side: requests as promises; *Stop* ends the worker and keeps the best layout. |
| `src/state.ts` | The job (signals), what the buttons do, and keeping it in the browser. |
| `src/manual.ts`, `src/sim.ts`, `src/quote.ts`, `src/print.ts`, `src/history.ts` | Placing parts by hand, the simulation, the quote, the documents to print, undo and redo. |
| `src/ui/` | The interface (Preact): `App.tsx` (the three layouts), `Panels.tsx` (the five steps), `SheetView.tsx` (the sheet on a canvas). |
| `src/words.ts` | The words in every language, one line per text. |

The classic version (the whole desktop program in the browser, `apps/web`) stays available.
