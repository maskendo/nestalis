# Nestalis

**Free nesting and cutting software for workshops that cut sheet metal, wood, plastic or textile.**

Nestalis places your parts on the sheets with as little waste as possible, plans the cut, shows it in a simulation, writes the program for your machine and prints the documents the workshop needs. It runs on Windows, Linux and in a web browser, in five languages, and it is open source: free, for everyone, for good.

[![Build](https://github.com/maskendo/nestalis/actions/workflows/build.yml/badge.svg)](https://github.com/maskendo/nestalis/actions/workflows/build.yml) [![Latest version](https://img.shields.io/github/v/release/maskendo/nestalis)](https://github.com/maskendo/nestalis/releases/latest) [![MIT licence](https://img.shields.io/badge/licence-MIT-blue)](LICENSE)

*Leer en español: [docs/README.es.md](docs/README.es.md).*

![Nestalis: a job nested on five sheets](docs/images/nestalis.png)

## Get it

- **Windows:** `Nestalis.exe`, a single file, nothing to install.
- **Linux:** `Nestalis-x86_64.AppImage`, a single file (`chmod +x` and double click).
- **In the browser:** <https://maskendo.github.io/nestalis/>, nothing to install, made for the computer, the tablet and the phone (the whole desktop program is there too, as the classic version). Your drawings never leave your device, and after the first visit it works without the internet.

All of them are on the [releases page](https://github.com/maskendo/nestalis/releases/latest).

## What it does

**Parts in.** SVG and DXF files, a library of 40 parametric shapes, a drawing editor, bent parts with their exact flat pattern, text, images and part lists from your ERP. It checks each part for what may not cut well.

**Nesting.** True-shape nesting on one or many sheets, with rotations, gaps and margins, parts inside the holes of others, urgent and filler parts, zones to keep free, and an optimisation that uses every core. Automatic or by hand, with your sheet and remnant stock.

**The cut.** Cutting order, lead-ins and lead-outs, kerf, micro-joints, common-line and skeleton cuts, engraving, a head shield against tipping pieces, and time and cost per sheet. A simulation plays the whole job for laser, plasma, oxy-fuel, waterjet, router or knife.

**To the machine.** 15 built-in postprocessors (ISO, Fanuc, Sinumerik, Hypertherm, GRBL, LinuxCNC, Mach3/4…), and your own, learned from a program your machine already runs or from its manual. Send the programs to the machine's folder or connect to it directly, and read any CNC program back in the viewer.

**For the workshop.** Quotes, shop sheets, labels, part drawings, bending sheets for the press brake, job details for traceability and a log of what was cut.

**Everywhere.** English, Spanish, German, French and Chinese. A command line for batch work. An engine you can use in your own software.

## Documentation

- [User manual](docs/MANUAL.md) (also inside the program: **F1**) · [en español](docs/MANUAL.es.md)
- [Full documentation](docs/DOCUMENTATION.md): every feature, the engine, the build options · [en español](docs/DOCUMENTACION.md)
- [Postprocessors](docs/POSTPROCESSORS.md) · [AI manual reader](docs/AI.md) · [The web version](apps/webui/README.md) ([classic](apps/web/README.md)) · [What's new](CHANGELOG.md)

## Build it

```bash
git clone https://github.com/maskendo/nestalis.git && cd nestalis
cmake -B build -S .
cmake --build build -j
ctest --test-dir build
```

It needs a C++20 compiler and, for the application, Qt 6 or Qt 5.15. The [full documentation](docs/DOCUMENTATION.md#download-and-build) has the details for each system.

The project has two parts: **the engine** (`include/`, `src/`), a C++20 library with no GUI dependency, and **the application** (`apps/gui/`), a Qt program that also runs in the browser (`apps/web/`), and **the web interface** (`apps/webui/`), made for browsers and phones on top of the engine compiled to WebAssembly (`apps/webengine/`).

## Take part

Reports of problems, ideas, translations and code are all welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) and the [code of conduct](CODE_OF_CONDUCT.md). Security issues: [SECURITY.md](SECURITY.md).

## Support Nestalis

Nestalis is free and will stay free: no paid version, no adverts, no account. If it is useful to you or your workshop, you can help it grow from *Help › Support Nestalis* or the **Sponsor** button of this repository. Telling other workshops about it helps just as much.

## Licence

[MIT](LICENSE). The components it uses and their licences are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
