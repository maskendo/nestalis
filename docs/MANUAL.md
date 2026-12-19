# Nestalis user manual

Nestalis places parts on sheets to cut them with as little waste as possible, and prepares everything the workshop needs: the machine's program, the quote and the paperwork. This manual tells what is needed to work with it, step by step. It opens with **F1** or with the **?** button at the right of the tabs.

## First steps
<!-- id: start -->

A job always has the same four steps. They are the four numbered blocks of the window:

1. **Parts.** Add what you want to cut: **Open…** (SVG or DXF files, or drag them onto the window), **Library** (flanges, brackets, gears… to measure) or **Draw**. Set the quantity of each part in the list.
2. **Sheet.** Choose the **format** (or type the size), the **edge** left free, the **gap** between parts and the **material** with its **thickness**.
3. **Placement.** Press **Nest** (F5). Nestalis places the parts on as many sheets as needed. To place them yourself, switch to **Manual**.
4. **Cutting.** Choose the **machine**, look at the **path** and press **Simulate** to see how it will cut. Then **Send** (or Export › G-code) gives the machine its program.

**To try it without preparing anything:** open an example from *Documents › Nestalis › Examples*. `02 Complete nested job.nestalis` is a job already nested: open it, press Simulate and look at the result.

Under the view, the **results bar** always gives the parts, the sheets, the use of material (density), the time, the cost, the pierces and the time it would finish.

## The window
<!-- id: window -->

- **Tabs at the top (ribbon).** They follow the steps of the work:
  - **Start:** open, save, export, and the whole work in one row (Library, Draw, Nest, Simulate, Postprocessors, Send). This tab is enough for everyday work.
  - **Parts**, **Placement**, **Cut** and **Documents:** everything else, by subject.
- **Top right:** find a command (magnifier, **Ctrl+K**), keyboard shortcuts, language, light or dark theme, and this help (**?**).
- **Left:** the list of parts. The right mouse button on a part opens everything that can be done with it.
- **Centre:** the sheets. Mouse wheel to zoom, drag the background to move, double-click (or **F**) to see them whole.
- **Right:** the Sheet, Placement and Cutting blocks. The arrow next to each block's title folds it.
- **Help in every window.** Each window opens this manual at its own topic in three ways, all alike: the **Help** button at the bottom, the **F1** key and, on Windows, the **?** of the title bar. In the main window, **F1** or the **?** at the top right.

**Can't find something?** Press **Ctrl+K** and type what you are looking for ("shop sheet", "rotate", "remnant"…): the command comes up, with its shortcut, and runs with Enter. Every command is also in the menus.

## Parts
<!-- id: parts -->

- **Open…** (Ctrl+O) imports **SVG** or **DXF**. Each closed outline is a part, and the inner ones are holes. In a DXF, a text inside the part gives it its name, and "bracket x4" asks for 4 units.
- **Library** (Ctrl+B): 40 typical shapes to measure (plates, flanges, washers, gears, sprockets, brackets, signs…). Type the measurements, look at the preview and add it. With the right button on a part of the list, **Save to my library** keeps it for other jobs.
- **Draw** opens the part editor: rectangles, circles, polygons, arcs, holes, chamfers and fillets, with dimensions.
- **Text to parts**, **Image to part** (traces a logo or a drawing) and **Bent part** (a profile or a tray from its dimensions, with its exact flat pattern) are on the Parts tab.
- **The 3D view** (in the part editor, **See in 3D**, and in the bent part): drag to turn it, the wheel zooms. The buttons in its top right corner **fit** it, show it **over the whole window** (the drawing or the flat pattern hidden; the same button brings it back) and, in the editor, **close** it (the drawing alone). Keys: **F** to fit, **1 2 3 4** for the views, arrows to turn it.
- **Dimensions.** The **Dimensions** button (or **D**) shows or hides them, and each view remembers it: in the drawing, the width and height of the part and the diameter of round holes; in 3D, the length, width and height seen from that view (in plan, length and width; from the front, length and height; in iso, all three); on the flat pattern of a bent part, where each bend line is, from edge to edge, and the length.
- **Bill of materials (CSV)** from the ERP or the CAD: **⋯** menu of the Parts block › *Import part list (CSV)…*
- **Check the parts** (F8) looks for what may not come out well with that thickness and that machine: areas thinner than the beam, holes too small, parts that do not fit…
- **Right button on a part:** details and how many fit, rotations allowed (for example only 0° and 180°, to keep the grain), urgent part (goes on the first sheets), filler part (only in the free space), mirror…

## Sheet and material
<!-- id: sheet -->

- **Format:** sheets from 2000 × 1000 to 6000 × 2000, 2440 × 1220 boards, desktop laser plates… or type the size.
- **Edge:** what is left free around the sheet. **Gap:** the distance between parts.
- **Material and thickness:** used by the quote, the shop sheet, the program names and the machine's **cutting table**. Under them you see what the table gives.
- **Stock** (Ctrl+Shift+A): the sheets and remnants in the workshop. **Use in this job** sets its size, material and thickness. **Save this job's remnant** notes what is left over.
- **Compare sheet formats:** nests the job on each format and on what is in stock, and says which is cheapest.
- **Free zones:** areas where no part may go (the clamps, a damaged area).

## Placement
<!-- id: nesting -->

- **Automatic:** choose the **rotations** allowed and the **optimisation** time and press **Nest** (F5). More time usually gives fewer sheets. While it works, the button becomes **Stop**.
- **Manual** (Ctrl+2): drag parts from the list onto the sheet, move them with the mouse or the arrows (1 mm; with Shift 10 mm; with Ctrl 0.1 mm), **R** rotates and **Del** removes. With collision on they never overlap.
- **Fill** fills the free space with copies of the chosen part. **Un-nest** empties the sheets without touching the list.
- **Undo** (Ctrl+Z) also undoes a whole nesting, so you can try without fear.
- **View:** part names (Ctrl+L), dimensions, heat map and a ruler to measure (**M**).

## Cutting and simulation
<!-- id: cutting -->

- **Machine…:** the kind of machine (fibre or CO₂ laser, plasma, oxy-fuel, waterjet, router, knife), its speeds, pierce, lead-in, kerf, micro-joints and price per hour. Thirteen typical machines to start from; yours are kept as **workshop machines**.
- **Cutting order:** shortest, by rows, from the inside out… Holes always go before the outline around them.
- **Cutting options**, with the buttons of the Cutting block: **Path** (see the route), **Remnant line**, **Numbers** (engrave each part's number), **Bending** (mark the bend lines), **Common line** (one cut between two touching parts), **Skeleton** (cut the skeleton into pieces) and **Shield** (the head avoids parts that may tip up).
- **Simulate** (Space to pause): the machine cutting, with the clock and the speed. Use it to see the order and spot problems before cutting.
- **Compare machines:** the same job on each workshop machine, with its time and cost.

## Cutting tables
<!-- id: cuttables -->

A cutting table says at what **speed**, with what **pierce**, **kerf**, **lead-in**, **power** and **gas** the machine cuts each material at each thickness.

- **Cut › Cutting tables…** Choose a table and press **Use for this machine**. From then on, when the sheet's material or thickness changes, the machine takes its settings by itself.
- **Between two thicknesses**, they are worked out. If the sheet is **thicker** than the table covers, the machine's own settings are used, and the Sheet card says so in orange.
- **Tables included:** fibre 3 kW, CO₂ 100 W, plasma 65 A, oxy-fuel and waterjet. They are **rough figures**: press **Duplicate** and put in those of your machine's manual.
- **Import CSV** brings a table from a spreadsheet. It needs the columns material, thickness and feed; the rest is optional.
- **Try with:** type a material and a thickness and see what the table would give.

## Postprocessors
<!-- id: posts -->

The postprocessor writes the program the way the control of **your** machine understands it (Fanuc, Fagor, Sinumerik, Hypertherm, GRBL, ESSI…).

- **Cut › Postprocessors:** on the left, the list; in the middle, the settings; on the right, **the program it writes** for this job, whole. Use **Find**, **Copy** and **Wider** to read it comfortably.
- **Use on this machine** makes it the current machine's.
- **Is your machine not there?** There are three ways to get it:
  - **Find my machine:** by maker and model.
  - **Learn from a program:** open a program your machine already cuts well, and Nestalis copies its form.
  - **Read a manual:** open the control's programming manual (see [Reading a manual with AI](help:ai)).
- **The check:** every program is read back and compared with the cutting plan. If something does not match (a missing code, a different move), you are told before cutting.
- **Program viewer** (Ctrl+Shift+V): opens any CNC program and draws it on the sheet, line by line.

## Reading a manual with AI
<!-- id: ai -->

**Postprocessors › Read a manual…** opens the control's programming manual (PDF or text) and looks for how the machine wants its programs: comments, dwells, on and off codes, marker, end of program…

- **Each finding** comes with its **page** and the **words of the manual**, and the page is shown beside it with those words marked. Tick what is right, choose which postprocessor to start from and press **Make the postprocessor**.
- **An AI model** finds much more. In **AI models…** you can:
  - **download** one of the list (each with its description, size and the memory it needs; Qwen3.5 4B is recommended);
  - **add a .gguf file** you already have;
  - **connect to a server** (Ollama, LM Studio).
- **Privacy:** the model runs on your computer. The manual never leaves it, and once the model is downloaded no Internet is needed.
- **The AI cannot make things up:** an answer only counts if its words are in the manual.
- **Always check** the page of each finding, and try the first program on scrap.

## Sending to the machine
<!-- id: send -->

- **Send** saves the program (or one program per sheet) in the **machine's folder** (a network folder, or a USB stick), with a name that says the job, the material and the thickness. The folder is chosen in the machine window.
- **Export › G-code** saves the program wherever you want.
- **Connect** drives a GRBL machine live, over USB or the network: send, pause, resume and see where it is.
- **Job data** (customer, work order, notes) go in the program, on the shop sheet and in the log.

## Documents
<!-- id: documents -->

On the **Documents** tab:

- **Quote:** material, cutting, bending and margin, per part and in total, as PDF.
- **Shop sheet:** for the operator. It has the sheets drawn, the order, the machine with its settings (and the gas from the cutting table) and the notes.
- Part **labels**, **drawings** of each part, **bending sheet** and **part list (CSV)**.
- **Job log:** every job sent, with its time and material, to know what has been cut.

## In a web browser
<!-- id: web -->

Nestalis also runs in a web browser: the same window, nothing to install, and everything is worked out on your computer (the drawings are not sent anywhere). After the first visit it opens at once, also without the internet.

- **Install it as an app** (Chrome, Edge): *Help › Install Nestalis as an app*. It gets its own window and icon, and opens `.nestalis`, `.dxf` and `.svg` files with a double click.
- **Files.** In Chrome and Edge, Open and Save use your computer's windows, and *Save* writes into the very file you opened: as on the desktop, also the next day (the browser asks once for permission). In Firefox and Safari, files are chosen with the browser's picker and saved files go to the downloads. You can also drag files onto the window. *Open recent* keeps working: the browser keeps a copy of what you opened and saved.
- **Sending to the machine.** In Chrome and Edge, choose the machine's folder once (its USB stick or its shared folder) and the programs are written there. In Firefox and Safari they are downloaded, to take them to the machine. A browser cannot reach a cable or the network, so the connection offers only the virtual machine.
- **Your settings, own parts, stock and job log** are kept by the browser. Use one tab: a second one says so first, because two would write over each other.
- **Speed.** The nesting uses every core of the processor when the page allows it (it says so while loading); otherwise one.
- The local AI model is not available in a browser (it is several GB); an AI server can still be used.

## Keyboard shortcuts
<!-- id: shortcuts -->

The most useful:

| Shortcut | What it does |
|---|---|
| Ctrl+K | Find any command |
| F1 | This help |
| Ctrl+O · Ctrl+S | Open · Save |
| F5 | Nest |
| Ctrl+1 · Ctrl+2 | Automatic · manual placement |
| R · Del | Rotate · remove the selected part |
| Ctrl+Z · Ctrl+Y | Undo · Redo |
| F · double-click | See the sheets whole |
| M | Measure |
| F8 | Check the parts |
| Ctrl+B | Parts library |

[See all shortcuts](help:action-shortcuts)

## Common problems
<!-- id: faq -->

**A part is red.** It overlaps another part or sticks out of the sheet (in manual mode with collision off), or it does not fit in any rotation. Move it, or nest again.

**A DXF comes in with no parts, or broken ones.** Outlines must be closed. Nestalis joins pieces that almost touch, but not those far apart. Check the drawing in the CAD, or open it with **Draw** to see what was read.

**Nesting leaves a lot of space.** Allow more rotations (every 90° or 45°), raise the **Optimise** time, or use **Fill** with a small part to use up the remnant.

**The machine does not understand the program.** Check in **Postprocessors** that the chosen one is your control's. If it is not there, try *Find my machine*, *Learn from a program* or *Read a manual*.

**The time is far from the real one.** Adjust the speed, pierce and sheet change in **Machine…**, or use a **cutting table** with your machine's figures.

**Something does not work as it should.** **Help › Report a problem…** prepares a report with the program's details to send to the project.
