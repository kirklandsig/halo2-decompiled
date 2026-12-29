# Matching unfinished functions

Every game and physics library function in this tree matches. These tools are
for a fork with work left, or for studying how a match was found. Run them
from the repository root, for example `python3 tools/matching/near.py --list`.
[Decompiling a function](../../docs/DECOMPILING.md) explains the workflow.

| Tool | When to use it |
| --- | --- |
| [ready.py](ready.py) | Pick a function whose callees are available. Use `--claims FILE` to skip claimed addresses. |
| [open_work.py](open_work.py) | Find files and functions outside personal claims in a saved claims table. |
| [drafts.py](drafts.py) | Check which disabled drafts the work queues omit. |
| [near.py](near.py) | Count near misses by file or list them from the inventory alone. |
| [ltcg_probe.py](ltcg_probe.py) | Measure register arguments to tell whether a build used link-time code generation. |
| [match.py](match.py) | Compare a small set of sources and symbols in isolation, as in [the first match](first_match/README.md). |
| [signature_scan.py](signature_scan.py) | Compare stack and register arguments after a full build when a call looks wrong. |
| [retail_inlines.py](retail_inlines.py) | Look for callees whose bodies might have been inlined into a target. |
| [flag_sweep.py](flag_sweep.py) | Test the effect of file flags on one or more functions in a clean source file. |
| [frame_probe.py](frame_probe.py) | Test how a local’s size affects stack layout and register allocation. |
| [permute.py](permute.py) | Search source variants for a closer match. The [package](permute/) implements the mutations, scoring and search. |
| [steer_lint.py](steer_lint.py) | Review a diff for changes made only to lower the score. See [the review rules](../../docs/MATCHING_WITH_LANES.md). |

The two probes share [probes.py](probes.py). Use `--dry-run` to preview edits.
Keep a clean file because a hard stop can prevent restoration. The permuter
works in scratch directories and only edits source with `--write` or
`--write-only-match`. Review the diff and confirm with `python3 tools/check.py`.
