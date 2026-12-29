# Files

The console's paths on a PC, the game's copies of its maps, and what a player is told when a disk is full or gone.

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`, `t:\`, `n:\sgf`, `u:\` for saves):

| Console path | Host path |
| --- | --- |
| the root, Linux | `$HALO2_PORT_ROOT`; else `$XDG_DATA_HOME/halo2-port`, where that is a whole path; else `$HOME/.local/share/halo2-port`; with no `HOME`, the home in the system's list of users; for a user with no home at all, `.local/share/halo2-port` in the folder the program is in, which one line says |
| the root, Windows | `%HALO2_PORT_ROOT%`; else `%LOCALAPPDATA%\halo2-port`; where that variable is missing, the folder Windows itself names for it; where Windows names none, `halo2-port` in the folder the program is in, which one line says. A player's start sets the first when a folder `drives` is beside the program |
| drive `X:` | `<root>/x`, or `$HALO2_PORT_DRIVE_X` |
| `t:\content\NAME`, with a name the game got from its search for map packs | that map's pack, wherever the player has put it; its `patch.lvl` is that map's part of the pack's file, or a record that the runtime has made for the map ([Map packs](../../docs/map_packs.md)) |
| a path with no drive | on `d:`, the title's own drive |
| `\`, `.` and `..` | `/`; dropped; one level up, never above the drive's folder |
| a name that is not there as it is written | on Linux the name in that folder that matches it without regard to case; the folder's list serves for a second, since the game asks for 28 missing names in a row at each start. Windows finds it itself |
| an empty path | nothing: a path that is not found |

- `port_host_path` in `paths.c` translates the paths above. If you change how `port_root_folder` chooses the root,
  change the same rule in `linux/play.sh` and `linux/check-pc.sh`.
- A folder that cannot be listed (no right to read it, no room for another open file) fails with that error, and not
  as a missing file.
- A drive's folder is made the first time a path on it is used, but for two: one that `HALO2_PORT_DRIVE_D` names,
  which is the player's own copy of the game, and one that was there while the program ran and has gone (its disk was
  pulled out).

## The disc drive, as a folder or an image

`d:` is a folder with the disc's files, or the image of the disc itself: `HALO2_PORT_DRIVE_D` names one or the other.
Everything of the port that reads the disc's files goes through `disc_files.c`, which answers for both: the game's own
file calls, its searches in a folder, the films and the music, the start-up loader, and the looks at the maps.

- **A file on an image** is a place in it: a descriptor of the image, where the file begins and its size. A host path
  goes on behind the image's name, as `/games/disc.iso/maps/fonts`. `disc_files.c` knows by the setting that the first part
  is an image, so nothing else has to.
- **What is the same as with a folder**: opening, reading at any offset, sizes, searches, names in any case, and the
  errors for a name that is not there. The image shows what a copy of it would hold: `maps`, `bink` and `default.xbe`.
  Every file has the date of the image file.
- **Writing** is refused, as on a disc (`EROFS`), and is no fault of the drive.
- **Reads are at a place** (`pread`, on Windows a read with an offset), so the threads never share a position.
- **The image's list** is read once and kept. Each file that is opened gets a descriptor of its own, if the
  image still has the same length and the same sector that names its first folder. So a drive that was pulled out and put back works again, and another image
  of the same name is not taken for this one.
- `disc_image.c` is the one reader of the format. It trusts nothing in an image
  ([The first start](../../link/docs/first_start.md)).
- **Map packs beside an image** go into the folder `d/content` with the saves, or where `HALO2_PORT_CONTENT` says.

## The copies of the maps

At startup the game opens six files on `z:` and `n:`. Each is a slot for one map copied from `d:` as needed.
Slots 0 and 1 hold the two shared maps, 2 the menu, 3 a multiplayer map and 4 and 5 campaign maps
(`include/maps/cache_file_slots.h`). A lobby waits for the copies it needs.

- **Which copies stay.** At startup `port_menu_copy_empty` clears the menu copy's header so the menu and music
  fade in after the film. `HALO2_PORT_KEEP_COPIES=1` skips this step for test runs.
  `port_copies_compare` still clears a copy's header if it can read both headers and they differ, apart from the
  path and time of last use that the game fills in. This catches a map replaced at the same path. Clearing the
  header keeps the file's length, since a change of length makes the game delete later slots too.
- **The copies' full length**, 1.5 GB in all, is given before the first picture. A FAT stick writes it out as zeros,
  and Windows takes its room at once. On such a stick, and on Windows with less room than that, the runtime keeps the
  length itself (`map_copies.c`): each file is as long as what was written to it.
- **A file that another program holds** as the game starts (Windows). The game opens the copies, its settings and the
  two files for a level's checkpoints once. Each that is held is waited for, 10 seconds at most for all of them:
  without a copy the game calls the disc dirty, without the settings it forgets them and copies every map anew, and
  without the checkpoints a death begins the level anew.
- **A mark against writing** on a file of `z:` or `n:`, as from a backup, is taken off when the game opens it to write
  (`port_make_writable` in `files.c`), and so is one on the log on Linux and on the lock file on Windows. A drive's own
  folder keeps its mark: the player is told.
- **How fast a copy goes.** The game normally advances a copy one step per picture. In the menus
  `map_copy_advance_for_picture` in `map_copy_pace.h` asks for the next piece as soon as the last one finishes.
  The loading screen can copy several pieces between pictures. It sleeps until the file thread finishes a piece
  or the next picture is due. Pieces are up to 1 MB, or 256 KB at the lowest priority
  (`cache_copy_state_machine.cpp`). During play and for steps such as retries the pace stays one step per picture.
- **Writing to disk.** After at least 4 MB the file thread asks `port_flusher` in `map_copies.c` to flush the
  copy in the background. It waits up to 150 ms. After a timeout it skips that initial wait for the next four
  flushes. If it writes another 16 MB while a flush runs, it waits up to 50 ms for that flush. At 32 MB it waits
  without a time limit. These waits end early if the game needs the file thread for other work.
  At the end of a copy the file thread waits for the flush to finish. A failed flush makes a later write fail,
  so the game cannot mark the copy complete in its header.
- **The order.** The menu comes first, then the first shared map, the start of the campaign when selected, the
  second shared map and the map the game is waiting for. A request of equal or higher priority can interrupt a
  copy (`include/maps/map_types.h`).
- **Keeping a cache between runs.** Keep `z/preferences.dat` with the slot files. Each slot's header identifies
  its map. The preferences hold the cache's language and game build number. If either differs at startup,
  `src/maps/map_cache_startup.cpp` deletes all six copies. `global_preferences_write_if_changed` queues a write when
  the preferences have changed and the previous write has finished.

## When a drive fails

The game can mistake a full disk for a bad disc. `drives.c` gives the cause on lines beginning `port runtime: drives:`,
in the Windows terminal or a Linux message when nobody reads the log.

| What happens | What the game shows | The line says |
| --- | --- | --- |
| the disk is full | a dirty or damaged disc, and the program ends; in a lobby, to all, that somebody failed to load the map, and no match begins with that map until the next start; a checkpoint that finds no room is not mentioned, and a death then begins the level anew | that it is full, and at the start how much room there is and how much the copies of the maps may still take |
| the drives' folder may not be written to | the same | the folder, and what to do |
| the profiles' folder may not be written to | too many profiles | the folder, and that the game's reason is not the true one |
| the profiles' folder is not there at the start and cannot be made, as when its drive is away | too many profiles | that it is not there, and to plug the drive in and start again |
| the profiles' folder may not be listed | no profile and no saved game | that your account has no right to it, or that another program holds it |
| the folder of the game's files, or the disc image, goes away | nothing, as long as it plays from its own copies. The next level's map is copied once the drive is back ([how](../../link/docs/first_start.md#what-the-program-says-of-the-games-data)). A map that it wants to play before that gives problems reading the disc | that the folder or the image is no longer there |
| the folder of the maps' copies goes away | the game itself, while all it needs is in memory; then the last picture, until the folder is back | that the game waits for it, and that it is there again |
| too little room for a save, and the player takes the game's offer to make some (its first choice) | nothing more: the program ends | which folder's disk is full, how much the game wants, how much is free and missing, and how many saves lie there and their size |
| the same page, for as many saves as the game can list (4,096) | the same | their number, and how to get rid of some |
| another copy of the game has one of the folders | nothing: this copy ends with status 2 | which folder, and which setting gives this copy another one |

Each reason is said once for the game's files (`d:`), once for the copies of the maps and the settings (`z:`, `n:`),
and once for the rest, with what to do. The game waits for the disk of the maps' copies: when that one comes back and
goes away again, it is named again. A missing file is no fault. Reporting a failed file call leaves its result
unchanged.

**Room for the checkpoints.** The two files for a level's checkpoints have their room (4.2 MB each) from the game's
start if there is room. A disk that fills up later still has room for those checkpoints.

**A disk that comes back.** The game has its copies of the maps, its settings and its checkpoints open for as long
as it runs, and does not ask whether a read of them went well: on the console their disk is always there. A file
that was open when its disk went stays dead when the disk is back. So a call on such a file waits for the disk,
however long that takes, and opens the file anew (`lost_files.c`). What was written shortly before may be lost:

- The copies of the maps are on the disk before the game reads them, so it reads on. A copy in the making is made again.
- A checkpoint is read on when the disk that is back has it as it was written (`port_file_is_whole`). Else it is not
  trusted, and going back to it ends in the main menu.
- The player's own maps on `d:`, in a folder or in the disc's image, are opened anew too, but not waited for by
  themselves, since the game reads them only to copy one. When the disk of the copies is away too, as on a stick that
  holds everything, they wait with it.
- [Saves](saves.md#saved-games) wait when the disk of the copies is away too. One that is being written is written anew
  if the runtime still has it in memory.
- A call that names a file or a folder waits as well, before it looks (`port_name_waits`): on `z:` and `n:` for their
  disk, on any other drive only while the disk of the copies is away with it. It would find nothing, and the game would
  take that for the truth: no profiles in its list, or no room for a new one.
- A call that makes, looks for, lists or deletes a save is made once more if the disk went in the middle of it
  (`port_name_again`). A new save's name and its folders are flushed within that call, which takes a slow stick a while.
- A system can go on answering for the names of a disk that is gone, a network folder's on Windows for ten seconds. The
  folder is there then, and the file in it is missing. So after a call that failed the runtime writes a small file into
  the folder, flushes it and removes it (`port_drive_answers`). A disk that fails it is waited for too. While it
  still has its names, a call that the game can do without gives up after 12 seconds, since the disk may be there and
  fail, and waits no more until the disk takes a file. A read of a map's copy goes on waiting: the game would crash
  without what it was to read. A full disk, or a program with too many open files, is no lost disk.
- The same small file is written where a call for a save finds none: a name that is not there, a delete, or a list
  that has to pass something over or has no save at all. The game asks for the files of a listed save by themselves.
  There the disk is not asked, since most of those names are missing on any disk. So a disk that goes between the list
  and these questions, with its folders still remembered, can leave a save out until the game next lists them.
- On Windows a network path that is not found counts as a disk that fails, not as a missing file.
- A read or a write that fails on a disk that is there is not waited for. A file of `z:` or `n:` that is missing on such
  a disk is given up after two tries.
- The films are read from `d:` by the film player, which goes by the same rules (`port_host_disc_wait`). A film stands
  still while the game waits, and a button ends it as usual ([Movies](../../library/docs/movies.md#the-file)).
- The window takes its events with the frames, and none comes meanwhile. So the game's thread has the window answer
  wherever it waits (`port_away_turn`): the desktop does not call the game hung, the title says what it waits for,
  and it can be [closed](../../window/docs/closing.md#closed-in-a-campaign-level).

**One copy per folder.** To protect maps and saves the game locks `z:`, `n:` and `u:` until exit. Linux locks the
folder, Windows a hidden `port~saves.lock` file. A second copy waits three seconds for the first to finish, then ends.
Give each copy its own `HALO2_PORT_ROOT`. If you set `HALO2_PORT_DRIVE_Z`, `HALO2_PORT_DRIVE_N` or
`HALO2_PORT_DRIVE_U`, give each copy a separate folder for that drive too. These settings override the root.
A disk without folder locking cannot keep a second copy out.

At startup `port_drives_start` writes a small file in each of the three folders and removes it.
With `HALO2_PORT_DATA_CHECK` set, `port_drives_check` checks the drives before the player's game files are checked.
It creates no folders. For a missing folder it checks the nearest parent that exists.
