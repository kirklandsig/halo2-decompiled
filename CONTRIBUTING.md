# Contributing to the Halo 2 decompilation

Thanks for helping. This is a matching decompilation. `tools/check.py`
compares the code our compiler produces with the original Xbox executable
(retail). Where the linker fills in an address, the checker compares
[what it points to](docs/DECOMPILING.md#what-a-match-means).
Every function of the game and of the physics library matches. A change to
the source has to keep every match. The repository preserves the original game: new features belong
in a fork, and we are glad to hear about yours.

Please read [LEGAL.md](LEGAL.md) and [PROVENANCE.md](PROVENANCE.md) before
contributing. For a step-by-step start, including a prompt to paste into an AI
coding agent, see [docs/START_HERE.md](docs/START_HERE.md).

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

The list below is for checking against retail. You can
[build and check the native port on Linux](port/README.md#first-steps-for-work)
without the Xbox development kit or game files.

- **Your own copy of Halo 2** for the original Xbox (the retail disc build),
  which you are legally entitled to use. From the repository root, run
  `python tools/xiso_extract.py <image.iso> orig default.xbe` with the path
  to your disc image. Check the SHA-256 it prints for `orig/default.xbe`
  against the one in the README. Never commit it, or any other game file.
- **A development toolchain** for byte-for-byte checking. The project does
  not distribute the Microsoft Xbox SDK/XDK or any proprietary Microsoft
  development tools. You are responsible for ensuring that any tools you use
  are obtained and used lawfully, and the maintainers cannot provide, link
  to, or help with obtaining proprietary SDK/XDK materials. Never commit any
  part of an SDK. Analysis, documentation and review don't need it.
- Python 3 with `pip install -r requirements-dev.txt`. The matching checker
  runs on Windows and under Wine on Linux and Apple Silicon Macs.

The README's [Build and check](README.md#build-and-check) section has the
setup steps.

## Say what you are working on

There are no address ranges left to claim. To avoid working on the same
files as someone else, including the maintainer's automated agents (lanes),
take these steps.

1. Look through the [open pull
   requests](https://github.com/kirklandsig/halo2-decompiled/pulls). Each one
   names the files it changes.
2. Open a **draft pull request** early, with the files you are taking and what
   you want to do in its description. The maintainer's automated lanes then
   leave them alone. A draft with no new work for five days is closed; its work
   and credit stay.
3. Do you want to rewrite something that another person matched lately? Ask on
   their pull request first. If there is no answer within 48 hours, go ahead.
   Their credit stays.

For ideas, see [the list of open files](docs/tracker/open_files.tsv),
the [whole-game build](docs/RECOMPILING.md#what-is-needed-now) or the
[port](port/README.md). If a file has a reader's note, check whether the
problem is still there. For a fork with unwritten functions, see
[how to pick a function](docs/DECOMPILING.md#before-you-start).

## Working

Run the [pull request tests](.github/workflows/python-tests.yml) from the repository root.
**For comments alone, stop after these tests.** You can run them without the Xbox SDK
or retail executable. Tests that need either skip when the required files are missing.

```
python -m pip install -r requirements-dev.txt
python -m pytest -q -rs
```

On Windows set `PYTHONUTF8=1` first. Our files are UTF-8, and older versions of Python
read them in the encoding of the system otherwise.

For port code, follow [First steps for work](port/README.md#first-steps-for-work).
For code in `src/` or `include/`, including a [rename](docs/DECOMPILING.md#naming-and-readability),
also check the compiled bytes against retail.

1. Before editing, run `python tools/check.py` from the repository root.
   Expect [all game and physics library functions](README.md#status) to match. The checker
   exits 1 because a separate library function at `0x2cb510` differs.
   Check for the final `address targets in ...` summary and save a copy of the
   new `build/report.json` as `build/baseline-report.json`.
2. After an edit, run `python tools/check.py <va> ...` with the hex addresses
   from the `// @retail` lines of the functions you changed, their callers
   and their callees. Each should still match. While trying changes you can
   use [the fast check](docs/DECOMPILING.md#the-fast-check), then confirm with the plain check.
3. Before pushing, run `python tools/check.py` without addresses again.
   Once it prints `address targets in ...` and writes a fresh report, run
   `python tools/check.py --compare-reports build/baseline-report.json build/report.json --exit-on-loss`.
   Expect `Lost matches: 0` and exit 0. Exit 1 means a match was lost.
   Compare only fresh reports from full checks.

- You don't need to commit `config/functions.csv`; we regenerate its
  statuses when we merge.

## Pull requests

- Commit with your GitHub no-reply email address
  (`<id>+<username>@users.noreply.github.com`). Our publishing checks reject
  other addresses.
- Fill in the pull request template's provenance checklist.
- Say what you changed and how you checked it. List any changes outside
  the files named in your draft (shared headers, stubs, other files' flags).
- Mark the pull request ready when you want it merged. We check it against
  current `main` and merge it with a merge commit, so your authorship stays
  in the history.
- Every merge also runs the provenance checks described in
  [PROVENANCE.md](PROVENANCE.md). Now and then they flag a name that happens
  to match one the project excludes, even though you chose it from the code.
  We'll ask you to rename it. If you'd rather we did it, say so, and with
  "Allow edits by maintainers" on we push the rename to your branch before
  merging.

## Licence

By contributing you agree that your contribution is licensed under the GNU
General Public License, version 3 or (at your option) any later version
(GPL-3.0-or-later), like the rest of the repository, with the same additional
permission under section 7 for the Xbox Development Kit's libraries (see
[LICENSE](LICENSE) and the
[README](README.md#additional-permission-for-the-xbox-development-kit)).
Contributions merged before the change on 2026-10-27 were made under CC0 1.0.
The GPL covers only material you have the right to license. It does not cover
Halo 2's code, content or trademarks, which belong to their owners (see
[LEGAL.md](LEGAL.md#licence-scope)).
