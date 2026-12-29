# Where the saves are

The console's own drives are folders on the PC. All of them lie in one place:

| Started with | The folder |
| --- | --- |
| `halo2-port` or `play.sh` on Linux | `$XDG_DATA_HOME/halo2-port` if `XDG_DATA_HOME` is an absolute path, otherwise `~/.local/share/halo2-port` |
| the program, `halo2-port.exe` or `play.cmd` on Windows | `%LOCALAPPDATA%\halo2-port` |
| either, with a folder named `drives` beside the program | that folder |
| `port/window/demo.py` | `build/port/window-drives` in the checkout |

`HALO2_PORT_ROOT` names another folder for the drives. If you set it in `settings.txt`, the settings
file itself stays where it was. Here is what to look for in the drives' folder.

| Folder | What it holds |
| --- | --- |
| `u` | your profiles and saved games: the folder to keep a copy of. `port~saves.room` in it (4 MB) keeps room for a save should the disk fill up |
| `z`, `n` | settings and checkpoints. To free about 1.5 GB, delete only `cache000.map` and `cache001.map` in `z` and `cache002.map` through `cache005.map` in `n`. The game makes these map copies again |
| `d` | the game's files copied from a disc image, if you chose the copy. A folder `content` in it is for [map packs](map_packs.md) when you play from an image |
| `t` and other letters | what the game works with. A folder `content` in `t` is looked through for [map packs](map_packs.md) too |
| `log.txt`, `log-before.txt` | on Linux, what the last game said and the one before it |
| `settings.txt` | what the game has to be told about your PC, for you to change ([Settings](../README.md#settings)) |
| `data-folder.txt` | where your copy of the game is, a folder or an image; delete it to be asked again |
| `shapes.bin` | what the graphics card was asked to draw, so that the next start is ready for it |

- **To keep your saves**, close the game and copy `u` somewhere else. To have them back, close the game and copy
  what is in that copy into `u`. **To start from nothing**, delete
  the drives' folder. This also deletes any files copied from a disc image into `d` and any map packs there.
- **Everything in one folder**, on a USB stick for example: make an empty folder named `drives` beside the program
  before you start it. Profiles, saved games, `settings.txt` and the cache are then in it. What you have in the usual
  place already you can move into it while no game runs.
- **To add a save from another PC**, close the game and copy the save's folder, such as `00000001`, into `u`. If that
  number is taken, give the copy one that is free and higher than your own: eight digits, from 0 to 9 and A to F in
  capitals. The game sees no folder whose name is longer than 15 characters. If two of your profiles or game types then
  have the same name, the next start of the game puts a number behind the name of the one whose folder has the higher
  number, in the menus and in play. Each profile keeps its own settings and its own campaign.
- **The same saves on two PCs**, in a folder that a program keeps the same on both. The first save of every PC lies in a
  folder `00000001`. If both PCs have saves already, first give the folders of one of them numbers that the other does not
  have, as above, or one PC's save replaces the other's. Then close the game on one PC and wait until everything is copied
  before you play on the other: if the game runs on both, the one that saves last replaces the other's campaign. A
  profile that you delete on one PC while the other plays with it comes back once the other game writes to it.
  Some of these programs keep a file that was replaced, beside the other and with `conflict` or the PC's name in its own
  name. If that is the campaign you want, close the game, move `auxilary.bin` out of the folder and give the kept file
  that name.
- **A save that is missing from the menu, comes back after you deleted it, or cannot be made:** another program may be
  holding a file of it, such as a backup, a virus scanner or a folder kept the same on two PCs. The game leaves alone what
  it cannot read, and the log names the save's folder. Close that program or wait a moment, then open the menu again.
- **A newer version** finds the usual saves wherever you unpack it. If you keep them in `drives`
  beside the program, move that folder beside the new program. On Windows, if you have no saves
  in the usual place yet, the first start also looks for an older copy nearby and copies its saves.
- **Saves work across versions and between Linux and Windows.** If a build cannot read the saved
  state of a campaign, the level starts from the beginning without a warning.
  [What must still match](../link/docs/checks.md#a-campaign-saved-by-another-build). The level also starts from the
  beginning if its own file was changed since the save, and then the log says so.
- **A campaign for two or more keeps no place in a level**, as on a console: what stays is how far each of
  them has come. A campaign saved alone is still there afterwards.
- **Two games on one PC.** Unpack the port into a second folder. Make an empty folder named
  `drives` beside the second program. Start both and give the second the same copy of the game.
  Each now has its own saves. On Windows even the two programs need separate folders for their logs.

How a save is written, why a crash or a power cut does not cost it, and the one case on a full disk in which it can, is
in [Saved games](../runtime/docs/saves.md#saved-games).
