# Contributing to the Halo 2 decompilation

We preserve the game as it shipped. Clearer source and fixes that make the
port behave like the original are welcome. New features belong in a fork.
Every game and physics library function must still [match the original](docs/DECOMPILING.md#what-a-match-means).

Read [LEGAL.md](LEGAL.md) and [PROVENANCE.md](PROVENANCE.md) before contributing.
For a first task or a prompt for a coding agent, see [Start here](docs/START_HERE.md).

## Contribution provenance

Contributions must be your own work, or work you have permission to
contribute. They must **not** contain, or copy into the repository, code,
symbols, names, strings, comments or other material from:

- leaked Halo or Halo 2 source code;
- leaked Microsoft, Bungie or 343 Industries source code;
- leaked PDB files or leaked linker maps, or symbol data derived from them
  (including names propagated from them by third-party datasets);
- internal or unreleased builds, or the symbols and strings inside them;
- confidential or internal documentation;
- material obtained in breach of a non-disclosure agreement;
- stolen development material;
- proprietary SDK/XDK files;
- the SDK of the physics library: its headers, documentation, samples or
  source, including versions that were once free to download. The project's
  own code for that library is written from the retail executable, and must
  not contain or copy anything from its SDK.

Sources that are acceptable, where appropriate:

- analysis of a retail executable you are lawfully entitled to use;
- disassembly and decompilation you performed yourself;
- the game's observable behaviour and runtime testing;
- publicly released documentation;
- source material its authors published under a licence compatible with
  GPL-3.0-or-later;
- independently developed tools and research, credited.

[Naming and readability](docs/DECOMPILING.md#naming-and-readability) explains how
to choose a name and rename a function throughout the source.
[Reading the source](docs/READING_THE_SOURCE.md) shows how to look up an old name or path.
If an important lead came from an external source, say which one in your pull request.
This is the repository's contribution policy, not legal advice. You are responsible
for complying with the law that applies to you.

## What you need

Use Git and Python 3. The [pull request tests](.github/workflows/python-tests.yml)
use Python 3.12 on Linux. You can run them without game files.
For the port's C and C++ builds, see [the tools](port/docs/building.md#the-tools).

Only the [comparison with the original](#checking-against-the-original)
needs your own lawful copy of the original Xbox game and the original compiler.
[Build and check](README.md#build-and-check) covers setup on Windows, Linux
and Apple Silicon Macs. Without the compiler, follow [Working](#working).

## Say what you are working on

1. Check the [open pull requests](https://github.com/kirklandsig/halo2-decompiled/pulls)
   for your files. Before rewriting a recent match, ask on its pull request.
   If nobody answers within 48 hours, go ahead. The original credit stays.
2. Fork the repository on GitHub. Clone **your fork**. Replace `YOUR-LOGIN`
   with your GitHub login and `fix-loop-report` with a short branch name.
   If you already have a clone of your fork, start from an up-to-date
   `main` and run just the last command.

   ```sh
   git clone https://github.com/YOUR-LOGIN/halo2-decompiled.git
   cd halo2-decompiled
   git switch -c fix-loop-report
   ```

3. Copy the no-reply address from your GitHub email settings. Use it in
   place of `YOUR-NOREPLY-EMAIL` in `git config --local user.email YOUR-NOREPLY-EMAIL`.
   Our publishing checks reject commits with other addresses.
4. Follow [Working](#working) before editing. [Push a small first change](#pull-requests)
   and open a **draft pull request** against this project's `main` early.
   Name the files you plan to change and what you want to do. The maintainer's
   automated agents then leave those files alone. A draft with no new work
   for five days is closed. Its work and credit stay.

For ideas, see the [first-reading list](docs/tracker/open_files.tsv),
[whole-game build](docs/RECOMPILING.md#what-is-needed-now) or
[port](port/README.md#how-to-help). Nearly all files on that list are finished,
so check that a reported problem still exists.

## Working

First [make a branch in your fork](#say-what-you-are-working-on).
Check the table below **before editing**. Some changes need a build to
compare against.

Run commands from the repository root. Use `python3` if that is the name
of Python 3 on your system. On Windows set `$env:PYTHONUTF8 = "1"` in
PowerShell or `export PYTHONUTF8=1` in Git Bash first.
Ubuntu and Debian want a separate Python environment: install `python3-venv`
and run `python3 -m venv build/venv`. Elsewhere `python -m venv build/venv`
makes one if you want it.
Activate it with `source build/venv/bin/activate` on Linux or macOS,
`source build/venv/Scripts/activate` in Git Bash or
`.\build\venv\Scripts\Activate.ps1` in Windows PowerShell.

Install the requirements once. While editing, use the table below to pick
a first check. Run the full Python suite after your change.

```sh
python -m pip install -r requirements-dev.txt
python -m pytest -q -rs
```

[GitHub runs these commands](.github/workflows/python-tests.yml) on pull
requests to `main` and pushes to `main`. Pytest collects [tests/](tests/README.md)
as set in [pytest.ini](pytest.ini). Allow about a minute for pytest on Linux
without game files. The GitHub job has a ten-minute limit. Read the skip reasons
printed by `-rs`. GitHub checks tools, port scripts, source files and guide
links. It skips cases that need the original game, the original compiler or
Python's `unicorn` package. It does no byte comparison and runs neither the
port build nor its folder suites.

| What you changed | What to check |
| --- | --- |
| Comments alone | Check the wording against the code and its callers. For a game function write above the unchanged `@retail` line. Pytest cannot tell whether the comment is true. No build needed. |
| Documentation | `python -m pytest -q tests/test_links.py` checks [local paths and Markdown headings](tests/test_links.py) in a few seconds. Open external links yourself. Check `git status` for untracked targets that pass locally but will be missing on GitHub. |
| A tool or its messages | Run the [tests for that tool](tools/README.md#testing-a-tool). For example, `python -m pytest -q tests/test_disasm.py` takes a few seconds. Check that a case reads the words you changed. |
| Code in `port/`, even with a comment fix | Read the [port rules](port/README.md#how-to-help) and your folder's README. Follow [First steps for work](port/README.md#first-steps-for-work) before and after editing. Skip the clone step. Try [one test](port/README.md#which-port-test-to-run-first) between edits. |
| Code in `src/` or `include/`, including a [rename](docs/DECOMPILING.md#naming-and-readability) | With the original compiler, [check against the original](#checking-against-the-original) starting **before** the edit. Without it, use the steps below. |

For port code, run `python3 port/link/same_objects_test.py` before committing.
Add `--game-too` if both [builds](port/link/docs/checks.md#a-change-that-must-change-nothing)
should stay unchanged. A port fix can give `0 files recompiled` because this
checks the game's objects. Run the folder test even then.

**Without the original compiler**, run pytest for a game code change.
It checks source conventions. To try an expression on specific inputs,
[test the function](tests/README.md#test-a-game-function-without-game-files).
On x86-64 Linux with the [port tools](port/docs/building.md#the-tools),
you can also check a cleanup before committing.

```sh
python3 port/compat/same_code.py HEAD
```

This [port check](port/compat/same_code.py) compares the optimized code of
affected game files with the last commit. It follows [recorded renames](docs/RENAMES.tsv).
If you already committed, replace `HEAD` with the commit before your first change.
It ignores comment changes when choosing files. Check how many it compared.
For one small file, adding `--files src/base/string_length_limited.cpp` took
about five seconds on one Linux PC. Omit `--files` to include other affected files.
Look for `0 differ, 0 in one only` on the final `same code:` line.
The earlier lines include deliberate differences. Investigate differences
in the final comparison and explain any that remain.

Only the [original comparison](#checking-against-the-original) can prove a
match. Say which checks you ran and ask for that comparison in your draft.
The maintainers check every change against current `main` before merging.

### Checking against the original

1. Before editing, run `python tools/check.py`. The full check in
   [Build and check](README.md#build-and-check) counts. It currently exits 1
   because a separate library function differs. Look for the final
   `address targets in` summary and check all three match counts against
   [Status](README.md#status). Copy the fresh `build/report.json` to
   `build/baseline-report.json`. Keep that copy until the final comparison.
2. After editing, run `python tools/check.py` followed by the hex addresses
   from the `// @retail` lines of changed functions, their callers and their
   callees. Each should still match. You can try the [fast check](docs/DECOMPILING.md#the-fast-check)
   first. Confirm with the plain check.
3. Before pushing, run `python tools/check.py` without addresses again.
   Check the final summary and compare only fresh reports from full checks.

   ```sh
   python tools/check.py --compare-reports build/baseline-report.json build/report.json --exit-on-loss
   ```

   Expect `Lost matches: 0` and exit 0. Exit 1 means a match was lost.

## Pull requests

Stage just your changes. Leave out game files and build products.
Maintainers update `config/functions.csv` at merge time.
Replace the file and message in this example with your own.

```sh
git add port/link/loops.py
git diff --cached
git commit -m "Port: Count a loop that reads a flag on each pass as a wait"
git push -u origin HEAD
```

On GitHub compare your branch with this project's `main`. Choose **Create
draft pull request**. Fill in the [template](.github/pull_request_template.md),
including the provenance checklist. Explain the fault, how to see it and
what changed. List commands, results, checks you could not run and any
edits outside the files named in the draft. Push later commits to the same
branch and mark the draft ready for review when done.

At every merge we [check names](PROVENANCE.md#known-issues-under-review), including
those in comments and documents. If a name you chose from the code is
flagged, we'll ask for another. To have a maintainer rename it for you,
say so and turn on "Allow edits by maintainers". We use a merge commit
so your authorship stays in the history.

## Licence

By contributing you agree that your contribution is licensed under the GNU
General Public License, version 3 or (at your option) any later version
(GPL-3.0-or-later), like the rest of the repository, with two additional
permissions under section 7: for the [Xbox Development Kit's
libraries](README.md#additional-permission-for-the-xbox-development-kit) and for
the libraries of [other development
kits](README.md#additional-permission-for-other-development-kits) (see also
[LICENSE](LICENSE)). Contributions merged before the change on 2026-10-27 were
made under CC0 1.0. Those merged from then until 2026-12-31 have the second
permission only if their author agreed to it in
[#2591](https://github.com/kirklandsig/halo2-decompiled/issues/2591).
The GPL covers only material you have the right to license. It does not cover
Halo 2's code, content or trademarks, which belong to their owners (see
[LEGAL.md](LEGAL.md#licence-scope)).
