# Where the saves are

Profiles and saved games normally live in `u` under the root below.
The PC launchers [runtime/linux/play.sh](../runtime/linux/play.sh) and
[runtime/launch_windows.c](../runtime/launch_windows.c) check for a `drives` folder beside the program first.
In [paths.c](../runtime/paths.c), `port_root_folder` chooses the root and `port_drive_folder` maps each drive.

| Started with | Default root |
| --- | --- |
| `halo2-port` or `play.sh` on Linux | `$XDG_DATA_HOME/halo2-port` if `XDG_DATA_HOME` is an absolute path, otherwise `~/.local/share/halo2-port` |
| the program, `halo2-port.exe` or `play.cmd` on Windows | `%LOCALAPPDATA%\halo2-port` |
| either, with a folder named `drives` beside the program | that folder |
| Android app | the app's private files folder. [Play.java](../android/app/java/Play.java) passes `getFilesDir()` to [Bridge.java](../android/app/java/Bridge.java) for `HALO2_PORT_ROOT` |
| [Mac app](../macos/README.md) | `~/Library/Application Support/Halo 2 Port/saves` |
| `port/window/demo.py` | `build/port/window-drives` in the checkout |

On Linux and Windows, look for `settings.txt` in the root above, beside `u`. To change the root,
set `HALO2_PORT_ROOT` in the environment or, with `demo.py`, use `--root DIR`. If you set
`HALO2_PORT_ROOT` inside `settings.txt`, the drives move but the settings file stays where it was.
`HALO2_PORT_DRIVE_U` can put the saves alone elsewhere. Here is what to look for in the drives' folder.

| Folder | What it holds |
| --- | --- |
| `u` | Back up this folder for profiles and saved games. Each [profile folder](../../src/saves/README.md#profiles-and-variants) keeps progress in `profile` and the saved campaign in `auxilary.bin`. The shared file `u/port~saves.room` reserves about 4 MB for a save if the disk fills up. |
| `z`, `n` | the game's settings in `z` and checkpoints in `n`. To free up to about 1.5 GB, close the game and delete only `cache000.map` and `cache001.map` in `z` and `cache002.map` through `cache005.map` in `n`. The game makes these map copies again |
| `d` | the game's files copied from a disc image, if you chose the copy and not the folder `game files` beside the program for it. A folder `content` in it is for [map packs](map_packs.md) when you play from an image |
| `t` and other letters | what the game works with. A folder `content` in `t` is looked through for [map packs](map_packs.md) too |
| `what is in here.txt` | a guide to the folders, what to back up and what you can delete. On Linux and Windows the game puts it beside `settings.txt` and leaves your edits alone |
| `log.txt`, `log-before.txt` | on Linux, what the last game said and the one before it |
| `settings.txt` | [player settings on Linux and Windows](settings.md#the-players-file). On Android use [Settings](../android/docs/playing.md#settings). The [Mac app](../macos/README.md) uses `options.txt` one folder above `saves` |
| `settings.txt.part0`, `settings.txt.part1`, … | Temporary copies used while saving settings. After an interrupted write, the game reads `settings.txt` and skips occupied temporary names. A backup of the settings needs only `settings.txt`. |
| `data-folder.txt` | the folder or image you chose. Delete it to forget that choice. The game still looks for `HALO2_PORT_DRIVE_D` and for `maps` or `game files` beside the program before it asks |
| `shapes.bin` | what the graphics card was asked to draw, so that the next start is ready for it |
| `driver-code.bin`, `driver-code` | [work the graphics driver can reuse](../graphics/docs/shapes.md#the-drivers-finished-code-kept-from-start-to-start). You can delete both to make room |

- **To keep your saves**, close the game and copy `u` somewhere else. To have them back, close the game and copy
  its contents into `u`. **To start without profiles or saves**, close the game and move the contents of `u` (or the
  folder named by `HALO2_PORT_DRIVE_U`) to a backup. Leave `u` in place so Windows skips the search for older saves.
- **If the game stopped while you were renaming a profile**, leave both folders in place. Reconnect the
  drive, make sure it has free space and start the game again. A file whose name starts with `savename.old-`
  tells the game which folders go together. With that file, the game finishes the move if the new profile
  is whole and restores the old name otherwise. An empty folder can stay for a day in case files are still
  coming from another PC. If the disk was too full for the name file to change, both names may appear.
  Back up `u` and check your campaign under the old name before removing an incomplete copy.
- **An old name may stay in the list** after a rename or a delete, since the game keeps a save when in doubt: two players
  changed names at once, the new name could not be written, or another program held the save. Once the drive works and
  has room, check which of the two has your campaign and delete the other in the menu.
- **Everything in one folder**, on a USB stick for example: make an empty folder named `drives` beside the program
  before you start it. Profiles, saved games, `settings.txt` and the cache are then in it. What you have in the usual
  place already you can move into it while no game runs. Your copy of the game can come along as well: choose `game files`
  beside the program at [the first start](playing.md#the-first-start), before you make `drives`. With `drives` there an image's files go to `drives/d`.
- **To add a save from another PC**, close the game and copy the save's folder, such as `00000001`, into `u`. If that
  number is taken, give the copy one that is free and higher than your own: eight digits, from 0 to 9 and A to F in
  capitals. The game skips [folder names longer than 15 bytes](../runtime/docs/saves.md#saved-games). If two of your profiles or game types then
  have the same name, the game appends a number to one name the next time it starts. In menus and in play, the
  number identifies the copy in the higher-numbered folder. Each profile keeps its own settings and its own campaign.
- **The same saves on two PCs.** Have your sync program keep the two `u` folders the same. Before you start
  syncing, close both games. Each PC numbers its saves from `00000001`. If both PCs have saves already, give the
  folders of one of them numbers that the other does not have, as above, or one PC's save replaces the other's.
  After playing on one PC, close the game and wait until everything is copied
  before you play on the other: if the game runs on both, the one that saves last replaces the other's campaign. A
  profile that you delete on one PC while the other plays with it comes back once the other game writes to it.
  Some of these programs keep a file that was replaced, beside the other and with `conflict` or the PC's name in its own
  name. If that is the campaign you want, close the game, move `auxilary.bin` out of the folder and give the kept file
  that name.
- **A save that is missing from the menu, comes back after you deleted it, or cannot be made:** another program may be
  holding a file of it, such as a backup, a virus scanner or a folder kept the same on two PCs. The game leaves alone what
  it cannot read, and the log names the save's folder. Close that program or wait a moment, then open the menu again.
- **A newer version** finds the usual saves wherever you unpack it. If you keep them in `drives`
  beside the program, move that folder beside the new program, and `game files` too if you have it. On Windows, if the usual `u` folder
  does not exist yet, the first start also looks for an older copy nearby and copies its saves.
- **Saves work across versions and between Linux and Windows.** If a build cannot read the saved
  state of a campaign, the level starts from the beginning without a warning.
  [What must still match](../link/docs/checks.md#a-campaign-saved-by-another-build). The level also starts from the
  beginning if its own file was changed since the save, and then the log says so.
- **A campaign for two or more keeps no place in a level**, as on a console: what stays is how far each of
  them has come. A campaign saved alone is still there afterwards.
- **Two games on one PC.** Unpack the port into a second folder. Make an empty folder named
  `drives` beside the second program. Start both and give the second the same copy of the game.
  Each now has its own saves. On Windows even the two programs need separate folders for their logs.

[Saved games](../runtime/docs/saves.md#saved-games) explains how the port protects a save and when a full disk
puts the old save at risk.
