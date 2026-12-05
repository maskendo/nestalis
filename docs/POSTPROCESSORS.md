# Postprocessors: reaching any machine

A cutting plan (which contours, in what order, where each one starts, its lead-in, micro-joints, engraving) is the same for every machine. What changes from one control to another is how the program is written. A **postprocessor** describes that, and Nestalis writes the plan in its dialect.

*Cut › Postprocessors…* (Ctrl+Shift+O) shows the list, the settings of the one chosen and, on the right, the program it writes for the job on screen, checked against the plan.

## Four ways to get yours

1. **Find my machine…** — type the maker of the machine or of its control. The list (in `apps/gui/MachineFinder.cpp`) says which postprocessor suits it and how the program gets there: a network folder, a USB stick, the serial port (DNC), or, for machines programmed only with their maker's software (Trumpf, Bystronic, Amada…) or whose controller does not read G-code (Ruida), the DXF of each sheet to open there.
2. **Learn from a program…** — open a program that the machine already runs. Nestalis reads it and makes a postprocessor of your own that writes the same way. This is the surest way: whoever set up the machine decided its codes, and a program of its own shows them.
3. **Read a manual…** — open the programming manual of the control (PDF). The rules, and an AI model on this computer if you choose one, find what it says about how programs must be written; each finding comes with its page and the words of the manual, and the ones you tick make a postprocessor of your own. See [AI.md](AI.md).
4. **Duplicate** a built-in one and adjust it by hand.

Whatever the way, try the first program on scrap.

## What learning finds

From a G-code program:

| What | How it is found |
|---|---|
| Comments | `( … )` or `;`; none if the program has none (then Nestalis writes none). ASCII only if the program's are. |
| Line numbers | `N` on most lines: the first number, the usual step, zero padding (`N0010`), and the highest number if they start again. |
| Decimals | The most seen after the point; at least 3 (4 in inches) when zeros are trimmed, so that whole millimetres in the sample never round the parts. Fixed decimals if any number ends in 0. A point always (`X10.`) if whole numbers carry one. |
| Codes | `G00 G01 M03` or `G0 G1 M3`; spaces between words or not. |
| Units, mode | `G20`/`G70` inches; `G91` incremental. |
| Arcs | `G2`/`G3`; `R`, or `I J`: from the start of the arc or the centre itself, whichever puts the centre as far from both ends. |
| Modal words | Moves without their `G`, or with only X or only Y. |
| Switching on | Between a rapid and the first cut: the last code is the beam; codes before it go to *Before switching on*; a `G4` is the pierce dwell (its unit from its letter and number); `G41`/`G42` is the kerf on the control. Power `S`: the highest in the program is full power. |
| Switching off | Between the last cut and a rapid: the first code is the beam; codes after it go to *After switching off*; `G40` ends the kerf. |
| Engraving | Switchings on at lower power or with a code of their own (a plasma marker); its own off code; what brings the power back after the last stroke. |
| Start, setup, end | `%`, the program number (`O1234` → `O{program}`), the codes before the first move, the codes after the last one. |
| Between sheets | `M0`/`M00`/`M1` between contours. |
| Z axis | A program that goes below Z 0 to cut: safe height, depth, tab thickness, spindle `M3 S…`. |

ESSI, HP-GL and DXF programs are recognised too. What the program does not show (a single sheet says nothing of the sheet change) stays as in the generic postprocessor, and the window says which.

## The check

Every time a program is shown, and before *Export G-code*, Nestalis writes the program, **reads it back** with its program reader (the same one as the program viewer, told the postprocessor's own codes) and compares it with the plan:

- every contour switched on where the plan starts it, in the same order;
- the same length cut and engraved (allowing for arcs and for the rounding of the units);
- in the same place (the bounds of what is cut);
- the beam off at the end;
- a stop for each sheet, when they go in one program.

Codes the reader does not simulate (those of the events, a gas, a height control) are listed, not counted as errors: they go to the machine as written.

## Settings

### Format
| Setting | Example |
|---|---|
| Extension | `nc`, `tap`, `mpf`, `esi` |
| Line numbers, from, step | `N10 N20…` |
| Digits | `N0010` (4) |
| Start again after | `9999`: after N9999, N10 again |
| Comments | `( … )`, `;`, none; ASCII only |
| Decimals, trailing zeros | `X12.5` or `X12.500` |
| Always a decimal point | `X10.` (old Fanuc read `X10` as 0.010 mm) |
| Two-digit codes | `G01`, `M03` |
| Spaces between words | `G1 X10 Y20` or `G1X10Y20` (also in the templates, not inside comments) |
| CR LF line ends | for some controls and DNC links |

### Moves
| Setting | Notes |
|---|---|
| Units | mm or inches; in inches coordinates and feeds are converted, and `G21`/`G71` in the setup become `G20`/`G70`. |
| Coordinates | absolute, or incremental (`G90` in the setup becomes `G91`; Z too). Rounding is done on the grid of the program's unit, so it never adds up. |
| Arcs, tolerance | G2/G3 fitted to the polylines within the tolerance (0.05 mm). |
| Arc centre | `I J` from the start; `I J` absolute; `R` (arcs over half a turn are split in two). |
| Modal words | G only when the motion changes; X or Y only when it changes. |
| ESSI unit | mm per unit of the moves (0.1 by default; inches with *Units*). |

### Beam
Switch on, switch off, maximum power (`{power}` is that number), engrave and the end of an engraving stroke (empty: as switching off), after engraving, pierce dwell (`{s}` seconds, `{ms}` milliseconds, `{cs}` hundredths), kerf on the control (`G41 D1` … `G40`; the program then follows the parts exactly).

### Program
Start (`%`, `O{program}`), program number, setup, end, between sheets, one file per sheet.

### Events
Lines written at each point of the program, one per line:

| Event | When |
|---|---|
| Start / end of each sheet | before its first contour (choose the cutting table: `M102 E{thickness}`), after its last one |
| Before switching on | at the pierce point (lower the torch, open a gas) |
| After switching off | after each contour |
| Before / after a hole | instead of the two above for holes (empty: the same) |
| Small holes | holes smaller than this are cut at this % of the feed |

### Variables
Any template line can say:

| Variable | Is |
|---|---|
| `{power}` | full power (engraving: its power) |
| `{program}` `{title}` | program number, title of the job |
| `{sheet}` `{sheets}` | sheet number and count |
| `{part}` `{item}` | name and number of the part |
| `{hole}` `{kind}` | hole number (0: the outline); `outline`, `hole` or `line` |
| `{x}` `{y}` | the pierce point |
| `{feed}` `{kerf}` | cutting feed, kerf |
| `{material}` `{thickness}` `{width}` `{height}` | of the job's sheet |
| `{date}` | today, `2026-12-05` |
| `{rpm}` | spindle speed (routers) |
| `{s}` `{ms}` `{cs}` | pierce time in seconds, milliseconds, hundredths |

### ESSI
ISO 6582, used by many plasma and oxy-fuel controls (Esab, Messer, Burny, Koike; Hypertherm reads it too). The built-in one writes `%`, then per contour `5` (rapid on), the move, `6`, `29` (kerf left), `7` (torch on), the moves, `8`, `38`, and `0` at the end. Moves are incremental whole units, `+dx+dy`; arcs `+dx+dy+i+j+` anticlockwise or `…-` clockwise, with the centre from the start of the arc. Marking: `9` and `10`. Dwell: `41+ms`. One file per sheet.

## Sharing a postprocessor

The «…» button exports a postprocessor as `.json` and imports one (or several). If yours works on a machine that is not in *Find my machine*, share it: open an issue with the form **A machine or a control** and attach the `.json` (or a program of the machine), or a pull request that adds a line to `Machines::all ()` in `apps/gui/MachineFinder.cpp` and, if it needs one, a built-in postprocessor in `src/PostProcessor.cpp` with a test in `tests/test_post_formats.cpp`.

The `.json` keys (older files keep working: a missing key is the old behaviour):

`id`, `nombre`, `descripcion`, `extension`, `dialecto` (`iso`, `essi`, `hpgl`, `dxf`), `numerosDeLinea`, `lineaInicio`, `lineaPaso`, `cifrasLinea`, `vueltaLinea`, `comentarioAbre`, `comentarioCierra`, `soloAscii`, `decimales`, `quitarCeros`, `puntoDecimal`, `dosCifras`, `espacios`, `crlf`, `invertirY`, `pulgadas`, `incremental`, `centroArcos` (`relativo`, `absoluto`, `radio`), `modalG`, `modalXY`, `unidadEssi`, `inicio`, `preparacion`, `fin`, `numeroPrograma`, `encender`, `apagar`, `potenciaMaxima`, `grabar`, `apagarGrabado`, `trasGrabar`, `pausaPerforar`, `pausa`, `arcos`, `toleranciaArcos`, `compensacionMaquina`, `compensacionOn`, `compensacionOff`, `cambioChapa`, `ficheroPorChapa`, `inicioChapa`, `finChapa`, `inicioContorno`, `finContorno`, `inicioAgujero`, `finAgujero`, `agujeroPequeno`, `avanceAgujeroPequeno`, `ejeZ`, `zSeguridad`, `zProfundidad`, `zLengueta`, `avanceBajada`, `rpm`.

## In the engine

`nestalis/PostProcessor.hpp` (`PostProcessor::write`, `check`, `readerOptions`, `JobInfo`), `nestalis/PostLearner.hpp` (`PostLearner::learn`), `nestalis/ProgramReader.hpp` (reads G-code, ESSI, HP-GL and DXF back; `Options` takes a postprocessor's own codes). Tests: `tests/test_post_formats.cpp` (every option, hundreds of random combinations checked against the plan), `tests/test_post_learner.cpp` (every built-in learned back from its own program gives the same program; programs in other styles).
