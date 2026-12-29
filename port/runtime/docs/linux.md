# On a Linux desktop

How a player's folder starts the game on Linux, and what the game says there: its log and its messages.

## The start file

From the player's folder run `sh play.sh` with the path of a game folder or disc image. With no argument the
program looks for `HALO2_PORT_DRIVE_D` in the environment, then `settings.txt`, then a `maps` folder beside
`play.sh`. Otherwise it uses the last copy or asks. The script sets defaults for window, graphics and sound and
uses a neighbouring `drives` folder when present.

`sh play.sh --menu` adds an entry under Games and exits. It prints where to find the entry. Starting the game
after moving its folder repairs an entry whose old file has gone. Starting the program directly runs a readable
`play.sh` beside it if `HALO2_PORT_DRIVE_D` is unset or empty (`start_beside.c`).

`play.sh` calls `check-pc.sh` for a missing window (status 4), a program that could not start (126 or 127), or
status 99 with `Failed loading SDL3 library` in the log.

To make a test folder from an existing build, run this from the repository's root, replacing `TAG` with the build's
tag and `FOLDER` with the destination.

    python3 port/runtime/linux/folder.py FOLDER build/port/TAG/image-run.elf

Look for `halo2-port` and `play.sh` in `FOLDER`. For a folder to hand on use
[the player folder command](../../link/docs/player_folder.md).

## After a game

After status 0 or 130 `play.sh` checks the new log for missing sound or music,
map packs with a fault, settings or keys the game could not use, and a settings
file beside the program, which it does not read. It shows the lines in one
message, at most five of each kind, and says how many more the log has. It shows
fewer, or only how many there are, when the message would be too tall for a small
display, whose edge would hide the button. It counts for GNOME's setting of the
letters' size. It skips this message in a terminal or if the caller set
`HALO2_PORT_WINDOW`.

Two things are said even in a terminal, and in place of that message:

- **The pictures had stopped** ([how the log says so](crashes.md#a-game-that-shows-no-new-picture)) when the game was
  ended by Ctrl+C (130), by a request to end (5) or by force (137). The player is asked to send the report.
- **The game was ended by force** (137) without that. The player may have done it, or the system for want of memory.

After a game that was ended by force the script tries to show its message in a systemd group of its own, so that the
message can outlast the game.

## The log

The log is what the program writes to the standard error. `player.c` decides where it goes. Where nobody reads the
standard error (the null device, the system's own log, the file in which older desktops collect every program's lines),
the lines go to `log.txt` in the folder of the saves. The log of the game before is in `log-before.txt`, and a second
copy that is refused writes `log-second.txt`. A terminal, a pipe or any
other file has a reader and is left alone; a reader that goes away does not end the game. The `play.sh` of a player's
folder keeps a terminal run's log too, and links the last two beside itself. If the disk with `z:` or `n:` goes away
and the game has waited until it is back, a log that the port keeps itself goes on behind the lines it has.

One of its first lines, on both systems, says which settings the game was started with, and which of them are from
`settings.txt`; of a folder, a file, an address or any other text, such as a device's name, it says `(given)`
(`port_value_shown` in `settings.c`).
When the runtime's log grows past 8 MB it keeps the first and last 256 KB and says how much it left out.
`HALO2_PORT_LOG_MB` changes the limit. Set it to 0 for no limit. A crash waits up to two seconds for a cut to end.
The player's `play.sh` makes its own copy of terminal output. That copy has a separate limit and keeps the beginning.

## The messages

On Linux a message comes as a window where nobody reads the standard error, by zenity, kdialog, xmessage or a desktop
notification, on KDE kdialog first. The game does not wait for the player to close it. Windows uses the system's
message window. For a message shown just before the program ends, Windows waits up to ten minutes (`port_player_say`
in `player.c`). Each message says what is wrong and what to do next.

## No window to open

If the window cannot open, `HALO2_PORT_WINDOW_NEEDED=1` makes the program report the reason and end with status 4.
This is the default in `play.sh`. Set it to 0 to continue without a window. If the setting is absent the program
ends only when nobody reads standard error.

## Older Linux systems

The headers of glibc 2.38 and later give the calls that read numbers (`strtol`, `sscanf` and
their like) names of 2.38. `older_linux.c` supplies all but those for wide text
and those given a locale. `linux/older_linux_checks.py`
checks that a test program linked with the runtime needs at most glibc 2.34. `port/link/player_folder.py`
checks the game it packages against glibc 2.35.
