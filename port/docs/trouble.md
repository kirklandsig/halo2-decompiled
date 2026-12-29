# When something fails

Look for what you see in the table below. To check what the PC lacks, double-click `check-pc.exe`
on Windows or run `sh check-pc.sh` in a terminal in the program's folder on Linux.
Read the messages on the screen and the results in `pc-check.txt`.

**To ask for help, send one file.** Double-click `make-report.cmd` on Windows; on Linux right-click
`make-report.sh`, "Run as a Program". If that file is missing, open a terminal in the program's
folder and run `check-pc.exe --report` on Windows or `sh check-pc.sh --report` on Linux.
Look for `report.txt` beside the program. If the folder cannot be written to, look in `%TEMP%`
on Windows or [with the saves](saves.md) on Linux. The report gives the build, the settings
you changed, what the last two games said, and the check's answer. Names, folders, network addresses
and serial numbers are taken out of it, and nothing in it comes out of the game's files. Read it
before you send it. Make it before you play twice more, while the log of the game that failed is still there.

If you build the port yourself, `port/link/name_report.py` names the functions in which the game
crashed, from that report and your build ([how](../link/docs/running.md#reading-a-players-report)).

| What you see | What it is |
| --- | --- |
| nothing happens at a double click | on Linux try `sh play.sh` in a terminal in the program's folder. Run `sh check-pc.sh` there to check the 32-bit libraries. On Windows unpack the whole ZIP file and check that `halo2-port.exe` is still there |
| the menu says that downloaded content is damaged | something in one of your [map packs](map_packs.md) cannot be used. After the game the text window on Windows and a message on Linux say which one and what to do. So does the PC check |
| the game goes back to the menu as a level begins, or after a death, and a message says why | the level's data is damaged, or a part of the level has more rooms than the game can count: get it again, or a smaller version of it. A level that has too much of something else is played without the rest, and the log says what is left out. After a death the last checkpoint could not be read back: look at the disk with [your saves](saves.md) |
| a black window and no more | the game cannot use your copy of its files. Its lines, "port link: game data: ...", say which file is missing, cut short or of another build |
| the menus work and the game stops as a level begins | `default.xbe` is not beside the `maps` folder ("Physics library start-up values were not found") |
| the picture stands still for some seconds, mostly the first time a level or a match begins on this PC | the graphics driver may be making shaders. [The log](../graphics/docs/slow_frames.md) says what took the time. Sound goes on except during scenes. To quit, [close the window once and wait](../window/docs/closing.md#closed-in-a-campaign-level). In system link a PC silent for more than 22 seconds drops out of the match and can join again |
| the picture stands still and stays so, and a line says that a folder is no longer there | the stick or drive with the game's copies of the maps, its settings and its checkpoints was pulled out, or its network is down. The window's title says so too. They are in the same folder as [your saves](saves.md) unless you moved them. The game waits: plug the drive in again and it goes on from there. To quit instead, close the window twice, a second apart |
| the picture stands still for good | wait 15 seconds, so that the log gets the places where the game is. Then end the game: on Windows close its text window, on Linux press Ctrl+C where you started it or let the desktop end it. The next start still has the log. Send `report.txt` |
| the game uses the wrong graphics card | When Vulkan finds several devices, the log lists them under "Vulkan devices". If the list is missing, look for the card name on the "graphics: Vulkan backend on" line. In [settings.txt](../README.md#settings), set `HALO2_PORT_VULKAN_DEVICE` to a unique part of the card's name, matching case. Restart. See [how Vulkan chooses](../graphics/docs/vulkan.md). |
| a second or more for each picture | look for "graphics: Vulkan backend" in the log. Both "off" and "on (llvmpipe" mean the processor draws. Run the PC check to see whether a 32-bit program can use the card's Vulkan driver |
| the picture is jerky everywhere, on a PC whose graphics chip is part of the processor | the chip may be too slow for the exact way of drawing. `HALO2_PORT_VULKAN_LIGHT = 1` in `settings.txt` draws nearly the same picture with a small part of the work |
| the picture is jerky everywhere, on a phone | on the app's page Settings, set **How the game draws** to **Faster** ([more](../android/docs/playing.md#how-the-game-draws)). **Automatic** takes the faster way on Qualcomm's chips (Adreno) and on small ones. It cannot tell how fast a chip is and takes the exact way on some slow ones of other makers. If it is jerky with **Faster** too, please share a report |
| the game says that the disc is dirty or damaged, that you failed to load the map, or that there are too many profiles | Check "port runtime: drives:" for a full disk, an unwritable folder or a missing drive. Retry when the drive is back. If the [map check](../link/data_given_up.c) reports a checksum mismatch, replace the damaged map or make a fresh image from your disc. In system link also check that everyone has the [map pack](map_packs.md) |
| the game has run out of blocks and offers the dashboard | the game cannot make a save in `u`. The disk may be full or the game may already have as many saves as it can list. The first choice ends the game and a message says what to do. The other lets you go on. Do not count on a new save |
| after a death the level begins again, not at its last checkpoint | the game could not open or write its checkpoint files. Check the log for a full disk, a folder the game cannot write to or a file another program holds. Leaving a solo campaign level still saves where you are if `u` can be written; then put the fault right and restart the game |
| a gamepad does nothing | if you began with the keyboard, return to the title and press Start on the pad. Check the log and the PC check. A pad shown through another program may need a button press of its own. On Linux check read access to `/dev/input`. If the log asks for a controller line, put it in `HALO2_PORT_GAMEPAD_MAP` in `settings.txt`. See [how to give a pad a layout](../runtime/docs/gamepads.md#maps-for-pads-with-another-layout) and [which pads Windows knows](../runtime/docs/gamepads.md#gamepads-on-windows) |
| the voices are there and the music is not | the decoder is missing: `check-pc` says so, and what to install |
| no sound at all | the start files and `demo.py` use `auto`. Check the log and the PC check for a missing library or device. With `demo.py`, remove `--no-sound`. The drivers `dummy` and `offscreen` need `--sound auto` to play sound. For a direct run set `HALO2_PORT_SOUND_OUTPUT=auto` |
| sound stutters on Windows | After quitting, look for `underruns` and `frames dropped` in `log.txt`. Try raising `HALO2_PORT_SOUND_QUEUE_MS` above its default of 200. See [the queue and clock tests](../sound/docs/output.md#testing-for-gaps). |
| short holes in the sound, with the Windows program under Wine on Linux | Wine asks the sound server to keep little ahead, and a busy PC can let that run out. Try setting `PULSE_LATENCY_MSEC=100` in the environment before you start the program. One hole of about 0.1 s remains, half a minute after the start: Wine writes its registry then, and its sound waits for that. The Linux program has neither |
| the first start asks for your copy again and again | read the reason above the question. Choose the disc image or `default.xbe` beside the `maps` folder. If you play from an image, keep it in its place: if you moved it, choose it where it is now. If copying stopped halfway through, choose the same image again. The game keeps the files it finished ([the first start](../link/docs/first_start.md)) |
| "a fixed place of the program was taken" | another program, often one that draws over games, sits where the game needs its memory. The game starts again by itself and mostly gets it. Where it does not, end that program |
| "The game's program ... is not the one of ..." | `play.cmd` or `play.sh` and the program are of two builds: one stayed from an older version, or a virus scanner took the new program away. Unpack the whole file into a new folder |
| black bars beside the picture, and above and below a scene | no fault: a console that was told nothing else shows 4:3, and its scenes have bars. `HALO2_PORT_WIDESCREEN = 1` in `settings.txt`, or **Wide picture** on the Android app's page Settings, is the console's wide picture, without either on a display of 16:9. On a longer phone narrow bars stay, and **Stretch over the whole screen** on the same page takes them away |
| in split screen, flat and pale patches with straight edges on rock and walls, which come and go with the distance; or a large machine that is one flat gray shape in the second window | no fault of the port: as on the console, the game draws distant walls in less detail and uses the first window's lighting for the machine even when the second shows it at another level of detail. `HALO2_PORT_SPLIT_SCREEN_DETAIL = 1` in `settings.txt` draws both as for one player |
| the picture tears | an X11 desktop on Linux that shows windows as they are drawn: `HALO2_PORT_WINDOW_VSYNC=1 sh play.sh` has each picture wait for the display |
| a setting does nothing | remove the `#` at the start of its line in [settings.txt](saves.md) and restart the game. The game normally reads the file with the saves, not one beside the program. If you moved the saves by setting `HALO2_PORT_ROOT` in that file, keep editing the file in its old place. Check the settings near the start of the log and look for "port runtime: settings:". A value set in the environment can override the file |
| the game is gone | the log says why, in words: its last line, or the one with "the game crashed" or "the program crashed". Where Linux ended it, mostly for want of memory, a message or `check-pc.sh` says so. Send `report.txt`, not the log itself: that has names of your folders in it |

In a player's build look for `log.txt` beside the program on Windows or with the saves on Linux.
A game started in a terminal says its lines there too. With `demo.py` look for the path to `run.log`
in the terminal after the game. Among the first lines are the build's name and the settings of that start.
These are the game's exit statuses. On Windows the program that starts the game reports the result
in words. Its own status is 0 for a normal end, 1 when it reports a failure, or 2 if `play.cmd`
belongs to another build.

| Status | Meaning |
| --- | --- |
| 0 | it ended by itself |
| 2 | another copy runs on one of the same folders, or a fixed place in memory could not be had |
| 3 | a crash, on Windows |
| 4 | no window could be opened |
| 5 | a time limit that was asked for. On Linux also a request to end, by the desktop's list of programs for one |
| 6 | no copy of the game's files was given |
| 99 | a fault on Linux, or a call to a missing function in a test build |
| 130, or -1073741510 on Windows | you ended it, by its window or by Ctrl+C |
| 137, on Linux | it was ended by force: by you, by the desktop, or by Linux for want of memory |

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
