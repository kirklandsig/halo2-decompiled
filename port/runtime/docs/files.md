# Files

The console's paths on a PC, the game's copies of its maps, and what a player is told when a disk is full or gone.

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`, `t:\`, `n:\sgf`, `u:\` for saves):

| Console path | Host path |
| --- | --- |
| the root, Linux | `$HALO2_PORT_ROOT`; else `$XDG_DATA_HOME/halo2-port`, where that is a whole path; else `$HOME/.local/share/halo2-port`; with no `HOME`, the home in the system's list of users; for a user with no home at all, `.local/share/halo2-port` in the folder the program is in, which one line says |
| the root, Windows | `%HALO2_PORT_ROOT%`; else `%LOCALAPPDATA%\halo2-port`; where that variable is missing, the folder Windows itself names for it; where Windows names none, `halo2-port` in the folder the program is in, which one line says. A player's start sets the first when a folder `drives` is beside the program |
| drive `X:` | `<root>/x`, or `$HALO2_PORT_DRIVE_X` |
| `t:\content\NAME`, with a name the game got from its search for map packs | that map's pack, wherever the player has put it; its `patch.lvl` is that map's part of the pack's file ([Map packs](../../docs/map_packs.md)) |
| a path with no drive | on `d:`, the title's own drive |
| `\`, `.` and `..` | `/`; dropped; one level up, never above the drive's folder |
| a name that is not there as it is written | on Linux the name in that folder that matches it without regard to case; the folder's list serves for a second, since the game asks for 28 missing names in a row at each start. Windows finds it itself |
| an empty path | nothing: a path that is not found |

- `linux/play.sh` and `linux/check-pc.sh` have the same rule for the root; change all three.
- A folder that cannot be listed (no right to read it, no room for another open file) fails with that error, and not
  as a missing file.
- A drive's folder is made the first time a path on it is used, but for two: one that `HALO2_PORT_DRIVE_D` names,
  which is the player's own copy of the game, and one that was there while the program ran and has gone (its disk was
  pulled out).

## The copies of the maps

The game copies the maps it needs from `d:` to its cache drives `z:` and `n:` before it plays them, as on the console:
six maps at its start, and a level's or a match's before it begins. The copies take 1.5 GB in all, and a lobby waits for
them.

- **The copies of the maps stay from start to start**, but for two kinds, which lose their header (with another length
  the game would delete the copies after it too). The menu's (`port_menu_copy_empty`), as a real console's opening
  shows: with no copy, menu and music fade in after the film; with one, unseen behind it. And one whose header is not
  that of the player's own map (`port_copies_compare`): the game knows a copy by its path alone, and after a change to
  another language's files would call the disc dirty. Whether a console keeps any is not known.
- **The copies' full length**, 1.5 GB in all, is given before the first picture. A FAT stick writes it out as zeros,
  and Windows takes its room at once. On such a stick, and on Windows with less room than that, the runtime keeps the
  length itself (`map_copies.c`): each file is as long as what was written to it.
- **A copy that another program holds** as the game starts (Windows) is waited for, 10 seconds at most for all six:
  without it the game calls the disc dirty. A mark against writing on a file of `z:` or `n:`, as from a backup, is taken
  off.
- **The game copies its maps ahead by itself** while the menus and the levels are shown, one step for each picture.
  That kept a console's disc busy; a PC's disk stands idle most of that time. So in the menus the port asks for the
  next piece of a map, 1 MB, as soon as the last one is there, and the loading screen holds the copy up no longer
  between two pictures (`map_copy_advance_for_picture` in `src/loading.cpp`). The loading screen sleeps until the
  file thread finishes a piece or the next picture is due. In a level, and for each step that is no piece of a map,
  the pace is the original's, so a copy that failed is tried again no sooner than there.
- **The copies go to the disk as they are written**, as on the console: a thread of the runtime's (`port_flusher` in
  `map_copies.c`) flushes a file the game opened unbuffered, 4 MB and more at a time. The game has one thread for files,
  textures and sounds alike. It waits 0.15 s at most for such a flush, and not for the next four where that was too
  short: another program keeps the disk busy. It waits no longer either once the game stands and waits for it, as at a
  return to a checkpoint: the flush goes on beside it. It waits for the disk at a copy's end and from 32 MB behind. A
  flush that fails is a later write's failure, so no copy with a lost piece gets the header that calls it whole, and one
  cut off, also by the power, is made again.
- **The order.** One step a picture, the most urgent first: the main menu's map, the first shared map, the campaign's
  first level when one is begun, the second shared map, and only then the lobby's. So the first game waits for both
  shared maps, as on a console. A run that begins with another one's cache needs its slots 0 to 3 and
  `z/preferences.dat`.
- **With the copies go the game's preferences** (`z/preferences.dat`): the last game type, the last profile of each
  gamepad, the main menu's last choice, and which maps the slots hold. The game writes them once a row of the main menu
  has been chosen (`global_preferences_write_if_changed`), so a run that ends before that copies the maps again, and so
  does one whose preferences were deleted. `HALO2_PORT_KEEP_COPIES=1` keeps the copy of the menu's map too, for test
  runs.

## When a drive fails

The game can mistake a full disk for a bad disc. `drives.c` gives the cause on lines beginning `port runtime: drives:`,
in the Windows terminal or a Linux message when nobody reads the log.

| What happens | What the game shows | The line says |
| --- | --- | --- |
| the disk is full | a dirty or damaged disc, and the program ends; in a lobby, to all, that somebody failed to load the map, and no match begins with that map until the next start; a checkpoint that finds no room is not mentioned, and a death then begins the level anew | that it is full, and at the start how much room there is and how much the copies of the maps may still take |
| the drives' folder may not be written to | the same | the folder, and what to do |
| the profiles' folder may not be written to | too many profiles | the folder, and that the game's reason is not the true one |
| the folder of the game's files goes away | problems reading the disc; that map is not tried again until the next start | that the folder is no longer there |
| too little room for a save, and the player takes the game's offer to make some (its first choice) | nothing more: the program ends | which folder's disk is full, how much the game wants, how much is free and missing, and how many saves lie there and their size |
| the same page, for as many saves as the game can list (4,096) | the same | their number, and how to get rid of some |
| another copy of the game has one of the folders | nothing: this copy ends with status 2 | which folder, and which setting gives this copy another one |

Each reason is said once for the game's files (`d:`), once for the copies of the maps and the settings (`z:`, `n:`),
and once for the rest, with what to do. A missing file is no fault. Reporting a failed file call leaves its result
unchanged.

**Room for the checkpoints.** The two files for a level's checkpoints have their room (4.2 MB each) from the game's
start, as on the console, so a disk that fills up later costs none. The copies of the maps take theirs as they are
written.

**One copy per folder.** To protect maps and saves the game locks `z:`, `n:` and `u:` until exit. Linux locks the
folder, Windows a hidden `port~saves.lock` file. A second copy waits three seconds for the first to finish, then ends.
Give each copy its own `HALO2_PORT_ROOT`. A disk without folder locking cannot keep a second copy out.

At the start `port_drives_start` also writes a small file in each of the three and takes it away again. With
`HALO2_PORT_DATA_CHECK` set the look is made before the one at the player's files, and makes no folder.
