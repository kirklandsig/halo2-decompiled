# On a Linux desktop

## The start file

`linux/play.sh` passes on its argument, else `HALO2_PORT_DRIVE_D`, else its own folder if it contains `maps`.
Otherwise the program uses the last copy or asks. The script sets defaults for window, graphics and sound and uses a
neighbouring `drives` folder when present. `sh play.sh --menu` adds a desktop entry, and a start from a new location
repairs one whose file has gone. A start that failed, a missing window or a missing SDL 3 behind SDL 2 brings up
`check-pc.sh`. A double click on the program itself runs the neighbouring `play.sh` (`start_beside.c`).
`linux/folder.py FOLDER PROGRAM` makes a test folder, not [the one that is handed on](../../link/docs/player_folder.md).

## After a game

`play.sh` shows one message, in the log's own words, when the next game could be better: no sound, no
music, a line of the settings file or a key in it that is of no use. A game that the system killed, as when the PC has
no memory left, gets one too. systemd may then ask all that was started with the game to end, so the script outlasts
that request and starts the message in a group of its own; `systemd-oomd` ends it at once, and `check-pc.sh` says it
later. No message comes in a terminal, where the lines are read already, nor where `HALO2_PORT_WINDOW` was set for
`play.sh`.

## The log

In `player.c`. Where nobody reads the standard error (the null device, the system's own log, the file in
which older desktops collect every program's lines), the lines go to `log.txt` in the folder of the saves. The game
before is in `log-before.txt`, and a second copy that is refused writes `log-second.txt`. A terminal, a pipe or any
other file has a reader and is left alone; a reader that goes away does not end the game. The `play.sh` of a player's
folder keeps a terminal run's log too, and links the last two beside itself.

One of its first lines, on both systems, says which settings the game was started with, and which of them are from
`settings.txt`; of a value that could name a folder, a file, a device, an account or an address it says `(given)`.
Past 8 MB (`HALO2_PORT_LOG_MB`) the middle is taken out in the file, and one line says how much; the first and the last
256 KB stay. A crash waits for a cut to end, two seconds at most.

## The messages

They go through the program the desktop has for them (zenity, kdialog, xmessage or a notification), on
Windows in the system's own message window. The game waits for none. Each says what is wrong and what to do next, and so
does each failing line of the two checks: their tests refuse one that does not.

## No window to open

Where nobody reads the lines, or with `HALO2_PORT_WINDOW_NEEDED=1`, the player
gets the reason in a message and the program ends with status 4. Otherwise it goes on without one.

## Older Linux systems

The headers of glibc 2.38 and later give the calls that read numbers (`strtol`, `sscanf` and
their like) names of 2.38. `older_linux.c` supplies all but those for wide text. `linux/test.py` holds the program to
2.34, the folder maker to 2.35.
