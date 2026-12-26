# Where the saves are

The console's own drives are folders on the PC. All of them lie in one place:

| Started with | The folder |
| --- | --- |
| the program, `halo2-port` or `play.sh` on Linux | `~/.local/share/halo2-port` (in `$XDG_DATA_HOME` where that is set) |
| the program, `halo2-port.exe` or `play.cmd` on Windows | `%LOCALAPPDATA%\halo2-port` |
| either, with a folder named `drives` beside the program | that folder |
| `port/window/demo.py` | `build/port/window-drives` in the checkout |

`HALO2_PORT_ROOT` names another place for any of them. In it:

| Folder | What it holds |
| --- | --- |
| `u` | your profiles and saved games: the folder to keep a copy of. `port~saves.room` in it (4 MB) keeps room for a save should the disk fill up |
| `z`, `n` | settings and checkpoints. Only the numbered cache files (two in `z`, four in `n`, about 1.5 GB in all) are map copies the game can make again |
| `d` | the game's files copied from a disc image |
| `t` and other letters | what the game works with. A folder `content` in `t` is looked through for [map packs](map_packs.md) too |
| `log.txt`, `log-before.txt` | on Linux, what the last game said and the one before it |
| `settings.txt` | what the game has to be told about your PC, for you to change ([Settings](../README.md#settings)) |
| `data-folder.txt` | where your copy of the game is; delete it to be asked again |
| `shapes.bin` | what the graphics card was asked to draw, so that the next start is ready for it |

- **To start from nothing**, delete the folder. **To keep your saves**, copy `u`.
- **A newer version** of the port finds them by itself, wherever you unpack it. Only a folder
  `drives` that you made beside the program has to come along. The first test version for Windows
  kept them in such a folder: a newer one that is unpacked near it copies them at its first start.
- **Saves of an older version go on**, campaigns too, from Linux to Windows as well: the game makes
  anew, after each load, whatever in a save belongs to one build. The oldest tried are of 2026-12-19.
  Where a version cannot take a campaign, its level begins at the start, and nothing says why.
- **A campaign for two or more keeps no place in a level**, as on a console: what stays is how far each of
  them has come. A campaign saved alone is still there afterwards.
- One game at a time uses a folder. A second one says so and ends. Two on one PC need a folder
  each: `HALO2_PORT_ROOT`, or an empty folder `drives` beside one's program.

How a save is written, and why a crash or a power cut does not cost it, is in
[Saved games](../runtime/docs/saves.md#saved-games).
