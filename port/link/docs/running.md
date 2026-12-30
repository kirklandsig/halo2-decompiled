# Running the program from link.py

For a test on Linux, `--run SECONDS` builds the program and runs it for up to that many seconds.
`--run` alone gives it 30 seconds. Install [the Linux tools and libraries](../../docs/building.md#the-tools).
From the repository's root, with `copy` the folder containing `maps` and `default.xbe`:

    HALO2_PORT_DRIVE_D="$PWD/copy" python3 port/link.py --tag try --run 60 --frame 200

In `build/port/try/run.txt`, look for `ended` and the line for `frame 200`. It gives the picture's
size and colors or says `none written`. The run normally ends with `time limit` and the game with
status 5. [The exit status of `link.py`](../README.md#exit-status) is separate.

- **The drives.** Each Linux run replaces `build/port/TAG/run/` and everything in it. By default
  the run makes its drives in `run/root/` and deletes them afterwards.
  To carry saves from one run to the next, give both runs the same `--port-root DIR` outside `run/` and
  give the first `--keep-run-files`. This works across Linux and Windows too. The cleanup leaves existing
  drive folders and folders named by `HALO2_PORT_DRIVE_X` alone. Replace `X` with the drive letter.
  Use one folder per simultaneous run.
- **A gamepad.** `--press start-button@20,a-button@40/3` presses Start 20 seconds after the game's input
  starts and A at 40 seconds. Start stays down for the default half second and A for three seconds.
  Give the run more than 40 seconds to see both presses. `--pad-script FILE` uses a script in place
  of `--press`. Both skip gamepad discovery even with `HALO2_PORT_GAMEPADS=1`.
  See [the button names, sticks and conditions](../../runtime/docs/gamepad_script.md).
- **Pictures.** `--frame N` writes frame N to `run/frame.bmp`, counting from 1. `--frame` alone writes the
  first frame and then updates the picture at most once a second by default. `run.txt` gives the number of
  pixels that are not black and the number of colors. `--keep-run-files` keeps the picture until the next
  run in that folder. No picture of a game frame belongs in the repository.
- **Samples.** Every `--sample SECONDS`, `link.py` reads each thread's place and callers, the game's script
  threads, the game time and the values named by `--watch` and `--watch-file`. On Linux the brief stops
  to take samples can cause [sound underruns or dropped frames](../../sound/docs/output.md). Try the same
  run without sampling before drawing a conclusion. Under `strace` the Linux sampler skips the stop,
  so it can miss a running thread's place. On Windows the program holds each thread still in turn.
- **Files opened.** On Linux `--trace-files` uses `strace` to list attempts to open files on each drive,
  including failures. If `strace` is missing the run goes ahead without the list.
- **The network.** To keep tests from competing for ports, `link.py` sets `PORT_ONLINE_ADDRESS=off` unless
  `HALO2_PORT_WINDOW=1` or you have set any `PORT_ONLINE_` variable. In either case it leaves your
  [network settings](../../docs/settings.md#more-on-some-of-them) alone.

## A program of yours beside a run

Use `--sample-module 'FILE WORDS'` with `--run` and `--sample` on Linux. `FILE` is a Python file with a
`sample(view)` function. `WORDS` are optional arguments, available as `view.words`. `link.py` calls
`sample(view)` after each sample and, if present, `begin(view)` before the first and `end(view)` after the last.

`SampleView` in `port/linker/samples.py` describes the threads, scripts, clock, watched values, process ID
and lines the game wrote since the last call. `port/play/drive.py` uses them to decide what to press.
Use `view.say(text)` to write to `sample-module.log`. An exception in a callback is logged and the run goes on.

## The end of a run, and one link.py at a time

At the time limit or Ctrl+C, `link.py` asks the Linux game to end through `exit` so sound and graphics
can close. It kills the game if it is still running ten seconds later or you press Ctrl+C again during
that wait. It then writes `run.txt` and the lists. The limit uses a steady clock, so changing the PC's
time leaves the run alone. When `link.py` itself is killed, a Linux game with no window ends with it.

One link.py at a time works in a tag's folder. A second one is told so and stops with status 1, until the first and the
game it started have ended; another `--tag` has a folder of its own.

## Reading a run

`build/port/TAG/run.txt` starts with a summary line. The rows after it have five fields separated by tabs,
the kind first. `build/port/TAG/windows/run.txt` starts directly with the rows. In either file look for a
row beginning with

    ended<TAB>KIND<TAB>NOTE

KIND is `fault`, `missing function`, `signal`, `time limit`, `interrupt` or `exit`.
Linux can also report `start failed` and Windows `no status`.

| Row | What it holds |
| --- | --- |
| `missing` | a missing function's group, readable name, linker name and caller. With `--run-through` there can be several rows |
| `signal`, `stack`, `frame` | a fault's place, possible return addresses and callers; on Linux the first two also where the time limit ended the run. A `frame` row with an empty second field describes a picture instead |
| `overflow`, `stack limit` | the runtime's line for a stack overflow; `--stack-limit`'s size |
| `thread`, `threads` | each thread's place at the end; how many there were, whose, and with which signals blocked |
| `end`, `interrupt` | how the end through `exit` went; a Ctrl+C that came as the run ended by itself |
| `progress` | the frames, draws, sound moves and other counters the run reached |
| `drives`, `deleted` | what the run left on each drive, and what was deleted after it |
| `data`, `pad` | the lines on the game's data and the gamepad script. Windows gives the number of script lines and the last one |
| `files`, `samples` | what `--trace-files` listed; what the samples showed |
| `frame counts` | the Linux file only: the drawing layer's counts for the picture are in `frame-counts.tsv` |
| `status`, `crash`, `desktop`, `log` | the Windows file only: the program's status, its crash report, the desktop it ran on, the streams that `run.log` has cut |

| File beside it | What it holds |
| --- | --- |
| `summary.txt` | the report for both builds and runs, in `build/port/TAG/` |
| `run.log` | up to the last 20,000 bytes of each stream. Linux keeps longer streams in `run-stdout.txt` and `run-stderr.txt`. Windows keeps `stdout.txt` and `stderr.txt` in `windows/run/`. A desktop run also keeps `wine-stdout.txt` and `wine-stderr.txt` and includes Wine's errors in the log |
| `progress.tsv` | the counters, looked at ten times a second, a row each time one changes |
| `samples.tsv`, `scripts.tsv`, `script-bodies.txt` | the samples: the threads, the script threads, the scripts' bodies |
| `watch.tsv`, `watch-added.tsv` | the watched values, a row each time one changes; those added while the run went |
| `files.tsv`, `files-trace.txt` | files opened by drive and the raw Linux trace |
| `run-order.tsv`, `frame-counts.tsv`, `sample-module.log` | first calls to missing functions with `--run-through`, picture counts and the sample module's messages |

## Reading a player's report

A fault's report names the place, what it read or wrote, and the callers.
A player's `report.txt` or `log.txt` gives the addresses of a crash. To turn them into function names,
give `name_report.py` the same build that crashed. For Linux, `FOLDER` is the player's program folder.

    python3 port/link/name_report.py report.txt FOLDER/halo2-port                                    # Linux
    python3 port/link/name_report.py report.txt build/port/player-folder/windows/image-msvcrt.exe     # Windows

The names of the Windows program are in the `.map` beside it, on the PC that made the folder. Where that is gone, the
commit that the report names, the command in the folder's `built-from.txt` and the same tools make the same program
again. "perhaps" stands before a caller that cannot be told from what older calls left on the stack.

If the crash was in a library ("outside the program"), start with the first caller in the game.
The address alone cannot tell you what caused the crash. The other threads of a Windows report come last.
Threads with the same place and callers share a line.

After ten seconds without a new picture, Windows and x86 Linux log the game's thread positions
([more](../../runtime/docs/crashes.md#a-game-that-shows-no-new-picture)). The report lists these threads after the crashes,
with the main thread first when present. Where a line says "and then a new picture again" the game went on by itself.

## Running under Wine

For `--windows-run SECONDS` and tests with `--wine`, give Wine a folder of its own, called a prefix.
Install [the Windows build tools](../../docs/building.md#the-tools) first. On Debian or Ubuntu with i386 enabled:

    sudo apt install wine wine32:i386
    export WINEPREFIX="$HOME/.wine-halo2"
    wineboot --init

In the same terminal, from the repository's root, with `copy` the folder containing `maps` and `default.xbe`, try

    HALO2_PORT_DRIVE_D="$PWD/copy" python3 port/link.py --tag try --windows --windows-run 60 --windows-desktop

`--windows-run` goes with `--windows`, and `link.py` refuses it alone. The first C library selected supplies the
program for the run. `--windows-desktop` gives it a Wine desktop with no display. Host paths reach it on drive Z:.
Look for `ended` with `time limit` in `build/port/try/windows/run.txt`. The Windows run uses
`build/port/try/windows/run/` for its drives and picture. If you also give `--run`, the Linux run comes second.

The program ends itself at the time limit. `link.py` never stops a Wine process. After a Wine update,
run `wineboot --update` with the same `WINEPREFIX` before trying again.

## link.py's options

`python3 port/link.py --help` explains each.

| For | Options |
| --- | --- |
| what is built | `--tag`, `--files`, `--jobs`, `--reuse`, `--relink`, `--short`, `--check-tools`, `--no-online-native` (and `--online-native`, the default) |
| the compiler | `--compiler`, `--target`, `--game-build`, `--no-game-build`, `--define`, `--flag` |
| speed | `--game-opt`, `--port-opt`, `--port-flag`, `--host-fp` |
| the lists | `--compare`, `--loops`, `--no-loops`, `--reach` |
| what a link does about a fault | `--allow-left-out`, `--allow-missing`, `--allow-apart` |
| leaving a step out, to compare | `--no-host-link`, `--no-join` |
| a scratch form of a port file | `--source PORTFILE=FILE`, `--windows-source PORTFILE=FILE` |
| a run | `--run`, `--run-through`, `--port-root`, `--keep-run-files`, `--stack-words`, `--stack-limit`, `--trace-files`, `--frame` |
| its gamepad | `--press`, `--pad-script` |
| its samples | `--sample`, `--sample-module`, `--watch`, `--watch-file`, `--script-body` |
| Windows | `--windows`, `--windows-library`, `--windows-dlls`, `--windows-run`, `--windows-desktop` |

`--reuse` compares the source text, headers, compilers and command recorded for each object. Changing only a
source file's date leaves the object usable. Changing its text counts even if the date stays the same.
One header can rebuild every object. The check covers `.h` files under `src/`, `include/` and `port/`,
extensionless files directly in `port/compat/` and source files those headers include.

A tag can begin with a copy of another tag's `obj/`. A new link removes objects for files gone from the tree
and clears the old lists, `run.txt` and `run.log`. Copy any reports you need before linking again.

`--reuse` looks only in its own tag. To share game objects across tags, checkouts or tests, see
[`HALO2_PORT_KEPT_OBJECTS`](../../compat/docs/float_rounding.md).
