# Reading a machine's manual (with a local AI)

*Cut › Postprocessors… › Read a manual…* opens the programming manual of a machine's control (a PDF, or text) and finds what it says about how programs must be written: how comments start, the dwell code and its unit, millimetres, how arc centres are given, how far line numbers go, the codes that switch the torch or the beam on and off, the marker, the kerf compensation, the end of the program, the stop between sheets, the program number and the file extension. Each finding is shown **with its page and the words of the manual**, to check before ticking it, and the ticked findings make a postprocessor of your own, which is then checked against the cutting plan like any other (see [POSTPROCESSORS.md](POSTPROCESSORS.md)).

It is the fourth way to reach a machine, after *Find my machine*, *Learn from a program* and *Duplicate*. A program the machine already runs remains the surest source; the manual is for when there is none, or to fill in what a program does not show (the base can be a program: *Start from › From a program of the machine…*).

## Two readers

1. **Rules**, always: patterns that manuals write the same way in English, Spanish, German, French and Chinese — `G04 K50 ; dwell of 50 hundredths`, a table row `M07  Cutting device on`, "the comment begins with a semicolon", the name of the control. Instant, no model needed, but they miss what is said in sentences of their own.
2. **An AI model** on this computer, if one is chosen: one short question per setting, asked on the few passages of the manual that speak of it (four passages of about 900 characters, found by keywords in five languages). The answer is forced by a grammar into the form `{"quote": "…", "page": n, "value": …}`, with no randomness (the same manual gives the same answers).

**The model may only point at what the manual says, never make it up.** An answer counts only if:

- its quote is in the manual, word for word (spaces, case, hyphenation and line breaks aside), on that page or another;
- its value has the form the setting needs (`M07`, `G04 K{cs}`, one of the allowed choices…);
- for a code, the code is in the quote; for a dwell, `4` is in it (G04/G4); for line numbers and the extension, the value is in it.

Answers that fail are left out and counted ("Answers of the model left out: 2"). When the rules and the model agree, the finding is surer. The engine is `nestalis::ManualAssistant` (`include/nestalis/ManualAssistant.hpp`), tested in `tests/test_manual_assistant.cpp` with a model that invents quotes and gives wrong codes.

## Privacy

The model runs **on this computer** ([llama.cpp](https://github.com/ggml-org/llama.cpp), on the processor). The manual never leaves it, and once a model is downloaded nothing needs the Internet. The only network use is the download of the model you choose, from Hugging Face, when you press *Download*.

## The models

*Read a manual › AI models…* shows them, each with what it is good at, its size, the memory it needs and its licence; download, use, remove. All are open-weight models with licences that allow free use, in GGUF form, 4-bit (`Q4_K_M`):

| Model | Maker | Licence | Download | Memory | Good for |
|---|---|---|---|---|---|
| **Qwen3.5 4B** (recommended) | Alibaba (Qwen) | Apache 2.0 | 2.8 GB | ~4.5 GB | The best balance: many languages, keeps to the form of the answers. Computers with 8 GB. |
| Qwen3.5 2B | Alibaba (Qwen) | Apache 2.0 | 1.3 GB | ~2.5 GB | Light and twice as fast, for workshop computers with little memory; misses more. |
| Phi-4-mini 3.8B | Microsoft | MIT | 2.5 GB | ~4 GB | Careful, best with manuals in English. |
| SmolLM3 3B | Hugging Face | Apache 2.0 | 1.9 GB | ~3.5 GB | Fully open (data and recipe published); six European languages. |
| Gemma 4 E4B | Google | Apache 2.0 | 5.4 GB | ~7 GB | Strong in many languages; computers with 16 GB. |
| Qwen3.5 9B | Alibaba (Qwen) | Apache 2.0 | 5.7 GB | ~8 GB | The most accurate and the slowest; 16 GB, long or difficult manuals. |

The list is `apps/gui/ai/models.json`: to add one, give its direct download address (`…/resolve/main/<file>.gguf`), its page, size, memory, licence and a short description (translated in `apps/gui/i18n/translations.tsv`).

Downloads go to the models folder (*AI models › Open the models folder*):

- Windows: `%APPDATA%\Nestalis\Nestalis\models`
- Linux: `~/.local/share/Nestalis/Nestalis/models`

A download that is cut is kept as `<file>.part` and taken up where it stopped. When the download is done, the file is checked to be a GGUF model.

**Downloading by hand.** If the download does not work (a firewall, a proxy that needs a password, no OpenSSL on Linux), open the model's page (*Model page*), download the `Q4_K_M` file with a web browser and either put it in the models folder or use *Add a model file…*, which leaves it where it is. Any instruction model in GGUF form can be used this way.

**A server instead.** If you already run [Ollama](https://ollama.com), [LM Studio](https://lmstudio.ai) or `llama-server` (on this computer, or a bigger one with a graphics card on the network), write its address (Ollama `http://localhost:11434`, LM Studio `http://localhost:1234`), press *Connect*, choose the model and *Use this one*. Nestalis speaks the OpenAI API (`/v1/chat/completions`), sends the grammar (llama-server) and a JSON schema (Ollama, LM Studio), with temperature 0.

**Rules only.** Without a model, the rules read the manual alone.

## How fast

On the processor of an ordinary computer of recent years, a 4B model should read roughly 30–100 tokens a second and write 5–15 (a token is about three quarters of a word). A manual takes 14 questions of about 1 200 tokens each, so a few minutes — between two and ten — with a 4B model, about half with the 2B one, more with the 9B. These are estimates, not measurements: the window shows the question and the actual speed, and *Stop* keeps what was found until then.

## What it needs

- A 64-bit processor with **AVX2** (Intel from 2013, AMD from 2015). On an older one, the window says so and a server can be used instead.
- Memory: see the table; the window warns when a model is too big for the computer.
- A manual **with text**. Scanned manuals (pictures of pages) have none: a PDF reader with text recognition (OCR) can make one. Protected PDFs that open without a password — most protected manuals: they only forbid copying or printing — are read as they are (RC4 40–128 bits, AES-128 and AES-256). One that needs a password to open must be opened with it in a PDF reader and printed to a new PDF.

## Limits

- The model reads only the passages that the keywords find. A setting described in an unusual way, or only in a drawing or a table split across pages, may be missed; it is then taken from the base postprocessor, and the window lists what was not found.
- A finding is a proposal: check its page. The first program of a new postprocessor should be tried on scrap.
- The accuracy of each model on real manuals has not been measured yet; reports are welcome (*Help › Report a problem*, or an issue with the *A machine or a control* form).

## The PDF reader

`apps/gui/ManualText.cpp` reads PDFs without other programs: compressed streams (Flate, ASCII85, ASCIIHex, PNG predictors), object streams and cross-reference streams, the page tree with inherited resources, fonts with ToUnicode maps (any language), simple fonts with WinAnsi, MacRoman or Standard encodings and their differences, glyph widths (for spaces and line breaks), two-byte fonts, form XObjects and inline images; ligatures are read as their letters; protected PDFs with no password to open them (the standard security handler, revisions 2 to 6: RC4, AES-128, AES-256 — the AES is written here and checked against PDFs made by qpdf). If a PDF still gives almost no text, the system's `pdftotext` is tried when there is one. Plain text, Markdown and HTML are read too. The test PDFs (including the five protected ones) are made by `tests/data/manuals/make_manuals.py` (reportlab, fpdf2, pikepdf) and by Qt itself in the application checks.

## Building

The local AI is on by default (`-DNESTALIS_AI=ON`): CMake downloads llama.cpp (version `NESTALIS_LLAMA_TAG`, MIT licence) and builds its library statically, for the processor only (no GPU, no network). To use a copy already on disk: `-DNESTALIS_LLAMA_SOURCE=/path/to/llama.cpp`. Without it (`-DNESTALIS_AI=OFF`) the window works with the rules and with a server. On Linux, zlib (`zlib1g-dev`) is needed for the PDF reader; on Windows Qt's own zlib is used.

`tests/data/models/tiny-random.gguf` (160 KB, made by `make_tiny_model.py`) is a llama model with random weights: it knows nothing, but the application checks use it to prove that llama.cpp loads, writes in the chat form, keeps to the grammar and stops when asked.
