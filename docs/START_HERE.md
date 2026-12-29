# Start here

This guide is for a first contribution. To work on the port, start with
[First steps for work](../port/README.md#first-steps-for-work). You can build
and check the port on Linux without the Xbox development kit (SDK) or game files.

Follow the steps below to change the game's source and check that it still
compiles to the same bytes as the original Xbox executable (retail).

You can improve the source while keeping its compiled bytes the same,
work on the [whole-game build](RECOMPILING.md#what-is-needed-now) or
the [native port](../port/README.md), or
[play a test build](../README.md#play-it). Playing needs your own game
files but no matching tools. The [post-mortem](POSTMORTEM.md) explains
how the last functions came to match.

No decompilation experience is needed. Some C helps.

This is a community project. Many contributors use AI agents. The maintainer
also runs Claude and Codex agents in parallel, each on a separate task.
These agents are called lanes. A draft pull request tells everyone which
files you are working on. Everyone whose work is merged gets credit in the
README's [community list](../README.md#the-community).

## 1. Set up (once)

Read [What you need](../CONTRIBUTING.md#what-you-need) and the
[contribution rules](../CONTRIBUTING.md#contribution-provenance).
Then follow [Build and check](../README.md#build-and-check) from the repository root.
The full check should match all 11,326 game functions and all 1,436
functions in the physics library. It exits 1 because a separate
library function at `0x2cb510` differs. Check that the run ends with
`address targets in ...` and writes a fresh `build/report.json`.
Exit 1 alone does not tell you whether the check finished.

`orig/`, `sdk/` and `build/` are git-ignored. Never commit anything from them.

## 2. Choose something and say so

The source is in folders by subject. [The map of the folders](../src/README.md) says
where to look, and [Reading the source](READING_THE_SOURCE.md) how to find a file or a function.

1. Look through the [open pull
   requests](https://github.com/kirklandsig/halo2-decompiled/pulls), so that
   you don't start on a file someone is changing.
2. Open a **draft pull request** that says which files you are taking and what
   you want to do, for example "see whether `sound_play_nonspatial` in
   `src/sound/sound_play_requests.cpp` still matches without the `volatile`
   read of `tag_index`". The maintainer's automated lanes
   leave those files alone. A draft with no new work for five days is
   closed. Its work and credit stay.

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
their pull request first. If there is no answer within 48 hours, go ahead.
Their credit stays.

## 3. Improve a function

For work by hand, follow [DECOMPILING.md](DECOMPILING.md). For an AI agent,
paste this prompt in your clone. Replace "none yet" with the task from
your draft pull request. If you have not chosen a task, leave "none yet"
in place and let the agent help you with step 2 first.

```text
You are helping with a matching decompilation of Halo 2 for the original Xbox. A function counts as done when `python tools/check.py` records `matched` in `config/functions.csv`. It compares the linked code with the retail executable. It checks relocated addresses by their targets. A differing target costs a match. An unverified target does not.

My task: none yet.

First read docs/START_HERE.md, README.md (Build and check), CONTRIBUTING.md, PROVENANCE.md and docs/DECOMPILING.md, and follow them.

Setup check. Stop and tell me if any step fails:
1. Check the file named by `RETAIL_XBE`, or `orig/default.xbe` if the variable is unset. Its SHA-256 must be 03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d.
2. Check that `bin/vc71/CL.Exe` exists under the Xbox SDK's `xbox` folder. Use `XDK_DIR` if set and nonempty, otherwise `sdk/xbox`.
3. If `build/report.json` exists, move it to an unused backup name. Run `python tools/check.py` with no addresses. Expect exit 1 because library function 0x2cb510 differs.
4. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json`. Record the `matched` lines for both game and physics library functions.
5. Copy `config/functions.csv` to `build/baseline.csv` and the new report to `build/baseline-report.json`.

Finding work, if my task above is "none yet":
1. List the open pull requests with `gh pr list -R kirklandsig/halo2-decompiled`, or ask me to look at them on GitHub, and leave the files they name alone.
2. Look through `src/` for inline assembly or a `volatile` that a source note calls a workaround, a pragma around one function, or many raw offsets such as `*(long *)(reference + 0x14)`. Show me the three best options, small ones first, and say briefly why each is a good start.
3. When I pick one, give me one line that says which files we take and what we do. I'll open a draft pull request with that line, or you open it with `gh pr create --draft` if I ask you to. Wait until the draft is open before editing.


Work loop:
1. List the `@retail` functions in my files. Start with the smallest that fits the task.
2. Read the comments around the function. Run `python tools/disasm.py <va>` with the hexadecimal address from its `// @retail` line. Make one small change and keep that line.
3. After each change, run `python tools/check.py --fast <va> ...` with the addresses of the function and its matched callers and callees in one command. After a header edit or branch switch, run the plain check first.
   Before keeping a change or finishing a function, run `python tools/check.py <va> ...` for the same addresses. Trust the plain check if the results differ or the fast check prints `CAVEAT` (docs/DECOMPILING.md, "The fast check").
4. Undo any change that loses a match.

Rules:
- Never use or copy names, strings, comments or code from leaked source code, PDBs, linker maps, internal or debug builds, or datasets derived from them. Don't look up Halo 2 symbol names online. Name things by what they do. For an unknown purpose, use `function_<va>` for a function or `g_<va>` for a global, with the retail address in hex. Use `field_1c` or `unknown_1c` for an unknown member at byte offset 0x1c.
- For code of the physics library (`owner` is `third:physics_library` in `config/functions.csv`), follow the section "The physics library" of docs/DECOMPILING.md. Start new files with `// @flags /O2 /GL-`. Keep existing files' flags. Write `__cdecl` explicitly on free functions. Never use headers, docs, samples or source from the library's SDK.
- Stay inside my task. Outside it, change only declarations, or the arguments at a call site when a fix needs it, and list every such change.
- No false matches: never swap the arguments at a call to a function that doesn't match yet, unless you also change that function's definition and every other call site the same way. The bytes can match while the code passes the wrong values.
- Don't add attributes the original code wouldn't have had.
- Don't steer code generation through globals. Don't take a global's address or read it through a `volatile` cast as a trick. Don't offset one global's address to reach its neighbors or use `volatile` function pointers as anchors. Prefer a plain-source fix. Use `volatile` only on a local, a parameter or data reached through a pointer, with a comment saying why.
- Never commit anything from `orig/`, `sdk/` or `build/`, or any game or SDK file. Commit with my GitHub no-reply email address.

Finish:
1. Move any existing `build/report.json` to an unused backup name and run the full `python tools/check.py` again. Confirm this run printed its final `address targets in ...` summary and created a new `build/report.json` before comparing it.
2. Compare `config/functions.csv` with `build/baseline.csv`. List every function that went from `matched` to anything else (there must be none) and every new match.
   Before running any more checks, run `python tools/check.py --compare-reports build/baseline-report.json build/report.json --exit-on-loss` for the per-address changes. Expect `Lost matches: 0` and exit 0. Exit 1 means at least one match was lost.
3. Write a summary for my pull request: what matches, what is near, and every change outside my task.
```

Read what the agent did before you push. The checker compares the compiled
code. You need to check that the source makes sense and follows the rules
on where contributions come from.

If you work by hand, run `python tools/check.py` without addresses again
before you push. Check that both match counts are unchanged and that the
run finished as in [step 1](#1-set-up-once).

Only compare fresh reports from full checks. A plain check with addresses
updates only those rows in `build/report.json` and leaves the others as
they were. [Build and check](../README.md#build-and-check) gives the
comparison command and exit codes.

## 4. Finish the pull request

- Commit with your GitHub no-reply email address
  (`<id>+<username>@users.noreply.github.com`).
- Push your branch.
- Fill in the template's provenance checklist. Say what matched, what is
  near and what you changed outside the files named in your draft.
- Mark the draft pull request ready.
- You don't need to commit `config/functions.csv`. The maintainers update
  its match statuses when they merge your pull request.

We check every pull request against the current `main` and merge it with a
merge commit, so your authorship stays in the history. Questions are welcome
as issues.
