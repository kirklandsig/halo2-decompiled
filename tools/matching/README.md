# Matching unfinished functions

Every game and physics library function in this tree matches. These tools are
for a fork with work left, or for studying how a match was found. Run them
from the repository root. For example, `python3 tools/matching/near.py --list`
prints totals and lists the addresses and sizes of functions marked `near`
in `config/functions.csv`, grouped by source file. It needs no build.
[Decompiling a function](../../docs/DECOMPILING.md) explains the workflow.

| Tool | When to use it |
| --- | --- |
| [ready.py](ready.py) | Pick a function or recursive group with no unwritten callees of the same owner outside it. Use `--claims FILE` to skip claimed addresses. |
| [open_work.py](open_work.py) | Find files and functions outside personal claims. Pass `--claims FILE` with a Markdown copy of the Active claims table from issue #9. |
| [drafts.py](drafts.py) | See which functions the queues treat as disabled drafts. |
| [near.py](near.py) | Count near misses by file or list them from the inventory alone. |
| [ltcg_probe.py](ltcg_probe.py) | Look for signs of link-time code generation by counting direct call targets that read unusual argument registers on entry. |
| [match.py](match.py) | Compare selected functions in an isolated build, as in [the first match](first_match/README.md). |
| [signature_scan.py](signature_scan.py) | Compare estimated argument counts for unmatched functions after a full build. Use `--all` for register changes too. |
| [retail_inlines.py](retail_inlines.py) | Look for inlined functions, skipping known callees. |
| [flag_sweep.py](flag_sweep.py) | Test the effect of file flags on one or more functions in a clean source file. |
| [frame_probe.py](frame_probe.py) | Test how unused locals affect the score. Use `--widths` to vary local types too. |
| [permute.py](permute.py) | Search source variants for a closer match. The [package](permute/) implements the mutations, scoring and search. |
| [steer_lint.py](steer_lint.py) | Review a diff for changes made only to lower the score. See [the review rules](../../docs/MATCHING_WITH_LANES.md). |

`flag_sweep.py` and `frame_probe.py` share [probes.py](probes.py). Both
refuse to run on a file with uncommitted changes. Use `--dry-run` to list
the trials. `frame_probe.py` restores the file after each check.
`flag_sweep.py` restores it at the end of the sweep, even on a dry run.
A hard stop can leave an edit in place.

The permuter
works in scratch directories and only edits source with `--write` or
`--write-only-match`. Review the diff and run `python3 tools/check.py`.
Check the match counts. [Build and check](../../README.md#build-and-check)
explains why the full check exits 1 even in this tree.
