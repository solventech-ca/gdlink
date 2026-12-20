# Contributing to GDLink

Thank you for helping. GDLink is maintained by Solven Technology Inc.; contributions are welcome under the MIT licence.

## Before you start

- **Bugs:** open an issue with the Godot version, your platform, what you did, what you expected and what happened. A small scene that shows the problem helps most.
- **Bigger changes** (a new brick, a change to how graphs run or are saved): open an issue first so we can agree on the approach before you write code. [Add your first brick](https://gdlink.solventech.ca/guide/developers/adding-a-brick.html) walks through a new brick end to end.
- **Security problems:** do not open an issue. See [SECURITY.md](SECURITY.md).

New to the code? [docs/DESIGN.md](docs/DESIGN.md) explains how the parts fit together and lists the known debt.

## Set up

Follow **Build GDLink from source** in the [README](README.md). You need Godot 4.7.2, godot-cpp 10.0.0-stable, Python with SCons, and a C++ compiler.

## Making a change

1. Fork the repository and create a branch from `main`.
2. Keep the change to **one topic**: one fix, one brick, one refactor. Small pull requests are reviewed faster.
3. Follow the ground rules:
   - The runtime is **C++** (`src/`). The GDScript in `addons/gdlink/` is the editor; do not add game-time logic there.
   - **No network calls.** No file access outside `res://` (read) and `user://` (write). No running other programs.
   - **Check every value read from a scene.** Saved properties can be missing or the wrong type; fall back to the brick's default.
   - **Keep saved graphs working.** Graphs saved by GDLink 2.0 or later must still load and run.
   - Match the style of the surrounding code.
4. Check it loads cleanly (README step 5): no `ERROR` or `SCRIPT ERROR` lines, and run the unit tests (README step 6).
   A fix comes with a test that fails before it and passes after it.
5. If you changed a brick, run an example or a small scene that uses it and describe what you checked.
6. Run the linters. The settings are in the repository (`gdlintrc`, `src/.clang-format`, `src/.clang-tidy`) and the
   tool versions are pinned so you get the same result as the pull request checks:

   ```bash
   pip install gdtoolkit==4.5.0 clang-format==22.1.8 clang-tidy==22.1.8
   gdlint addons/gdlink/editor/bricks/your_file.gd
   python .github/scripts/check_cpp.py format --fix      # formats src/
   cd src                                                # clang-tidy needs a build and a compile database, once:
   python -m SCons platform=linux target=template_debug
   python -m SCons platform=linux target=template_debug compiledb=yes compile_commands.json
   cd ..
   python .github/scripts/check_cpp.py tidy
   ```

   `gdlint` must report no errors; pull requests run it on `addons/gdlink`. The file-length, return-count and
   method-count limits only warn for now: some older files exceed them and are being split up. C++ must be
   formatted and clang-tidy must report nothing; pull requests check both on Linux. If a clang-tidy warning is
   wrong for one line, silence that line with `// NOLINT(check-name): reason`.

## Commits and pull requests

- Write commit messages that say what changed and why, in plain words.
- **Sign off** every commit to confirm you wrote it and can contribute it under the MIT licence ([Developer Certificate of Origin](https://developercertificate.org/)):

  ```bash
  git commit -s -m "Delay listener: restart the count when its state becomes active"
  ```

- Open the pull request against `main` and fill in the template.

## What happens next

1. GitHub Actions checks the change on fresh Linux and Windows machines: it builds GDLink, loads it in Godot, runs
   the examples and the unit tests, and runs the lint. The results show on the pull request.
2. A maintainer reviews the change.
3. Solven runs its demo scenes and release checks on the change.
4. When everything passes, the change is merged and credited to you.

## How GDLink is made

GDLink is written with the help of AI coding assistants under the maintainers' direction; every change is
reviewed and tested before it lands. See [How GDLink is made](README.md#how-gdlink-is-made).

## Code of conduct

Everyone taking part is expected to follow the [Code of Conduct](CODE_OF_CONDUCT.md).
