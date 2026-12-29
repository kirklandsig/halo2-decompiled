# Contributing to the Halo 2 decompilation

Thanks for helping. This is a matching decompilation: a function is done
when the original compiler turns our source back into the retail XBE's exact
bytes, and `tools/check.py` decides that automatically. Every function of the
game and of the physics library is done, so a change to the source has to keep
every match. The repository preserves the original game: new features belong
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

Name things by what they do. If you don't know a function's purpose yet, use
the `function_<address>` placeholder form. (On 2026-12-24 nearly every function,
file and type that still had such a name got a real one:
[docs/RENAMES.tsv](docs/RENAMES.tsv) lists the old and the new names, and
[docs/READING_THE_SOURCE.md](docs/READING_THE_SOURCE.md) says how to find your way.) If an
important lead came from an external source, say which one in your pull
request. This is the repository's contribution policy, not legal advice; you
are responsible for complying with the law that applies to you.

## What you need

- **Your own copy of Halo 2** for the original Xbox (the retail disc build;
  the README lists its SHA-256), which you are legally entitled to use.
  Extract `default.xbe` with `tools/xiso_extract.py`. Never commit it, or
  any other game file.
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

Every function matches, so there are no address ranges left to claim. Two
people can still change the same file without knowing of each other:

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

Good things to take: a file from [the list of open
files](docs/tracker/open_files.tsv), which says what stopped its last reader,
a part of the
[whole-game build](docs/RECOMPILING.md#what-is-needed-now), or the
[port](port/README.md). In a fork with functions of its own that don't match
yet, `python tools/matching/ready.py` lists those whose callees are done.

## Working

- Follow [docs/DECOMPILING.md](docs/DECOMPILING.md): the `// @retail 0x...`
  markers, per-file `// @flags`, stubs for callees that aren't decompiled
  yet, and the known compiler idioms.
- Run `python tools/check.py <va> ...` for your functions and a full
  `python tools/check.py` before you push. A function that matched before
  must still match.
- Near-misses are fine to commit with their markers; the checker re-tests
  them on every build, and they often match once their callers or callees
  land. `python tools/matching/near.py` counts those near-misses from the csv, with no XBE.
- If a near miss gets a call's argument registers wrong, the callee probably
  doesn't match yet (see
  [Calling conventions under LTCG](docs/DECOMPILING.md#calling-conventions-under-ltcg)).
  If someone else is working on that callee, say so in your pull request, and
  we'll sort it out with them.
- You don't need to commit `config/functions.csv`; we regenerate its
  statuses when we merge.

## Pull requests

- Commit with your GitHub no-reply email address
  (`<id>+<username>@users.noreply.github.com`). Our publishing checks reject
  other addresses.
- Fill in the pull request template's provenance checklist.
- Say in the description what matched and what is near, and list any change
  outside your own files (shared headers, stubs, other files' flags).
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
