# Checking the game against the Xbox original

Run these commands from the repository root with Python 3 and the [development packages](../requirements-dev.txt).
For the native port, see [Building it](../port/docs/building.md).

[Build and check](../README.md#build-and-check) explains how to set up your retail executable
(**XBE**) and Xbox Development Kit 5849 (**SDK**). A **full check** runs `check.py` without
address filters. Keep its build and report for the commands that need them.

## Testing a tool

For a change to a tool, start with its [Python tests](../tests/README.md#where-to-add-a-test).
For example, run `python3 -m pytest -q -rs tests/test_disasm.py`.
In [test_disasm.py](../tests/test_disasm.py), `test_main_prints_the_inventory_row_and_the_listing`
calls the command with made-up inputs. It uses `capsys.readouterr().out` to check the printed lines.
For a diagnostic, check `capsys.readouterr().err` and the exit status.

For help text, `python3 -m pytest -q tests/test_tool_help.py` checks that
[each listed command](../tests/test_tool_help.py) prints its name in the usage line
and ends its description with a period. Read the changed command's `--help` too.
Finish with [the full Python suite](../CONTRIBUTING.md#working).

## From a source file to the original instructions

Take [game_state_malloc_aligned](../src/saves/game_state_memory.cpp). Its `@retail` marker gives
the hexadecimal address `0x123d80`. Going the other way, `git grep "^00123d80," -- config/functions.csv`
finds its source file, size, calls and match status without a build. The inventory pads addresses
to eight digits. Look in the source for the game's function names and in
[globals.csv](../config/globals.csv) for named variables.

| What you want to do | Run | Needs |
| --- | --- | --- |
| Read the original instructions and calls | `python3 tools/disasm.py 0x123d80` | XBE |
| Try other ways to write the function and show any improvement | `python3 tools/matching/permute.py 0x123d80 --tries 20` | SDK and XBE |
| List near misses by source file | `python3 tools/matching/near.py --list` | Neither |
| Find unwritten functions ready to start | `python3 tools/matching/ready.py 10` | Neither |
| Compare argument counts and registers for unmatched functions | `python3 tools/matching/signature_scan.py --all` | Full check and XBE |
| Review edits to marked functions since the last commit | `python3 tools/matching/steer_lint.py` | Git only |

The game and physics library already match, so the lists can be empty and the search can stop
at zero tries. By default `permute.py` works on copies. Before keeping an improvement, read the diff and
run the full check, which also checks where addresses point. See [the matching tools](matching/README.md)
for work on a fork and [the first match](matching/first_match/README.md) for small examples.

## Build, compare or link

| What you want to do | Run | Needs |
| --- | --- | --- |
| Build and compare every marked function | `python3 tools/check.py` | SDK and XBE |
| Build the checker image and print the map path | `python3 tools/build.py` | SDK |
| Link the whole game with the remaining stubs | `python3 tools/game_build.py --stubs --jobs 4` | SDK |
| Check floats, strings and script definitions the checker can miss | `python3 tools/masked.py` | XBE |
| Check direct calls to the Xbox graphics library | `python3 tools/d3d_call_audit.py` | Full check and XBE |
| Print candidate addresses for named globals | `python3 tools/address_fields.py --found` | Full check and XBE |
| Export progress for ByteMatch | `python3 tools/decomp_dev_export.py -o build/progress.json` | Neither |

The full check updates `config/functions.csv` and `build/report.json`. One library function
still differs, so expect exit 1. Compare both match counts with [Status](../README.md#status).
The [whole-game link](../docs/RECOMPILING.md) omits the checker's generated callers.
Leave off `--stubs` to see unresolved symbols. Add `--data` to a successful link to compare
starting values with the XBE and write `build/game/data.tsv`.

## Read a disc or rebuild the inventory

| What you want to do | Run | Needs |
| --- | --- | --- |
| List the files on your Xbox disc image | `python3 tools/xiso_extract.py "Halo 2.iso"` | Your disc image |
| Read the executable's header and library list | `python3 tools/xbe.py orig/default.xbe` | XBE |
| Count functions and jump tables in the main code section | `python3 tools/functions.py orig/default.xbe` | XBE |
| Count library functions recognized by their bytes | `python3 tools/libsig.py sdk/xbox/lib orig/default.xbe` | SDK libraries and XBE |
| Write a separate inventory of functions | `python3 tools/inventory.py --out build/functions.csv` | SDK libraries and XBE |

Substitute your paths for the disc image, XBE and SDK libraries. The repository already includes
[the inventory](../config/functions.csv). With no `--out`, `inventory.py` uses that file as
a starting point and rewrites it.

## Modules used by the commands

- [source_tree.py](source_tree.py) finds sources and headers by name and supplies the shared workspace and SDK paths.
  [global_names.py](global_names.py) resolves a variable's address from the table or its name.
- [sdk_tools.py](sdk_tools.py) runs the compiler and linker. [build_lock.py](build_lock.py)
  prevents simultaneous writes to a build output and runs the internal supervisor.
- [standins.py](standins.py) generates callers for marked functions.
  [reduced.py](reduced.py) chooses what to keep for a fast check.
- [pe.py](pe.py) reads the linked program and [linkmap.py](linkmap.py) reads its symbols.
  [game_build_data.py](game_build_data.py) compares globals and pointers.
- [check_targets.py](check_targets.py) follows address fields, [library_code.py](library_code.py)
  checks library targets and [check_reports.py](check_reports.py) compares saved reports.
