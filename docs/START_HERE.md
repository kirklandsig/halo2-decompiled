# Start here

For a fork, [build and check the native port](../port/README.md#first-steps-for-work)
on Linux with no Xbox SDK or game files. To compare the source with the
console's own bytes, follow the steps below.

What is left to do here: source that reads better and still matches, the
[whole-game build](RECOMPILING.md#what-is-needed-now), the
[native port](../port/README.md), and [playing the test build](../README.md#play-it),
which needs none of the setup below. How the last functions were matched is in
the [post-mortem](POSTMORTEM.md).

No decompilation experience is needed. Some C helps.

This is a community project. Many contributors use AI agents. The maintainer
also runs Claude and Codex agents in parallel, each on a separate task.
These agents are called lanes. A draft pull request tells everyone which
files you are working on. Everyone whose work is merged gets credit in the
README's [community list](../README.md#the-community).

## 1. Set up (once)

Follow [Build and check](../README.md#build-and-check) from the repository root.
The full check should match all 11,326 game functions and all 1,436 Havok functions.

`orig/`, `sdk/` and `build/` are git-ignored. Never commit anything from them.

## 2. Choose something and say so

All game and Havok functions match. You can still improve the source,
work on the whole-game build or contribute to the port.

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
the original Xbox executable does not call for. Others read fields by their raw
offsets. Remove a workaround or name a field if the full check keeps every
match. First read the comments around the function for any changes others
have tried and how they affected the compiled code.

**The whole-game build.** Retail's tables, starting values and shared objects
are open work too.
[RECOMPILING.md](RECOMPILING.md#what-is-needed-now) lists what is open and the
rules for that work.

Do you want to rewrite something that another person matched lately? Ask on
their pull request first. If there is no answer within 48 hours, go ahead;
their credit stays.

## 3. Improve a function

For work by hand, follow [DECOMPILING.md](DECOMPILING.md). For an AI agent,
paste this prompt in your clone. Replace "none yet" with a task such as
"Name the fields in src/projectiles.cpp and keep every match". Without a task the
agent looks for one with you first.

```text
You are helping with a matching decompilation of Halo 2 for the original Xbox. A function counts as done when `python tools/check.py` reports `matched`. It compares the original compiler's output with the retail executable, checking address fields separately from the other bytes.

My task: none yet.

First read docs/START_HERE.md, README.md (Build and check), CONTRIBUTING.md, PROVENANCE.md and docs/DECOMPILING.md, and follow them.

Setup check. Stop and tell me if any step fails:
1. `orig/default.xbe` exists (or `RETAIL_XBE` points to it) and its SHA-256 is 03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d.
2. `sdk/xbox/bin/vc71/CL.Exe` exists (or `XDK_DIR` points to the `xbox` folder).
3. If `build/report.json` exists, move it to an unused backup name. Run `python tools/check.py` with no addresses. Expect exit 1 because library function 0x2cb510 differs.
4. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json`. Record the `matched` lines for both game and Havok functions.
5. Copy `config/functions.csv` to `build/baseline.csv` and the new report to `build/baseline-report.json`.

Finding work, if my task above is "none yet":
1. List the open pull requests with `gh pr list -R kirklandsig/halo2-decompiled`, or ask me to look at them on GitHub, and leave the files they name alone.
2. Look through `src/` for files that read worse than the others: inline assembly or a `volatile` that a source note calls a workaround, a pragma around one function, or many raw offsets such as `*(long *)(x + 0x13c)`. Show me the three best options, small ones first, and say briefly why each is a good start.
3. When I pick one, give me one line that says which files we take and what we do. I'll open a draft pull request with that line, or you open it with `gh pr create --draft` if I ask you to.


Work loop:
1. List the `@retail` functions in my files. Start with the smallest that fits the task.
2. Read the comments around the function. Run `python tools/disasm.py <va>` with the hexadecimal address from its `// @retail` line. Make one small change and keep that line.
3. After each change, run `python tools/check.py --fast <va> ...` with the addresses of the function and its matched callers and callees in one command. After a header edit or branch switch, run the plain check first.
   Before keeping a change or finishing a function, run `python tools/check.py <va> ...` for the same addresses. Trust the plain check if the results differ or the fast check prints `CAVEAT` (docs/DECOMPILING.md, "The fast check").
4. Undo any change that loses a match.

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

Only compare fresh reports from full checks. An addressed check can mix
old and new rows. [Build and check](../README.md#build-and-check) gives
the command and exit codes.

## 4. Open the pull request

- Commit with your GitHub no-reply email address
  (`<id>+<username>@users.noreply.github.com`).
- Push your branch.
- Fill in the template's provenance checklist. Say what matched, what is
  near and what you changed outside the files named in your draft.
- Mark the draft pull request ready.
- You don't need to commit `config/functions.csv`; it is regenerated when your
  pull request is merged.

We check every pull request against the current `main` and merge it with a
merge commit, so your authorship stays in the history. Questions are welcome
as issues.
