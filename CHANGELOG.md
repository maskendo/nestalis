# Changes

Each published change raises the version (see docs/RELEASING.md): the third number for fixes and small improvements, the second for new features.

## 0.10.0

The web version learns most of what the desktop does before and after the nesting.

### New

- **More ways to add parts** (web): a library of forty shapes made to measure (flanges, plates, brackets, gears…) and one's own; a **part editor** with outline, holes, slots, corners, bend lines and exact sizes, for mouse and finger; **texts** as loose letters or as a plate; **pictures** (a logo) traced into parts; and parts lists in CSV.
- **Check the parts** (web): holes too small, thin webs, holes near a bend… for the job's thickness and kerf, with the places ringed on the part.
- **Sheet** (web): **zones** no part may use (clamps, a damaged corner), the **stock** of sheets and remnants, **which sheet suits the job** (the usual formats nested and priced side by side) and how many of a part fit on a sheet. Turns every 45°.
- **Cutting** (web): **cutting tables** by material and thickness that set speed, pierce, gas and kerf, to copy and adapt; the remnant cut off, the skeleton cut up, part numbers and bend lines engraved, and head protection.
- **Machine** (web): **postprocessors of one's own**, edited with the job's program beside them (the same files as the desktop); machines kept with all their settings; every program is **read back and compared** with the job before it is saved.
- **Documents** (web): labels with bar codes, part drawings with their sizes, the costs as CSV, and all the drawings or programs in one .zip.
- **My jobs** (web): every job is kept by the browser, with its picture.
- **Easier to use** (web): Ctrl+K finds any command; dark and light; part names and measuring on the sheet; bend lines drawn on the parts.

### Fixed

- Web: sizes show only the decimals they need, and the list of parts leaves more room for the names.

## 0.9.0

The web version gets the workshop's tools: parts placed by hand, the cut simulated, the quote and the documents.

### New

- **Parts by hand on the sheet** (web): drag a part to another place and it goes to the nearest free spot; click it (tap it on a phone) to turn it, add a copy, fill the room left with it, take it to another sheet or remove it. Arrows move it 1 mm (10 with Shift), R turns it, Delete removes it. Parts that overlap or stick out show in red. Engine: the desktop's `ManualLayout`, in the worker.
- **Simulation of the cutting** (web, *Cutting* step): the head goes over the sheet in the machine's order, at ×1 to ×100, with a timeline to go back and forth.
- **Quote** (web, *Machine* step): material by weight (price per kg and density, whole sheets or only the length used), machine time by the hour and the margin, part by part, with the customer's name.
- **Documents to print or save as PDF** (web): the shop sheet (each sheet drawn with its parts numbered, its time, pierces and length) and the quote.
- **Each part's options** (web): its own turns, urgent (on the first sheets), filler (only in the room left over), mirror, duplicate, rename; and its area, weight and cut length.
- **More cutting settings** (web): cutting order, micro-joints, lead-in as an arc, lead-out, overcut, entering on straight edges, marking small holes, common-line cutting and sheet change time.
- **Undo and redo** (web): Ctrl+Z and Ctrl+Y, or the buttons at the top.
- The programs written by the web version have their comments in its language, as the desktop's.

## 0.8.0

A new web version, made for the browser and for the phone.

### New

- **The new web interface**: parts, sheet, nesting, cutting and the machine program in five steps, with a layout for the computer, one for the tablet and one for the phone (where a wide sheet is shown turned, to fill the screen).
  - **Parts**: DXF and SVG drawings (button or drag and drop), rectangles and discs, quantities and names.
  - **Nesting that never freezes the page**: each better layout shows as it is found, and *Stop* keeps the best one. It uses every core when the browser allows it.
  - **The sheet**: zoom with the wheel or two fingers, one tab per sheet, the reusable remnant, and the cutting order drawn on it.
  - **Cutting and machine**: time, length and cost per sheet; the program for any of the built-in postprocessors, and each sheet as DXF or SVG.
  - The job is kept by the browser and can be saved as a file; installable, works offline, in five languages.
  - Engine: `apps/webengine` (the engine alone in WebAssembly, in a Web Worker); interface in `apps/webui`.
- **The classic version**: the whole desktop program in the browser stays available (menu › *Classic version*, `clasico/` of the site).

## 0.7.0

Nestalis in a web browser: the whole program, nothing to install, and the drawings never leave the computer.

### Added

- **The web version**: the same window as on the desktop, in a browser (Chrome, Edge, Firefox, Safari). Everything is worked out on the computer. It opens with a double click (`Nestalis-web.html`) or from a web site (`Nestalis-web.zip`, for any web server; the release also puts it on GitHub Pages).
  - **Every core**: the nesting uses all the cores of the processor when the page allows it, and one core otherwise; the page chooses by itself.
  - **Without the internet**: after the first visit it opens at once, also offline. A new version shows a notice to update.
  - **An app** (Chrome, Edge): *Help › Install Nestalis as an app* gives it its own window and icon, and it opens `.nestalis`, `.dxf`, `.svg` and machine programs with a double click.
  - **Your files** (Chrome, Edge): Open and Save use the computer's windows, and *Save* writes into the very file opened, dropped or saved, also the next day. *Send* writes the programs straight into the machine's folder (its USB stick or shared folder), chosen once. Firefox and Safari use the browser's picker and the downloads.
  - Settings, own parts, stock, job log, recent files and the copy to recover the work are kept by the browser. Chinese has its own font. Nestalis's shortcuts (Ctrl+S, F5…) are its own, not the browser's.
- **Help › Support Nestalis…**: Nestalis is free and will stay free; whoever wants to can help it grow (in the builds that have the project's page to do it). About says so too.

### Changed

- Qt's standard buttons (Yes, No, Save, Discard, Retry…) are now in the language of the program; they were in English.
- The manual has a section on the web version.
- The 3D view works the part out again only when the view changes: moving the cursor over it to read its coordinates is lighter.

## 0.6.1

Ready for Qt 6 (the way to the web version), with nothing changed for the user.

### Changed

- The program now builds with **Qt 6** as well as with Qt 5.15. The Windows and Linux downloads are still built with Qt 5.15, as before: they work and look exactly as in 0.6.0.
- With Qt 6 (6.4), every automatic check passes, in the five languages, and the windows look the same.

### Technical

- The decimal point of the language is read in a way that works in both (in Qt 6 it is a text, not a character).
- Texts are read and written in UTF-8 in both (Qt 6 no longer asks for it).
- The on/off switches notice the pointer in both (Qt 6 changed how).

## 0.6.0

Dimensions in the 3D view and on the flat pattern.

### Added

- **Dimensions in 3D**: the length, width and height of the part, drawn along the edges of its box, with arrows and extension lines, as on a drawing. Each view shows those it can see: in plan, length and width; from the front, length and height; from the side, width and height; in iso, all three. In the part editor, the bent part and the part details.
- **Dimensions on the flat pattern of a bent part**: from edge to bend line to edge, and the length; the bend angles move onto their lines to leave the sides free.
- **A «Dimensions» button** in the corner of each of these views, and the **D** key in 3D, to show or hide them. Each view remembers the choice (the drawing already had its own button, and keeps it).

### Changed

- The manual (Parts) tells about the dimensions in each view.

## 0.5.6

The 3D view: fit it, close it, or see it alone.

### Added

- **Buttons in the top right corner of every 3D view** (part editor, bent part, part details):
  - **Fit view**, after turning or zooming it by hand (before, only a double click did it, and nothing said so).
  - **Over the whole window**: the 3D view alone, with the drawing (part editor) or the flat pattern (bent part) hidden; the same button brings it back.
  - **Close** (part editor): the drawing alone again, as with «See in 3D».
- **The flat pattern of the bent part** can also be shown over the whole right side, the 3D view hidden.
- **Keys in the 3D view**: F or Home fits it, 1 2 3 4 for the views (iso, top, front, side), the arrows turn it.

### Fixed

- Chinese: the «Fit view» buttons had an unusual wording.

### Changed

- The manual (Parts) tells about the 3D view and its buttons.

## 0.5.5

The same help in every window.

### Fixed

- **The «?» of the title bar (Windows) did nothing useful**: it turned the pointer into a question mark that waited for a click, and no part of the windows had anything to tell. It now opens the manual at the window's topic, as the «Help» button does.
- **Only five windows had a «Help» button.** Every window with a topic in the manual now has one, always in the same place, at the left of the bottom row: library, job, stock, job log, connection, program viewer and the others with the usual buttons at the bottom The topic of each window is set in one place, so a new window cannot be forgotten.
- **F1 worked only in the windows with a «Help» button**; it now works in every window. A small window (the corners or the size of a part) opens the topic of the window it comes from.
- **The help window had a «?» of its own**, which opened nothing; it no longer has it.
- **Help closed and opened again quickly** (with F1, say) could stay closed; it now opens.
- The connection window and the program viewer end, as the others, with «Help» and «Close».

### Changed

- The manual (The window) tells how to open the help from any window.

## 0.5.4

Texts that did not fit, above all on Windows.

### Fixed

- **Ribbon tabs: the name of the chosen tab was cut** ("Placemen", "Documents" without its first and last letters) on Windows. The chosen tab is written in semibold, but Qt measured it with the normal font; each tab is now measured as wide as it is in semibold.
- **Machine window: it opened with a scroll bar even on a large screen** (Qt stops a scroll area at 24 lines). It now opens as tall as its settings, up to what the screen allows.
- **Connection window: a gap under the settings** of the virtual machine or the folder (the window kept the room of the tallest kind of connection). Each kind now takes only the room of its own settings.
- **Postprocessors: "from", "step", "digits"** were stuck to the box before them, and the "digits" box showed only part of "as they come"; and a long postprocessor name in the list hid under a scroll bar: it now ends in "…", with the whole name in its tip.
- **Title of the view: the job and sheets line** was cut at the edge in a narrow window; it now ends in "…", with the whole line in its tip.
- **Due date of the job**: its box now looks like the other boxes, in light and dark themes, and shows the whole date.

### Checked

- In each of the five languages, every label, button and number box of the main window, the ribbon tabs and the main windows of the program is checked to hold its whole text.

## 0.5.3

More fixes from a second review.

### Fixed

- **Cutting tables: a speed written "3.800"** (with a thousands point, as spreadsheets and people in Spanish or German write it) was read as 3.8 mm/min, in an imported CSV and in the table's window. It is now 3800 (only in the speed column: a kerf of 0.150 stays 0.15).
- **Cutting tables: a line break pasted into a cell** (the gas or the note) made the whole table disappear the next time the program started. Line breaks are now turned into spaces.
- **Help: opening a topic** (with a window's Help button) while a search was left in the help window could show it hidden in the list; the search is now cleared.

### Checked

- The application checks under AddressSanitizer and UndefinedBehaviorSanitizer, with everything added since 0.4.0: nothing found.
- Every usual material of the list, in each of the five languages, is one the cutting tables recognise (now in the checks).

## 0.5.2

Fixes found in a review of 0.4–0.5.1, and small improvements.

### Fixed

- **Cutting tables: a thickness the table does not cover kept the values of the material before.** Going from 3 mm of steel to 30 mm of stainless (thicker than the table) left the machine at 3 mm steel's speed and gas, though the card said "the machine's own settings". The machine's own values are now kept aside when it starts following a table, and put back whenever the table has nothing for the sheet, or the machine stops following a table. They travel with the machine in the settings and in projects.
- **Projects did not keep the sheet's material.** A project opened another day took the material in use, so the quote, the documents and the cutting table could be those of another job. The material, thickness, density and price now go in the project and come back with it (older projects keep the one in use).
- **Cutting tables window: closing it with Esc or its ×** lost what had been edited in a table of one's own; now it is kept, as with Close (and if a cell is wrong, it asks).
- **Thickness in the sheet card:** changing it with the arrows or the mouse wheel did not reach the cutting table until the field lost focus; now it does, a moment after.
- **A model server written without http://** ("localhost:11434", as Ollama's address is often given) could not be reached; it is now taken as http://.

### Checked

- AI models whose folder has accents or other scripts in its name (C:\Users\José…) load (now in the checks, on Linux and Windows).
- The download addresses of the six models of the list were checked against their pages on Hugging Face.
- Static analysis (clang-tidy: bugprone, performance, clang-analyzer) of the code added since 0.4.0: nothing to fix.

## 0.5.1

Help in the program, and a friendlier start.

### New

- **User manual in the program** (**F1**, the **?** at the right of the ribbon's tabs, or Help › *User manual*): thirteen topics — first steps, the window, parts, sheet and material, placement, cutting, cutting tables, postprocessors, reading a manual with AI, sending to the machine, documents, shortcuts and common problems — with a search that finds words with or without accents and marks them in the page. In Spanish and English (the other languages read the English one for now). The same text is in `docs/MANUAL.es.md` and `docs/MANUAL.md`.
- **Help buttons** in the windows of the machine, the postprocessors, the cutting tables, reading a manual and the AI models: they open the manual at their topic (F1 there too). The help window stays open beside the work.
- **Four steps to cut**: on an empty job, a card over the sheet says what to do, in order, with **Try an example** (opens a job already nested, ready to simulate), **Open parts…** and the manual. It goes away as soon as there are parts.

### Changed

- **F1** opens the manual; the list of keyboard shortcuts moves to **Ctrl+/** (and stays in Help and beside the tabs).

## 0.5.0

Cutting tables: the machine's settings follow the sheet's material and thickness.

### New

- **Cutting tables** (Cut › *Cutting tables…*, also on the Cut tab): how fast, with what pierce time, kerf, lead-in, power and gas a machine cuts each material at each thickness. A machine that follows a table takes its settings from it whenever the sheet's material or thickness changes — those of that thickness, or worked out between the two nearest (speed on a logarithmic scale); thinner than the table, its thinnest row; thicker, nothing, and the card says so. Five typical tables to start from (fibre laser 3 kW, CO₂ laser 100 W, air plasma 65 A, oxy-fuel, abrasive waterjet); duplicate one and put in your machine's figures, or import and export **CSV** (semicolons or commas, decimal commas, column names in the five languages). Engine: `nestalis::CutTable`.
- **Material and thickness in the sheet card**, with what the cutting table gives for them under it. The quote, documents, program names and the cutting table follow them (before, the material was only set in the quote or from the stock).
- The machine window chooses the **table the machine follows**; the values it sets are shown and cannot be typed there. Workshop machines keep their table, also in projects.
- **Cutting power and gas**: the power of the table goes in the S word of the controls that take one (CO₂ lasers on wood); the gas and its pressure in the program's comments and on the shop sheet. Without a table, programs are written exactly as before.
- **Compare machines** works each workshop machine out with its own table for the job's material.

## 0.4.0

Read a machine's manual, with a local AI if you want, and get its postprocessor.

### New

- **Read a manual** (Cut › Postprocessors › *Read a manual…*): open the programming manual of the machine's control (PDF, text, Markdown or HTML). Nestalis finds what it says about how programs must be written — comments, the dwell and its unit, millimetres, arc centres, how far line numbers go, the codes that switch the torch or beam and the marker on and off, kerf compensation, the end of the program, the stop between sheets, the program number, the extension and the control itself — and shows each finding with **its page and the words of the manual**, the page beside it with the words marked. Tick what is right (values can be corrected), choose what to start from (the control's built-in postprocessor, any other, or one learned from a program of the machine), and a postprocessor of your own is made and checked against the cutting plan. Engine: `ManualAssistant`.
- **A local AI that reads manuals**, optional: *AI models…* offers Qwen3.5 2B, 4B (recommended) and 9B, Phi-4-mini, SmolLM3 3B and Gemma 4 E4B, each with what it is good at, its download size, the memory it needs and its licence (all open-weight, Apache 2.0 or MIT). Download (it can be stopped and taken up again), use, remove; add any GGUF model of your own; or use a server you already run (Ollama, LM Studio, llama-server). It runs on the processor with llama.cpp: the manual never leaves the computer, and once downloaded it works without Internet. Its answers are forced into a fixed form, with no randomness, and **an answer counts only if its quote is in the manual word for word** and its value has the right form; the others are left out and counted. Without a model, rules in five languages read the manual alone. See docs/AI.md.
- **A PDF reader of its own** for manuals, with no other program: compressed and object streams, fonts in any language, and **protected PDFs** that open without a password (most protected manuals: RC4, AES-128 and AES-256); one that needs a password, and scanned manuals (pictures of pages), are told apart and explained.

### Easier to use

- **The ribbon in tabs** that follow the steps of the work: *Start*, *Parts*, *Placement*, *Cut*, *Documents*. Each tab shows all its buttons **with their text** (before, at ordinary window widths, some 50 buttons in one row lost their text and were hard to tell apart). *Start* holds the whole work in one row (Library, Draw, Nest, Simulate, Postprocessors, Send); **Postprocessors** is a big button on *Start* and *Cut*. Find a command, shortcuts, language and theme sit at the right of the tabs. Nothing was taken away: every command is still in the menus and in *Find a command* (Ctrl+K).
- **The postprocessors window**, clearer: more room between things, the list on the left with the ways to get your machine's under it («Is your machine not in the list?»), and **the whole program** on the right (before, only its first 400 lines: «… 21074 more lines»), kept where it was being read while settings change, with **Find**, **Copy** and **Wider** (the program at the full width of the window).

### Other

- llama.cpp (MIT) is part of the program (`-DNESTALIS_AI`, on by default; `-DNESTALIS_LLAMA_SOURCE` for a copy on disk). Linux builds need zlib (`zlib1g-dev`).

## 0.3.0

Postprocessors for any machine: find yours by its maker, learn it from one of its programs, and every program checked against the cutting plan.

### New

- **Learn from a program** (Cut › Postprocessors): open a program that the machine already runs, from its maker, another CAM or written by hand, and Nestalis makes a postprocessor that writes the same way: comments, line numbers (padded, wrapping), decimals, trailing zeros and decimal points, two-digit codes, spaces, units, absolute or incremental moves, arcs (I J from the start, I J absolute or R), the codes that switch the beam on and off and the lines around them, engraving, the dwell, the kerf on the control, start, setup and end, the stop between sheets, the Z axis of routers; ESSI, HP-GL and DXF programs too. It shows what it found and what the program did not show. Engine: `PostLearner`.
- **Find my machine** (Cut › Postprocessors): 46 makers and controls of lasers, plasma and oxy-fuel tables, waterjets, routers and knife cutters, with the postprocessor that suits each one and how the program gets there; machines programmed only with their maker's software get the DXF of each sheet, and it says so.
- **Every program checked**: Nestalis writes the program, reads it back as the machine would and compares it with the plan: every contour switched on where it starts, the same length cut and engraved, in the same place, the beam off at the end, a stop between sheets. Shown live in the postprocessor window; *Export G-code* warns before writing a program that fails. Engine: `PostProcessor::check`, `readerOptions`.
- **New postprocessors**: ESSI (ISO 6582) for Esab, Messer, Burny, Koike and other plasma and oxy-fuel controls; EIA plasma for Fangling, Start and similar; MASSO plasma; Fagor 8055 (`G04 K` in hundredths); Marlin laser. Engine: `PostProcessor::Dialect::Essi`.
- **Postprocessor options for any control**, in tabs: inches, incremental moves, arc centres absolute or as R, no spaces between words, modal G codes and coordinates, always a decimal point (`X10.`), padded and wrapping line numbers, CR LF line ends, the ESSI unit, its own code to end an engraving stroke, and **events**: lines at the start and end of each sheet, before switching on and after switching off, for holes apart, with variables (`{material}`, `{thickness}`, `{sheet}`, `{part}`, `{x}`, `{y}`, `{feed}`…), and small holes cut slower. Built-in postprocessors write the same programs as before.
- **The program viewer** reads programs with the codes of the machine's postprocessor (M71, M102…), its arcs and its units.
- **A form for machines** on GitHub (*A machine or a control*), and docs/POSTPROCESSORS.md with every setting, variable and the `.json` format.

### Fixed

- With *No comments*, the comment lines (title, sheets, parts) were written into the program as bare text; now nothing is written.
- Hypertherm: the marker is switched off with M10 after each engraving stroke (it was M08, the torch's code).
- The program viewer took engraving for micro-joints in router programs written in inches or with incremental Z.

## 0.2.1

The part editor gets the drawing tools it was missing.

### New

- **More drawing tools in the part editor**: **Erase** (X) removes a bend line or a hole with a click, lighting up in red what it would remove; **Slot** (O) drags an oblong hole; **Measure** (M) gives distance, ΔX, ΔY and angle between two snapped points, and the diameter and centre of a round hole; a **Delete** button for the selection (point, hole or bend line); a **bend line parallel to a side** at a typed distance (click a side with *Bend line*, or L). The side panel is no taller than before.
- **What's new** after an update shows every version since the one you had, not only the last one.
- **Versions**: every published change raises the version number and is described here (docs/RELEASING.md).

## 0.2.0

The program in English (with Spanish, German, French and Chinese), a new window, and new tools for nesting, cutting and drawing.

### New

- **Head shield** (Ctrl+Shift+U, the *Shield* chip): keeps the cutting head away from pieces that may tip once cut. It predicts which parts and slugs tip on the slats (16 positions of the table, centre of mass over the supports), cuts the contours round them before freeing them, holds the parts that would tip with micro-joints if asked, and takes every travel move round the pieces that may be up (A* on a visibility graph of their convex wrappers, pulled straight). The detours go into every program, the time and the simulation; the pieces show with the cutting path; its settings show a live count of what may tip. Engine: `nestalis/HeadShield.hpp`.
- **Check the parts** (F8): holes smaller than the thickness, thin webs and sharp tips, narrow slots and notches, places thinner than the kerf, parts bigger than the sheet or small enough to fall between the slats, drawn on each part; a mark in the list on the parts with something to look at; one click to mark the small holes for the drill. Engine: `checkPart` (`nestalis/PartCheck.hpp`).
- **Part details** (Alt+Enter): size, area, cut length, pierces, weight, material and cutting cost of one part, and **how many fit on one sheet**, with a picture of the full sheet and "Set the quantity to N".
- **Part editor tools**: exact shapes typed with their sizes (rectangle with rounded corners, circle, slot, regular polygon, bolt circle) with a preview; mirror left–right and top–bottom; turn by any angle; size of the whole part; round or chamfer corners; copies of a hole round a centre or in rows and columns; bend lines; dimensions on the drawing; snaps to points, mid-sides and hole centres; Shift for 15° sides; lengths and coordinates typed while drawing; arrows to nudge the selection.
- **Lead-ins and lead-outs**: lead-ins as a tangent quarter circle, a lead-out into the scrap (straight or arc), and entry in the middle of a straight side so that corners stay sharp (machine dialog). Engine: `CutParams::leadArc`, `leadOut`, `entryOnEdges`.
- **Skeleton cut**: the leftover frame of the sheet cut into pieces of 150 to 1000 mm, so it comes off the table by hand. Engine: `CutPlanner::skeletonCuts`.
- **The part in 3D** (part editor › *See in 3D*): the part as a solid with the sheet's thickness, flat or folded along its bend lines (an angle per line, inside radius, K factor), turned, zoomed and seen from four views, with the X, Y, Z of the point under the cursor; size, volume and weight; **Export 3D…** to STL or OBJ. Engine: `Model3D` (points in space, meshes, triangulation with holes, extrusion, folding), `Part::bendAngles` (kept in projects, SVG part lists and the library; DXF bend layers come folded 90°, −90° when they say DOWN).
- **Translations by the community, without building**: View › Language › *Translate Nestalis…* shows how far each language goes and writes a file to fill; Nestalis reads the files in its translations folder as new languages, or as corrections of its own. `tools/i18n_check.py` counts what is translated and catches lost placeholders (it runs in CI); docs/TRANSLATING.md tells how.
- **Report a problem** (Help): what happened, with the details of the program and the computer, as a report to paste in an issue; a copy of the job to attach. **What's new** (Help) shows this list once after each update. **About** has the licences of the components and copies the system details.
- **For the community**: issue forms (problem, idea, translation), a pull request checklist, a code of conduct, a security policy, and a release workflow that builds, tests and drafts a GitHub release with the AppImage, the Windows zip and these notes when a tag `v*` is pushed.
- **Sheets cut** (Cut › *Mark the next sheet as cut*, Ctrl+Shift+C, or right click on a sheet): sheets marked as cut are greyed with a stamp, counted in the *Sheets* figure («✓ 3 / 7») and kept in the project; when the last one is marked, the job goes into the job log.
- **Job log chart**: the last 12 months, machine hours and their cost.
- **Part drawings (PDF)** (File › Export, Documents, or right click on a part): a dimensioned A4 drawing of each part at a standard scale, with its holes numbered and tabulated, its bend lines and a title block.
- **K factor from a test strip** (Press brake › *Measure…*): the strip's length before, the angle and the two legs after give the K factor of your tools and material. Engine: `kFactorFromTest`.
- **Press brake time and cost**: a set-up for each kind of part and seconds a bend, at a cost per hour: in the quote (a line with the minutes, shared out over the parts), the part details and the bending sheet. Engine: `PressBrake::costPerHour`, `setupMinutes`, `secondsPerBend`, `bendingSeconds`.
- **Bent part examples**: `05 Bent parts (flat patterns).dxf` and `06 Bent parts nested job.nestalis`, inside the program and copied to Documents › Nestalis › Examples like the others.
- **Export flat patterns (DXF)**: the part list flat, with names and copies, each bend line on a layer that gives its direction and angle (`BEND_UP_90`, `BEND_DOWN_45`); read back with the same angles. Engine: `flatPatternsDxf`, `bendLayerName`, `layerBendAngle`.
- **Holes in the bent part wizard**: a row of round holes along any leg, centred on its flat part. Engine: `addLegHoles`, `FlatPattern::legSpans`.
- **Press brake** (Cut › *Press brake…*): V opening, longest bend, force, material and its tensile strength, inside radius (or from the V) and K factor, with what they give for the job's thickness. *Check the parts* (F8) flags bends too long or too heavy for it; part details and the bent part wizard show the force. Engine: `PressBrake`, `bendForce`, `airBendRadius`, `minFlangeFor`, `bendSteps`; `BendIssue::TooLong`/`TooHeavy`, `PartIssue::BendTooLong`/`BendTooHeavy`.
- **Bending sheet (PDF)** (File › *Bending sheet (PDF)…*): a page per part that bends, with the flat pattern's bend lines numbered in a suggested order, the part folded in 3D, and each bend's angle, direction, flanges, backgauge, length and force, with a box to tick.
- **Bent parts from their sizes** (Parts › *Bent part…*, Ctrl+Shift+B): an angle, a channel, a Z, a hat, a tray with relieved corners or your own profile of up to 12 legs, from the sizes on the drawing (outside or inside), the thickness, inside radius and K factor: the exact flat pattern with its bend lines and angles, shown folded in 3D, added to the parts ready to nest, engrave, check and quote. Engine: `nestalis/SheetMetal.hpp` (`bendAllowance`, `bendSetback`, `bendDeduction`, `developProfile`, `developTray`).
- **Bending checks** in *Check the parts* (F8): holes too near a bend line, flanges too short for the die, bend lines across a hole, bend lines that cross. Engine: `bendIssues`, new `PartIssue` kinds.
- **Bends in the documents**: part details show the bends, the size folded, the bending cost and the part in 3D; the quote takes a **price per bend** (a column, a line of the total, the PDF and the CSV); the shop sheet counts the bends at the press brake and lists each part's.
- **DXF with its third coordinate**: arcs, circles and polylines written seen from below (extrusion 0, 0, −1, common from 3D CAD) are no longer mirrored, and parts drawn on another plane (XZ, YZ, tilted) are laid flat (`DxfParser::layFlat`, `DxfPlaneReport`).
- **Zones to keep free on the sheet** (Placement menu, *Zones* on the ribbon): the clamps, a damaged spot, a corner already used; drawn or typed, or a strip along an edge. The nesting, manual mode, fill, how many fit, compare formats and the skeleton cut keep off them; hatched on the view and the shop sheet; in the report and the project.
- **Loops on sharp corners** (machine dialog): the cut goes on past each sharp corner, turns round in the scrap and comes back along the next side, so the corner comes out sharp in thick sheet; never near another contour, counted in the report and the shop sheet. Engine: `CutParams::cornerLoop`, `cornerLoopAngle`, `CutSheetPlan::cornerLoops`.
- **Urgent parts** (right click › *Urgent*): nested before the others, so they go on the first sheets, the ones cut first; the report and the shop sheet say which sheets to cut first (also a column `Urgent` in the CSV part list, `data-urgente` in SVG, `urgentSheets` in the batch summary). Engine: `Part::urgent`.
- **Filler parts**: they go only into the space the other parts leave, as many as fit, and never open a sheet (also a `Filler` column in the CSV part list). Engine: `Part::filler`, `Solution::fillersLeft`.
- **Compare sheet formats**: the job nested on every commercial format and on the stock's sheets and remnants of its material, compared by sheets, utilisation and the cost of the material.
- **Bend lines** from a bend or marking layer of the DXF stay on their part (`Part::marks`) and are engraved before cutting; drawn in the view and on the shop sheet, exported on the layer BEND.
- **Clear the sheets (un-nest)** (Ctrl+Shift+Del): every part off the sheets in one step, the part list untouched; Ctrl+Z puts them back.
- **Rotations every 15°** for irregular parts (24 angles).

### Changed

- **Fuller sheets.** The placer compares 16 positions by how snugly the part rests against its neighbours, not 4, and the search makes about a quarter more trials in the same time (a trial starts from a copy of the current fill taken just before the first copy it changes, and the free positions are worked out from the forbidden region already merged): same trials, same results, sooner. On the example job with 20 s the last sheet comes out about 36 mm shorter with every 90° (383 mm against 419 mm, mean of four seeds) and about 25 mm shorter with every 15°; on eight benchmark jobs the result is better or the same.
- **A new window** that fits on one screen (nothing scrolls from 1440 × 900 up): the figures of the job in a bar under the view; Sheet, Placement and Cut on the right, the options of the cut as chips; the result in words in a **Result report** that unfolds over the view (F7), with Export; **Add** gathers every way of bringing parts in; **Find a function** (Ctrl+K) in the menu bar; blocks that fold with a click on their name.
- The program, its engine, the examples, the documentation and the tooling are written in **English**; Spanish, German, French and Chinese are translations (`apps/gui/i18n/translations.tsv`). The first start uses the system's language if it is one of those five, otherwise English. Names saved by earlier versions in Spanish (machines, materials, postprocessors) are still recognised; projects, the job log and the stock open as before.
- Example files renamed: `01 Assorted parts.svg`, `02 Complete nested job.nestalis`, `03 Parts from a CAD drawing.dxf`, `04 CNC program for the viewer.nc`.
- Layers of the exported DXF and of the «DXF per sheet» postprocessor: SHEETS, MARGIN, PARTS, HOLES, LABELS, ENGRAVING, REMNANT, BEND, SKELETON. The program viewer still reads the old engraving layer (`GRABADO`).
- Program names: the default pattern is `{job}`, and one program per sheet adds `_sheet1`, `_sheet2`… The fields work in every language (`{trabajo}`, `{auftrag}`, `{travail}`…).
- Command line: the summary is `<name>_summary.json`, with the keys `input`, `machine`, `postprocessor`, `partsRequested`, `partsPlaced`, `sheets`, `utilization`, `machineSeconds`, `machineCost` and `files`.
- The machine dialog has three columns and scrolls on low screens instead of running off them; the *Add* button of the part list is a plain button like the ones under the list (only *Nest* stands out); the chips of the cut are shared out evenly between their rows; *Check the parts* has its own icon, no longer a shield like the head shield's.

### Fixed

- The DXF of the result put every bend and marking line on one BEND layer, so opened again they all came as bends up 90°: now each goes on the layer of its angle, and marking lines on MARK. Layers named «PLIEGUE…» are bend layers too, and texts on bend layers no longer name parts (the parser now reads the layer of TEXT and MTEXT).
- The quote's press brake column is hidden when no part bends, as was meant.
- A flat pattern exported with a name that ends like a count («Tray 300x200x40») came back as 40 copies of «Tray 300x200»: such a name is now written with its count («x1»).
- *See in 3D* in the part editor: its icon and text are centred in the button, as the buttons below it.
- Editing a part in the editor kept neither its turning rule nor its bend lines in place: both are kept now (the bend lines turn and mirror with the part).
- The lead-out length was not kept in the machines saved in the workshop (its key clashed with the output folder's).
- `LICENSE` now holds the full text of the MIT licence.
- Check the parts: round parts (washers, rings, discs) were reported as thinner than the beam, and the tips of triangles, stars and arrows as thin webs. A narrow place now has to lie between two edges (two contours, or two separate stretches of one) or be long; plain corners and the arcs of round parts are fine.
- The ribbon, the decimal boxes, the switches and the chip rows were not real Qt classes (`Q_OBJECT` was missing), so looking them up by type could return another widget.
- The Windows program carries its version and description (Properties › Details).
- Rotations every 45° or every 15° could fill the sheets worse than every 90° (the example job: 81/77/72/67/37 % against 83/78/77/72/23 %), although they include the right angles. The placer turned most parts a little because the centre of gravity ended up a hair further left, which left wedge-shaped gaps; working out the tilted angles of every part also made the first layout about 13 times slower (54 s against 4 s) and left the search almost no time. Now the right angles go first: tilts go where a part fits no other way and where the search pins them. The example job with every 15° and 20 s now ends as well as, or better than, with every 90°, and starts as fast. The layout "all a quarter turn round" also took 15° (or 45°) for 90° with those settings.

### For developers

- New engine modules with their tests: `PartCheck`, `HeadShield`; `CutContour::approach` (the travel before a pierce) is written by every postprocessor.
- The engine and its tests build with `-Wall -Wextra -Wpedantic -Werror` and run clean under AddressSanitizer and UndefinedBehaviorSanitizer; so does the whole application check.
- Application checks: `CONNECTION_ONLY`, `CHECK_LANGUAGE`, `MAKE_EXAMPLES`, `SCREENS_ONLY`, `FEATURES_ONLY`; they end with `RESULT: all correct`.
- The Spanish manual is in `docs/README.es.md`.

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
