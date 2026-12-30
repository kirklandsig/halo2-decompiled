# Files

The console's paths on each system, the game's copies of its maps, and what a player is told when a disk is full or gone.

## Console paths

The [save folders](../../docs/saves.md) under `u:` hold profiles, game types and saved campaigns.
The two [checkpoints](../../../docs/notes/saving_and_checkpoints.md#the-two-checkpoint-copies) are
`n:\savegame0.bin` and `n:\savegame1.bin`. The game keeps its preferences in `z:\preferences.dat`.

| Console path | Host path |
| --- | --- |
| the root, Linux | `$HALO2_PORT_ROOT`, then `$XDG_DATA_HOME/halo2-port` if the path is absolute, then `$HOME/.local/share/halo2-port`. Without `HOME`, the runtime asks the system for the user's home. If none exists, it uses the program's folder as home and says so |
| the root, Windows | `%HALO2_PORT_ROOT%`, then `%LOCALAPPDATA%\halo2-port`. Without `LOCALAPPDATA`, the runtime asks Windows for that folder. If Windows gives no answer, the runtime uses `halo2-port` beside the program and says so |
| the root, Android | the app's private files folder. [Play.java](../../android/app/java/Play.java) passes `getFilesDir()` to [Bridge.java](../../android/app/java/Bridge.java). Uninstalling the app removes its saves |
| the root, Mac app | `~/Library/Application Support/Halo 2 Port/saves` by default. [The launcher](../../macos/app/launch.sh) sets `HALO2_PORT_ROOT` |
| drive `X:` | `<root>/x`, or `HALO2_PORT_DRIVE_X` if set. For example, `HALO2_PORT_DRIVE_U` replaces the whole path to `u` |
| `t:\content\NAME`, with a name the game got from its search for map packs | that map's pack, wherever the player has put it; its `patch.lvl` is that map's part of the pack's file, or a record that the runtime has made for the map ([Map packs](../../docs/map_packs.md)) |
| a path with no drive | on `d:`, the game's disc drive |
| `\`, `.` and `..` | `/`; dropped; one level up, never above the drive's folder |
| a name that is not there as it is written | on Linux the name in that folder that matches it without regard to case; the folder's list serves for a second, since the game asks for 28 missing names in a row at each start. Windows finds it itself |
| an empty path | nothing: a path that is not found |

- On Linux and Windows the player's start file uses a folder named `drives` beside the program as the default root
  if that folder exists. See [Where the saves are](../../docs/saves.md).
- [`port_settings_start`](../settings_written.h) puts `what is in here.txt` beside the settings file on Linux and
  Windows, even if a line in that file moves the drives. When changing the guide, raise `PORT_GUIDE_EDITION`.
  Its last line gives the edition and a checksum of the text so that an update can leave a player's edits alone.
- [`port_host_path`](../paths.c) translates the paths above. If you change how `port_root_folder` chooses the root,
  change the same rule in `linux/play.sh` and `linux/check-pc.sh`.
- A folder that cannot be listed (no right to read it, no room for another open file) fails with that error, and not
  as a missing file.
- On first use `port_drive_make` in `drives.c` tries to create the drive's folder. It never creates the folder
  named by `HALO2_PORT_DRIVE_D` or replaces a folder that disappeared during play. With `HALO2_PORT_DATA_CHECK`
  set it creates no folders.

## The disc drive, as a folder or an image

`d:` is a folder with the disc's files, or the image of the disc itself: `HALO2_PORT_DRIVE_D` names one or the other.
Everything of the port that reads the disc's files goes through `disc_files.c`, which answers for both: the game's own
file calls, its searches in a folder, the films and the music, the start-up loader, and the looks at the maps.

- **A file on an image** has a descriptor for the image, a starting offset and a length. In a path such as
  `/games/disc.iso/maps/fonts`, `disc_files.c` uses `HALO2_PORT_DRIVE_D` to tell where the image's name ends
  and the path inside it begins.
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
  `port_copies_compare` still compares the copy's header with the original's if it can read both in full and
  both have the `daeh` signature. It ignores the path and time of last use that the game fills in. Any other
  difference clears the copy's header. This catches a replacement at the same path with a different header. Clearing the
  header keeps the file's length, since a change of length makes the game delete later slots too.
- **The copies' full length**, 1.5 GB in all, is given before the first picture. A FAT stick writes it out as zeros,
  and Windows takes its room at once. On such a stick, and on Windows with less room than that, the runtime keeps the
  length in memory (`map_copies.c`). The file on disk ends at the last byte written. The game sees the full
  length and reads zeros beyond the end of the file.
- **Files held open by another program on Windows.** At startup the game opens the copies, its settings and the
  two checkpoint files once. The runtime waits up to 10 seconds in all for other programs to let go of them.
  Without a copy the game calls the disc dirty. Without the settings it forgets them and copies every map again.
  Without the checkpoints a death sends the player back to the start of the level.
- **Read-only files.** When the game opens a file on `z:` or `n:` for writing, `port_make_writable` in `files.c`
  clears the read-only mark a backup may have left. The port does the same for the log on Linux and the lock
  file on Windows. If the drive's folder itself is read-only, the port leaves it that way and tells the player.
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
| the disk is full | the game reports a dirty or damaged disc and ends. In a lobby everyone hears that somebody failed to load the map. After three failed copies the game stops trying that map while it keeps the failure record. A failed checkpoint goes unmentioned and a death sends the player back to the start of the level | that the disk is full and, at startup, how much room is free and how much more the map copies may need |
| the drives' folder may not be written to | the same | the folder, and what to do |
| the profiles' folder may not be written to | too many profiles | the folder, and that the game's reason is not the true one |
| the profiles' folder is not there at the start and cannot be made, as when its drive is away | too many profiles | that it is not there, and to plug the drive in and start again |
| the profiles' folder may not be listed | no profile and no saved game | that your account has no right to it, or that another program holds it |
| the folder of the game's files, or the disc image, goes away | nothing, as long as it plays from its own copies. The next level's map is copied once the drive is back ([how](../../link/docs/first_start.md#what-the-program-says-of-the-games-data)). A map that it wants to play before that gives problems reading the disc | that the folder or the image is no longer there |
| the folder of the maps' copies goes away | the game itself, while all it needs is in memory; then the last picture, until the folder is back | that the game waits for it, and that it is there again |
| too little room for a save, and the player takes the game's offer to make some (its first choice) | nothing more: the program ends | which folder's disk is full, how much the game wants, how much is free and missing, and how many saves lie there and their size |
| the player asks to make room when the game already lists 4,096 saves | the program ends | how many saves there are and how to remove some |
| another copy of the game has one of the folders | nothing: this copy ends with status 2 | which folder, and which setting gives this copy another one |

Each reason is said once for the game's files (`d:`), once for the copies of the maps and the settings (`z:`, `n:`),
and once for the rest, with what to do. The game waits for the disk of the maps' copies: when that one comes back and
goes away again, it is named again. A missing file is no fault. Reporting a failed file call leaves its result
unchanged.

**Room for the checkpoints.** At startup the game tries to [reserve space](../../../src/saves/game_state_cache.cpp)
for both files. Each gets `0x40b000` bytes, of which a checkpoint uses `0x3fe000`.

**A disk that comes back.** The game keeps its map copies, settings and checkpoints open as long as it runs.
After a disk goes away, the original file handle may no longer work. The runtime waits for the disk
and reopens the file (`lost_files.c`). Recent writes may be lost.

- The copies of the maps are on the disk before the game reads them, so it reads on. A copy in the making is made again.
- When the disk returns, [`port_file_is_whole`](../lost_files.c) checks the bytes written against a sum
  kept in memory. The checkpoint file carries no such sum. If the runtime cannot verify it, trying to restore
  it takes the player to the main menu.
- The player's own maps on `d:`, in a folder or in the disc's image, are opened anew too, but not waited for by
  themselves, since the game reads them only to copy one. When the disk of the copies is away too, as on a stick that
  holds everything, they wait with it.
- [Saves](saves.md#saved-games) wait when the disk of the copies is away too. One that is being written is written anew
  if the runtime still has it in memory.
- A call that names a file or a folder waits as well, before it looks (`port_name_waits`): on `z:` and `n:` for their
  disk, on any other drive only while the disk of the copies is away with it. It would find nothing, and the game would
  take that for the truth: no profiles in its list, or no room for a new one.
- If the disk goes away during a call to create, find, list or delete a save, `port_name_again` allows up to
  two retries. The call that creates a save also flushes its name and folders to disk. This can take a while
  on a slow stick.
- The system may remember a folder after its disk has gone. Windows can remember names in a network folder for ten
  seconds. The folder then seems to exist, but a file in it appears to be missing. To check the disk after a
  failure, `port_drive_answers` writes a small file, flushes it and removes it. If the folder is still visible
  but the disk fails this test, most calls wait up to 12 seconds, since the disk may be present and failing,
  and then stop waiting until the disk passes the test again. A read of a map's copy keeps waiting because the
  game would crash without the data. A full disk or too many open files do not count as a lost disk.
- The runtime also tests the disk when it cannot find or delete a save, or when a list skips an entry or comes
  back empty. The game then asks about individual files in each listed save. Most of those files are normally
  absent, so these searches skip the disk test. If the disk goes away between the list and the searches, the
  game may miss a save until it next lists them.
- On Windows a network path that is not found counts as a disk that fails, not as a missing file.
- A read or a write that fails on a disk that is there is not waited for. A file of `z:` or `n:` that is missing on such
  a disk is given up after two tries.
- The films are read from `d:` by the film player, which goes by the same rules (`port_host_disc_wait`). A film stands
  still while the game waits, and a button ends it as usual ([Movies](../../library/docs/movies.md#the-file)).
- The window normally handles events once a frame. While the game waits for a disk, `port_away_turn` lets it
  handle events without a new frame. The window stays responsive, its title says it is waiting for the disk
  with the saves and the player can [close it](../../window/docs/closing.md#closed-in-a-campaign-level).

**One copy per folder.** To protect maps and saves the game locks `z:`, `n:` and `u:` until exit. Linux locks the
folder, Windows a hidden `port~saves.lock` file. A second copy waits three seconds for the first to finish, then ends.
Give each copy its own `HALO2_PORT_ROOT`. If you set `HALO2_PORT_DRIVE_Z`, `HALO2_PORT_DRIVE_N` or
`HALO2_PORT_DRIVE_U`, give each copy a separate folder for that drive too. These settings override the root.
A disk without folder locking cannot keep a second copy out.

At startup `port_drives_start` writes a small file in each of the three folders and removes it.
With `HALO2_PORT_DATA_CHECK` set, `port_drives_check` checks the drives before the player's game files are checked.
It creates no folders. For a missing folder it checks the nearest parent that exists.
