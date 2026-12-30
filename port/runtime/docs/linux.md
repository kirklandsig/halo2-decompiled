# On a Linux desktop

How a player's folder starts the game on Linux, and what the game says there: its log and its messages.

## The start file

From the player's folder run `sh play.sh "/path/to/Halo 2.iso"` with the path of your disc image or game folder.
The game should open in a window. With no argument the program looks for `HALO2_PORT_DRIVE_D` in the environment,
then in `settings.txt`. If neither gives a path, it looks for a `maps` folder beside `play.sh`, then uses the last
copy or asks you to choose one. The script sets defaults for the window, graphics and sound. A `drives` folder
beside the script becomes the default [folder for saves](../../docs/saves.md).

`sh play.sh --menu` adds an entry under Games and exits. It prints where to find the entry. Starting the game
after moving its folder repairs an entry whose old file has gone. Starting the program directly runs a readable
`play.sh` beside it if `HALO2_PORT_DRIVE_D` is unset or empty (`start_beside.c`).

`play.sh` calls `check-pc.sh` for a missing window (status 4), a program that could not start (126 or 127), or
status 99 with `Failed loading SDL3 library` in the log.

To make a test folder from an existing 32-bit x86 Linux build, run this from the repository's root, replacing `TAG` with the build's
tag and `FOLDER` with the destination.

    python3 port/runtime/linux/folder.py FOLDER build/port/TAG/image-run.elf

Look for `halo2-port` and `play.sh` in `FOLDER`. For a folder to hand on use
[the player folder command](../../link/docs/player_folder.md).

## After a game

After status 0 or 130 `play.sh` checks the new log for missing sound or music,
map packs with a fault, settings or keys the game could not use, and a settings
file beside the program, which it does not read. It shows the lines in one
message, at most five distinct lines of each kind, and counts the rest. It shows
fewer lines, or just the counts, to keep the button on screen. It allows for
larger text in GNOME. It skips this message when a terminal, pipe or file takes
standard error, or when `HALO2_PORT_FILE_FIRST` omits `HALO2_PORT_WINDOW`.
The script adds that name when it supplies the window setting itself.

Two things are said even in a terminal, and in place of that message:

- **The pictures had stopped** ([how the log says so](crashes.md#a-game-that-shows-no-new-picture)) when the game was
  ended by closing the window or pressing Ctrl+C (130), by a time limit or a request to end (5), or by force (137).
  The message asks the player to run `make-report.sh` and send `report.txt`.
- **The game was ended by force** (137) without that. The player may have done it, or the system for want of memory.

After a game that was ended by force the script tries to show its message in a systemd group of its own, so that the
message can outlast the game.

## The log

The log is what the program writes to the standard error. `player.c` decides where it goes. Where nobody reads the
standard error (the null device, the system's own log, the file in which older desktops collect every program's lines),
the lines go to `log.txt` in the folder of the saves. The log of the game before is in `log-before.txt`, and a second
copy that is refused writes `log-second.txt`. A terminal, a pipe or any
other file has a reader and is left alone. If the reader goes away, the game continues.
The `play.sh` made by `port/link/player_folder.py` also saves terminal output and links the last two logs beside
itself. The test folder made by `linux/folder.py` lacks this step. `HALO2_PORT_LOG=0` turns off both ways of
keeping a log. If the disk with `z:` or `n:` goes away, the runtime resumes its own log at the end of the file
when the disk returns.

On Linux and Windows an early log line lists the settings used at startup. It marks those from `settings.txt`
with `(settings.txt)`. For values the log leaves out, such as paths and network addresses, it prints `(given)`
(`port_player_settings` in `player.c` and `port_value_shown` in `settings.c`).
When the runtime's log grows past 8 MB it keeps up to 256 KiB at each end and says how much it left out.
`HALO2_PORT_LOG_MB` changes the limit. Set it to 0 for no limit. A crash waits up to two seconds for a cut to end.
The [copy of terminal output](../../link/docs/player_folder.md#after-a-game) has a separate limit and keeps the beginning.

## The messages

On Linux a message comes as a window where nobody reads the standard error, by zenity, kdialog, xmessage or a desktop
notification, on KDE kdialog first. The game does not wait for the player to close it. Windows uses the system's
message window. For a message shown just before the program ends, Windows waits up to ten minutes (`port_player_say`
in `player.c`). Each message says what is wrong and what to do next.

## No window to open

If the window cannot open, `HALO2_PORT_WINDOW_NEEDED=1` makes the program report the reason and end with status 4.
This is the default in `play.sh`. Set it to 0 to continue without a window. If the setting is absent the program
ends only when the runtime keeps standard error in its own log or in memory.

## Older Linux systems

The headers of glibc 2.38 and later redirect number readers such as `strtol` and `sscanf` to names that older
libraries lack. `older_linux.c` defines those names using the older calls. It leaves out wide text and calls
that take a locale. The older calls lack support for binary numbers such as `0b101`, which the port does not need.

`linux/older_linux_checks.py` checks that a test program linked with the runtime needs at most glibc 2.34.
`port/link/player_folder.py` checks that the game it packages needs at most glibc 2.35.
