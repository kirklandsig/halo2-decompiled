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
automated Claude and Codex lanes. The claims issue in step 2 keeps everyone
out of each other's way, and everyone whose work is merged is credited in the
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

## 2. Claim some work

Several people and automated lanes work at once, so everyone works on their
own part of the game.

The pinned
[Active claims](https://github.com/kirklandsig/halo2-decompiled/issues/9)
issue lists who has what. The maintainers' automated lanes cover the whole
game, but **they make way for you**. You may claim one source file, or an
address range of up to 0x2000 bytes, anywhere except a range another person
holds (an `@user` row on that issue), and the lanes will leave it alone.

1. Save the claims issue and list open work:

   ```
   gh issue view 9 -R kirklandsig/halo2-decompiled --json body -q .body > build/claims.md
   python tools/matching/open_work.py --claims build/claims.md
   ```

   Without the GitHub CLI, copy the issue's text from the web page into
   `build/claims.md` instead. The tool lists source files whose functions
   don't all match. In this repository none is left, so what you claim is a
   file to clean up or a part of the whole-game build (see below); in a fork
   with functions of its own, the tool finds the next one.
2. Check the [open pull requests](https://github.com/kirklandsig/halo2-decompiled/pulls)
   too, in case someone claimed something a moment ago.
3. Open a **draft pull request** that says what you are taking. The tool
   prints the line to use, for example
   "Retail range claimed: `0x224240`-`0x224da0` (src/unknown_224240.cpp)".
   That is your claim; the maintainers add it to the issue. A claim stays
   held while it shows work: a pushed change that still matches, within 48
   hours of the claim, and again within every 48 hours after that. Otherwise it
   lapses and is open to everyone. Each person holds at most two claims at
   a time; finish or release one to take another. A draft pull request
   with no new work for five days is closed, and its work and credit stay.

**Cleaner source.** Some functions match only through a workaround: inline
assembly where C would do, a compiler barrier, a `volatile` or a pragma that
retail's code does not call for. Others read fields by their raw offsets. Taking
such a thing out is a real improvement, as long as every function still matches
in the full check. Read a function's source notes before you start; they record
what earlier attempts measured, and a form already tried is listed there.

**The whole-game build.** Retail's tables, starting values and shared objects
are open work too, and they are claimed the same way.
[RECOMPILING.md](RECOMPILING.md#what-is-needed-now) lists what is open and the
rules for that work.

Want to improve code someone else wrote and already merged? Ask its author
first, on the claims issue or their pull request. If they haven't answered
within 48 hours, you may go ahead; their work and credit stay. Functions in
it that don't match yet open to everyone after 48 hours without a pushed
match or score gain.

## 3. Decompile

To work by hand, follow [DECOMPILING.md](DECOMPILING.md). To work with an AI
agent, open it in your clone of the repository and paste this prompt. It was
written for matching functions, and it serves for a clean-up as well: the work
loop is the same, and rule 6 (never lose a match) is then the whole point. Say
in the claim line what you want cleaned up, for example "clean up
src/unknown_224240.cpp: remove its workarounds, keep every match". Without a
claim the agent looks for open work with you first.

```text
You are helping with a matching decompilation of Halo 2 for the original Xbox, in this repository. A function counts as done only when the original compiler turns our C/C++ back into the retail executable's exact bytes; `python tools/check.py` decides that.

My claim: none yet.

First read docs/START_HERE.md, README.md (Build and check), CONTRIBUTING.md, PROVENANCE.md and docs/DECOMPILING.md, and follow them.

Setup check. Stop and tell me if any step fails:
1. `orig/default.xbe` exists (or `RETAIL_XBE` points to it) and its SHA-256 is 03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d.
2. `sdk/xbox/bin/vc71/cl.exe` exists (or `XDK_DIR` points to the `xbox` folder).
3. If `build/report.json` exists, move it to an unused backup name. Run `python tools/check.py` with no addresses. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json`. Record its "matched N of M game functions" line, copy `config/functions.csv` to `build/baseline.csv`, and copy the new report to `build/baseline-report.json`.

Finding work, if my claim above is "none yet":
1. Save issue #9 with `gh issue view 9 -R kirklandsig/halo2-decompiled --json body -q .body > build/claims.md`. If the GitHub CLI isn't available, ask me to paste the issue's text into that file.
2. Run `python tools/matching/open_work.py --claims build/claims.md` and show me the three best options: a small source file with few bytes left, or a few functions nobody has written yet. Say briefly why each is a good start.
3. When I pick one, give me the claim line the tool prints for it. I'll open a draft pull request with that line, or you open it with `gh pr create --draft` if I ask you to. Don't start until the claim is up.

Work only on the functions my claim covers.

Work loop:
1. Find candidates in my claim: the functions `python tools/matching/ready.py` lists, and the near misses `python tools/matching/near.py --list` lists. Start with the smallest.
2. For each function, read retail's code with `python tools/disasm.py <va>`. Write or tune the C++ in the right `src/` file, with `// @retail 0x<va>` on the line above it, and stub callees that aren't decompiled yet as docs/DECOMPILING.md describes.
3. After each change, run `python tools/check.py --fast <va> ...` for the function and its matched callers and callees, in one command. It takes seconds, but only the plain check counts: before you keep a change and before you finish a function, run `python tools/check.py <va> ...` for them, and if a `CAVEAT` line appeared, trust the plain check (docs/DECOMPILING.md, "The fast check").
4. If what differs is the registers a call's arguments travel in, or retail's `ret N`, check whether that callee matches yet. Under LTCG an unmatched callee's body decides how its arguments travel, so fix the callee first if it is in my claim, and tell me if it isn't (docs/DECOMPILING.md, "Calling conventions under LTCG"). Aligned locals (`__declspec(align)`, `__m128`, `_mm_*` stores) stop a function taking arguments in `ebx`; use them only where retail's prologue aligns its frame too.
5. When a function is down to a few differing instructions and your own edits stop helping, run `python tools/matching/permute.py <va> --fast --anneal --jobs 1 --time-limit 600 --write-only-match`. Then move on; don't spend more than about 20 attempts on one function.
6. Never keep a change that makes a function that matched before stop matching.

Rules:
- Provenance: never use or copy anything from leaked source code, PDBs, linker maps, internal or debug builds, or datasets derived from them: no names, strings, comments or code. Don't look up Halo 2 symbol names online. Name things by what they do, or use the `function_<va>` and `unknown_<va>` placeholders.
- If my claim is Havok code (`owner` `third:havok` in config/functions.csv), follow docs/DECOMPILING.md's "Havok" section: every file starts `// @flags /O2 /GL-`, free functions are written `__cdecl`, and never use Havok SDK headers, docs, samples or source.
- Stay inside my claim. Outside it, change only declarations, or the arguments at a call site when a fix needs it, and list every such change.
- No false matches: never swap the arguments at a call to a function that doesn't match yet, unless you also change that function's definition and every other call site the same way. The bytes can match while the code passes the wrong values.
- Don't add attributes Bungie's code wouldn't have had.
- Don't steer code generation through globals: don't take a global's address or read it through a `volatile` cast as a trick, don't offset one global's address to reach its neighbours, and don't use `volatile` function pointers as anchors. Prefer a plain-source fix; `volatile` is acceptable only on a local, a parameter or data reached through a pointer, with a comment saying why.
- Never commit anything from `orig/`, `sdk/` or `build/`, or any game or SDK file. Commit with my GitHub no-reply email address.

Finish:
1. Move any existing `build/report.json` to an unused backup name and run the full `python tools/check.py` again. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json` before comparing it.
2. Compare `config/functions.csv` with `build/baseline.csv`. List every function that went from `matched` to anything else (there must be none) and every new match.
   Immediately after the unfiltered full check, run `python tools/check.py --compare-reports build/baseline-report.json build/report.json --exit-on-loss` for the per-address changes.
3. Write a summary for my pull request: what matches, what is near, and every change outside my claim.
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
