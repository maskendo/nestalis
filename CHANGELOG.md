# Changes

## 0.2.0 · English base

- **A new window**: it fits on one screen (nothing scrolls from 1440 × 900 up). The figures of the job (parts, sheets, density, machine time, cost, pierces, finish time) are a bar under the view; the right column keeps Sheet, Placement (with the Automatic / Manual switch in its title) and Cut (the machine, the order and the options as chips). The result in words is a **Result report** that unfolds over the view from a button under Cut (F7, or a click on a figure), with Export; the button turns orange when something needs a look. **Add** gathers every way of bringing parts in. The brand and **Find a function** (Ctrl+K) are in the menu bar. The blocks fold with a click on their name. What the ribbon already has is not repeated. The previous window is kept in git as the tag `v0.2.0-before-redesign`.

- The program, its engine, the examples, the documentation and the tooling are now written in **English**; Spanish, German, French and Chinese are translations (`apps/gui/i18n/translations.tsv`, columns `en es de fr zh`). The first start uses the system's language if it is one of those five, otherwise English.
- Names saved by earlier versions in Spanish (typical machines, materials, postprocessors) are still recognised and shown in the language of the interface. Project files, the job log and the stock open as before.
- Example files renamed: `01 Assorted parts.svg`, `02 Complete nested job.nestalis`, `03 Parts from a CAD drawing.dxf`, `04 CNC program for the viewer.nc` (in `apps/gui/examples/`).
- Layers of the exported DXF and of the «DXF per sheet» postprocessor: SHEETS, MARGIN, PARTS, HOLES, LABELS, ENGRAVING, REMNANT. The program viewer still reads the old engraving layer (`GRABADO`).
- Program names: the default pattern is `{job}`, and one program per sheet adds `_sheet1`, `_sheet2`… The fields keep working in every language (`{trabajo}`, `{auftrag}`, `{travail}`…).
- Command line: the summary is `<name>_summary.json`, with the keys `input`, `machine`, `postprocessor`, `partsRequested`, `partsPlaced`, `sheets`, `utilization`, `machineSeconds`, `machineCost` and `files`.
- Application checks: `CONNECTION_ONLY`, `CHECK_LANGUAGE`, `MAKE_EXAMPLES`; they end with `RESULT: all correct`.
- The Spanish manual is in `docs/README.es.md`.
- **Skeleton cut**: after the parts, the leftover frame of the sheet is cut into pieces of 150 to 1000 mm (lines both ways that keep clear of the parts and of the remnant), so it comes off the table by hand. Engine: `CutPlanner::skeletonCuts`.
- **Rotations every 15°** for irregular parts (24 angles).
- **Filler parts**: marked in the list (or with a `Filler` column in the CSV part list), they go only into the space the other parts leave, as many as fit, and never open a sheet. Engine: `Part::filler`, `Solution::fillersLeft`.
- **Compare sheet formats**: the job nested on every commercial format and on the stock's sheets and remnants of its material, compared by sheets, utilisation and the cost of the material; "Use this sheet".
- **Bend lines**: lines on a bend or marking layer of the DXF stay on their part (`Part::marks`) and are engraved before cutting; drawn in the view and on the shop sheet, exported on the layer BEND, kept in projects and part lists. The DXF example has one.
- **Head shield** (Ctrl+Shift+U): predicts which parts and slugs may tip on the slats (16 positions of the table, centre of mass over the supports), cuts the contours round them before freeing them, holds the parts that would tip with micro-joints if asked, and takes every travel move round the pieces that may be up (A* on a visibility graph of their convex wrappers, pulled straight). Detours in every program, the time and the simulation; the pieces shown with the cutting path; a settings dialog with a live count of what may tip. Engine: `nestalis/HeadShield.hpp`; tests.
- Fixed: the lead-out length was not kept in the machines saved in the workshop (its key clashed with the output folder's).
- **Check the parts** (F8): holes smaller than the thickness, thin webs and sharp tips, narrow slots and notches, places thinner than the kerf, parts bigger than the sheet or small enough to fall between the slats, drawn on each part; a mark in the list for the parts with something to look at; one click to mark the small holes for the drill. Engine: `checkPart` (`nestalis/PartCheck.hpp`).
- **Arc lead-in and lead-out** (machine dialog): tangent quarter-circle lead-ins, and a lead-out into the scrap (straight or arc). Engine: `CutParams::leadArc`, `CutParams::leadOut`. The machine dialog now has three columns, so it is shorter.
- **Part editor, pro tools**: exact shapes typed with their sizes (rectangle with rounded corners, circle, slot, regular polygon, bolt circle) with a preview; mirror left–right / top–bottom; turn by any angle (15°, 30°, 45°…); size of the whole part; round or chamfer corners; copies of a hole round a centre or in rows and columns; bend lines drawn in the editor (and kept, turned and mirrored with the part); dimensions on the drawing; snaps to points, mid-sides and hole centres; Shift for 15° sides; lengths and coordinates typed while drawing; arrows to nudge the selection.
- **Part details** (Alt+Enter, or right click › *Details and how many fit…*): size, area, cut length, pierces, weight, material and cutting cost of one part, and **how many fit on one sheet**, with a picture of the full sheet and "Set the quantity to N".
- **Enter on the sides, never at a corner** (machine dialog): every contour is pierced in the middle of a straight side, so corners stay sharp. Engine: `CutParams::entryOnEdges`.
- Editing a part in the editor keeps its turning rule (it used to be lost).
- **Clear the sheets (un-nest)** (Placement menu, a button over the view, Ctrl+Shift+Del): every part off the sheets in one step, the part list untouched; Ctrl+Z puts them back.

## 0.1.0 · first public version

Nesting engine (NFP with Clipper2, sheet-by-sheet search on several threads) and a desktop application for Linux and Windows.

- **Parts:** SVG and DXF from any CAD, part lists in CSV (ERP, CAD), a library of 40 parametric shapes, text and image to part, editor, mirror part, per-part rotations (rolling direction).
- **Nesting:** automatic (optimised for a given time) or manual with collision, fill gaps, push until touching, several sheets, usable remnant, identical sheets, sheet and remnant stock.
- **Cutting:** cutting order (shortest, by columns, spreading the heat), lead-ins, kerf compensation, micro-joints, overcut, common line, remnant line, engraved numbers, small holes marked for drilling, time and cost, simulation with heat map, machine comparison.
- **Programs:** 10 built-in postprocessors (ISO, GRBL, LinuxCNC, Mach3/4, Hypertherm, Fanuc, Sinumerik, router, DXF per sheet, HP-GL) and your own; CNC program viewer; sending to the machine's folder, live to GRBL (USB or network) or by serial DNC.
- **Workshop:** job details (work order, customer, due date, heat number), shop sheet and labels in PDF, quote, job log, workshop machines.
- **Production:** a windowless mode from the command line (`--batch`) to automate nesting from the ERP.
- **Languages:** Spanish, English, German, French and Chinese.
- **Robustness:** engine tests, tests with damaged files, a complete check of the application (`nestalis_gui_checks`), autosave and recovery, damaged projects that open with their part list.
