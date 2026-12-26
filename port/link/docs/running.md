# Running the program from link.py

`--run SECONDS` links the program and runs it for that long, with its drives in a fresh folder that is emptied
afterwards. It is the port makers' way to run: a player's program is started by the one command or by hand.

    python3 port/link.py --compiler clang --tag try --run 60 --frame 200     # HALO2_PORT_DRIVE_D names the data

- **The drives.** `--port-root DIR` names the folder of the console's drives and `--keep-run-files` leaves in it what
  the run wrote; with both, the next run goes on from there, the Windows program's run too. A `HALO2_PORT_DRIVE_X`
  folder of your own is used as it is and never deleted. One folder serves one run at a time.
- **A gamepad.** `--press start-button@20,a-button@40/3` presses each button at its second, for its hold. The names are
  the game's: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
  `right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
  `right-thumb`. `--pad-script FILE` takes the runtime's own script format, with sticks and conditions ([the
  format](../../runtime/docs/gamepad_script.md)). `port/play/` drives whole runs so.
- **Pictures.** `--frame N` has the graphics device write presented frame N, or the newest without N; `run.txt` says how
  many of its pixels are lit and how many colours it has. The file is deleted unless `--keep-run-files` is given. No
  picture of a game frame belongs in the repository.
- **Samples.** `--sample SECONDS` stops the run for a moment each time and reads where every thread is and by which
  calls, the game's script threads, the game time and the values `--watch` and `--watch-file` name. The run's sound
  stops with the run, so a line that sound was skipped or ran dry (`sound: NAME output: N underruns, M frames dropped`)
  comes, in a sampled or driven run, from these stops and not from the port. A Windows run is read without being
  stopped.
- **Files opened.** `--trace-files` lists what the run opened on each drive.
- **The network.** A run with no window is off it (`PORT_ONLINE_ADDRESS=off`): runs side by side would take the game's
  ports from each other, and a test has nothing to send. Any [setting of the network's](../../docs/settings.md) lets it
  on, and a game in a window is on it.

## A program of yours beside a run

`--sample-module 'FILE WORDS'` calls `sample(view)` of a Python file after each sample, and its `begin(view)` and
`end(view)` where it has them. The view has the sample's values: the threads, the scripts, the game's clock, the watched
places, the lines the game wrote since the last call, and the process itself, so a driver can play by what it reads
(`port/play/drive.py` does). `SampleView` in `port/linker/samples.py` describes each. What the file says, and its
faults, go to `sample-module.log`; a fault there does not end the run.

The run ends at its time limit through `exit`, as at Ctrl+C: the sound and the graphics are closed, then `run.txt` and
the lists are written. A second Ctrl+C ends the program at once. The limit goes by a clock nobody sets, so a PC whose
time is put right while the game plays goes on. When link.py itself is killed, a game with no window ends with it.

One link.py at a time works in a tag's folder. A second one is told so and stops with status 1, until the first and the
game it started have ended; another `--tag` has a folder of its own.

## Reading a run

`build/port/TAG/run.txt`, and `windows/run.txt` for the Windows run, are rows separated by tabs, the kind first. How a
run ended is one row in either:

    ended<TAB>KIND<TAB>NOTE

KIND is `fault`, `missing function`, `signal`, `time limit`, `interrupt`, `exit` or, for Windows, `no status`. The
others:

| Row | What it holds |
| --- | --- |
| `missing` | the first function the program lacks: its group, name and caller |
| `signal`, `stack`, `frame` | a fault's place, the code addresses on its stack, its callers |
| `overflow`, `stack limit` | the runtime's line for a stack overflow; `--stack-limit`'s size |
| `thread`, `threads` | each thread's place at the end; how many there were, whose, and with which signals blocked |
| `end`, `interrupt` | how the end through `exit` went; a Ctrl+C that came as the run ended by itself |
| `progress` | the frames, draws, sound moves and other counters the run reached |
| `drives`, `deleted` | what the run left on each drive, and what was deleted after it |
| `data`, `pad` | the lines on the game's data; each scripted press with its second |
| `status`, `crash`, `desktop` | the Windows file only: the program's status, its crash report, the desktop it ran on |

| File beside it | What it holds |
| --- | --- |
| `summary.txt` | the report printed at the end |
| `run.log` | the last 20,000 characters of each stream; a longer one is whole in `run-stdout.txt` or `run-stderr.txt` |
| `progress.tsv` | the counters by the second |
| `samples.tsv`, `scripts.tsv`, `script-bodies.txt` | the samples: the threads, the script threads, the scripts' bodies |
| `watch.tsv`, `watch-added.tsv` | the watched values, a row each time one changes; those added while the run went |
| `files.tsv` | the files opened, by drive |

A fault's report names the place, what it read or wrote, and the callers.

## Reading a player's report

A crash stands in the `report.txt` that a player sends as addresses. `name_report.py` names the functions, with the
program that the player has:

    python3 port/link/name_report.py report.txt FOLDER/halo2-port                                    # Linux
    python3 port/link/name_report.py report.txt build/port/player-folder/windows/image-msvcrt.exe     # Windows

The names of the Windows program are in the `.map` beside it, on the PC that made the folder. Where that is gone, the
commit that the report names and the command in the folder's `built-from.txt` make the same program again. "perhaps"
stands before a caller that cannot be told from what older calls left on the stack.

## Running under Wine

`--windows-run SECONDS` and tests with `--wine` want a prefix of their own. On Debian or Ubuntu with i386 enabled:

    sudo apt install wine wine32:i386
    export WINEPREFIX="$HOME/.wine-halo2"
    wineboot --init

Use the same terminal, and run `wineboot --update` there after a Wine update. `--windows-run` runs the first image.
link.py never stops a Wine process: the program ends itself at the time limit. `--windows-desktop` gives it a desktop of
Wine's own that shows nothing anywhere. Settings that name a host path reach it as paths on drive Z:. The run's files
are in `windows/`.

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

`--reuse` keeps every object whose source, headers, compilers and command are what they were, and what was read in each
unchanged file. It compares the texts: a file with an old date and another text is compiled, and one with a new date and
the same text is not. A tag can begin from a copy of another tag's `obj/`. What an earlier link left for a file that is
not in the tree any more is deleted, and so are its lists and the report of its run.

`--reuse` knows only its own tag. For many tags, checkouts or tests at once see `HALO2_PORT_KEPT_OBJECTS` in
[port/compat/README.md](../../compat/README.md).
