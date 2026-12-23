# Contributing

Thank you for wanting to improve Nestalis. It is free software (MIT licence): what you contribute is published under that same licence.

*Se aceptan incidencias y cambios en español, alemán, francés o chino: no hace falta escribir en inglés para contribuir.*

## Building

```
cmake -B build -S .                 # Release by default
cmake --build build -j
ctest --test-dir build              # engine tests (including robustness with damaged files)
```

The interface needs Qt 5.15 or Qt 6 (Widgets and Network). If CMake does not find Qt it builds the rest and says so; tell it where Qt is with `-DCMAKE_PREFIX_PATH=…`. The details for Linux and Windows are in [docs/DOCUMENTATION.md](docs/DOCUMENTATION.md#download-and-build) («Download and build»).

## Checking the application

Changes to the interface are tested with `nestalis_gui_checks`, which drives the whole program from code and saves a screenshot of each step:

```
cmake -B build -S . -DNESTALIS_GUI_CHECKS=ON
cmake --build build -j --target nestalis_gui_checks
cd build/apps/gui && QT_QPA_PLATFORM=offscreen ./nestalis_gui_checks
```

It must end with `RESULT: all correct`. Environment variables:

| Variable | What it does |
|---|---|
| `CONNECTION_ONLY=1` | Only the machine link and the newest features (about two minutes; also runs on Windows). |
| `CHECK_LANGUAGE=en` (or `es`, `de`, `fr`, `zh`) | Runs the interface in that language and lists what is left untranslated. |
| `FEATURES_ONLY=1` | Only the newest features (part details, the editor tools, the part check, lead-ins, the head shield, postprocessors for any machine), in a minute. |
| `SCREENS_ONLY=1` | Only the window at several screen sizes, with screenshots, and whether the right column fits. |
| `ROTATION_SHOTS=20` | Only the example job nested with every 90° and with every 15°, 20 s each, with a screenshot of each (`rotations_2.png`, `rotations_4.png`). |
| `MAKE_EXAMPLES=<folder>` | Writes the example files of the program (`apps/gui/examples/`) again, in English. |
| `MAKE_BENT_EXAMPLES=<folder>` | Writes only the bent part examples (`05`, `06`) again. |

By default the checks run the interface in Spanish: many of them compare the texts the user sees, and running in a translation also proves that the translation table is complete. Every new feature should bring its check, there or in `tests/`.

## Sanitizers and static analysis

Before a release, build once with AddressSanitizer and UndefinedBehaviorSanitizer and run both the engine tests and the application checks; they must report nothing:

```
cmake -B asan -S . -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNESTALIS_BUILD_SHARED=OFF -DNESTALIS_GUI_CHECKS=ON \
      -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build asan -j
ctest --test-dir asan
cd asan/apps/gui && QT_QPA_PLATFORM=offscreen ASAN_OPTIONS=detect_leaks=0 ./nestalis_gui_checks
```

The engine also builds with `-DNESTALIS_WARNINGS_AS_ERRORS=ON`. `clang-tidy -p <build> src/*.cpp apps/gui/*.cpp` with the `clang-analyzer-*` and `bugprone-*` checks is worth a run too: what it reports should be fixed, or be known to be harmless (Qt objects owned by their parent, the `bi-- > 0` loop idiom, `_USE_MATH_DEFINES` for MSVC).

## Versions

Every published change raises the version and gets its section in `CHANGELOG.md`: PATCH (0.2.0 → 0.2.1) for fixes and small improvements, MINOR (0.2.1 → 0.3.0) for new features. A pull request adds its lines to the changelog; whoever publishes sets the number. The steps are in [docs/RELEASING.md](docs/RELEASING.md).

## Style

- Formatting: `_clang-format` at the root (`clang-format -i file.cpp`).
- Code, comments and the texts of the interface are written in English. Texts the user sees go inside `T ("…")` (or `I18n::text`) so that they can be translated.
- Interface texts are written for people who work in the workshop: clear, without programmers' jargon, saying what happens and what to do.
- A damaged file or an absurd value must never close the program: say so and carry on. The tests in `tests/test_robustness.cpp` feed damaged files to the readers; if you add a format, add its case.
- Keys of the project files (`.nestalis`), the job log and the stock are kept as they are (some are Spanish words), so that files saved by any version still open.

## Translations

**Anyone can translate without building:** View › Language › *Translate Nestalis…* writes a file to fill, which the program reads from its translations folder — see [docs/TRANSLATING.md](docs/TRANSLATING.md).

The built-in ones are in `apps/gui/i18n/translations.tsv`: one row per text and one column per language (`en es de fr zh`), separated by tabs. Column `en` is the text as written in the code. To correct a translation, edit its cell; an empty cell leaves the English text. To add a language: a new column with its code and a line in `I18n::languages ()` (`apps/gui/I18n.cpp`). Reviews by people who work in the trade in each language are very welcome.

After adding or changing texts in the code, `python3 tools/i18n_check.py` lists the texts of the code that the table does not have and any translation that lost a placeholder (`%1`); the checks with `CHECK_LANGUAGE=es` (and the other languages) show what is left untranslated in the window.

## Reporting a problem

Help › *Report a problem…* in the program writes a report with the details of the program and the computer; paste it in a new issue. Security problems go privately: see [SECURITY.md](SECURITY.md). Everyone taking part follows the [code of conduct](CODE_OF_CONDUCT.md).

## Postprocessors

If your control is not among the built-in ones, Cut › Postprocessors lets you duplicate one, adjust it and export it as `.json`. If it works on your machine, open an issue with that file and the make and model of the control, so that it can become a built-in one.
