# Contributing

Thank you for wanting to improve Nestalis. It is free software (MIT licence): what you contribute is published under that same licence.

*Se aceptan incidencias y cambios en español, alemán, francés o chino: no hace falta escribir en inglés para contribuir.*

## Building

```
cmake -B build -S .                 # Release by default
cmake --build build -j
build/tests/nestalis_tests          # engine tests (including robustness with damaged files)
```

The interface needs Qt 5.15 or Qt 6 (Widgets and Network). If CMake does not find Qt it builds the rest and says so; tell it where Qt is with `-DCMAKE_PREFIX_PATH=…`. The details for Linux and Windows are in the README («Download and build»).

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
| `MAKE_EXAMPLES=<folder>` | Writes the example files of the program (`apps/gui/examples/`) again, in English. |

By default the checks run the interface in Spanish: many of them compare the texts the user sees, and running in a translation also proves that the translation table is complete. Every new feature should bring its check, there or in `tests/`.

## Style

- Formatting: `_clang-format` at the root (`clang-format -i file.cpp`).
- Code, comments and the texts of the interface are written in English. Texts the user sees go inside `T ("…")` (or `I18n::text`) so that they can be translated.
- Interface texts are written for people who work in the workshop: clear, without programmers' jargon, saying what happens and what to do.
- A damaged file or an absurd value must never close the program: say so and carry on. The tests in `tests/test_robustness.cpp` feed damaged files to the readers; if you add a format, add its case.
- Keys of the project files (`.nestalis`), the job log and the stock are kept as they are (some are Spanish words), so that files saved by any version still open.

## Translations

They are in `apps/gui/i18n/translations.tsv`: one row per text and one column per language (`en es de fr zh`), separated by tabs. Column `en` is the text as written in the code. To correct a translation, edit its cell; an empty cell leaves the English text. To add a language: a new column with its code and a line in `I18n::languages ()` (`apps/gui/I18n.cpp`). Reviews by people who work in the trade in each language are very welcome.

After adding or changing texts in the code, run the checks with `CHECK_LANGUAGE=es` (and the other languages) to see which rows are missing.

## Postprocessors

If your control is not among the built-in ones, Cut › Postprocessors lets you duplicate one, adjust it and export it as `.json`. If it works on your machine, open an issue with that file and the make and model of the control, so that it can become a built-in one.
