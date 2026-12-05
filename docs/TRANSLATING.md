# Translating Nestalis

Nestalis speaks English, Spanish, German, French and Chinese. Any other language can be added
**without programming and without building the program**.

## In the program

1. **View › Language › Translate Nestalis…** shows how far each language goes.
2. Type the language's code (`it`, `pt`, `pl`, `pt_BR`…) and its name in itself (`Italiano`), and
   press **Create the file to translate**. Nestalis writes `it.tsv` in its translations folder and
   opens the folder:
   - Windows: `%APPDATA%\Nestalis\Nestalis\translations`
   - Linux: `~/.local/share/Nestalis/Nestalis/translations`
3. Open the file in a spreadsheet (LibreOffice Calc: *Text CSV*, separated by **tab**, character set
   **UTF-8**) or in a text editor. Fill the **second column**; leave a cell empty to keep the English.
4. Save it the same way (tab separated, UTF-8), choose the language in **View › Language** and
   restart Nestalis. Untranslated texts show in English, so you can try it at any time.

The file can also complete or correct a language the program has: its cells take the place of the
built-in ones (create the file for `es`, fix what you want, and only those texts change).

## Rules of the table

- Keep `%1`, `%2`… : they become numbers and names. Their order may change in your language.
- Keep the `&` that marks the keyboard shortcut (`&File` → `&Archivo`); choose a letter of your word.
- `\n` is a new line. Keep spaces at the start or end of a cell when the English has them (units: ` mm`).
- Write for people in the workshop: the words of the trade in your language, short and clear.

Check your file with:

```
python3 tools/i18n_check.py it.tsv
```

It counts what is translated and points out lost placeholders (`%1`) or shortcut marks (`&`).

## Sending it

Open an issue with the *A translation* form and attach the file (zipped), or open a pull request that
adds its column to `apps/gui/i18n/translations.tsv` and a line to `I18n::languages ()` in
`apps/gui/I18n.cpp`. Reviews by people who work in the trade are very welcome too.

---

*Para traducir Nestalis a otro idioma no hace falta programar: Ver › Idioma › Traducir Nestalis…
crea el fichero; rellena su segunda columna y envíalo al proyecto.*
