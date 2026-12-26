# Nestalis — documentation

**Free nesting and cutting software for sheet metal, wood, plastic and textile workshops.** Nestalis places parts on sheets with as little waste as possible, plans the cut, simulates it, writes the program for your machine's control and prints the documents the workshop needs. It runs on Linux, Windows and in a web browser, in English, Spanish, German, French and Chinese, and it is open source under the MIT licence: free, for everyone, for good.

*Leer en español: [DOCUMENTACION.md](DOCUMENTACION.md). The summary of the project is the [README](../README.md).*

![Nestalis: the example job nested on five sheets](images/nestalis.png)

It is made of two parts:

- **The engine** (`include/`, `src/`): a C++20 library for nesting arbitrary shapes (no-fit polygons computed on an integer grid with Clipper2, a greedy placer and a sheet-by-sheet search), cutting plans, postprocessors and a CNC program reader. It has no GUI dependency.
- **The desktop application** (`apps/gui/`): a Qt program that a workshop can use every day, from the part list to the machine. The same program also runs in a web browser (`apps/web/`), installable and without the internet once opened.

| Part | State |
|---|---|
| SVG and DXF import (`SvgParser`, `DxfImport`) | Works: lines, arcs, circles, polylines with bulges, ellipses, splines, texts with names and quantities; Z and each entity's plane (arcs drawn from below, parts on XZ or YZ) |
| NFP / IFP (`NfpEngine`) | Works, checked against a brute-force oracle |
| Nesting (`NestingSolver`) | Works: several sheets, rotations, gaps, margins, parts inside the holes and hollows of others |
| Optimisation (`NestingSolver`) | Works: sheet-by-sheet local search over order and rotations, on several threads |
| Cutting plan (`CutPlan`) | Works: cutting order, straight or arc lead-ins, lead-outs, kerf, micro-joints, overcut, common line, engraving, skeleton cut, head shield, time and cost |
| Head shield (`HeadShield`) | Works: which pieces may tip on the slats, and travel moves that go round them |
| Part check (`PartCheck`) | Works: holes, webs, slots and notches narrower than the thickness, places thinner than the kerf, parts that do not fit |
| 3D (`Model3D`) | Works: points in space, the part as a solid (its outline with the sheet's thickness), folded along its bend lines (angle, inside radius, K factor), STL and OBJ |
| Sheet metal (`SheetMetal`) | Works: bend allowance, setback and deduction; the flat pattern of a profile or a tray from its sizes (outside or inside); what the press brake will find hard; the press brake (V die, force 1.42 · Rm · t² · L / V, longest bend) and each bend's length, force, flanges, backgauge and a suggested order |
| Postprocessors (`PostProcessor`) | 15 built in (ISO, GRBL, LinuxCNC, Mach3/4, Hypertherm, Fanuc, Sinumerik, router, ESSI, EIA plasma, MASSO, Fagor 8055, Marlin, DXF per sheet, HP-GL) and your own, learned from a program (`PostLearner`) or from a manual |
| Manual reader (`ManualAssistant`) | Works: rules in five languages and, if one is given, a language model whose every answer must quote the manual |
| Cutting tables (`CutTable`) | Works: material families in five languages, rows worked out between thicknesses, CSV both ways, five typical tables |
| Program reader (`ProgramReader`) | Reads G-code, HP-GL and DXF programs back for the viewer |
| Desktop application (`apps/gui`) | Works, in five languages |

## Download and build

[![Build](https://github.com/maskendo/nestalis/actions/workflows/build.yml/badge.svg)](https://github.com/maskendo/nestalis/actions/workflows/build.yml) [![Latest version](https://img.shields.io/github/v/release/maskendo/nestalis)](https://github.com/maskendo/nestalis/releases/latest) [![MIT licence](https://img.shields.io/badge/licence-MIT-blue)](../LICENSE)

**Download:** [the latest version](https://github.com/maskendo/nestalis/releases/latest) · **Use it in the browser:** <https://maskendo.github.io/nestalis/>

Ready-made programs: `Nestalis.exe` for Windows (one file, no installation) and `Nestalis-x86_64.AppImage` for Linux (one file: `chmod +x` and double click; it needs glibc 2.39 or newer: Ubuntu 24.04, Debian 13, Fedora 40, Mint 22 and later).

**In a web browser:** the whole program, nothing to install, and the drawings never leave the computer. `Nestalis-web.html` opens with a double click; `Nestalis-web.zip` is the site to put on any web server (it uses every core of the processor, works without the internet after the first visit and installs as an app in Chrome and Edge). How it is built and how it differs from the desktop: [apps/web/README.md](../apps/web/README.md).

**The web interface** (from 0.8.0, the page that opens first on the site): made for the browser, the tablet and the phone, on top of the same engine compiled to WebAssembly. Parts (DXF, SVG, rectangles and discs), sheet, nesting (it never freezes the page; *Stop* keeps the best layout), cutting (time, cost, cutting order) and the machine program, in five steps; parts can be moved, turned and copied by hand on the sheet, the cut is simulated, and the quote and the shop sheet print or save as PDF. From 0.10.0 it also has a shapes library, a part editor, texts and pictures as parts, the part check, zones, stock and sheet comparison, cutting tables, postprocessors of one's own, the program check, labels and part drawings. Bent parts, the 3D views, the program viewer and sending to the machine are still only in the desktop program and the classic version. The whole program above stays on the site as the classic version (`clasico/`). See [apps/webui/README.md](../apps/webui/README.md).

To build it yourself:

```bash
git clone https://github.com/maskendo/nestalis.git && cd nestalis
cmake -B build -S .            # Release by default
cmake --build build -j
ctest --test-dir build
```

The desktop application needs Qt 6 or Qt 5.15 (Widgets and Network). If CMake does not find Qt it builds the rest and says so; point it to Qt with `-DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"`.

**Linux.** On Ubuntu, Debian or Mint:

```bash
sudo apt install build-essential cmake ninja-build qtbase5-dev qtbase5-dev-tools zlib1g-dev
cmake -S . -B build -G Ninja
cmake --build build
./build/apps/gui/Nestalis
sudo cmake --install build      # optional: program, icon and entry in the applications menu
```

On Fedora: `sudo dnf install gcc-c++ cmake ninja-build qt5-qtbase-devel zlib-devel`. To use a serial port (GRBL or DNC) the user must be in the `dialout` group (`sudo usermod -aG dialout $USER`); Nestalis says so when connecting otherwise.

**AppImage:** `packaging/linux/make-appimage.sh build dist`, with [appimagetool](https://github.com/AppImage/appimagetool) in the `PATH`.

**Windows.** With Visual Studio and Qt 5.15 or 6, or with MinGW. The `.exe` that is distributed is built with MinGW and static Qt: a single file, no DLLs.

**Continuous integration.** `.github/workflows/build.yml` builds and tests on Linux and Windows on every change, runs the application checks and a command-line run, and keeps the AppImage and the Windows folder as artefacts.

| CMake option | Default | What for |
|---|---|---|
| `NESTALIS_BUILD_GUI` | `ON` | Build the Qt application |
| `NESTALIS_BUILD_SHARED` | `ON` | `ON` = shared library; `OFF` = static (single executable) |
| `NESTALIS_BUILD_TESTS` | `ON` | Build the engine tests |
| `NESTALIS_GUI_CHECKS` | `OFF` | Build `nestalis_gui_checks`, the automated checks of the application |
| `NESTALIS_AI` | `ON` | Read manuals with a local AI model: downloads and builds [llama.cpp](https://github.com/ggml-org/llama.cpp) (MIT) for the processor |
| `NESTALIS_LLAMA_SOURCE` | *(empty)* | A llama.cpp source tree on disk, instead of downloading version `NESTALIS_LLAMA_TAG` |

## The desktop application

The window reads from left to right, in the order of the work, and fits on one screen (from 1440 × 900 up, nothing scrolls). Each block has a number:

| Area | Block | What is done there |
|---|---|---|
| Left | **1 · Parts** | What you want to cut. **Add** (the blue button) brings parts in every way: files, library, drawing, text, image, part list. |
| Centre | View | The sheets as they are, in both modes. Under it, the **figures of the job**: parts, sheets, density, machine time, cost, pierces and the time it would finish if started now. |
| Right | **2 · Sheet** | Format, size, edge and gap; the **stock** and **compare formats** buttons in its title. |
| | **3 · Placement** | **Automatic** or **Manual** (the switch is in its title), rotations, optimisation time and **Nest**. |
| | **4 · Cut** | The **machine** (click to set it up), the cutting order and the options as chips: path, remnant line, numbers, bend lines, common line, skeleton. **Simulate** in its title. |
| | **Result report** | One button under the cut: it unfolds the result in words over the view. |

**Result report** (the button under Cut, F7, View › Result report, or a click on any figure) unfolds the result in words over the view: remnant, warnings, metres of cut, programs and the machine time of each sheet, with **Export** in its title. When there is something to look at (parts that do not fit, overlaps, a nesting out of date) the button turns orange («Something needs a look») and the parts figure shows «475 / 486». The blocks on the right fold with a click on their name (remembered), for small screens (on a 768-pixel-high screen, fold one). The brand is at the left of the menu bar and **Find a function** (Ctrl+K) at its right.

**Help.** **F1**, or the **?** at the right of the ribbon's tabs, opens the **user manual** ([docs/MANUAL.md](MANUAL.md); in Spanish, [docs/MANUAL.es.md](MANUAL.es.md)): first steps, each part of the work, and common problems, with a search. The windows of the machine, postprocessors, cutting tables and AI models have a **Help** button that opens their topic. On an empty job, a card over the sheet shows the **four steps** and opens a ready example.

Above it, a **ribbon** holds what is used most, in **tabs that follow the steps of the work**: **Start** (open, save, export, and the whole work in one row: Library, Draw, Nest, Simulate, Postprocessors, Send), **Parts**, **Placement** (with View), **Cut** (machine, cutting tables, postprocessors, the program and how it cuts) and **Documents**; at the right of the tabs, find a command, shortcuts, language and theme. Each tab has few enough buttons to show them all with their text; the tab used last is kept. Its buttons are the same actions as the menus (File, Edit, Parts, Placement, View, Cut, Help), so text, shortcut and state always match. Only in a narrow window do the small buttons keep just their icon, and then the big ones too, instead of cutting the text. What the ribbon already has is not repeated in the blocks: exports, documents, G-code and sending are in the ribbon (and in **Export** of the report).

- **Keyboard shortcuts** (Ctrl+/) lists every shortcut, plus the keys of the view and of the simulation.
- **Find a function** (Ctrl+K): a command palette. Type a few letters of what you want («remnant», «save», «measure») and press Enter. Case and accents do not matter, and letters in order with gaps work too: «spr» finds *Save project*. Functions that cannot be used right now come last, in grey.

### Projects

**Save project** (Ctrl+S) keeps the whole job in a `.nestalis` file (readable JSON): the part list and quantities, the sheet, margin and gap, rotations and optimisation time, the exact placement (nested or by hand), the machine with all its settings, the job data and the view options. Opening it (Ctrl+O, or dragging it onto the window) brings everything back without nesting again. Coordinates are kept in internal units: nothing is rounded.

- **Autosave.** Every minute, with unsaved changes, a copy goes to the program's data folder. If Nestalis was not closed properly, it offers to **recover** the work at the next start.
- **Open recent** remembers the last ten projects and drawings. The title shows the project's name, with a dot (•) when there are unsaved changes; Nestalis asks before losing them.
- A project whose placement is damaged still opens with its part list, and says so.

### 1 · Parts

- **Open…** imports parts from **SVG or DXF** files (or drag them onto the window).
  - **SVG:** each closed outline is a part, inner outlines are holes; quantities (`data-cantidad`) are kept.
  - **DXF** (from any CAD): lines, arcs, circles, polylines (with bulges), ellipses and splines. Loose pieces are chained into closed outlines; an outline inside another is a hole, and one inside a hole is another part. A text inside a part names it, and «bracket x4», «4x bracket» or «bracket 4 pcs» ask for 4. Identical parts drawn several times become one with its quantity. Units come from the header (`$INSUNITS`). The third coordinate is read too: arcs, circles and polylines that a 3D CAD writes seen from below (extrusion 0, 0, −1) are turned the right way round instead of coming mirrored, and a part drawn on another plane (XZ, YZ or tilted, as flat patterns from a 3D model often are) is laid flat; the message after opening says so. Lines on a layer for bend lines or marking (a name with BEND, FOLD, PLEG, BIEG, KANT, PLIAGE, MARK, ENGRAV, SCRIBE, ETCH…: «BEND_UP», «Plegado», «Biegelinien») are not outlines: they stay on their part as **bend lines**, to be engraved (see 4 · Cut). A bend layer gives the **angle** when its name says it with a direction or a unit: «BEND_UP_45», «PLIEGUE_ABAJO_135», «FOLD 30DEG» (90° otherwise; down when the name says DOWN, ABAJO, UNTEN, BAS…); texts on a bend layer («UP 90°») do not name the part. Open outlines and unexploded blocks are reported and ignored.
- **Part library…** (Ctrl+B): **40 parametric shapes** of fabrication work. Choose the shape, type the sizes, see the part and add it with its name and quantity. Groups: plates (rectangle, grid of holes, slotted plate, chamfered plate, base plate, frame, perforated sheet, trapezoid, triangle), round (washer, open washer, ellipse, semicircle, eccentric, lightened wheel, ring sector, polygon), flanges and joints (flange, square flange, oval flange, lifting lug, corner plate), profiles and stiffeners (L bracket, slotted bar, gusset, T plate, U and Z parts, cross), mechanical (gear, chain sprocket ISO 606, keyed wheel DIN 6885, rack, link, lever) and decoration (star, arrow, heart, moon, drop). It has a search box; sizes that cannot be (a hole bigger than the part, bolts that touch) are refused with the reason.
  - **My parts:** right click on a part of the list › **Save in my library** keeps it for any other job.
- **Text to parts…** (Ctrl+Shift+T): each letter as a part (signs, 3D letters), or a plate with the text cut out.
- **Image to part…** (Ctrl+Shift+I): traces the outline of a PNG, JPG, BMP, GIF or WebP (a logo, a drawing), with threshold, smoothing and real width.
- **Press brake…** (Cut menu, or the *Documents* group of the ribbon): the press brake the bent parts go to: the **V opening** (Auto: 6 t up to 3 mm, 8 t up to 10 mm, 10 t above), the **longest bend** it takes, its **force** in tonnes, the **material** (S235, S355, galvanised, stainless 304, aluminium, or any tensile strength), the **inside radius** (or *From the V*: V / 6) and the **K factor** — **Measure…** works it out from a test strip: type the strip's length before bending, the angle and the two legs measured after (outside or inside), and it gives the K factor of your own tools and material with its bend allowance and deduction (`kFactorFromTest`). The **time** at the press brake (a set-up for each kind of part, seconds a bend) and its **cost per hour** go into the quote (a line with the minutes and the cost, shared out over the parts), the part details and each page of the bending sheet («about 25 min at the press brake»). It shows what they give for the job's thickness: V, radius, shortest flange (0.7 · V), tonnes a metre and the longest bend it can press. With *Check each bend's length and force*, *Check the parts* (F8) flags bends longer than the press brake or heavier than it can press; the part details give the force of the heaviest bend, and the bent part wizard the force per bend.
- **Export flat patterns (DXF)…** (File › Export): the parts of the list, flat and side by side, for any CAD or for another shop: outlines on CUT, holes on HOLES, each bend line on the layer of its direction and angle (**BEND_UP_90**, **BEND_DOWN_45**, BEND_UP_22.5), marking lines on MARK, «UP 90°» beside each bend and each part's name with its copies («bracket x4») inside it. Nestalis opens it back with the same parts, copies, bend lines and angles. *Export result (DXF)* puts the bend lines of the sheets on the same layers. Engine: `flatPatternsDxf`, `bendLayerName`, `layerBendAngle`.
- **Bending sheet (PDF)…** (File, Documents): a page for each part that bends, for the press brake operator: the **flat pattern** with its bend lines numbered in the **order suggested** (shortest flanges first, from the edges in; blue up, orange down), the part **folded in 3D**, and a table with each bend's **angle**, **direction**, the **flange against the backgauge** and the other, the **backgauge** on the flat part, the **length**, the **force** and a box to tick; holes near a bend and the like at the foot. Engine: `bendSteps`, `bendForce`, `PressBrake`.
- **Bent part…** (Ctrl+Shift+B, *Bent part* on the ribbon, or **Add**): a bent profile or a tray from the sizes on the drawing, and Nestalis works out the **exact flat pattern** to cut. Choose an **angle (L)**, a **channel (U)**, a **Z**, a **hat (omega)**, a **tray** (a box without lid, its corners cut away with a relief so the bends do not tear) or **your own profile** (up to 12 legs, each with the bend after it: + up, − down); type the sizes (A, B, C on a sketch of the profile), the bend angle and the length; a row of **holes** along any leg (diameter, how many, distance from the ends, centred on the leg's flat part; checked against the bends); say whether the drawing measures them to the **outside** or the **inside** of the bends; the sheet's **thickness** (from the quote's material), the **inside radius** and the **K factor** (shared with the 3D view of the editor). The flat pattern is the sum of the straight parts of the legs plus each bend's allowance, θ · (r + K · t); each size measured outside runs to the outside's virtual sharp, (r + t) · tan (θ / 2) past the bend. It shows the part **folded in 3D** (turn it, zoom it) and the flat pattern with its bend lines dashed and their angles, its size, weight and size once folded; a flange too short for the die is pointed out, and sizes that cannot be bent are refused with the reason. **Add to the parts** puts it in the list with its bend lines and angles (to engrave, to see in 3D, to check and to quote), named after its sizes («Channel 30×60×30 L200 e2»). Engine: `developProfile`, `developTray`, `bendAllowance`, `bendSetback`, `bendDeduction` (`nestalis/SheetMetal.hpp`).
- **Draw…** opens the part editor (below); **Edit** (or double click) opens the selected part in it.
- **Import part list (CSV)…** (in the **⋯** menu of the block, or with Open): the bill of materials of your ERP or CAD, one line per part with the file (DXF or SVG), the quantity and, if wanted, the name. `;`, comma or tab, with or without a header in any of the five languages (`File;Qty;Name`, `Archivo;Cantidad;Nombre`…). A column `Filler` (`Relleno`, `Füllteil`, `Remplissage`…) marks filler parts, and a column `Urgent` (`Urgente`, `Dringend`…) urgent ones: anything but empty, `0` or `no`. Files are looked for next to the list. What cannot be loaded is reported with its line number; the rest is loaded.
- **Multiply the quantities…** for several identical assemblies.
- **Add the mirror image** (Ctrl+M): the left-hand and right-hand of the same bracket.
- **Search the list** appears above the list from ten kinds of part on.
- **This part's rotations** (right click): as the job, **only 0° and 180°** (rolling direction of brushed or grained sheet) or **not turned**.
- **Check the parts** (Parts › *Check the parts…*, F8, the *Check* button of the ribbon): looks in every part for what may not cut well, for the material's thickness and the machine's kerf: places thinner than the beam (burnt away), holes smaller than the thickness (conical or not cut at all), slots and notches narrower than the thickness, thin webs between holes or near the edge and sharp tips, parts bigger than the sheet in every turn they may take, and parts small enough to fall between the slats. On parts with **bend lines** (those with an angle), what the press brake will find hard: **holes too near a bend** (nearer than twice the thickness plus the inside radius: the bend pulls them out of shape), **flanges too short for the die** (under four times the thickness, measured to the outside), **bend lines across a hole**, and bend lines that **cross** on the part (an error). Each part is drawn with its bend lines dashed and the places ringed (red: error, amber: warning); **Mark holes under N mm for the drill** sets the machine to engrave a cross instead of cutting them, **Edit the part…** opens it in the editor. In the list, the parts with something to look at carry ⚠ (✖ for errors) and the line under it says how many.
- **Part details** (Parts › *Part details…*, Alt+Enter, the *Details* button of the ribbon, or right click › *Details and how many fit…*): the part drawn with its dimensions and bend lines, its size, net area, cut length, pierces, weight, material cost and cutting time and cost on the current machine. A part that bends also shows its **bends** with their angles, its **size folded** and the **bending cost** (the quote's price per bend), and the part **folded in 3D** beside the flat drawing (*Flat* / *Folded (3D)*). **How many fit?** fills an empty sheet of the job with copies of it (same gap, margin and rotations) and tells how many fit, how much of the sheet they use and what each one costs if the sheet is charged whole; **Set the quantity to N** (for one or more full sheets) puts that number in the list.
- **Filler part** (right click › *Filler part (only in the space left)*): stock parts, spare washers, small brackets for the shelf. Its copies go only into the space the other parts leave on the sheets they use, as many as fit and up to its quantity; no sheet is ever opened for them. The list shows «filler ·» under its name, and the report «Filler parts: 38 of 300 fitted in the space left»; the ones left out are no warning. Kept in the project, in the SVG part list (`data-relleno="1"`) and in the command line (`fillersLeft` in the summary).
- **Urgent part** (right click › *Urgent (on the first sheets)*): a part needed first (a rush order, the parts the welder is waiting for). Its copies are nested before the others, so they go on the first sheets, the ones cut first, and the other parts fill the space they leave. The list shows «urgent ·» under its name, the report «Urgent parts: all on sheets 1–2: cut them first», and the shop sheet tells the operator the same. A part is urgent or a filler, not both. Kept in the project, in the SVG part list (`data-urgente="1"`), in a column `Urgent` of the CSV part list (`Urgente`, `Dringend`…) and in the command line (`urgentSheets` in the summary). Engine: `Part::urgent`.
- **Examples** are files like any other. They come inside the program and are copied to **Documents › Nestalis › Examples**: `01 Assorted parts.svg` (42 parts, 486 pieces), `02 Complete nested job.nestalis` (the same, nested on five sheets, with work order and notes), `03 Parts from a CAD drawing.dxf`, `04 CNC program for the viewer.nc`, `05 Bent parts (flat patterns).dxf` (eight flat patterns of 2 mm steel with their bend lines and angles: an angle, a channel with holes, a Z, a hat, a drip edge bent 135°, a tray, a plate with a hole too near its bend for F8 to find, and a gusset bent at 45° with a line only engraved) and `06 Bent parts nested job.nestalis` (those 28 pieces nested, to try the part details in 3D, F8, the bending sheet and the quote with a price per bend). In the sources they are in `apps/gui/examples/`.

### 2 · Sheet

**Format** picks a commercial size (sheets from 2000 × 1000 to 6000 × 2000 mm, 2440 × 1220 boards, small laser beds) or type the width and height. It can change at any time; in manual mode the parts stay and those that no longer fit turn red.

**Material** and **thickness** of the sheet: the quote, the documents, the program names and the machine's **cutting table** follow them. Under them, the card says what the table gives for that material and thickness (or offers to choose one).

**Sheet and remnant stock** (Ctrl+Shift+A): the workshop's whole sheets and the remnants kept from other jobs, with material, thickness, size, quantity, location and a note. **Use in this job** takes its size and material; **Keep this job's remnant** records what the last sheet leaves; **Take off the job's sheets** discounts them. Remnants are listed before whole sheets of their material.

**Compare sheet formats…** (Placement menu, or *Formats* on the ribbon): which sheet suits this job? It is nested on every commercial format and on what the stock has of its material and thickness (remnants first), one after the other in the background, and compared: sheets needed, parts that do not fit, utilisation, kilos and cost of the material (from the quote's material) and the remnant left. The cheapest sheet that takes every part and the one with the least waste are marked; a stock entry with fewer sheets than the job needs says so. **Use this sheet** takes its size (and, from the stock, its material) and nests again.

**Zones to keep free** (Placement › *Zones to keep free on the sheet…*, *Zones* on the ribbon, or the third button in the title of the block): where no part may go, on every sheet of the job: the clamps that hold the sheet, a damaged or marked spot, a corner already used. Drag on the drawing of the sheet to draw one, drag it to move it, Delete removes it; or type it in the table (mm from the top-left corner); **Add a strip along an edge** puts a 50 mm strip along the left, right, top or bottom edge, where the clamps are. The parts keep the margin from the zones as from the edge, in the automatic nesting, in manual mode (a part dropped on a zone slides off it; one moved onto it turns red), in *Fill*, *How many fit?* and *Compare sheet formats* (cut to each format). The skeleton cut goes round them. They show hatched on the view and on the shop sheet; the report says how many there are and how much of the sheet they take; the utilisation still counts the whole sheet, which is paid whole. Kept in the project. Engine: the zones are holes of the sheet (`Bin::boundary.holes`).

### 3 · Placement

**Automatic.** Choose the allowed rotations (none, 0° and 180°, every 90°, every 45°, or **every 15°** for irregular parts: tighter, slower) and the optimisation time and press **Nest** (F5). The first layout tries three ways at once (each part turned as it packs best at that moment, all as drawn, all a quarter turn round) and keeps the best; then better ones replace it as they are found. **Stop** keeps the best so far. With every 45° or every 15°, the right angles go first: a part is tilted where it fits no other way, or where the search finds that the tilt pays off, so the sheets never come out emptier than with every 90°.

**Manual.** Starts from what is on screen. Drag parts from the list onto the sheet (or **Place** puts the selected one in the first free spot) and drag placed parts to move them, also to another sheet. **R** turns 90° (Shift+R the other way), **Del** removes, **Esc** deselects. The **arrows** move it 1 mm (Shift: 10 mm, Ctrl: 0.1 mm) and **Ctrl+Shift+arrow** pushes it until it touches another part or the margin.

- **Collision on:** parts never overlap. Dropped on something, a part slides to the nearest free spot, which may be inside the hole or hollow of another part, keeping gaps and margins exactly as the automatic nesting does.
- **Collision off:** parts stay where dropped; overlaps and parts outside the sheet are marked red.
- **Fill** (Ctrl+Shift+F) fills the free space of a sheet with copies of the selected part.

**Clear the sheets (un-nest)** (Placement menu, the button over the view, or Ctrl+Shift+Del) takes every part off the sheets in one go and leaves one empty sheet of the same size, in either mode. The part list is not touched. It is one step of undo: Ctrl+Z puts everything back where it was.

### View

- **Undo and redo** (Ctrl+Z, Ctrl+Y) cover changes on the sheet (moving, turning, placing, a whole nesting as one step) and in the part list.
- **Part names** (Ctrl+L), **dimensions** of the selected part (width, height, X/Y position from the machine origin, hole diameters), **measure** (M: two clicks, snapping to corners and edges).
- Wheel to zoom, drag the background to move, double click (or F) to fit.

### 4 · Cut

With parts on the sheet, Nestalis works out how the machine would cut them and keeps it up to date:

- **Time, cost and pierces**, with a time chart per sheet and the **estimated finish time**.
- **Cutting order:** shortest (least travel), by columns (the remnant is cut last) or spreading the heat over the sheet. Holes always go before the outline around them; lead-ins start in the scrap.
- **Kerf:** the path is offset half the kerf towards the scrap, so parts come out at their size (or the control compensates with G41/G42, per postprocessor).
- **Micro-joints:** short uncut stretches that hold the part in the sheet.
- **Overcut:** the cut goes on a little past the entry point, so the part comes completely free (plasma, thick sheet).
- **Head shield** (Cut › *Head shield*, Ctrl+Shift+U, the *Shield* chip; right click or *Head shield settings…* for its settings): keeps the cutting head away from pieces that may tip once they are cut free. A part or the slug of a hole that does not rest steadily on the slats tips: one end drops between them and the other one comes up, right where the head may pass next — the usual cause of head crashes on fibre lasers. The shield:
  1. **predicts which pieces tip**: the slats are knife edges a set distance apart, along Y or X; since where the sheet lies on them is not known, 16 positions are tried. In each one the piece touches the slats where they cross its material (holes count), and it rests if it touches two slats or more with its centre of mass inside the polygon of the contacts; it falls through if it touches none. A piece that tips in at least the risk share of the positions (30 % by default) and is not tiny is a risk;
  2. **cuts the neighbours first**: the contours within a set distance of a risky piece are cut before it is freed, so nothing has to be cut next to it afterwards (unless nothing else can go);
  3. **holds the parts that would tip** with micro-joints (one by default, opposite the entry), only those and only if asked; slugs are never held;
  4. **takes every travel move round the pieces that may be up**: each one is wrapped in a 16-sided convex polygon plus the head's clearance, and a move that would cross one goes by the shortest way round (A* on a visibility graph of their corners, then pulled straight). Next to a piece it has just cut, the head keeps off the piece itself; where the clearances of close pieces close every gap, it goes between them. The detours go into the program as rapid moves (every postprocessor), the time and the simulation; the pieces show, dotted amber, with the cutting path; the report says how many pieces may tip, how many were held, cut later or gone round (and the extra travel); the shop sheet tells the operator.
  The settings dialog shows, as you change them, how many kinds of part and hole slugs of the job may tip, and the riskiest part on the slats. Engine: `nestalis/HeadShield.hpp` (`tipRisk`, `TravelShield`) and the `shield…` fields of `CutParams`.
- **Lead-in as an arc** (machine dialog): the lead-in is a quarter circle (radius: the lead-in length) that meets the contour tangentially, so the start leaves no mark; where there is no room for it (a tight inside corner, a small hole) it is straight. Engine: `CutParams::leadArc`.
- **Lead-out** (machine dialog): when the contour closes, the beam goes on this far into the scrap before it is switched off, an arc if the lead-in is an arc, straight otherwise, none where there is no room. Engine: `CutParams::leadOut`.
- **Loops on sharp corners** (machine dialog: the loop's size, and the angle under which a corner is sharp, 95° by default so square corners count): in thick sheet the head slows down and turns at a corner, and the heat burns and rounds it. With loops, the cut goes on straight past each sharp corner of the part, turns round in the scrap and comes back into the corner already along the next side, so the head never stops or turns on the part and the corner comes out sharp. The loop runs along the compensated sides, so the part keeps its size; corners where it would come near another contour (parts close together) are cut as usual. Holes get them on their sharp tips, never on their own corners (for the material round a square hole they are 270°). In the time, the simulation and every program; the report and the shop sheet count them. Engine: `CutParams::cornerLoop`, `cornerLoopAngle`.
- **Enter on the sides, never at a corner** (machine dialog): every contour is pierced and entered in the middle of one of its straight sides (at least 5 mm, or twice the lead-in), with the lead-in square to it, so corners come out sharp, with no burn or nib. Round contours are entered as usual, nearest the head. The same cut length; on the shop sheet. Engine: `CutParams::entryOnEdges`.
- **Holes to drill:** holes smaller than a size are not cut but marked with a cross on their centre, to drill later (plasma and oxy-fuel cannot cut holes smaller than the thickness).
- **Common-line cutting** (Ctrl+Shift+L): edges shared by two parts placed one kerf apart are cut once.
- **Skeleton cut** (Cut › *Cut up the skeleton*, Ctrl+Shift+X, or the *Skeleton* chip; the size of the pieces in Cut › *Skeleton pieces* or with a right click on the chip: 150 to 1000 mm): after the parts, the leftover frame of the sheet is cut into pieces, so it comes off the table by hand or falls through the slats instead of being one big sharp grid. Straight lines both ways that stop clear of every part (half the gap, or the kerf if bigger), never across the remnant (up to the remnant line, or the parts). Each piece is a cut of its own, in the time, the cost, the simulation and the program («skeleton cut» in the comments, layer SKELETON in the DXF per sheet). Kept in the project.
- **Remnant line** (Ctrl+Shift+R): a straight cut that separates the reusable remnant of each sheet.
- **Engrave part numbers** (Ctrl+Shift+G) before cutting: the same numbers as the shop sheet and the labels.
- **Bend lines** (Cut › *Engrave the bend lines*, on by default): the bend and marking lines a part brought from its DXF are engraved before cutting, at the engraving power and speed, in the same pass as the numbers, so the press brake operator finds them on the part. They turn and move with the part, show dashed on the view and in red on the shop sheet, go to the exported DXF on the layer BEND, and are kept in the project, in the SVG part list and in mirrored copies.
- **Simulate** (F6): the job played over the sheets, from slow motion to ×3000, with the machine drawn on top (fibre and CO₂ laser, plasma, oxy-fuel, waterjet, router, knife, each with its own effect) and a **heat map**.
- **Machine…**: speeds, pierce time, lead-in, kerf, micro-joints, engraving, sheet change time, holes to drill, overcut, cost per hour, postprocessor and output folder. Thirteen typical machines to start from; your own are saved as **workshop machines**. **Compare machines…** works out this same job on each of them (each with its cutting table, if it follows one).
- **Cutting tables…** (Cut tab, or Cut menu): how fast, with what pierce time, kerf, lead-in, power and gas a machine cuts **each material at each thickness**, as the makers give them. A machine that follows a table takes its settings from it whenever the sheet's material or thickness changes: those of that thickness, or worked out between the two nearest (the speed on a logarithmic scale, the rest in a straight line); thinner than the table, its thinnest row; thicker, nothing (the machine's own values, and the card says so in orange). Five tables come with it, as rough figures to start from: **fibre laser 3 kW** (steel with N₂ or O₂, stainless, aluminium, brass), **CO₂ laser 100 W** (wood and acrylic, with power), **air plasma 65 A** (holes under the thickness marked to drill), **oxy-fuel** (6 to 100 mm) and **abrasive waterjet**. Duplicate one and put in your machine's figures, or **import a CSV** from a spreadsheet (semicolons or commas, decimal points or commas, column names in any of the five languages); **export** it the same way. In the machine window, a machine that follows a table shows its values and they cannot be typed there. The power goes in the S word of the controls that take one, and the gas and its pressure in the program's comments and on the shop sheet. Engine: `nestalis/CutTable.hpp`.
- **Documents:** **quote** in PDF (material and machine cost per part, margin; and, with a **price per bend**, the press brake: so much a bend of each part, in the table, the total and the PDF), **shop sheet** in PDF for the operator (each sheet drawn with numbered parts, pierces, remnant, check boxes and the program to load; how many bends the cut parts take at the press brake, and each part's bends in the list), **labels** with a barcode for each part, and the **part list with costs** in CSV for Excel.

### Result and report

The bar under the view: parts placed against those asked for, sheets, density, machine time, cost, pierces and the finish time. The **Report** (F7) tells the rest in words: the length used on the last sheet, the usable remnant, identical sheets («Identical sheets: 1 = 2»: one program for all of them), warnings, the metres of cut and the programs, with the machine time of each sheet. Its **Export** button (and the ribbon) holds every export. **Export DXF…** (Ctrl+Shift+E) writes the sheets side by side for any CAD, in mm, on the layers SHEETS, MARGIN, PARTS, HOLES and LABELS. **Export SVG…** writes what is on screen.

### Postprocessors

Each CNC control wants the program its own way. The postprocessor turns the cutting plan into its dialect; the plan is the same. **Cut › Postprocessors…** (Ctrl+Shift+O) shows the list with a live preview of the program for the current job.

| Postprocessor | Extension | What changes |
|---|---|---|
| Generic ISO (RS-274) | .nc | M3/M5, G4 to pierce, M0 between sheets, M30 at the end. |
| GRBL 1.1 · laser | .gcode | `;` comments, dynamic laser mode `M4 S…` (0–1000), no dwell. |
| LinuxCNC / QtPlasmaC | .ngc | Between `%`, `G64 P0.05`, G2/G3 arcs, ends with M2. |
| Mach3 / Mach4 · plasma | .tap | Line numbers, 4 decimals, arcs. |
| Hypertherm EDGE Pro / Phoenix · plasma | .txt | Torch with M07/M08, two-digit codes, arcs and **compensation on the control (G41/G40)**. |
| Fanuc · industrial laser | .nc | `%` and program number `O1000`, line numbers, `G04 X` in seconds, fixed decimals. |
| Siemens Sinumerik | .mpf | `;` comments, `G71`, dwell with `G4 F`. |
| CNC router (with Z axis) | .nc | Spindle, safe Z, cutting depth, **micro-joints as bridges** at a shallower depth. |
| ESSI · plasma and oxy-fuel (Esab, Messer, Burny, Koike…) | .esi | Not G-code: ISO 6582 numeric codes (7/8 torch, 29/38 kerf on the control, 5/6 rapid) and incremental moves in tenths of a mm, arcs `+dx+dy+i+j±`, one file per sheet. |
| EIA plasma · Fangling, Start and similar | .cnc | M07/M08, G41/G40 on the control, G02/G03, no comments and no dwell (the control pierces). |
| MASSO · plasma | .nc | M03/M05, `G04 P` in milliseconds, arcs. |
| Fagor 8055 | .nc | `;` comments, line numbers up to N9999, `G71`, `G04 K` in hundredths of a second, arcs. |
| Marlin · laser | .gcode | `M3 S…` from 0 to 255, M5 off, `;` comments. |
| DXF per sheet · CypCut and controls with their own CAM | .dxf | Not G-code: one drawing per sheet with the placed parts, without lead-ins, on layers PARTS, HOLES, ENGRAVING and REMNANT. |
| HP-GL · plotter and knife | .plt | `IN;SP1;PU…;PD…;` in 1/40 mm, pen 2 engraves, one file per sheet. |

**Any machine.** Two ways in, at the top of the window:

- **Find my machine…**: type the maker of the machine or of its control (46 makers and controls: Bystronic, Trumpf, Bodor, Hypertherm, ESAB, Messer, Fangling, Fagor, Fanuc, Siemens, GRBL, Ruida, OMAX, Weihong, Zünd…) and see which postprocessor suits it and how the program gets there. Machines programmed only with their maker's software get the DXF of each sheet, and the window says so.
- **Learn from a program…**: open a program that the machine already runs (from its maker, another CAM or written by hand) and Nestalis makes a postprocessor that writes the same way: comments, line numbers (N0010, wrap at N9999), decimals, trailing zeros and decimal points, two-digit codes, spaces, units, absolute or incremental, arcs with I J from the start, I J absolute or R, the codes that switch the beam on and off and the lines around them (lowering a torch, a gas), engraving, the dwell (seconds, milliseconds or hundredths), the kerf on the control, start, setup and end, the stop between sheets, and for routers the Z axis. ESSI, HP-GL and DXF programs too. It lists what it found and what the program did not show.

- **Read a manual…**: open the programming manual of the control (PDF or text). Nestalis finds what it says about comments, the dwell and its unit, millimetres, arc centres, line numbers, the codes that switch the beam and the marker on and off, kerf compensation, the end of the program, the stop between sheets, the program number and the extension, and shows each finding **with its page and the words of the manual**; tick what is right and a postprocessor of your own is made from it. Rules read it always; an **AI model on this computer** finds much more, if you choose one in *AI models…*: Qwen3.5 (2B, 4B, 9B), Phi-4-mini, SmolLM3 or Gemma 4, each described with its size, the memory it needs and its licence, downloaded once and then used without Internet; or a server you already run (Ollama, LM Studio, llama-server). The model may only point at what the manual says: an answer whose words are not in the manual is left out. Details in [docs/AI.md](AI.md).

Every program is **checked**: Nestalis writes it, reads it back as the machine would and compares it with the cutting plan (every contour switched on where it starts, the same length cut and engraved, in the same place, the beam off at the end, a stop between sheets). The window shows the result live, in green or red, and *Export G-code* warns before writing a program that fails.

Everything can be adjusted, in tabs: **Format** (extension, line numbers with digits and wrap, comments, decimals, trailing zeros, decimal point, two-digit codes, spaces, CR LF line ends), **Moves** (mm or inches, absolute or incremental, G2/G3 arcs with their tolerance and centre as I J relative, I J absolute or R, modal G codes and coordinates, ESSI unit), **Beam** (on, off and power `{power}`, engraving and its own off code, pierce dwell `{s}` `{ms}` `{cs}`, compensation on the control), **Program** (start, number, setup, end, between sheets, one file per sheet), **Events** (lines at the start and end of each sheet, before switching on and after switching off, for holes apart, slower small holes; with variables such as `{material}`, `{thickness}`, `{sheet}`, `{part}`, `{x}` `{y}`) and **Z axis**. Built-in ones are not edited: **Duplicate** makes an editable copy, which can be exported and imported as `.json`. A project carries its own postprocessor with it. The full reference is in [docs/POSTPROCESSORS.md](POSTPROCESSORS.md).

The program comments (header, sheets, parts, sheet change) are written in the language of the interface, in plain ASCII because older controls refuse anything else; in English when the interface is in Chinese.

### Getting the program to the machine

In a workshop the program is rarely streamed while the machine cuts: it goes to the control through a shared folder, a USB stick or, on older machines, a serial cable (DNC), and the operator loads it there. Lasers with their own control (CypCut and the like) import a DXF instead. Streaming line by line is for GRBL controls.

- **Send to the machine** (F9): writes the job's programs (and, if wanted, the shop sheet) into the machine's folder, named with a pattern: `{job}`, `{wo}`, `{customer}`, `{material}`, `{thickness}`, `{machine}`, `{date}` (the fields have names in every language of the interface, and any of them works). Accents, spaces and symbols are removed so any control takes them; with one program per sheet `_sheet1`, `_sheet2`… is added, and **8-character names** suit older controls. Nothing is overwritten without asking.
- **Connect to the machine** (Ctrl+Shift+K): **folder**; **USB / serial** and **network (TCP)** for GRBL, streamed with character-counting flow control, with pause, resume, stop, homing and unlock, the live position on the view, a console with GRBL's errors explained, and the sheet and time left; **DNC serial cable** for industrial controls (Fanuc, Siemens, plasma tables): the whole program with XON/XOFF, waiting for the control to ask for it if wanted; and a **virtual GRBL machine** to try everything without hardware.

### Job data and traceability

**File › Job details…** (Ctrl+I): work order, customer, job name, due date, notes for the operator and the **heat / batch number** of the material (EN 1090, EN 10204 3.1 certificate). They go in the program header and names, the shop sheet, the labels and the job log.

### CNC program viewer

**Cut › CNC program viewer…** (Ctrl+Shift+V), or open any `.nc`, `.gcode`, `.ngc`, `.tap`, `.mpf`, `.cnc`, `.iso` or `.plt`. It reads a program from Nestalis or any other software and draws it as the machine would: cut, engraving, micro-joints, travel and pierces, sheet by sheet. It gives the estimated time, metres of cut, pierces and dwells, and lists what it does not understand line by line («line 7: G73 is unknown: it has been ignored»). Code and drawing are linked both ways; it can play the program and send it to the machine as it is.

### Job log

Every program that leaves for the machine is recorded: exported, left in the machine's folder, or sent (with how it ended). Date, job, material, machine, postprocessor, sheets, parts, machine time and cost; filters by month, search, totals and export to CSV. A **chart of the last 12 months** shows the machine hours of each month (bars) and their cost (line).

**Sheets cut** (Cut › *Mark the next sheet as cut*, Ctrl+Shift+C, or right click on a sheet): follow the job in the workshop. A sheet marked as cut is greyed with a «✓ CUT» stamp; the *Sheets* figure reads «✓ 3 / 7» and its tooltip the pieces cut. The marks are kept in the project (`chapasCortadas`), so the job can be closed and taken up again; a new nesting clears them. When the last sheet is marked, the job goes into the job log («All sheets marked as cut»), once.

**Part drawings (PDF)…** (File › Export, Documents, or right click on a part › *Drawing of this part*): a dimensioned drawing of each part on an A4 page, for the customer, inspection or the archive: the part at a standard scale (1:1, 1:2, 1:5, 2:1…) chosen to fill the page, its overall width and height, its holes numbered with a **table of their positions** from the lower left corner and their diameters (round holes recognised as such, «4 × Ø9»), its bend lines with their angles, and a **title block** with the part, material, thickness, quantity, order, customer, weight, cut length, size, area, date, scale and sheet.

### Command line (no window)

For automation: the ERP drops a part list in a folder, a script calls Nestalis, and the output folder gets everything the workshop needs.

```
Nestalis --batch order.csv --out output --sheet 3000x1500 --time 60 --machine "Plasma"
```

- **Input:** a part list (CSV), an SVG or DXF drawing, or a `.nestalis` project (nested again if something is changed, or with `--nest`).
- **Options:** `--sheet WIDTHxHEIGHT` (mm), `--margin`, `--spacing`, `--time` (optimisation seconds), `--machine` (a workshop machine or a typical one, by its name or part of it), `--sets N` (every quantity times N), `--labels`, `--lang`. Anything not given is as in the last session of the program.
- **Output:** the project, the machine's programs (named as «Send to the machine» does), the shop sheet in PDF, the part list in CSV and a summary in JSON (`*_summary.json`: parts asked for and placed, filler parts left out, how many first sheets the urgent parts take, sheets, utilisation, machine time and cost, files). It is recorded in the job log.
- **Exit code:** 0 everything placed and written; 2 some parts do not fit; 1 an error (explained in one line). No window opens, nothing is asked, and no recovery copy is left.
- On Windows, to wait for it from a console: `start /wait Nestalis.exe --batch …` (or `Start-Process -Wait` in PowerShell). On Linux it also runs without a display.
- `Nestalis --help` lists every option; `Nestalis --version` gives the version.

### Languages

English, Spanish, German, French and Chinese. **View › Language** (or the globe at the right of the ribbon's tabs); it applies when Nestalis opens again, which it offers to do at once. The first time, the system's language is used if it is one of those, otherwise English. For one session: `Nestalis --lang de`. Numbers and dates are written as in that language.

The program is written in English; the translations are in `apps/gui/i18n/translations.tsv`, built into the executable: one row per text, columns `en es de fr zh` separated by tabs. Column `en` is the text as written in the code (`T ("…")`); `\n` is a new line, `%1`, `%2`… must be kept, and `&` marks the shortcut letter. An empty cell leaves the English text. To add a language: a new column with its code and a line in `I18n::languages ()` (`apps/gui/I18n.cpp`). Names saved by versions written in Spanish (typical machines and materials) are still recognised.

Chinese uses the system font (Microsoft YaHei on Windows; on Linux whatever is installed, for example Noto Sans CJK).

### Numbers with a point or a comma

Every number field takes «1.5» and «1,5» as one and a half. (Qt, on a Spanish Windows, used to read the point as a thousands separator: «1.20 €/kg» became 120 €/kg.)

### Look

Everything visual is in `apps/gui/Theme.*` and `apps/gui/theme/nestalis.qss`: Qt's Fusion style, a **dark** and a **light** palette (the sun or moon at the right of the ribbon's tabs, or View › Theme), and icons drawn in code. On Windows the font is Segoe UI; elsewhere [Inter](https://rsms.me/inter/) is built in (OFL 1.1).

### Part editor

- **Polygon:** click to mark points; close with a double click, Enter or a click on the first point. **Rectangle** and **Circle** by dragging. The first outline is the part; the next ones are holes.
- **Edit points:** drag a point or a whole outline, double click on a side to add a point, right click to remove it. **Delete** (Del, or its button under the tools) removes what is selected: a point, a hole or a bend line.
- **Erase** (X): a click on a bend line or a hole removes it; what a click would remove lights up in red first. The outline is not erased (that is *Clear all*); Ctrl+Z brings back what was removed.
- **Slot** (O): drag the box of an oblong hole; its round ends go on the short sides (a square box gives a round hole). Exact sizes: *Exact shape…*.
- **Measure** (M): two clicks, which snap to corners, middles of sides and centres of holes, give the distance, ΔX, ΔY and angle; over a round hole it shows its diameter and centre. Esc clears.
- **Random part** makes a valid part at random (for trying the program); **Open part…** and **Save part…** read and write a single part in SVG.
- Grid with snapping, zoom with the wheel, Ctrl+Z to undo.
- **Snaps and exact input:** the cursor snaps to the points of the drawing, the middle of a side and the centre of a round hole (a small marker shows which). While drawing a polygon, **Shift** keeps the sides at 15° steps and the length and angle of the side show by the cursor; or **type** a length and Enter (along the line to the cursor), `X;Y` for the first point and `dX;dY` for the next ones.
- **Exact shape…** (S): a rectangle (with rounded corners), circle, slot, regular polygon or a **bolt circle** (holes on a circle) typed with its sizes, angle and centre, as outline or hole, with a preview.
- **Mirror** left to right (H) or top to bottom (V); **turn** anticlockwise or clockwise (Ctrl+← / Ctrl+→) by any angle: 1, 5, 15, 30, 45, 60, 90, 120, 180° or the one you type. They act on the whole part, or on the hole selected with *Edit points* (the bar says which).
- **Size…**: width and height of the whole part, with or without keeping its proportions (holes and bend lines too).
- **Corners…**: rounds or chamfers every corner of the outline (inside and outside), the holes' too or only the selected hole's; the radius shrinks where a side is too short.
- **Pattern…**: copies of a hole round a centre (how many, over how many degrees) or in rows and columns; the preview shows in red the copies that would not fit, which are left out.
- **Bend line** (B): drag the bend or marking lines of the part. A **click on a side** of the outline (or **L**, then a click on the side) asks for a distance and an angle and adds a bend line parallel to that side, from edge to edge of the part. They are engraved before cutting, turn and mirror with the part and are kept when it is edited again. Right click, *Erase* or *Delete* removes one. Each one also says how it folds (see 3D): new lines fold 90° up.
- **See in 3D** (in the left column): the part as a solid beside the drawing, updated as you draw. Drag to turn it, the wheel zooms where the cursor is, the right button moves it, a double click fits it; **Iso**, **Top**, **Front** and **Side** views; the axes X, Y and Z in a corner and, under the cursor, the **three coordinates** of the point of the part (X and Y as in the drawing, Z the height above the sheet's bottom face; the 2D cursor shows Z 0 too). **Folded** folds it along its bend lines: each line's angle in the table (+ up, the top face inside the bend; − down; 0 only marked), with the sheet's **thickness** (from the job's material), the **inside radius** of the bends and the **K factor** (0.33 by default), which set how much of the flat pattern each bend takes, as on the press brake. Lines that cross on the part cannot all be folded: it is shown flat and the panel says why. Under the view: size in X × Y × Z, volume and weight (the material's density). **Export 3D…** writes the solid as **STL** (binary) or **OBJ**, to see it in any 3D program, print it, or send it to whoever bends it. While the 3D is shown, the bar over the drawing keeps its icons only. The angles are kept in the part, the project, the SVG part list (`data-plegados`) and the library; DXF lines on a bend layer come at 90° up (−90° if its name says DOWN, ABAJO, UNTEN…). Engine: `Model3D` (`Point3`, `Mesh`, `triangulate`, `extrude`, `fold`, `writeStl`, `writeObj`), `Part::bendAngles`.
- **Dimensions** (D): the width and height of the part and the diameter of every round hole, on the drawing. **Arrows** move the selection one grid step (ten with Shift).

## How the engine works

**No-fit polygon convention** (the usual one, as in SVGnest):

```
outerNfp(A, B) = B ⊕ (−A) = { t : A + t overlaps B }
innerNfp(A, C) =            { t : A + t lies inside C }
```

A position is valid if it is **not** inside any `outerNfp` (on its border the parts touch, which is allowed) and **is** inside the `innerNfp` of the sheet.

**Placer** (`Nester::place` in `src/NestingSolver.cpp`). For each copy, in order: try the allowed rotations on each open sheet (right angles first; with every 45° or 15°, the other angles only where the part fits nowhere square, since a part tilted just because its centre of gravity ends up a hair further left leaves wedge-shaped gaps that nothing fills); the candidate positions are the inside of the sheet minus the NFPs of the parts already placed (NFPs keep legitimate holes, so a part may go inside another's hole or hollow); keep the 16 positions that leave the part's centre of gravity furthest left, and among them the one whose outline rests most against other parts or the edge (with only 4, the sheets of the benchmark jobs came out emptier); open a new sheet if it fits nowhere.

**Search** (`NestingSolver::solve`). The first layout (biggest parts first, in three rotation variants) is shown at once. With a time or generation budget it is improved **sheet by sheet**: a local search over the order and rotations of the copies left (tilted angles included, pinned to single copies) fills the current sheet as well as possible (with a slight preference for big parts, so small ones are left to fill gaps later), then that sheet is fixed and the next one is filled. On the last sheet the shortest used length wins, to leave the biggest remnant. Trials run in parallel. A trial differs from the current fill only from some copy on, so it starts from a copy of the current fill taken just before that copy instead of placing everything before it again (same result, found sooner); and the candidate positions take the forbidden region already merged instead of merging it again.

**What is minimised** (`Solution::fitness`): unplaced parts first, then the number of sheets, then the length used on the last sheet. `Solution::density` is the area of the parts divided by the area really used. Without a budget the result is deterministic; with `maxGenerations` and a seed it is too, whatever the number of threads.

**Cutting plan** (`CutPlanner` in `src/CutPlan.cpp`): what lies inside is cut first (holes before their outline, a part nested in a hole before the hole); the nearest available contour goes next (or the chosen order), entered at its nearest vertex; lead-ins start in the scrap; outlines are cut clockwise and holes anticlockwise (seen on the machine), so the scrap is always on the left, as G41 expects.

## Tests

- `tests/` (`nestalis_tests`, run by `ctest`): the engine. NFPs against an oracle of exact Boolean operations for thousands of positions; in every solution no part overlaps another or leaves the sheet; per-part rotations; the cutting plan (order, lead-ins, kerf, micro-joints, overcut, holes to drill, engraving, remnant line, common line); every postprocessor, read back by the program reader with the same metres, pierces and sheets as the plan.
- Sanitizers: the engine tests and the application check also run clean built with `-fsanitize=address,undefined`.
- `tests/test_robustness.cpp`: damaged input. The examples cut short in many places, with random bytes, with lines lost, and pure garbage, fed to the DXF, SVG and program readers; parts that make no sense fed to the nesting and the cutting plan. Nothing may hang or crash. (It found a real bug: a damaged SVG could hang the program for ever.)
- `tests/gui/check.cpp` (`-DNESTALIS_GUI_CHECKS=ON`): the whole application driven from code, with a screenshot of each step, including the DNC link against a pseudo-terminal acting as the control and damaged projects. See `CONTRIBUTING.md`.

## Taking part

Nestalis is made with the people who use it. Everyone is welcome — in English, Spanish, German, French or Chinese:

- **Something does not work?** Help › *Report a problem…* writes a report with the details of the program and your computer: paste it in a new issue (a file that shows the problem helps most).
- **An idea?** Open an issue with the *An idea* form: tell the job in the workshop you need to do.
- **Your language?** View › Language › *Translate Nestalis…* makes the file to fill, without programming ([docs/TRANSLATING.md](TRANSLATING.md)); `python3 tools/i18n_check.py` checks it.
- **Code, postprocessors, examples:** see [CONTRIBUTING.md](../CONTRIBUTING.md). Security problems go privately ([SECURITY.md](../SECURITY.md)); everyone follows the [code of conduct](../CODE_OF_CONDUCT.md).
- **What changed:** Help › *What's new* shows it after each update; all of it is in [CHANGELOG.md](../CHANGELOG.md).

**Releases:** pushing a tag `vX.Y.Z` builds and tests Nestalis on Linux and Windows, builds the web version and drafts a GitHub release with the AppImage, the Windows zip, the web site, the single web page and the notes of that version from CHANGELOG.md (`.github/workflows/release.yml`); publishing it puts the web version on GitHub Pages (`.github/workflows/pages.yml`). The builds there know the project's page, so About shows it and *Report a problem* opens its issues; other builds can set them with `-DNESTALIS_HOMEPAGE=…`, `-DNESTALIS_ISSUES_URL=…` and `-DNESTALIS_DONATE_URL=…`.

## Supporting Nestalis

Nestalis is free and will stay free: no paid version, no adverts, no account, nothing kept from anyone. Making it takes time and tools, though, and some people like to give something back. If Nestalis is useful to you or your workshop, *Help › Support Nestalis…* (or the **Sponsor** button of this repository) takes you to the page to do it. Every contribution goes into making Nestalis better, faster. Telling other workshops about it, reporting problems and translating help just as much.

*For maintainers:* the platforms go in `.github/FUNDING.yml` (the Sponsor button) and the page in the repository variable `NESTALIS_DONATE_URL` (the program's menu entry, in the builds of the release workflow); without it the program shows no such entry.

## Licence

MIT (`LICENSE`). The components it uses and their licences are listed in `THIRD_PARTY_NOTICES.md`.
