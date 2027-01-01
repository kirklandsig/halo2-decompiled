# The checks a player starts first, and the report

The PC check writes `pc-check.txt`. Run it with `--report` to get `report.txt` for a helper instead.
[When something fails](../../docs/trouble.md) tells players how to run both. This page is for changing the checks.

**`check-pc.exe`** (`windows/pc_check.c`). [What only a Windows PC can show](../../docs/windows_by_hand.md) has the
build command and both lists of checks. `pc_check.py` makes `by-hand.txt` from "What a person looks at". Keep that
heading and the form of its numbered lines.

[How the check works](#how-the-check-works) says what may go into `pc-check.txt` and what the check does to the PC.

**The build's name.** A build with a name has `port build: NAME` in its log. The start file has the same name
(`HALO2_PORT_START_FILE` in `play.cmd`, `build=` in `play.sh`). On Linux `play.sh` checks the names if it has a
build name. On Windows the launcher checks them when started by `play.cmd`. A mismatch stops that start.
Both PC checks and `report.txt` also say when the files are from different builds.

**The file for a helper.** `make-report.cmd` runs `check-pc.exe --report`. `make-report.sh` runs
`sh check-pc.sh --report`. [When something fails](../../docs/trouble.md) says where to find the report and what
it contains.

On Windows `windows/report.c` includes `version.txt`, the program's build name, size and `cksum` number, and
`window.txt`. It lists nondefault settings and all settings taken from `settings.txt`, omitting `HALO2_PORT_DRIVE_D`
and `GROUP_OUTSIDE`. Of a long log it keeps the first 96 KB and the last 384 KB.

The Windows rules for paths are beside `may_follow` in `windows/report_lines.h`. Below a known folder the filter allows
only the port's own folders and at most one plain file name. If the path fails this check, the filter drops the
rest of the line too. It does the same for a path under the player's home folder that it does not recognize. `report_cases.py` tests what both systems keep and leave out. Before adding a log line that quotes a name
or path, add a case there.

**`linux/check-pc.sh`** is a script, since a program of the port's own would not start just where it is needed. It looks
at 32-bit programs and each 32-bit library the game needs, the graphics driver, the sound, the decoders, the gamepads,
the folder of the saves and its room, how the last game went, the lines of the settings file that are of no use, and the
player's copy of the game with its map packs. It leaves the same words in `pc-check.txt`. When it can name the packages
to install, the command comes at the end.

## How the check works

This is about `check-pc.exe` (`windows/pc_check.c`).

**A process for each part.** The program starts itself again with `--part NAME`, and the part writes its results to a
pipe. A driver that crashes ends its own part only, and the text says so. Each part tries to start a thread
to end it if it takes too long. The parent stops waiting after another ten seconds. A part that starts the game's program
can end that program after 25 seconds.

**The port's own code.** The check reserves the game's fixed addresses before `main` and starts again if one is
taken, just as the game does (`places_windows.c`). It also uses the port's code for the two views of graphics
memory, files, folder locks, clocks, sound and network calls.

**What the text file may hold.** No user name, computer name, address or folder, and nothing out of the game's files.
Every line is a text of the program's own files with numbers in it. Besides the names of the builds, three kinds of word
come from outside: a graphics card's name, a drive's kind of file system and the file name of what sits in the game's
memory. `outside_words` keeps up to 60 characters of each, allowing plain letters, digits, spaces and a few
punctuation marks. It leaves out a name containing the user's or computer's name, a folder or an address.
Details of faults in the player's copy can name folders. Only a check without `--report` shows those details,
in the window after it writes `pc-check.txt`.

**What it does to the PC.**

- The check writes temporary files in the saves folder (`saves_folder`). It removes any folders it made if they
  are empty. When the saves are elsewhere, it also tries to write and remove `pc-check.tmp` beside the program.
- Half a second of silence is played. A microphone is counted, never opened.
- With `XInputSetState` the check asks each pad found through XInput to set its motors to zero speed.
- Sockets are opened to send only within this PC.
- The check opens the game's files. It tries to start the game's program up to three times and can start the program
  once more to check the files. All these runs set `HALO2_PORT_DATA_CHECK`. Each run ends before play begins.
- With films and both decoder files present, the check tries to load them as the game does.
- Three of Windows's settings are read and none is changed: the microphone's switches, the protected folders' and the
  firewall's rules for the game's program.
- The check looks for signs of trouble in the last game's `log.txt` and `window.txt`. It quotes neither file
  in `pc-check.txt`. With `--report`, filtered copies go into `report.txt`.

**The list for a person** (`by-hand.txt`) has items that not every PC needs, such as the one on two displays.
Each part calls `needless` with the number of any item the player can skip. The check lists those numbers at the end.

**Settings for the test** (`pc_check_test.py`). A text file made with any of them but the last says so. The test's own
libraries and programs are in `windows/pc_check_stand_ins.c` and `port/sound`.

| Setting | What it does |
| --- | --- |
| `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, `HALO2_PORT_SOUND_MUSIC_LIBRARY`, `HALO2_PORT_GAMEPAD_LIBRARY` | other libraries, as for the game |
| `PORT_PC_CHECK_GRAPHICS` | another graphics loader |
| `PORT_PC_CHECK_NETWORK` | `none` (no network), `refused` (no socket), `two` (two networks) or `tunnel` (the one that leads out is a tunnel) |
| `PORT_PC_CHECK_REGISTRY` | a file read in place of Windows's settings, a line `HKCU\|key\|name\|text` or `HKLM\|key\|name\|text` for each |
| `PORT_PC_CHECK_PC` | words for other things of a PC (`stands_in`) |
| `PORT_PC_CHECK_SECONDS` | every part's time |
| `PORT_PC_CHECK_NAME` | one more name of the user's (`windows/report_names.h`) |
