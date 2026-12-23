# Versions and releases

Nestalis follows [semantic versioning](https://semver.org/): **MAJOR.MINOR.PATCH**.

| Change | Raises | Example |
|---|---|---|
| A fix, a translation, a small improvement that changes nothing the user relies on | PATCH | 0.2.0 → 0.2.1 |
| A new feature, new options, a new postprocessor | MINOR | 0.2.1 → 0.3.0 |
| Something that breaks projects, files or postprocessors made with an earlier version (avoided while possible) | MAJOR | 0.9.0 → 1.0.0 |

While the major number is 0, a MINOR release may still change things that are not yet settled; the notes say so.

## Every change is a version

Each change that is published raises the version and is written down, so that anyone can tell which version they have and what it brought:

1. Raise the version in the root `CMakeLists.txt` (`project(Nestalis VERSION x.y.z …)`). The program, the Windows file details, the AppImage and *About* take it from there.
2. Add a section at the top of `CHANGELOG.md`:

   ```
   ## 0.3.0

   One line saying what the version is about.

   ### New
   - **Feature** (where it is, shortcut): what it does for the user. Engine: `TheClass`, `theFunction`.

   ### Fixed
   - What was wrong, and in which case.
   ```

   The section is what *Help › What's new* shows after an update (every section since the version the user had), and the text of the GitHub release. Write it for the people who use the program; put the names in the code after "Engine:".
3. Update the documentation where the feature is described (`docs/DOCUMENTATION.md` and `docs/DOCUMENTACION.md`) and any page in `docs/` it touches. The README (`README.md`, `docs/README.es.md`) is a summary: change it only when the overview changes (a new area of work, a new platform).
4. Run the checks of CONTRIBUTING.md (engine tests, `nestalis_gui_checks` in every language, sanitizers).
5. Commit, then tag and push the tag:

   ```
   git tag -a v0.3.0 -m "Nestalis 0.3.0"
   git push origin main v0.3.0
   ```

   The *Release* workflow (`.github/workflows/release.yml`) builds and tests Nestalis on Linux and Windows, builds the web version (`apps/web/build-web.sh` for the classic one, then `apps/webui/build.sh`, which puts it under `clasico/`) and drafts the GitHub release with the AppImage, the Windows zip, `Nestalis-web.zip`, `Nestalis-web.html` and the notes of that version. Check the draft and publish it: publishing puts the web version on GitHub Pages (`.github/workflows/pages.yml`; or upload `Nestalis-web.zip` to your own server, see its `LEEME.txt`).

   The repository variable `NESTALIS_DONATE_URL` (Settings › Secrets and variables › Actions › Variables) is the page of *Help › Support Nestalis*; the same platforms go in `.github/FUNDING.yml` for GitHub's Sponsor button.

Projects (`.nestalis`) and postprocessor files (`.json`) keep their format across versions: newer versions read older files. If a field is added, its default is the old behaviour.
