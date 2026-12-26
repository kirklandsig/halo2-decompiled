# When something fails

A message says what is wrong and what to do. For more start the check, `check-pc.sh` on Linux,
`check-pc.exe` on Windows: it says what the PC lacks.

**To ask for help, send one file.** Double-click `make-report.cmd` on Windows; on Linux right-click
`make-report.sh`, "Run as a Program". (Is it not in your folder: `check-pc.exe --report`, or `sh
check-pc.sh --report`.) It leaves `report.txt` beside the program: which build this is, the settings
you changed, what the last two games said, and the check's answer. Names, folders, network addresses
and serial numbers are taken out of it, and nothing in it comes out of the game's files. Read it
before you send it. Make it before you play twice more: the words of two games are kept.

| What you see | What it is |
| --- | --- |
| nothing happens at a double click | on Linux the 32-bit libraries are missing: right-click `check-pc.sh`, "Run as a Program". On Windows the ZIP file was not unpacked |
| the menu says that downloaded content is damaged | something in one of your [map packs](map_packs.md) cannot be used. The log's lines "port runtime: map packs: ..." say which and why |
| a black window and no more | the game cannot use your copy of its files. Its lines, "port link: game data: ...", say which file is missing, cut short or of another build |
| the menus work and the game stops as a level begins | `default.xbe` is not beside the `maps` folder ("Physics library start-up values were not found") |
| the picture stands still for some seconds, mostly as a level or a match begins that you have not played on this PC | the graphics driver makes its shaders, once: the next time it has them. The sound goes on, but for scenes. If you want to leave meanwhile, close the window once and wait: closed twice before the picture moves, the game ends without saving the campaign. In a system link game a PC that stands still for more than 22 seconds is out of the match, and can join it again |
| a second or more for each picture | the processor draws. The graphics card's Vulkan driver is not there in its 32-bit form; the line "graphics: Vulkan backend ..." says what draws. With no card at all most PCs are too slow for a level |
| the game says that the disc is dirty or damaged, that you failed to load the map, or that there are too many profiles | the disk is full, or the saves' folder (`u` for the profiles) cannot be written to. The log says which |
| the game has run out of blocks and offers the dashboard | the disk of the folder `u` is full. The first choice ends the game, and a message says how much is missing; the other one goes on, and a campaign you have is still saved |
| after a death the level begins anew, not at its last checkpoint | the disk was full as the game started, so the checkpoint had no place. The log says so. Leaving the level saves it where you are |
| a gamepad does nothing | In a game begun with the keyboard, go back to the title and press start on the gamepad. Check the log and the PC check. A pad shown through another program may wait for a button press of its own. On Linux check read access (`steam-devices` on many systems). On Windows the game knows Xbox pads and their like, plus the DualShock 4, DualSense, Switch Pro Controller and Joy-Con (a left and a right one together), by cable or wireless, and, without rumble, pads made like a PlayStation's: other makers' for the PlayStation 3 and 4, those with a cable for the Switch, Logitech's with their switch at D; on Linux also the pads that the window library SDL has a line for. For any other put the controller line the log calls for in `HALO2_PORT_GAMEPAD_MAP` in `settings.txt`, or use a program that presents the pad as an Xbox pad |
| the voices are there and the music is not | the decoder is missing: `check-pc` says so, and what to install |
| no sound at all | The start files and `demo.py` use `auto`. Check the log and `check-pc` for a missing library or device. In `demo.py`, remove `--no-sound` or a silent `--driver`. For a direct run set `HALO2_PORT_SOUND_OUTPUT=auto` |
| the first start asks for your copy again and again | the sentence above the question says what is wrong with the file you chose ([link/README.md](../link/README.md), "The first start") |
| "a fixed place of the program was taken" | another program, often one that draws over games, sits where the game needs its memory. The game starts again by itself and mostly gets it. Where it does not, end that program |
| "The game's program ... is not the one of ..." | `play.cmd` or `play.sh` and the program are of two builds: one stayed from an older version, or a virus scanner took the new program away. Unpack the whole file into a new folder |
| black bars beside the picture, and above and below a scene | no fault: a console that was told nothing else shows 4:3, and its scenes have bars. `HALO2_PORT_WIDESCREEN = 1` in `settings.txt` is the console's wide picture, without either |
| in split screen, flat and pale patches with straight edges on rock and walls, which come and go with the distance; or a large machine that is one flat grey shape in the second window | no fault of the port: from two players on the console draws a wall in a cheaper form until it is large in its window, and lights a machine for the first window alone. `HALO2_PORT_SPLIT_SCREEN_DETAIL = 1` in `settings.txt` draws both as for one player |
| the picture tears | an X11 desktop on Linux that shows windows as they are drawn: `HALO2_PORT_WINDOW_VSYNC=1 sh play.sh` has each picture wait for the display |
| a setting does nothing | its line still has a `#` in front, or it cannot be used: the log says why, "port runtime: settings: ...", and after the game the text window on Windows or a message on Linux |
| the game is gone | the log says why, in words: its last line, or the one with "the game crashed" or "the program crashed". Where Linux ended it, mostly for want of memory, a message or `check-pc.sh` says so. Send `report.txt`, not the log itself: that has names of your folders in it |

The log is `log.txt`: beside the program on Windows, with the saves on Linux; a game started in a
terminal says its lines there. Among the first are the build's name and the settings of that start.
The game ends with one of these numbers. On Windows the text window says it in words and stays when
something went wrong; the status of that start is then 1, else 0.

| Status | Meaning |
| --- | --- |
| 0 | it ended by itself |
| 2 | another copy runs on one of the same folders, or a fixed place in memory could not be had |
| 3 | a crash, on Windows |
| 4 | no window could be opened |
| 5 | a time limit that was asked for |
| 6 | no copy of the game's files was given |
| 99 | a crash, on Linux |
| 130, or -1073741510 on Windows | you ended it, by its window or by Ctrl+C |

## When a virus scanner takes the program away

The port is a new program that few PCs have, so a scanner may guess. Windows's own did on a tester's
PC: it said that it had found a threat, and `halo2-port.exe` was gone from the folder. A threat's name
with `!ml` at its end stands for such a guess by machine learning; a guess can be right or wrong.

1. **Leave the scanner on.** Never switch it off for the game.
2. **Compare the ZIP file with the release page before you take anything back.** In a command prompt
   `certutil -hashfile "%USERPROFILE%\Downloads\NAME.zip" SHA256`, with the file's own name and place,
   shows its checksum. It must be the one on the release page, letter for letter.
3. **If they differ,** or the page has none, take nothing back. Delete the ZIP file and its folder and
   say so in [the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316).
4. **If they are the same,** it is the file that was put there. That is no promise that it is safe: the
   choice is yours, and the source is here to read and to build from. The scanner's list is in Windows
   Security, "Virus & threat protection", "Protection history"; "Restore" is among the entry's
   actions. Let only that one file through, and tell the issue the name the scanner gave.
