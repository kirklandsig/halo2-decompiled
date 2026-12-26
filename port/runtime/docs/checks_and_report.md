# The checks a player starts first, and the report

The PC check writes `pc-check.txt`. Run it with `--report` to get `report.txt` for a helper instead.
[When something fails](../../docs/trouble.md) tells players how to run both. This page is for changing the checks.

**`check-pc.exe`** (`windows/pc_check.c`). [What only a Windows PC can show](../../docs/windows_by_hand.md) has the
build command and both lists of checks. `pc_check.py` makes `by-hand.txt` from "What a person looks at". Keep that
heading and the form of its numbered lines.

Each part runs in its own process, so a driver that crashes ends only that part. No microphone is opened or setting
changed. `pc-check.txt` holds fixed words and numbers and filtered names of cards and libraries. Details of faults
in the player's copy can name folders, so they appear only in the window, after the file has been written.

**The build's name.** A program that was built with one says it first in its log, `port build: NAME`, and its start file
has the same (`HALO2_PORT_START_FILE` in `play.cmd`, `build=` in `play.sh`). If the names differ, the game does
not start. On Linux `play.sh` checks the names. On Windows the launcher checks them. Both PC checks and `report.txt`
also say when the files are from different builds.

**The file for a helper.** `make-report.cmd` runs `check-pc.exe --report`. `make-report.sh` runs
`check-pc.sh --report`. The report adds the build, settings and the last two logs to the check's answer.
If the program's folder cannot be written to, look in `%TEMP%` on Windows or the saves folder on Linux.

On Windows `windows/report.c` includes `version.txt`, the program's build name, size and `cksum` number, and
`window.txt`. It lists settings that differ from their defaults and settings taken from `settings.txt` even at
their defaults. Of a long log it keeps the first 96 KB and the last 384 KB.

The Windows rules for paths are beside `may_follow` in `windows/report.c`. Below a known folder the filter allows
only the port's own folders and at most one plain file name. It leaves out everything below the home folder.
`report_cases.py` tests what both systems keep and leave out. Before adding a log line that quotes a name or path,
add a case there.

**`linux/check-pc.sh`** is a script, since a program of the port's own would not start just where it is needed. It looks
at 32-bit programs and each 32-bit library the game needs, the graphics driver, the sound, the decoders, the gamepads,
the folder of the saves and its room, how the last game went, the lines of the settings file that are of no use, and the
player's copy of the game with its map packs. It leaves the same words in `pc-check.txt`. When it can name the packages
to install, the command comes at the end.
