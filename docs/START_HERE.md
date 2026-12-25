# Start here

Every function of the game matches now: all 11,326 of its own and all 1,436 of
Havok. This page gets you from nothing to a copy that you can build and check
yourself, for a project of your own or for your first pull request here. Most
of it is a one-time setup. After that you can work by hand, or paste the prompt
below into an AI coding agent (Claude Code, Codex, Cursor or similar) and
review what it does.

What is left to do here: source that reads better and still matches, the
[whole-game build](RECOMPILING.md#what-is-needed-now), the
[native port](../port/README.md), and [playing the test build](https://github.com/kirklandsig/halo2-decompiled/issues/2316),
which needs none of the setup below. How the last functions were matched is in
the [post-mortem](POSTMORTEM.md).

No decompilation experience is needed. Some C helps.

This is a community project. You'll be working alongside other contributors,
many of them with AI agents of their own, and alongside the maintainer's
automated Claude and Codex lanes. A draft pull request that says what you are
working on keeps everyone out of each other's way, and everyone whose work is merged is credited in the
README's [community list](../README.md#the-community).

## 1. Set up (once)

- [ ] **Your own copy of Halo 2** for the original Xbox, which you are legally
  entitled to use. Extract the executable from your disc image:

  ```
  python tools/xiso_extract.py "Halo 2.iso" orig default.xbe
  ```

  Its SHA-256 must be
  `03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d` (the
  retail disc build). Other builds, such as title updates, won't match.
- [ ] **The development toolchain:** the `xbox` folder of the Xbox SDK (XDK
  5849, whose `bin/vc71/cl.exe` is version 13.10.3077), at `sdk/xbox` or
  pointed to by `XDK_DIR`. The project does not distribute it and can't help
  you obtain it; see the README's [Requirements](../README.md#requirements).
  Analysis, documentation and review don't need it.
- [ ] **Python 3**, then `pip install -r requirements-dev.txt`.
- [ ] **Windows**, Linux with Wine, or macOS on Apple Silicon with Wine.
  See [Build and check](../README.md#build-and-check) for setup. In Git Bash,
  also run `export MSYS_NO_PATHCONV=1`.
- [ ] **Check it works:** run `python tools/check.py`. It builds the whole
  game and takes several minutes. It ends with a line like
  `matched N of M game functions`, and both numbers should equal those in the
  README's [Status](../README.md#status). If they do, you're
  ready. It still exits with code 1, which is normal: one function of a
  library, 0x2cb510, has source here and does not match. It is not part of the
  game's own count.

`orig/`, `sdk/` and `build/` are git-ignored. Never commit anything from them.

## 2. Choose something and say so

Every function matches, so there is nothing left to claim. What is open is
below: cleaner source, the whole-game build and the port.

1. Look through the [open pull
   requests](https://github.com/kirklandsig/halo2-decompiled/pulls), so that
   you don't start on a file someone is changing.
2. Open a **draft pull request** that says which files you are taking and what
   you want to do, for example "clean up `src/projectiles.cpp`: named fields in
   place of raw offsets". The maintainer's automated lanes leave those files
   alone. A draft with no new work for five days is closed; its work and credit
   stay.

**Cleaner source.** Some functions match only through a workaround: inline
assembly where C would do, a compiler barrier, a `volatile` or a pragma that
retail's code does not call for. Others read fields by their raw offsets. Taking
such a thing out is a real improvement, as long as every function still matches
in the full check. Read a function's source notes before you start; they record
what earlier attempts measured, and a form already tried is listed there.

**The whole-game build.** Retail's tables, starting values and shared objects
are open work too.
[RECOMPILING.md](RECOMPILING.md#what-is-needed-now) lists what is open and the
rules for that work.

Do you want to rewrite something that another person matched lately? Ask on
their pull request first. If there is no answer within 48 hours, go ahead;
their credit stays.

## 3. Decompile

To work by hand, follow [DECOMPILING.md](DECOMPILING.md). To work with an AI
agent, open it in your clone of the repository and paste this prompt. It was
written for matching functions, and it serves for a clean-up as well: the work
loop is the same, and rule 6 (never lose a match) is then the whole point. Say
in the task line what you want, for example "clean up src/projectiles.cpp:
named fields in place of raw offsets, keep every match". Without a task the
agent looks for one with you first.

```text
You are helping with a matching decompilation of Halo 2 for the original Xbox, in this repository. A function counts as done only when the original compiler turns our C/C++ back into the retail executable's exact bytes; `python tools/check.py` decides that.

My task: none yet.

First read docs/START_HERE.md, README.md (Build and check), CONTRIBUTING.md, PROVENANCE.md and docs/DECOMPILING.md, and follow them.

Setup check. Stop and tell me if any step fails:
1. `orig/default.xbe` exists (or `RETAIL_XBE` points to it) and its SHA-256 is 03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d.
2. `sdk/xbox/bin/vc71/cl.exe` exists (or `XDK_DIR` points to the `xbox` folder).
3. If `build/report.json` exists, move it to an unused backup name. Run `python tools/check.py` with no addresses. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json`. Record its "matched N of M game functions" line, copy `config/functions.csv` to `build/baseline.csv`, and copy the new report to `build/baseline-report.json`.

Finding work, if my task above is "none yet":
1. List the open pull requests with `gh pr list -R kirklandsig/halo2-decompiled`, or ask me to look at them on GitHub, and leave the files they name alone.
2. Look through `src/` for files that read worse than the others: inline assembly or a `volatile` that a source note calls a workaround, a pragma around one function, or many raw offsets such as `*(long *)(x + 0x13c)`. Show me the three best options, small ones first, and say briefly why each is a good start.
3. When I pick one, give me one line that says which files we take and what we do. I'll open a draft pull request with that line, or you open it with `gh pr create --draft` if I ask you to.

Work only on the files my task covers.

Work loop:
1. Find candidates in my task: the functions `python tools/matching/ready.py` lists, and the near misses `python tools/matching/near.py --list` lists. Start with the smallest.
2. For each function, read retail's code with `python tools/disasm.py <va>`. Write or tune the C++ in the right `src/` file, with `// @retail 0x<va>` on the line above it, and stub callees that aren't decompiled yet as docs/DECOMPILING.md describes.
3. After each change, run `python tools/check.py --fast <va> ...` for the function and its matched callers and callees, in one command. It takes seconds, but only the plain check counts: before you keep a change and before you finish a function, run `python tools/check.py <va> ...` for them, and if a `CAVEAT` line appeared, trust the plain check (docs/DECOMPILING.md, "The fast check").
4. If what differs is the registers a call's arguments travel in, or retail's `ret N`, check whether that callee matches yet. Under LTCG an unmatched callee's body decides how its arguments travel, so fix the callee first if it is in my task, and tell me if it isn't (docs/DECOMPILING.md, "Calling conventions under LTCG"). Aligned locals (`__declspec(align)`, `__m128`, `_mm_*` stores) stop a function taking arguments in `ebx`; use them only where retail's prologue aligns its frame too.
5. When a function is down to a few differing instructions and your own edits stop helping, run `python tools/matching/permute.py <va> --fast --anneal --jobs 1 --time-limit 600 --write-only-match`. Then move on; don't spend more than about 20 attempts on one function.
6. Never keep a change that makes a function that matched before stop matching.

Rules:
- Provenance: never use or copy anything from leaked source code, PDBs, linker maps, internal or debug builds, or datasets derived from them: no names, strings, comments or code. Don't look up Halo 2 symbol names online. Name things by what they do, or use the `function_<va>` and `unknown_<va>` placeholders.
- If my task is Havok code (`owner` `third:havok` in config/functions.csv), follow docs/DECOMPILING.md's "Havok" section: every file starts `// @flags /O2 /GL-`, free functions are written `__cdecl`, and never use Havok SDK headers, docs, samples or source.
- Stay inside my task. Outside it, change only declarations, or the arguments at a call site when a fix needs it, and list every such change.
- No false matches: never swap the arguments at a call to a function that doesn't match yet, unless you also change that function's definition and every other call site the same way. The bytes can match while the code passes the wrong values.
- Don't add attributes Bungie's code wouldn't have had.
- Don't steer code generation through globals: don't take a global's address or read it through a `volatile` cast as a trick, don't offset one global's address to reach its neighbours, and don't use `volatile` function pointers as anchors. Prefer a plain-source fix; `volatile` is acceptable only on a local, a parameter or data reached through a pointer, with a comment saying why.
- Never commit anything from `orig/`, `sdk/` or `build/`, or any game or SDK file. Commit with my GitHub no-reply email address.

Finish:
1. Move any existing `build/report.json` to an unused backup name and run the full `python tools/check.py` again. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json` before comparing it.
2. Compare `config/functions.csv` with `build/baseline.csv`. List every function that went from `matched` to anything else (there must be none) and every new match.
   Immediately after the unfiltered full check, run `python tools/check.py --compare-reports build/baseline-report.json build/report.json --exit-on-loss` for the per-address changes.
3. Write a summary for my pull request: what matches, what is near, and every change outside my task.
```

Read what the agent did before you push. A function's bytes matching is
checked automatically, but whether the code reads like the original, and
follows the provenance rules, is up to you.

The comparison reads two saved reports offline. With `--exit-on-loss`, exit 1
means a previously matched address differs or disappeared, even if another
address gained a match. Exit 0 means comparison succeeded (and, with the
flag, there were no losses). Invalid arguments or input give exit 2.
`ours` and `size` are compiled and retail lengths in bytes. `null` is a
saved value, `unrecorded` means the report omitted a field, and `absent`
means the address has no row in that snapshot.

A failed or interrupted full check can leave an older `build/report.json`
in place. Moving the old file aside lets you verify that this invocation
created the report. Its final `address targets in ...` summary confirms
the checker reached the end of the comparison and wrote the file. A
completed full check can exit 1 when it finds a difference.

Save both snapshots immediately after those unfiltered full checks. An addressed
check merges rows into an existing report or creates a report with just the
requested addresses. The file records neither coverage nor run identity, so
a partial or mixed-age snapshot can look complete. A reduced-image report
(`report-fast.json`) carries caveats and is rejected. Target counts describe
individual rows. For whole-run verification and demotion totals, keep the
full check's stdout. The report omits the list of byte-equal functions
demoted for a differing address field.

## 4. Open the pull request

- Push your branch and mark the draft pull request ready.
- Fill in the template's provenance checklist, and say what matched, what is
  near, and any change outside your claim.
- Commit with your GitHub no-reply email address
  (`<id>+<username>@users.noreply.github.com`).
- You don't need to commit `config/functions.csv`; it is regenerated when your
  pull request is merged.

We check every pull request against the current `main` and merge it with a
merge commit, so your authorship stays in the history. Questions are welcome
as issues.
