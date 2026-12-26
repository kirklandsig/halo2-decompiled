# The native port

This folder makes Halo 2 a program of your own PC: the game's decompiled source, built with another compiler
than the console's, and native code in the place of the console's libraries. It needs no emulator, no console
firmware and no BIOS. You need your own copy of the game to play.

**This is the original game as it was.** The port is made to preserve it, so on Windows and Linux it
shows and plays the game as the console did: the console's picture, enlarged to your window and no
finer, 30 pictures a second, the console's rules and menus. The few settings there are tell it about
your PC: where your files are, a window or the full screen, the devices, the keys. Three more are off
until you ask for them: the wide picture, which the console had among its own settings; aiming with the
mouse itself; and, as an experiment, a campaign on one screen for three or four. Others are welcome to
build on it and to add what this port leaves out, under the terms of the [LICENSE](../LICENSE).

The port keeps the [matching build](#rules) intact. What the console gave the game comes from the folders here:
Vulkan or the processor for the graphics, the PC's sound, files, clock, threads, gamepads and network.
Where the port fits in the project is in [Native port](../docs/RECOMPILING.md#native-port).

For a player: [What works](#what-works-today), [Getting it and starting
it](#getting-it-and-starting-it), [Map packs](#map-packs), [Your saves](#where-the-saves-are), [When something
fails](#when-something-fails), [Settings](#settings). For work on the port: [First steps for
work](#first-steps-for-work) and all that follows it.

## What works today

| | |
| --- | --- |
| The menus | all of them, with profiles, settings, game types and the lobbies |
| The campaign | fifteen levels with scenes and saves, alone or in split screen for two (as an experiment for three or four, by a [setting](#settings)). The [driver](play/README.md) finished the first seven on easy. Runs of the last eight used test settings and help with movement |
| Split screen | up to four players on one PC, a gamepad each or the keyboard for one of them |
| System link | up to four players per copy, sixteen in all (for example, twelve on three PCs). Two Windows PCs have played together. Tests on one PC mix Linux and Windows copies ("System link", below) |
| Map packs you own | the game's own feature for downloaded maps: put yours into a folder ([Map packs](#map-packs)). Tried with packs made from the disc's maps. Nobody knows yet whether the ones that came with the game's later updates run on the disc's version |
| Sound and music | stereo or six speakers. The music needs a decoder your system has or can install |
| Keyboard and mouse | they stand for a gamepad, so every control works |
| Linux and Windows | both programs come from the same source and are made on Linux |
| [Mac](macos/README.md) | Apple Silicon, built on a Mac. It has been played past the first level on one, with sound and a gamepad; no network play yet |
| [Android](android/README.md) | 64-bit ARM, touch or gamepads. Build with `--decoder` for music and films. It runs at console speed on a Retroid Pocket 6. A slower phone falls behind. Use **Share report** after a slow or interrupted run |
| The online service | not there: nobody signs in, no matchmaking, no friends |
| The game's films | play with sound when `bink` is beside `maps` and the decoder is available. Linux uses the system's decoder. On Windows include it when building the folder (below). Otherwise the game skips the films |

**How well it is tried.** People have played it on at least four Windows PCs, among them two with
Windows 11, a GeForce RTX 3070 in one and an RTX 4090 in the other, and one with Windows 10 and a
Radeon RX 9060 XT. The one with the RTX 3070 keeps a steady 30 pictures a second in play, as the
console did, and 60 in the menus. A tester has played the campaign from its first level to its end on
Windows. Split screen works, and so does system link, between two Windows PCs and between three copies
on one. Two faults they reported are mended, and the player with the RTX 4090 has confirmed both: an
echo on the sounds, and dark stripes in dark places. On the Radeon card, which showed the stripes too,
nobody has looked again yet. Nobody has told of a Linux PC with a graphics card, nor of most kinds of
gamepads: all else on record are the port's own tests, on one Linux PC where the processor draws, with
the Windows program under Wine. ["What only a Windows PC can show"](#what-only-a-windows-pc-can-show)
lists what is worth a look on yours; [the testers'
issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) is the place to say how it went.

## Getting it and starting it

[Play it](../README.md#play-it) lists the Windows, Android and Mac downloads.
On Windows unpack the whole ZIP and open `READ ME FIRST.txt`.
If the program disappears, see [virus scanners](#when-a-virus-scanner-takes-the-program-away).

Build Linux, Windows and [Android](android/README.md#build) on 64-bit Linux.
Build for [Mac](macos/README.md) on an Apple Silicon Mac.

You need **your own copy of the game**, in one of two forms:

- the **image of the disc**, one file. The folder for a player, below, takes it and copies the
  game's files out of it once, about 4 to 5 GB.
- a **folder with the disc's files**: the `maps` folder, whole, with its map files and the `fonts`
  folder; `default.xbe` beside it, from which the port reads some start-up values of the physics
  (without it the menus work and the game stops as a level begins); and beside both the films'
  folder, `bink`, without which the films are passed over.

The port only reads these files. Its own copies of the maps and your saves take about 2 GB more.

### On Linux

1. Install the tools. On Debian and Ubuntu:

       sudo dpkg --add-architecture i386 && sudo apt update
       sudo apt install python3 git clang lld llvm binutils g++-multilib
       sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
       sudo apt install libavcodec60:i386

   For a build alone, the first two lines suffice. To play, install the 32-bit
   libraries too. For NVIDIA, use your driver's 32-bit package in place of
   `mesa-vulkan-drivers:i386`. The last line adds music and films on Ubuntu 24.04.
   See [packages for other releases](sound/README.md#the-games-music).

   Check `clang --version`. The tested versions are Clang and LLVM 18, GCC 13
   and Python 3.12. Clang 21 builds the game too, but at two tested places it rounds
   a number otherwise than the console. For the exact game, or if another Clang fails, run

       sudo apt install clang-18 lld-18 llvm-18
       export PATH=/usr/lib/llvm-18/bin:$PATH

2. Get the source. For a fork, use its clone URL instead.

       git clone https://github.com/kirklandsig/halo2-decompiled.git
       cd halo2-decompiled

   For a fork, [check the build](#first-steps-for-work) now. Only play needs game files.

3. To play, stay in the repository root in a desktop terminal. If you have a disc image, unpack it first.

       python3 tools/xiso_extract.py "Halo 2.iso" copy

   Each file prints with its SHA-256. Use the folder that contains `maps` for
   `--data` or `HALO2_PORT_DRIVE_D`. With the folder above, run

       python3 port/window/demo.py --data copy

   The terminal lists missing libraries and the graphics device. The first run
   builds the game. Later runs build only what changed. See [window options](window/README.md).

   After the film or loading screen, press Escape at the title. Press Enter to
   create a profile and Escape to accept the suggested name. Choose "Don't Sign In"
   to reach the main menu. The demo stops after a day unless you set `--seconds`.
   The player folder has no time limit.

### A folder for a player, for Linux and for Windows

From a Git clone on Linux, run one of these commands. Each makes a folder and an archive.

    python3 port/link/player_folder.py --linux ~/halo2
    python3 port/link/player_folder.py --windows ~/halo2-windows

For Windows add `sudo apt install libwine:i386` for the library lists. To include the film decoder
in the Windows folder and ZIP, add `--film-decoder OUT` where OUT is the [decoder build](library/README.md#movies) folder.

| | On Linux | On Windows |
| --- | --- | --- |
| 1. Unpack | the whole `.tar.gz` | the whole ZIP file: nothing runs from inside it |
| 2. What the PC lacks | `check-pc.sh`, right-click, "Run as a Program" | `check-pc.exe`, a double click |
| 3. Play | a double click on `halo2-port` | a double click on `halo2-port.exe` |

Choose the disc image or `default.xbe` at the first start, or drop it on the program: the game remembers it. `play.sh`
and `play.cmd` in the folder start the same game. `READ ME FIRST.txt` has the controls, and
[the folder guide](link/README.md#a-folder-for-a-player-on-windows-and-on-linux) what each system needs.

- **Linux** needs 32-bit libraries. The runtime targets glibc 2.34. A packaged build can require 2.35.
  Red Hat 10 and openSUSE Leap 16 lack required 32-bit packages. `sh play.sh --menu` puts the game in the desktop's menu.
- **Windows:** it has to be a 64-bit one, with the graphics card's current driver, which brings
  Vulkan. The editions with an N in their name need the Media Feature Pack for the music.

### The keys

| To | Press |
| --- | --- |
| start from the title; open the menu in a level | Escape |
| move in a menu, choose, go back | the arrow keys, Enter, Backspace |
| move; move slowly | W, A, S, D; left Shift held with them |
| look; fire; throw a grenade | the mouse; its left button; its right button |
| jump; the action button; the melee hit | Space; E or R; Q |
| Y; black and white | 1 or the wheel; G and F |
| press the left stick; the right stick | left Ctrl or C; Z or the middle button |
| full screen | F11 or Alt+Enter |

The keys stand for a gamepad's controls ([window/README.md](window/README.md) has each, and how to
change them). Whoever presses first at the title, keyboard or gamepad, is player one. A fourth
gamepad is the keyboard's player's too; with `HALO2_PORT_WINDOW_PLAYER=first` the first one is.

**To quit**, close the game window once and wait. Leave the text window open. In a solo campaign this saves your last
checkpoint. In System Link it leaves the session. Ctrl+C skips both steps.
See [what happens on close](window/README.md#closed-in-a-campaign-level).

### System link

Linux and Windows include networking unless built with `--no-online-native`. System Link in the
main menu finds other PCs that run the port on the same network, but no real consoles: the port has
its own form of the packets. The steps for everybody, the firewall's too, are in
[online/README.md](online/README.md#playing-together-on-a-home-network).

A PC can be on several networks at once: a VPN, two network cards, a virtual machine. The game looks
on all of them. If you and the others still do not find each other, keep it to one: write this PC's
address on *their* network into `settings.txt` ("Settings"), as in `PORT_ONLINE_ADDRESS = 192.0.2.7`.
On Windows `ipconfig` in a command prompt shows it as "IPv4 Address"; on Linux `ip -4 address` does.

**Over the internet:** a program that joins PCs in different places into one private network makes System
Link work between them. A tester did it with Radmin VPN and no setting: make a room, let every PC join it,
and the game appears in the list.

### Map packs

The game reads downloaded map packs by itself, and so does the port. The packs are never a part of
this project: they have to be your own, from your own console.

On the console each pack is a folder. It holds:

| Files | What they are |
| --- | --- |
| one or more that end in `.map` | the maps, some 50 MB each |
| `patch.lvl` | what the game's menu shows of a map: its name, its words and its picture |
| `patch_v3.lvl`, in a pack with several maps | the same for each of its maps, as far as its size tells |
| `ContentImage.xbx`, `contentmeta.xbx` | for the console's own pages. The game does not need them |

1. Make a folder named `content` beside your copy's `maps` folder. If you gave the game a disc image,
   both lie in the folder `d` in [the folder of your saves](#where-the-saves-are).
2. Put each pack into `content` as a folder of its own, with all its files. Rename no file in it. The
   folders may have any names, also the letters and digits that a console gives them. A folder that
   holds several packs is good too:

       maps/
       content/
         first pack/
           patch.lvl
           (its map file)
         more packs/
           4d2f01/
             patch.lvl
             patch_v3.lvl
             (its map files)

3. Start the game. The maps are in the list of a custom game, on one screen and in system link. A pack
   with several maps shows them all.

- **In a system link match everybody needs the same pack,** and a version of the port that has this page. The
  folders' names may differ. While one PC lacks the pack, no match on its maps starts, and that PC's lobby
  says "You failed to load the map".
- **The menu says that downloaded content is damaged** when something in one of the folders cannot be used. The
  other maps can be played all the same. The log says which pack it is and why, in the lines that begin with
  "port runtime: map packs:". Take that folder out, or copy the pack again.
- **A map is missing in the list** though the log calls it good: some maps stay hidden until your profile
  has reached the campaign's last level, as one of the disc's own does.
- **The match does not begin, or ends at once:** the map may be made for another version of the game. This is the
  disc's version, and it loads only maps made for it. The log says so. Please tell [the testers'
  issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) how it went, with `report.txt`. Of your
  packs it has numbers alone, no names.

## Where the saves are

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
| `t` and other letters | what the game works with. A folder `content` in `t` is looked through for [map packs](#map-packs) too |
| `log.txt`, `log-before.txt` | on Linux, what the last game said and the one before it |
| `settings.txt` | what the game has to be told about your PC, for you to change ("Settings") |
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

## When something fails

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
| the menu says that downloaded content is damaged | something in one of your [map packs](#map-packs) cannot be used. The log's lines "port runtime: map packs: ..." say which and why |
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
| the first start asks for your copy again and again | the sentence above the question says what is wrong with the file you chose ([link/README.md](link/README.md), "The first start") |
| "a fixed place of the program was taken" | another program, often one that draws over games, sits where the game needs its memory. The game starts again by itself and mostly gets it. Where it does not, end that program |
| "The game's program ... is not the one of ..." | `play.cmd` or `play.sh` and the program are of two builds: one stayed from an older version, or a virus scanner took the new program away. Unpack the whole file into a new folder |
| black bars beside the picture, and above and below a scene | no fault: a console that was told nothing else shows 4:3, and its scenes have bars. `HALO2_PORT_WIDESCREEN = 1` in `settings.txt` is the console's wide picture, without either |
| in split screen, flat and pale patches with straight edges on rock and walls, which come and go with the distance; or a large machine that is one flat grey shape in the second window | no fault of the port: from two players on the console draws a wall in a cheaper form until it is large in its window, and lights a machine for the first window alone. `HALO2_PORT_SPLIT_SCREEN_DETAIL = 1` in `settings.txt` draws both as for one player |
| the picture tears | an X11 desktop on Linux that shows windows as they are drawn: `HALO2_PORT_WINDOW_VSYNC=1 sh play.sh` has each picture wait for the display |
| a setting does nothing | its line still has a `#` in front, or it cannot be used: the log says why, "port runtime: settings: ...", and after the game the text window on Windows or a message on Linux |
| the game is gone | the last line of the log says why, in words. Where Linux ended it, mostly for want of memory, a message or `check-pc.sh` says so. Send `report.txt`, not the log itself: that has names of your folders in it |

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

### When a virus scanner takes the program away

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

## Settings

None is needed to play: the start files choose the window, the graphics card and the sound, and everything
about the game itself is in its own menus, as on the console. What a PC may have to be told, the network
among it, is in one text file, `settings.txt`, in the folder of the saves ("Where the saves are"): on Linux
`~/.local/share/halo2-port/settings.txt`, on Windows `%LOCALAPPDATA%\halo2-port\settings.txt`. The game
writes it at its first start with every line below, each switched off by a `#` in front. To change one, open
the file with any editor, take the `#` away, put your value behind the `=` and start the game again:

    HALO2_PORT_WINDOW_FULLSCREEN = 1

| Setting | Values, and what they do | By itself |
| --- | --- | --- |
| **Your files (`runtime/`, `library/`, `link/`)** | | |
| `HALO2_PORT_DRIVE_D` | the folder that holds your copy's `maps` folder, and beside that `bink`, the films' folder; it is only read. Or the image of your disc, whose files are copied once. The start files find it themselves: they ask you and remember it |  |
| `HALO2_PORT_XBE` | your copy's executable, where it is not `default.xbe` in that folder |  |
| `HALO2_PORT_ROOT` | the folder for saves and the copies of the maps. In the settings file it moves those and not the file itself |  |
| `HALO2_PORT_DRIVE_U`, `HALO2_PORT_DRIVE_Z` | one of the console's drives in a folder of its own: `U` has the profiles and saved games, `Z` the copies of the maps; any other letter goes too |  |
| **The window and the graphics card (`window/`, `graphics/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_FULLSCREEN` | `1`: full screen from the start; `0`: a window. In the game F11 or Alt+Enter switches | `0` |
| `HALO2_PORT_WIDESCREEN` | `1`: the wide picture, 16:9, as on a console set to widescreen: a level shows more to the sides, its scenes have no black bars, and two players on one screen sit side by side. The menus, the letters and the films become a third wider. `0`: the normal picture, 4:3 | `0` |
| `HALO2_PORT_SPLIT_SCREEN_DETAIL` | `1`: in split screen walls and surfaces are drawn in full detail far away too, and vehicles and machines have their light in every window, as with one player; costs a little speed (with three players 2 in a hundred more work for the pictures of a canyon in the campaign, and 11 where a great machine stood in all three windows). `0`: as on the console, where walls get flat and paler from some way off, and a machine can be one flat shape in the second window | `0` |
| `HALO2_PORT_GRAPHICS` | what draws, `vulkan`: the graphics card, which the start files ask for; `software`: the processor, many times slower | `software` |
| `HALO2_PORT_VULKAN_DEVICE` | which graphics card, by a part of its name, where the PC has more than one |  |
| **The sound device and the headset (`sound/`, `online/`)** | | |
| `HALO2_PORT_SOUND_OUTPUT` | Use `off` for silence. The start files use `auto`. Choose `pulse` or `alsa` on Linux or `windows` on Windows to select a device interface. |  |
| `HALO2_PORT_SOUND_ALSA_DEVICE` | which device, for `alsa` |  |
| `PORT_ONLINE_HEADSET`, `PORT_ONLINE_HEADSET_MICROPHONE`, `PORT_ONLINE_HEADSET_EARPIECE` | who has a headset, `0` who plays with the keyboard, `1` the first gamepad, to `3`; its two ends, `host` for the PC's own sound, or a file. To talk, set all three |  |
| **The network (`online/`)** | | |
| `PORT_ONLINE_ADDRESS` | the one address of this PC that system link uses, such as `192.0.2.7`: for a PC on several networks at once (a VPN, two network cards, a virtual machine) that does not find the others, the one it has on their network; `off`: none; unset: all of its networks |  |
| `PORT_ONLINE_BROADCAST` | the other PCs' addresses, such as `203.0.113.11`, with commas between them, where the router or a VPN between two homes keeps back what is sent to everybody (the other PC's address in the VPN; one of the two PCs is enough): only these are asked then; unset: everybody on the network |  |
| **The mouse, the keys and the gamepads (`window/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_MOUSE` | the mouse's speed, 0 to 100, such as `1.5`: a higher number turns faster. The look sensitivity in the game's own menu counts on top | `1` |
| `HALO2_PORT_WINDOW_MOUSE_AIM` | `1`: the mouse aims by itself, by an angle for each step of its motion: 20 steps are one degree at a mouse's speed of 1, and the look sensitivity in the game's menu does not count. The game then gives no help with the aim. `0`: the mouse stands for the right stick | `0` |
| `HALO2_PORT_WINDOW_FULLSCREEN_KEY` | the key for full screen, beside Alt+Enter (`none`: no key) | `f11` |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | your own keys: a button of the gamepad, a colon and the key, with commas between, such as `lefttrigger:f, white:v, rightstick:mouseright`. A button you name has just the keys you give it, and all else stays. The page beside the game has the names (`window/README.md`, "Your own keys"), and the log says which part it could not use. The second one is a file of such lines |  |
| `HALO2_PORT_WINDOW_PLAYER` | `first`: the keyboard and the first gamepad are one player's; unset: each is a player of its own |  |
| `HALO2_PORT_GAMEPADS` | `0`: no gamepad of the PC is looked for | `1` |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `1`: X and Y the other way round; `0`: never; unset: as each kind of pad needs it |  |
| `HALO2_PORT_GAMEPAD_MAP`, `HALO2_PORT_GAMEPAD_MAP_FILE` | lines for a pad of another layout, in the form of SDL's list of game controllers; the same in a file |  |
| **The campaign on one screen (`runtime/`)** | | |
| `HALO2_PORT_CAMPAIGN_PLAYERS` | Experimental: `3` or `4` players in a campaign on one screen; `2`: the original game. The levels are made for two. All begin together and come along where a script moves the first two, and the computer's friends know all of them. Where a level has machines for two alone, as in the seventh level's flight, three and four wait until one of the two gets out. No later level was played to its end by more than two | `2` |
| **The log (`runtime/`)** | | |
| `HALO2_PORT_LOG` | `0`: no log on Linux, and no message windows on either system | `1` |
| `HALO2_PORT_LOG_MB` | how long the log may get, 1 to 2000 MB (`0`: no limit); past it the middle is left out | `8` |

- The game never writes over what you put there. A newer version adds its new settings at the end.
  To have a new file, delete the old one.
- Names of folders and files are written as they are, with spaces and letters of any language,
  with or without quotation marks around them. One that is no whole path is looked for beside the
  file, and `~/` is the home folder on Linux.
- The last line of a name counts. Only a whole line can be a remark: a `#` behind a value is a
  part of the value. The file may be saved as UTF-8 or UTF-16, with the line ends of any system.
- A line that cannot be read, a name that is none of these and a value out of range give one line
  each in the log, and the game's own value counts.
- Your file goes before what a player's start chooses by itself. `demo.py` goes before the file with what draws and
  with the sound.
- An environment variable of the same name goes before the file, for one start:
  `HALO2_PORT_WINDOW_FULLSCREEN=1 sh play.sh`, or on Windows `set HALO2_PORT_WINDOW_FULLSCREEN=1`
  in a command prompt before `play.cmd`.

## First steps for work

Follow [On Linux](#on-linux) through step 2. From the repository root, run

    python3 port/link.py --check-tools
    python3 port/link.py --tag work --game-opt 2 --port-opt 3 --reuse --reach --loops

The first command should print `every tool this link needs is installed`.
The second builds `build/port/work/image-run.elf` and writes `summary.txt`
beside it. Repeat the second command after your edit. Check the lists for
new problems and run the [tests](#the-tests) for the folder you changed.

For a change that should leave the game code alone, run
`python3 port/link/same_objects_test.py` before committing. Look for `ok` on both builds. It compares
[Clang objects with HEAD](link/README.md#a-change-that-must-change-nothing).
Only the [console checker](../README.md#build-and-check) verifies retail bytes.

To play with the same build and the [unpacked folder](#on-linux) named `copy`, run

    python3 port/window/demo.py --tag work --data copy

## The folders

The port builds the game from `src/` and `include/`.

| Folder | What it is | Its README |
| --- | --- | --- |
| `compat/` | the compiler layer: Microsoft's keywords, vector types and C library names for another compiler. Its files say what each is for; "The compiler" and "The C library" below say why | this one |
| `platform/` | the headers in the place of the console's libraries: each name the game calls, declared as the game uses it | the head of each header |
| `runtime/` | files, threads, clock, memory, saves, gamepads, the log, the start on both systems, the start files and both PC checks | [runtime/README.md](runtime/README.md) |
| `graphics/` | the graphics device: on the graphics card by Vulkan, or on the processor | [graphics/README.md](graphics/README.md) |
| `sound/` | the sound device, its mixer, the music, the PC's sound outputs | [sound/README.md](sound/README.md) |
| `window/` | the window, the keyboard and mouse, and `demo.py`, the one command that builds and plays | [window/README.md](window/README.md) |
| `online/` | the network, the headset, and the answers the online service gives when it is not there | [online/README.md](online/README.md) |
| `library/` | the other library calls: films, packed blocks, the network's memory, the physics' start-up values | [library/README.md](library/README.md) |
| `link.py`, `link/` | builds the game and the port into one program for Linux or Windows, runs it, and lists what it lacks | [link/README.md](link/README.md) |
| `probe.py` | compiles each game file with each compiler and groups what fails | "Running the probe", below |
| `play/`, `winplay/` | programs that play the campaign by themselves, on Linux and under Wine | [play/README.md](play/README.md), [winplay/README.md](winplay/README.md) |
| `menus/` | a program that goes every way through the menus | [menus/README.md](menus/README.md) |
| `speed/` | where the time of a frame goes | [speed/README.md](speed/README.md) |
| `longrun/` | what wears out in days of play | [longrun/README.md](longrun/README.md) |
| `checks/` | the game built and played under the compiler's address checker and its undefined-behaviour checker, and two builds of it compared tick by tick | [checks/README.md](checks/README.md) |
| `android/` | the app for 64-bit ARM phones around the game's library, built and checked on Linux | [android/README.md](android/README.md) |
| `macos/` | the whole game on a Mac with Apple Silicon | [macos/README.md](macos/README.md) |

`link.py` takes every C and C++ file that lies directly in one of these folders into the program,
but for the tests (`*_test.*` and their helpers). What must stay out lies one folder further down.

## The compiler

The port is built by **clang with Microsoft's object layout**: `i686-pc-windows-msvc` for Windows,
`i686-pc-windows-msvc-elf` (the same layout in ELF objects) for Linux. `probe.py` holds the
command shared with `link.py`, including `compat/float_unit.py` for optimised game files.

| Flag | Why |
| --- | --- |
| the target, `-fms-compatibility-version=13.10` | a pointer to a member function takes 4 bytes, and every class has the size the game's own checks ask for |
| `-fms-extensions -fms-compatibility -fasm-blocks` | Microsoft's keywords, its looser rules and its `__asm` blocks, read as they are |
| `-Xclang -fno-wchar` | `wchar_t` is `unsigned short`, 16 bits; `compat/msvc.h` names it |
| `-Xclang -fdefault-calling-conv=fastcall`, `-msse2` | the console build compiles each file with fastcall as the default (`/Gr`). Some functions name the convention in one file and not in another, so the port has to have the same default. clang has it only with SSE2 on |
| `-std=gnu++11` | clang reads a `__stdcall` destructor defined outside its class (`saved_game_progress.cpp`) from C++11 on |
| `-fno-exceptions -fno-rtti` | the game uses neither |
| `-fcheck-new` | a new object is made only if there was memory for it, as in the console's code |
| `-fno-builtin-exp2` | clang writes `pow(2.0, x)` as a call of `exp2` where it takes the target's C library to have one: for the Linux objects it does, for the Windows objects it does not. With the flag both programs call `pow`, and nothing else in an object changes |
| `-fno-builtin-wcslen` | clang 21 makes a call of `wcslen` out of a loop that looks for the end of a text. The game's characters have 2 bytes and those of Linux's function 4, so it would find another end. Clang 18 writes no such call |
| `-fno-strict-aliasing -fno-strict-overflow -fno-delete-null-pointer-checks -fno-strict-return -fno-finite-loops` | things clang takes for impossible and the game does: a value read as another type, a sum that wraps, a test of `this` for null, a function that ends with no value |
| `-fmax-type-align=4` | a vector read through a pointer may lie anywhere. The game builds some in stack buffers that only the console's frames happened to align |
| `-Wno-error=address-of-temporary`, `-Wno-c++11-narrowing` | two forms Microsoft's compiler takes |
| `-no-pie` at the link | code for Microsoft's targets has fixed addresses |
| `-DGAME_BUILD=1` | the whole game, as `tools/game_build.py` builds it, and not the checker's single functions |

The port's own C files are code of the host, built for `i686-linux-gnu` or `i686-pc-windows-msvc`
with `-msse2 -mfpmath=sse`. On Linux they also need `-mstackrealign`: the game keeps its stack
aligned to 4 bytes, the host's code expects 16.

## The C library

The game calls some 70 functions of the C library. `compat/` has its own small headers for them, each
with only the names the game uses and every function `__cdecl`: with the fastcall default, the host's
headers would have the game pass its arguments in the wrong places. The functions themselves come from
the host except for the calls in `compat/msvc_runtime.c` and its private headers in `compat/runtime/`.

- **Microsoft's names**: the prints with a limit, the compares that ignore case, the control word
  of the floating-point unit. `%e`, `%f` and `%g` print as the console's library did: 17 digits
  first, then rounded half up, `1.#INF` for infinity, three digits in the exponent.
- **16-bit text.** A Linux C library's wide text has 32 bits a letter, so the wide calls go to the
  port's own there, under `port_` names.
- **`new` and `delete`.** `new` gives null when there is no memory. `delete` refuses an address
  that `new` did not give and stops the program with a line that names it: such an object lives in
  one of the game's own pools and would damage the heap.

### The 64-bit helpers

clang divides a 64-bit number on a 32-bit processor by a call to Microsoft's helper: `_alldiv`,
`_aulldiv`, `_allrem`, `_aullrem`, and no other. The runtime has all four on Linux; Windows brings
its own. Each reads its arguments one at a time, as the game's stack may leave them off a 16-byte
boundary, where one read of both would fault.

### The host's C library

Four calls do something else on the host than the game relies on. The game gets the port's own for
them, by a name given in the header; the port's own code keeps the host's.

| Call | What the game relies on | The host |
| --- | --- | --- |
| `rand` | 0 to 32767, by the generator Microsoft publishes | Linux: another one, up to 2,147,483,647 |
| `memcpy` | a copy of a fixed size goes forward, so a cleared first entry can be spread over a table; any other may overlap | Linux: neither is promised |
| `fopen` | the console's paths, `d:\...` | cannot open them, on either system |
| `qsort` | the order of equal entries, which a player sees | each library has its own |

### The sort

All 11 files that call `qsort` use `port_qsort` on both systems. It handles inconsistent comparisons,
and leaves equal entries in the order of the game's own quicksort (`src/array_sort.cpp`), the nearest
there is to the console library's. Four equal players appear second, third, fourth, first; of nine and
more the first and the middle one change places. A real console's lobby has yet to be checked.

### Host differences

`compat/host_differences_test.py` measures two differences that could matter between Linux and Windows.
Library functions can differ in the last bit of a double, and Linux's `exp` and `pow` lose more at the game's
53-bit precision; 2,400,000 samples agreed as floats. On an x86 the game's sines, arc tangents and logarithms
are the processor's instructions, as on the console (`compat/math.h`). Both builds call `pow` for powers of two.

Approximate reciprocals and inverse roots can differ between processors. With `HALO2_PORT_RECIPROCAL=table`, the
intrinsics and the assembly replacements in `compat/runtime/reciprocal_blocks.h` use one Intel processor's
results (`compat/reciprocal.h`).
The console's results are unknown.

The game's waits for graphics memory count on a processor clock of 733 MHz; a 3 GHz one would cut them to a
quarter. The runtime [brings the count to that rate](compat/README.md#the-processors-time-stamp-counter).

**Where a float is rounded.** The console's x87 unit keeps double precision until a store, and
its compiler adds three products in an order of its own. Either can change a limit test or the
next tick, so the clang build of optimised x86 game objects [does as the console
does](compat/README.md#where-a-float-is-rounded). The probe's `--plain-floats`, unoptimised builds,
run-time checks, GCC and ARM skip that step; without it some `GAME_BUILD` paths still keep named
results in double. `PORT_ROUNDED` in the compiler header rounds a value as a store does.

The game also fixes values that would otherwise depend on earlier uses of the stack.

- `src/hs_evaluation.cpp` zero-extends byte results and sign-extends short results from script functions.
- `src/render_single_views.cpp` sets the menu model's fog flag so it draws clear of earlier fog.
- `src/sound_play_requests.cpp` fills the location marks compared byte for byte when sharing a voice.
- `src/havok_weld_entry_append.cpp` gives a contact without a place the distance 0, by which contacts are sorted.

## Linking

`link.py` puts the game's objects first, then the port's, and the libraries last. The order matters.
A Linux linker takes a library's member only for a name still missing, and never for a weak one. On
Windows the C library has names the port defines too (the prints, `new`), and a linker that has met
the port's first keeps those. So the port's code goes in as objects, never as a library.

Some names have a body on both sides. The game's is kept, except where it would come to a function
nobody has written: so it is with the writer of a packed block, whose body in the game's source calls
two functions of the console's compression library ([link/README.md](link/README.md), "A name the port
and the game both have"). `compat/msvc.h` declares that one weak besides, for a link by other means.

Three things are arranged at run time:

- **The end.** The console never ran the destructors of the game's globals: it restarted. Run at a
  program's end some of them fault. So the port ends the process itself, after its own functions
  for the end have run and before the game's would.
- **Misaligned vectors.** The game reads some vectors with an instruction that needs a 16-byte
  boundary, in buffers the port's compiler places elsewhere. The runtime catches the fault, does the
  instruction itself and goes on, with one line in the log for each place (`runtime/README.md`, "SSE
  instructions at addresses that are not aligned").
- **Memory with a new user.** When the game lends memory from one part to another it tells the
  console; the runtime passes that on, so that the graphics card's copies of the old contents are
  dropped.

What `link.py` ends with; where two of these meet, the first in the order 130, 3, 4, 6 counts:

| Status | Meaning | What lets it go on |
| --- | --- | --- |
| 0 | every step asked for was made; how a run went is in `run.txt` | |
| 1, 2 | a tool is missing or the options do not go together; nothing was built | |
| 130 | Ctrl+C | |
| 3 | a file of the port does not compile | `--allow-left-out` |
| 4 | the program lacks a function or variable that the game can come to, or that one of the port's files uses; the last line names each | `--allow-missing` |
| 6 | a name that lies inside another file's record cannot be placed there | `--allow-apart` |

### What a Windows build of the port needs

It is made on Linux with LLVM's tools; `link.py --windows` does all of it.

- The game's files compiled for `i686-pc-windows-msvc`, with `link.py`'s own units for the inline
  functions other files call.
- The port's C files with `-Iport/runtime/windows` first: small headers there stand for the C and
  POSIX ones and lead to `runtime/host_windows*.c`, so the sound, graphics and library files
  compile unchanged.
- The program's start, `runtime/windows/start.c`, with `start_msvcrt.c` or `start_ucrtbase.c` for
  one of Windows's two C libraries. It stands for the static part of Microsoft's library: the
  arguments, the constructors, Ctrl+C, thread-local variables, the report of a crash.
- Import libraries made from the lists of names in 32-bit Windows libraries: Wine's or a PC's own.
  Only those lists are read. Each system call is named with the size of its arguments.
- `lld-link` with `probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first. One method table is
  defined twice, by the library folder and by the game, and the first is kept.

The program needs only what every Windows has: one C library, `kernel32`, `ntdll`, `winmm`, and for the window
`user32`, `gdi32` and `imm32`. It looks for the graphics driver, the sockets, the sound and the gamepads as it runs.

## Running the probe

    python3 port/probe.py                                   # GCC
    python3 port/probe.py --strip-asm                       # GCC, the __asm blocks taken out first
    python3 port/probe.py --compiler clang                  # the port's compiler, for Windows
    python3 port/probe.py --compiler clang --target msvc-elf    # the same, for Linux
    python3 port/probe.py --compiler clang --target linux   # the host's own layout
    python3 port/probe.py --compiler clang --target arm     # 32-bit ARM ("Another processor")
    python3 port/probe.py --compiler clang --target msvc-elf --objects

It needs GCC and clang, builds no program and takes under a minute on a free PC. It prints how many files compile,
and the others by the kind of their first error. Each file has a log in `build/port/TAG/`.

| Option | What it does |
| --- | --- |
| `--tag TAG`, `--jobs N`, `--files FILE ...` | the log folder, files at once (8), only these files |
| `--compare TAG` | which files pass or fail otherwise than in that earlier run |
| `--list` | every failing file with its first error |
| `--objects`, `--opt 0\|1\|2` | makes objects, and lists each outside name they need, by who has it; and names a function that only a stub in `src/stubs/` has, where the program would stop |
| `--compat DIR`, `--platform DIR` | another compiler layer, another platform layer, to try a changed copy |

`--help` has the rest. The command for one file with GCC is:

    g++ -m32 -msse -msse2 -std=gnu++98 -fsyntax-only -fms-extensions -fshort-wchar \
        -malign-double -fpermissive -w -fmax-errors=50 -include port/compat/msvc.h \
        -Iport/compat -Iport/platform -Iinclude -Ibuild/port/shim FILE

### Current numbers

Of the 1,872 game files:

| Compiler | Files that compile | What stops the others |
| --- | --- | --- |
| clang 18, Microsoft's layout, for Windows and for Linux | 1,872, all to objects | |
| clang 18, the host's layout | 1,865 | size checks in seven files: a pointer to a member function takes 8 bytes |
| GCC 13, `__asm` blocks taken out | 1,861 | the same seven; three explicit constructor calls; one `ui64` number |
| GCC 13 | 345 | `__asm` blocks |
| clang 18, 32-bit ARM | 1,872 | with C calls in the place of the `__asm` blocks ("Another processor: ARM"); 1,486 without (`--as-written`) |
| clang 18, 64-bit ARM with addresses of 4 bytes | 1,872 | `--target arm64-32`, the same C calls |

## What each compiler does with Microsoft's rules

The game's source relies on these. clang with Microsoft's layout and the flags above has them all. GCC cannot
be the port's compiler for want of the first three; it stays as a second reader: what both take is plain C++.

| Rule | GCC 13 | clang 18, the host's layout |
| --- | --- | --- |
| `__asm { }` (75 source files and 11 headers) | cannot read it | reads it |
| fastcall as the default | has no option; `compat/msvc.h` leaves the word out, so that all functions are alike | has it |
| a pointer to a member function in 4 bytes (five classes hold one; every screen has the first) | 8 bytes, so those classes grow and seven files' size checks fail | the same |
| `goto` past a variable with a first value (about 20 files) | an error no option turns off. `compat/msvc.h` writes each `goto label;` as `goto *&&label;`, which is not checked and compiles to the same jump | taken |
| a byte after `dword` bit fields starts a new `dword` (6 structures) | it shares theirs, and no size check sees it; `-mms-bitfields` gives Microsoft's rule | the same |
| the padding at a base class's end stays empty (the session states) | the next class's first field goes there; no option changes it | the same |
| `wchar_t` is `unsigned short` | a type of its own, as large with `-fshort-wchar` | `-fno-wchar` |
| a parameter that carries more than its type | see below | see below; clang with Microsoft's layout has this one too |
| `p->T::T()`; the `ui64` ending; `new (place) T[n]` | an error; an error before C++11; `compat/new` gives it | taken |

## Another processor: ARM

The [ARM build](compat/README.md#another-processor-arm) keeps Microsoft's layout for member
pointers and session states. In an emulator the game runs on ARM Linux, 32-bit and [64-bit with four-byte
addresses](compat/not_x86/README.md), from the menus into the first level. On a Mac with Apple Silicon the [same
build](macos/README.md) keeps the game's addresses in a window of their own above 4 GB.

## `__assume(0)`: places the game says it never reaches

The source has `__assume(0)` in about a hundred files, mostly as a switch's `default`. It tells Microsoft's
compiler that no value gets there, and on the console such a value runs one of the cases. The game does reach
some of these places, so `compat/msvc.h` has the runtime report each once, with its file and line, and the
program goes on with the next statement. `HALO2_PORT_ASSUME_STOP=1` stops it there instead. An `__assume` of
anything else is looked at only in a game that `port/checks` builds: there a broken one is a finding.

Which case the console runs is a question for the game's source, answered from retail's code. Where runs reach
such a place the source answers it under `GAME_BUILD`: a light's kind, which is 0 as a level gives way to the
next (`src/contrail_rendering.cpp`, `src/light_shadow_constants.cpp`), and where every kind but the first runs
the second's case. In about 70 of the 175 places the port would go on with a number nobody set, so a new line of
this kind in a log is worth a look.

## Parameters that carry more than their type

On the console a parameter has 4 bytes on the stack whatever its type, and the game uses that:
some functions take a `bool` and read a pointer through its address. The port's compiler keeps a
copy of the one byte, so a write through that pointer goes astray. No option changes it. The
answer is a 4-byte type in the game build, which the source has for the actors' slot handlers and the
command script's call (`src/actor_behavior_command_script.cpp`). One call still shortens such an address, the joint
behaviour's (`joint_choose_behavior`, `src/ai_joint_behaviors.cpp`), and does no harm: the behaviours
below it take a plain true or false. `compat/narrow_parameters.py` lists the places in the text
that read more or less than a parameter's type and, with `--casts`, the casts between function types
that differ in a width. The type checks, next, find the rest in a running game.

## The type checks

`HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang ...` builds a game that reports,
once for each place, what the two compilers do differently:

| Check | What it reports |
| --- | --- |
| `bool` (in `1`) | a bool that holds neither 0 nor 1. The console tests the whole byte, clang the lowest bit |
| `call` (in `1`) | a function called through a pointer of another type. Most are harmless; `compat/type_reports.py PROGRAM LOG` keeps those that hand over another width |
| `float` | a float too large for a whole number, where the two turn it into different ones |
| `stack` | a write past a function's variables. What was overwritten is not known, so the program stops |

With the checks on, the optimised game (`--game-opt 2`) went through every level of the campaign, each ended
after a minute or two, and every multiplayer map, with no stop. A byte that holds a number and is called a bool
in the console's build is a byte in the game build: the kind of a damage and of a melee hit, a unit's aiming
mode, a sound's count of pitch ranges.

## Waits on plain memory

A loop that waits for another thread by reading a variable that is not `volatile` hangs once the
compiler reads it only once. The game has one, `cache_copy_buffer_reclaim`; `compat/msvc.h` keeps
clang from optimising that function. `compat/plain_waits.py` looks for more in the source and fails for
one that `msvc.h` does not list; `link.py --loops` looks in what a compiler made of it.

## Measuring and finding faults

The tests, and whoever looks for a fault, can turn parts of the port off, let two ways of doing one thing run
side by side, or have times and pictures written. These switches are variables of the environment alone: a
player's `settings.txt` does not take them, and none is needed to play. Some change what is seen or heard, such
as the language; the port as players get it leaves them alone.

"On" means unset or `1`, and `0` turns it off. `check`, where it is given, runs the faster and the
plain way side by side, compares them and tells a difference on the standard error; nothing else
changes. The log names each one that is set. The folder in brackets has a README with more words.

### Variables for work on the port

| Variable | Values, and what they do | By itself |
| --- | --- | --- |
| **The window and the picture in it (`window/`, `graphics/`)** | | |
| `HALO2_PORT_WINDOW_SCALE` | the window's size in frames, 1 to 16; `auto`: the largest that fits, which the start files take | `1` |
| `HALO2_PORT_WINDOW_FIT` | `whole`: only whole multiples of the frame, `any`: as large as the window holds | `any` |
| `HALO2_PORT_WINDOW_FILTER` | the picture where it is no whole multiple: `nearest`, `linear` (soft) or `sharp` | `nearest` |
| `HALO2_PORT_WINDOW_VSYNC` | `1`: each frame waits for the display's refresh, against tearing | `0` |
| `HALO2_PORT_WINDOW_TITLE_RATE` | `1`: the frames a second in the window's title. The start files turn it on | `0` |
| `HALO2_PORT_RASTER_THREADS` | the processor's drawing threads, up to 32 (unset: by its number of processors; `1`: none beside the game's) |  |
| `HALO2_PORT_RASTER_HALF` | where the processor draws, `1`: every second row of the scene is worked out and given to two (29% less work); `2`: every second column too (40% less). Menus, text and the display over the scene stay whole | `0` |
| `HALO2_PORT_PIXEL_SPREAD` | a texture seen at a slant is read several times along the slant; `0`: once | `1` |
| `HALO2_PORT_SHAPES`, `HALO2_PORT_SHAPES_WAIT` | the file of what was drawn before, so that it is ready at the next start, or `0` for none (unset: `shapes.bin` with the saves); `1`: the first draw waits for all of it | -, `0` |
| `HALO2_PORT_LEVEL_SHAPES`, `HALO2_PORT_LEVEL_SHAPES_MOST` | what a level draws is made ready behind its loading screen: the seconds that may take (`0`: it is not done, and only the other two kinds are made ready); how many shapes at most | `4`, - |
| `HALO2_PORT_OWN_SHAPES` | the shapes of the game's own passes (the menus' pictures, the glow, the fog, the sun, the scopes), made ready at the start: `0` none, `1` the usual ones, `2` all (unset: `2` on a graphics card, else `1`) |  |
| `HALO2_PORT_DRIVER_CODE` | `0`: the graphics driver's finished code is not kept. Unset: a file, `driver-code.bin`, and a folder, `driver-code`, with the saves keep it, 288 MB at most, so that a start has less to make; both may be deleted at any time | `1` |
| **The sound (`sound/`)** | | |
| `HALO2_PORT_SOUND_CHANNELS` | `6`: six speakers; `2`: two; `auto`: as many as the PC says it has when the game starts. A change while it plays counts from the next start on | `auto` |
| `HALO2_PORT_SOUND_QUEUE_MS` | how much sound waits ahead, 40 to 10,000 milliseconds; more keeps it whole on a busy PC, and later | `200` |
| **The pointer and the walk key (`window/`)** | | |
| `HALO2_PORT_WINDOW_CAPTURE` | `0`: the pointer is never held by the window | `1` |
| `HALO2_PORT_WINDOW_WALK` | the walk key's part of the stick's way, above 0 and up to 1 | `0.5` |
| **The network, but for a build with --no-online-native (`online/`)** | | |
| `PORT_ONLINE_PORT_BASE` | added to the game's ports; two copies on one PC need two | `30000` |
| **What the console's own menus would have set (`runtime/`)** | | |
| `HALO2_PORT_LANGUAGE` | the game's language: 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese; unset: the PC's own |  |
| `HALO2_PORT_VIDEO_STANDARD`, `HALO2_PORT_VIDEO_FLAGS`, `HALO2_PORT_GAME_REGION`, `HALO2_PORT_LAUNCH_DATA`, `HALO2_PORT_AUTO_LOGON` | the television standard (3: 50 Hz), the video flags as bits (8 progressive, 0x40 60 Hz on the 50 Hz standard), the region, the text a title is launched with, `1` to sign in at the start | `1`, `0`, `1`, -, `0` |
| **The window and the program (`window/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_CLOSE` | `now`: the closed window ends the game at once. Unset: a campaign level, or a game with other PCs, is left first, so that the level is saved at its last checkpoint and the others are told; closed once more, it ends at once |  |
| `HALO2_PORT_WINDOW` | `1`: a window, which the start files ask for; without it nothing is shown and only a gamepad plays | `0` |
| `HALO2_PORT_WINDOW_NEEDED` | `1`: with no window to open the game says why and ends (status 4); `0`: it goes on; unset: `1` where nobody reads its lines |  |
| `HALO2_PORT_WINDOW_ROOM` | the game has 4 GB of addresses, as every 32-bit program, and leaves the level in good order before they run out: the MB that must still fit in one piece, and after a comma the MB held back for the way out (`0`: no such watch) | `48,48` |
| `HALO2_PORT_WINDOW_RENDERER`, `HALO2_PORT_WINDOW_LIBRARY`, `HALO2_PORT_WINDOW_DRIVER` | how the window draws; on Linux another file for the window library, and that library's video driver | `auto`, -, - |
| `HALO2_PORT_WINDOW_THREAD` | on Windows, `0`: the window has no thread of its own, so the game stands still while its title bar is held | `1` |
| `HALO2_PORT_WINDOW_COUNTS`, `HALO2_PORT_WINDOW_STATE_FILE`, `HALO2_PORT_WINDOW_KEY_SCRIPT`, `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW` | for tests: counts every so many frames; a file that says whether the window opened; keys and mouse from a file, and that file read on as it grows | `0`, -, -, `0` |
| `HALO2_PORT_KEEP_COPIES` | `1`: the copy of the menu's map stays from start to start, for test runs that start the game many times; the menu then opens behind the film and not after it | `0` |
| `HALO2_PORT_SSE_FIXUP`, `HALO2_PORT_FAULT_STACK` | `0`: no mending of the game's misaligned moves; `0`: no stack of its own for a stack overflow's report (Linux) | `1` |
| `HALO2_PORT_RECIPROCAL` | `table`: the approximate `1 / sqrt(x)` and `1 / x` from the port's tables and not from the processor's instructions, the same on every PC ("Host differences") |  |
| `HALO2_PORT_WINDOWS_SECONDS` | Windows: the program ends itself after so many seconds, with status 5 | `0` |
| `HALO2_PORT_WINDOWS_STACK_WORDS`, `HALO2_PORT_WINDOWS_PLACES_FILE`, `HALO2_PORT_WINDOWS_NEW_THREADS` | Windows, for finding faults: how much of each thread's stack a report shows; a file that, when it appears, has every thread's place written; `1`: a line for each thread as it starts and ends | `256`, -, `0` |
| `HALO2_PORT_ASSUME_STOP` | `1`: the game stops at the first place its source says is never reached | `0` |
| **Gamepads, sound and network in tests (`runtime/`, `sound/`, `online/`)** | | |
| `HALO2_PORT_INPUT_DIR`, `HALO2_PORT_GAMEPAD_LIBRARY` | where Linux's devices are looked for; another library in the place of Windows's | `/dev/input`, - |
| `HALO2_PORT_GAMEPAD_SCRIPT`, `HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW` | a file of timed presses; `1`: lines added to it while the game runs count too | -, `0` |
| `HALO2_PORT_SOUND_WAV` | a wave file that gets the sound, in the speakers' place |  |
| `HALO2_PORT_SOUND_TICK_MS`, `HALO2_PORT_SOUND_FOLLOW` | how often the sound is worked out, 1 to 1,000 ms (`0`: only as the game asks); `0`: the PC's sound clock is not followed | `10`, `1` |
| `HALO2_PORT_SOUND_MUSIC_LIBRARY`, `HALO2_PORT_SOUND_PULSE_LIBRARY`, `HALO2_PORT_SOUND_ALSA_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY` | another file for the music's decoder, or for the system's sound library |  |
| `PORT_ONLINE_LINK_BASES` | the other copies' ports, for copies on one PC |  |
| `PORT_ONLINE_HEADSET_LIBRARY`, `PORT_ONLINE_HEADSET_TALK`, `PORT_ONLINE_ACCOUNTS`, `PORT_ONLINE_LAG`, `PORT_ONLINE_TRACE`, `PORT_ONLINE_TRACE_PACKETS`, `PORT_ONLINE_MENU_PAD` | for tests | -, -, -, -, `0`, `0`, - |
| **Long runs and pictures (`graphics/`)** | | |
| `HALO2_PORT_DRAW_FRAMES` | `N`: one frame in N is drawn; `10s`: one every ten seconds. The game itself runs on, so a run nobody watches gets further |  |
| `HALO2_PORT_VISIBILITY_WAIT` | whether a visibility test's answer is waited for: `0` never, `1` always; unset: only where every frame is drawn |  |
| `HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, `HALO2_PORT_FRAME_FILE_SECONDS` | a picture file of the frames, with notes beside it; that frame alone; the seconds between two | -, `0`, `1` |
| `HALO2_PORT_FRAME_NOTES`, `HALO2_PORT_FRAME_FILE_THREAD`, `HALO2_PORT_FRAME_FILE_QUEUE`, `HALO2_PORT_WINDOW_FRAME_FILE` | the notes alone; `0`: written while the frame waits; `0`: copied after a wait for the queued draws (`check`); the frame as the window got it | `0`, `1`, `1`, - |
| `HALO2_PORT_GRAPHICS_TIMES`, `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` | files of measurements: each frame's time by parts; the processor's draws by shape; the visibility tests; the words the game writes to the graphics unit itself |  |
| `HALO2_PORT_PASSED_OVER`, `HALO2_PORT_PASSED_OVER_EVERY` | what the game set and the device did not carry out, with the draws made under it: a file, or `1` for the standard error, written at the end of a run; and to a file anew every so many draws (`0`: at the end alone) | -, `1000000` |
| `HALO2_PORT_GRAPHICS_CHECK` | with Vulkan, `1`: both ways draw everything and each frame is compared | `0` |
| **The graphics card's memory (`graphics/`)** | | |
| `HALO2_PORT_VULKAN_WAIT` | the seconds a wait for the card may take before it counts as lost (unset 20, 120 where the processor draws; `0`: no limit) |  |
| `HALO2_PORT_VULKAN_AGAIN` | `0`: a card that was lost is not opened again; the processor draws from there on | `1` |
| `HALO2_PORT_VULKAN_OPEN_SHAPES` | `1`: one pipeline for each material; `0`: one for each state it is drawn in (unset: `1` where the processor draws) |  |
| `HALO2_PORT_VULKAN_PIPELINES` | how many pipelines are kept, and after a comma for how many seconds an unused one is (unset 2,048 and 20, fewer where the processor draws; `0`: all are) |  |
| `HALO2_PORT_VULKAN_TEXTURE_ROOM` | how many textures are kept on the card, 8 to 1,024, and after a comma how many megabytes of them (unset 1,024 and 768) |  |
| `HALO2_PORT_VULKAN_TEXTURE_UNREAD` | `0`: a texture let go waits for the frame the card is at, also when its last draw is long finished | `1` |
| `HALO2_PORT_VULKAN_LIGHT` | `1`: a lighter way of shading for small graphics chips, whose pixels may lie a step or two beside the exact ones; `0`: the exact way (unset: the lighter one on a phone's small chip) |  |
| `HALO2_PORT_VULKAN_CARD_WRITES` | `0`: the triangles' corners stay in the PC's memory, also where the card has room the processor can write to | `1` |
| `HALO2_PORT_BUSY_PAGES` | `0`: each of the game's busy tests looks through every kept texture; `1`: only when one may lie in the memory asked about | `1` |
| **Finding a fault: the vertices, both ways. All on; none changes a pixel (`graphics/`)** | | |
| `HALO2_PORT_VERTEX_PLAN`, `HALO2_PORT_VERTEX_CODE`, `HALO2_PORT_VERTEX_INDEXED` | a vertex program decoded once (`check`), run as machine code (`check`), its indexed constants in that code | `1` |
| `HALO2_PORT_VERTEX_FOUR`, `HALO2_PORT_VERTEX_BLOCK`, `HALO2_PORT_VERTEX_REUSE` | vertices run in blocks; a block's size, a multiple of 4 up to 16; an index's vertex run once a draw | `1`, `16`, `1` |
| `HALO2_PORT_STREAM_PLAN`, `HALO2_PORT_STREAM_ROWS` | the vertex streams' layout worked out once a draw; read four vertices at a time (`check` for both) | `1` |
| `HALO2_PORT_OUTSIDE`, `HALO2_PORT_PLACES`, `HALO2_PORT_RESOURCE_WAITS`, `HALO2_PORT_SWIZZLED_QUEUE` | triangles outside the picture left out; uncut draws handed on as vertices and places (`check`); a lock waits only for the draws on its own memory (`check`); copies of swizzled targets queued (`check`; `open`: the copy back is not) | `1` |
| **Finding a fault: the processor's drawing. All on; none changes a pixel (`graphics/`, `speed/`)** | | |
| `HALO2_PORT_RASTER_QUEUE`, `HALO2_PORT_RASTER_PIPE`, `HALO2_PORT_RASTER_AHEAD`, `HALO2_PORT_RASTER_CLEAR` | draws queued behind the game (`notes`: with counts; `check`); drawn in bands, several at once (`check`: what each reads compared); set up by any free thread; clears and copies queued too | `1` |
| `HALO2_PORT_RASTER_PASSES`, `HALO2_PORT_RASTER_VISIBILITY` | fewer waits between draws: for a pass that reads the draw before it; for a visibility test (`check`) | `1` |
| `HALO2_PORT_RASTER_KEEP`, `HALO2_PORT_RASTER_JOIN` | only the state a draw reads is copied (`check`); like draws after one another joined | `1` |
| `HALO2_PORT_RASTER_CULL`, `HALO2_PORT_RASTER_LATE`, `HALO2_PORT_RASTER_SETUP`, `HALO2_PORT_RASTER_BAND` | triangles that face away left out early (`check`); a triangle set up only when a pixel of it is seen; the cheaper set-up (`check`); the cheaper walk through a band (`check`) | `1` |
| `HALO2_PORT_RASTER_COARSE` | hidden blocks of eight by eight pixels passed over: unset, where nobody reads the counts of hidden pixels; `1` always; `check` |  |
| `HALO2_PORT_RASTER_STILL` | a triangle of one colour worked out once | `1` |
| `HALO2_PORT_RASTER_COUNTS` | the counts of hidden triangles: unset, with a frame file; `1` always; `0` never |  |
| `HALO2_PORT_RASTER_FOLLOW`, `HALO2_PORT_RASTER_FLIGHT` | the number of threads follows how busy the PC is (`shake`: a test); draws under way at once, 8 to 128 | `1`, `64` |
| `HALO2_PORT_RASTER_PIPE_TAKE`, `HALO2_PORT_RASTER_PIPE_SPIN`, `HALO2_PORT_RASTER_DELAY` | for measuring: the draws a thread takes from a band; how many times it looks before it sleeps; each band made late by so many microseconds | `0`, `1000`, `0` |
| `HALO2_PORT_PIXEL_PLAN`, `HALO2_PORT_PIXEL_CODE`, `HALO2_PORT_PIXEL_SPAN`, `HALO2_PORT_PIXEL_WIDE` | a pixel program compiled once (`check`); its combiners as machine code, as a list of steps where the processor is no x86 or at `0` (`check`); four pixels at once; eight at once where the processor can (`4`: four; `halves`: in two registers of four; `check`, `check4`, `checkhalves`; not together with `HALO2_PORT_RASTER_BAND` at `check`) | `1` |
| `HALO2_PORT_PIXEL_LEVELS`, `HALO2_PORT_PIXEL_KEPT` | a texture's levels worked out once (`check`); levels kept unpacked, up to 128 MB (`check`) | `1` |
| `HALO2_PORT_PIXEL_EVEN`, `HALO2_PORT_PIXEL_ALIKE`, `HALO2_PORT_PIXEL_DECODE` | shorter ways for passes that step a texel a pixel, textures of one colour, compressed blocks | `1` |
| **Finding a fault: the Vulkan drawing. On unless said; none changes a pixel (`graphics/`)** | | |
| `HALO2_PORT_VULKAN_TEXTURE_FOURS`, `HALO2_PORT_VULKAN_FIXED_STATE`, `HALO2_PORT_VULKAN_TEXTURE_BYTES` | a texel kept with its three neighbours; a draw's texture states written into its shader; `1`: textures kept as bytes (off) | `1`, `1`, `0` |
| `HALO2_PORT_VULKAN_FIRST_LANE` | the shaders' steps: a triangle's numbers read once for a group of pixels | `1` |
| `HALO2_PORT_VULKAN_DEPTH_READ` | the shaders test the depth early | `1` |
| `HALO2_PORT_VULKAN_HOST_BLEND` | `1`: the card blends by its own rules (the picture may differ) |  |
| `HALO2_PORT_VULKAN_RING_PARTS`, `HALO2_PORT_VULKAN_RING_ROOM` | the tests' own: the parts and the size of the rings | `0`, - |
| **The program's own notes, and the tools (`runtime/`, `compat/`, `winplay/`)** | | |
| `HALO2_PORT_SETTINGS_FILE` | another settings file; `0`: none is read or written |  |
| `HALO2_PORT_FILE_FIRST` | the names of settings that a player's start chose, and not the player, so that the settings file goes before them |  |
| `HALO2_PORT_START_FILE`, `HALO2_PORT_DROPPED` | `play.cmd`'s two notes to the program: which build it is of; what was dropped on it |  |
| `HALO2_PORT_DATA_CHECK` | set to anything: the program looks at your files, says what is wrong with them and ends before the game, with status 1 when something was |  |
| `HALO2_PORT_START_AGAIN` | not to be set: the program's own note to itself when it starts again |  |
| `HALO2_PORT_TYPE_CHECKS` | for `probe.py` and `link.py`: `1`, or a list of `bool`, `call`, `float`, `stack` ("The type checks") |  |
| `HALO2_PORT_WINPLAY_PREFIX` | for `winplay/`: the folder of its own Wine prefix |  |
| `PORT_PC_CHECK_GRAPHICS`, `PORT_PC_CHECK_NETWORK`, `PORT_PC_CHECK_SECONDS`, `PORT_PC_CHECK_REGISTRY`, `PORT_PC_CHECK_PC`, `PORT_PC_CHECK_CARD`, `PORT_PC_CHECK_MARK`, `PORT_PC_CHECK_SITS`, `PORT_PC_CHECK_ROOT`, `PORT_PC_CHECK_NAME` | for the tests of the two PC checks: stand-ins for parts of the PC. The text such a check leaves says so |  |

Names that begin with `HALO2_PORT_TEST_` or `PORT_TEST_` belong to single test programs, which explain them.

## The tests

Each folder has its own. None opens a window on the display, and none needs the game's files. They
can run side by side, but for the window's with `--wine` and the PC check's, which want no other
Wine program beside them. No test makes a Wine folder, brings one up to date or stops a Wine process.

| Command, from the checkout's root | What it tests |
| --- | --- |
| `python3 port/probe.py` | which game files each compiler reads |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime: the C library as the game meets it, `new` and `delete`, the reports, 40,000 random numbers printed; `--target msvc --wine` as Windows programs |
| `python3 port/runtime/settings_test.py` | that each setting the code reads is in a README and each one in this page's two tables is read, that the player's file has no other than a PC needs, and that the scripts and the Python programs read it alike |
| `python3 port/compat/float_unit_test.py` | 158 patterns with and without SSE, 20,000 inputs, the cases the compiler step must leave alone, and its list of functions |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the files' start-up code can matter: a linked Linux program is started with its own order, the other way round and mixed, stopped where `main` begins, and its variables are compared |
| `python3 port/runtime/test.py` | the runtime on Linux, and the settings; with `--windows --wine` as Windows programs, and `--windows-library ucrtbase` with Windows's other C library |
| `python3 port/runtime/linux/test.py` | `check-pc.sh`, `play.sh` and `make-report.sh` on made-up PCs |
| `python3 port/runtime/pc_check_test.py` | `check-pc.exe` and `make-report.cmd`, under Wine, with faults put in |
| `python3 port/compat/console_results_test.py` | 71 places where the game's source could give another result here than on the console, each from the game's own file; names after it (`tree_cells`, `'direction*'`) run those alone |
| `python3 port/compat/console_code_test.py --tag TAG` | a linked game's functions beside those of the console's program, `build/halo2.exe`, on the same made-up inputs, to the last digit |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own for the port: that it gives the console's numbers, and is needed |
| `python3 port/compat/same_code.py COMMIT` | no test, a comparison for a clean-up of the game's source: whether every function still makes the same code for the port as COMMIT's source does |
| `python3 port/compat/evaluation_order_test.py` | that no result of the game's source depends on which part of an expression is worked out first, which C++ leaves to the compiler |
| `python3 port/compat/assembly_carry_test.py` | that a register one of the game's assembly blocks sets reaches the next block, which clang does not promise; run it with a new compiler |
| `python3 port/compat/campaign_players_test.py` | the campaign for three or four on one screen, on a made-up game: how many players its options may have, beside whom one begins, who goes with whom where a level's script moves two, who rides and who waits where it has machines for two, who counts as fallen, what becomes of a unit that is kept back, and what the computer's soldiers know of each; and that without the setting nothing changes |
| `python3 port/compat/reciprocal_test.py`, `port/compat/replaced_names_test.py` | the tables of approximate reciprocals, against the processor's own, and the routines the game's assembly blocks call; that the port's function is kept where the game has a body of the same name. `reciprocal_test.py --windows` runs the routines as Windows programs under Wine |
| `python3 port/compat/x86_in_c_test.py` | that what stands in for x86 on ARM ("Another processor: ARM") answers like the game's `__asm` blocks and the PC's vector instructions, bit for bit, for a million inputs each; `--every` takes all 2^32 floats where a body has one input; `--arm` runs what stands in on ARM too, in an emulator |
| `python3 port/compat/not_x86/same_answers.py`, `arm64_test.py` there | that 13,029 of the game's functions, called one by one with made-up values, answer on both kinds of ARM (in an emulator) as on a PC; that the game's 64-bit code and ordinary C understand each other's calls |
| `python3 port/platform/test.py` | the sizes of the platform layer's records |
| `python3 port/graphics/test.py` | the graphics device, both ways |
| `python3 port/sound/test.py` | the sound device and the outputs |
| `python3 port/library/test.py`, `port/link/library_windows_test.py` | the other library calls, on Linux and as Windows programs |
| `python3 port/online/build_test.py` | the network and the headset; `--native`, `--windows --wine` |
| `python3 port/window/test.py` | the window; with `--wine` Windows's too |
| `python3 port/link/link_test.py`, `whole_test.py`, `two_programs_test.py` there | the link; that no function the game comes to is missing; after a link of both, that the Linux and the Windows program ask the same functions for each source line |
| `python3 port/link/first_start_test.py`, `port/link/player_folder_test.py` | choosing a copy of the game and testing both player folders, including simulated Linux PCs |
| `port/play/test.py`, `port/winplay/test.py`, `port/menus/test.py`, `port/speed/test.py` | the programs that play |
| `port/longrun/test.py`, `port/longrun/evening_test.py` | counters that come round; the program that plays an evening |
| `python3 port/checks/test.py` | the checkers' marks on the game's pools, page caches, heaps and level data, their reports, the table of values at odd addresses and the list of known places, the comparison of two builds, and each fault mended |

`port/menus/run.py` plays the menus on your own copy. Its status 1: a way did not go as its script says.

## What only a Windows PC can show

The port tests Windows under Wine. Both player folders have their own `by-hand.txt`.

    python3 port/runtime/pc_check.py FOLDER

This writes `check-pc.exe`, `by-hand.txt`, `make-report.cmd` and `version.txt`. The check leaves
`pc-check.txt` without personal names, addresses or folders.

### What the check looks at by itself

| Item | What it looks at |
| --- | --- |
| 1. The game's fixed memory and start | 64-bit Windows, ten trials of the fixed addresses and what holds them, three starts of the program, its integrity and the build name against `play.cmd`'s |
| The last game | faults, disk space, window, sound, missing music, what drew the pictures and how many it showed per second |
| 2. A folder with other letters | a folder named in three languages, made and read |
| 3. A protected folder | whether the folder for the saves and the game's own can be written to, and what stands in the way |
| 4. A memory stick | the file system, the room left, a file replaced while it is open, files left half written |
| 5. Virus scanners | 200 small files made, renamed and deleted; whether the check runs from inside a ZIP file |
| 6. Keeping time | 200 waits of a millisecond, also behind a hidden window; the battery and its saver |
| 8. Ctrl+C | whether it ends a program that puts its things away first |
| 9. A gamepad | count, motor requests and low batteries for library pads, PlayStation and Switch pads and possible duplicates, other pads with or without button maps |
| 10. A synced folder | whether the files are local and open, the `maps` folder and `default.xbe`, the game's own look at them all (a file cut short, a map of another build), the films and whether their decoder loads |
| 11, 12. The sound device | whether one opens and plays silence at the right pace; whether Windows's decoder for the music is there and starts |
| 13. The microphone | whether Windows lets programs use one. It is not opened |
| 14, 15. The network inside the PC | a packet to nobody, a port asked for twice, the game's seven ports and the ones it takes when they are held, the firewall's rule for the game |
| 16. A virtual machine or a tunnel | which kind of network the game would use |
| 17, 21, 22. Displays, a remote desktop, other keyboards | how many, how large, and whether the items below apply |
| 23. Two copies on one folder | whether the second is kept out |
| The graphics card | whether a 32-bit program gets one to draw with |

### What a person looks at

The numbers are the same. Each line says what to do, then what should happen. The last line of
`pc-check.txt` names the items that have nothing to show on that PC.

- **1. The game itself.** Start the game twice with a double click on halo2-port.exe, and once with play.cmd. Its window opens with a picture each time. The text window behind it goes away with the game, and stays after play.cmd.
- **2. A folder with other letters.** Put the game's folder under one with a space and letters outside English in its name, play, save and start again. The profile and the save are there.
- **4. A memory stick.** Play from a stick (FAT32 or exFAT) and start a second time. The second start is quicker than the first. Then run check-pc.exe from the stick: it finds no half-written file.
- **5. The download check.** Start halo2-port.exe after bringing the folder to the PC by a download. If Windows asks, "More info" and "Run anyway" start the game, and nothing asks at the next start.
- **6. The window covered.** Cover the game's window with another one for a minute while it plays (Windows 11 above all). The sound goes on evenly, and the game has not slowed down.
- **7. A click in the text window.** Click into the text window behind the game, so that words there are selected. The game goes on, and what it says there comes once a key is pressed in that window.
- **9. A real gamepad.** Play with it, let it rumble, and end the game while it does, once by closing the window and once with Ctrl+C; also pull it out and put it back. Every button does what it should, the motors stop each time, and the pad works again. A PlayStation pad and a Switch Pro Controller rumble too, on a cable and without, and so do a left and a right Joy-Con, which play as one gamepad. With two pairs, let the halves come back in a different order. Each pair plays together again. To change partners, hold L and R on the two waiting halves at once. The lamps of Nintendo's say which player it is: one is lit for the first, two for the second. Carry a pad without a cable out of reach while you walk: after about two seconds the game asks for it, and goes on once it is back. A pad for the PlayStation 3, one with a cable for the Switch and one of Logitech's with its switch at D play without rumble. With any of these, check each of its buttons, both sticks to their ends and both triggers, and say which kind it is.
- **10. A synced folder.** Give the game its files from a synced folder. It plays, with waits the first time a file is needed and none the second time.
- **11. The headset pulled out.** While the game plays, pull the headset out and put it back, switch a wireless one off and on, change the default device in Windows's sound settings, and once start the game with no device at all. The sound comes back within about two seconds on the new device, without a restart. The music plays from the title screen on, and after the PC slept in the middle of a spoken line the line goes on where it was.
- **12. A device another program has.** Play music with a program that takes the sound device for itself, then start the game and end the music. The game is silent at first and then sounds.
- **13. The microphone switched off.** Switch the microphone off for programs in Windows's privacy settings during a network game, then on again. The game goes on, and the others hear you again.
- **14. The firewall and a copy that goes.** At the first system link game allow it on private networks; then end one of three copies in the middle of a game, once by its window and once by its network cable. The others see each other's games, their game goes on, and they can join a new one without a restart.
- **16. A virtual machine or a tunnel.** If the check says that the PC is on more than one network, start a system link game. A PC with the port on your own network finds it. If it does not, write this PC's address on that network into settings.txt, in the line PORT_ONLINE_ADDRESS, without the # in front (ipconfig in a command prompt shows it as IPv4 Address), and start the game again.
- **17. Two displays.** With two, drag the window from one to the other, then unplug the second while the game is in full screen there, and leave full screen. The window keeps its size to the eye and stays sharp, and it is on the display that is left.
- **18. The title bar held.** Hold the title bar with the mouse, drag a border, and leave the window's menu open, half a minute each, in a level, while one loads and in a system link game. The picture, the sound and the other players go on, and no key or button stays held. (If not, HALO2_PORT_WINDOW_THREAD=0 brings back the old way, in which the game stops until the button is up.)
- **19. The screen locked, the PC asleep.** Lock and unlock the screen, then put the PC to sleep and wake it. The picture and the sound go on, the pointer is the window's again, and no key or button stays held.
- **20. The PC shut down.** Shut the PC down while the game runs, once right after a save. Windows does not ask about a program that does not answer, and the last save is whole.
- **21. A remote desktop.** If you play through one, or in a virtual machine that shares the mouse: the mouse turns the view, as far as the pointer can go in the window.
- **22. Other keyboards.** If the check names this item, press the right alt key of the German or French layout, or type with the Japanese, Chinese or Korean one. The left stick is not pressed, and no window for entering text opens over the game.
- **23. Two copies on one folder.** While the game runs, start halo2-port.exe of the same folder once more. The second one says that a game runs already and does not start, and the first goes on.
- **24. A maximised window.** Maximise the game's window, press F11 for full screen and F11 again, then click the button that makes the window smaller. It comes back from full screen maximised, the smaller window has the size and place it had before, and the mouse still turns the view.
- **25. The way to the first menu.** Give the ZIP file to someone who has not seen the game's port, with nothing else said, and watch: unpacking, check-pc.exe, halo2-port.exe, the title (Escape), a new profile and its name, the main menu. They get there with the folder's own words alone. Write down each place where they stopped or asked.
- **26. The disk pulled out.** Put your copy of the game on a USB stick, start the game with it, pull the stick out at the main menu, then start a new campaign. The game says that it has problems reading the disc and goes back to its menu, and the text window behind it says the true reason: the folder is no longer there. Put the stick back and start the game again: the campaign starts.
- **27. A program that draws over games.** If you use one (an overlay with the frame rate, a chat window over the game, a screen recorder), start the game five times with it running. The window opens each time. If it does not, the text window names what sits in the game's memory: write that name down.
- **28. The end in the middle of a save.** Let the game save, and close its window at that moment; then the same with the text window's own close button. At the next start the save is there each time, and the game had gone within a few seconds.
- **29. The game's language.** If Windows speaks French, German, Spanish, Italian, Japanese, Korean, Chinese or Portuguese to you, start the game. It speaks the same one, as far as your copy has it.
- **30. The speakers.** Stand beside something that sounds steadily, a machine or a fire, and turn round once. With six speakers the sound goes once round you with no gap and no jump, people talk from the middle, and the low-frequency speaker is silent unless the PC gives it the low tones of the others. With two, or a headset, left and right are right and what is behind you is a little quieter. In a fight the talk can be understood over the music and nothing crackles. Then change the PC's speaker setting while the game plays: the sound goes on with no jump, and the new speakers play from the next start on.
- **31. The virus scanner.** If Windows says that it found a threat, or halo2-port.exe is gone from the folder, leave the scanner on and take nothing back yet. In a command prompt type certutil -hashfile "%USERPROFILE%\Downloads\NAME.zip" SHA256, with the ZIP file's own name and place, and compare the checksum with the one on the release page. If they differ, delete the ZIP file and the folder. If they are the same, the ZIP file is the one that was put there; that is no promise that it is safe, and the choice is yours. The file is in Windows Security under Protection history, with Restore among its actions. A threat's name that ends in !ml is a guess: send that name with your report.
- **32. Aiming with the mouse itself.** Put HALO2_PORT_WINDOW_MOUSE_AIM = 1 into settings.txt and play a level with a mouse. The same way on the desk turns the view by the same angle, whether the hand goes slowly or quickly. The view does not jump when a menu closes, a level begins or the window is clicked again, and it is steady while you aim through a scope.
- **33. The wide picture.** With a wide display, 16:9, take the # away from HALO2_PORT_WIDESCREEN in settings.txt, put 1 behind its =, start the game and press F11. The picture fills the display with no bars. In a level the people and the wheels have their right shape, a scene has no bars above and below, and two players on one screen sit side by side. The menus, the letters and the display over a level are a third wider than usual: so they were on the console.
- **34. The campaign for four.** This one is an experiment. Take the # away from HALO2_PORT_CAMPAIGN_PLAYERS in settings.txt, put 4 behind its =, and start the game with three gamepads beside the keyboard, or with four. Choose the campaign, there the cooperative game, let each player press A and choose a profile, and play the first level. All four begin together, are still together when the level goes on to its next part, and come back beside each other when they fall. Tell us what went wrong: who was left behind, stuck or without a picture, and what you all did just before.
- **35. Map packs of your own.** If you own map packs, put them into a folder content beside the maps folder, one folder with all its files for each, and start a custom game. Every map of each pack is in the list with its name and its picture, and a match on it goes to its end. If one is missing or its match does not begin, make report.txt with check-pc.exe --report and send it: it says what is wrong with which pack.

## What is not done

- **The online service** answers as if there were no way to it. Nothing replaces it.
- **Films** have program comparisons of picture and sound. No viewing report is on record.
- **Hardware** still to try includes most gamepads, a headset, sleep and Linux graphics cards.
- **Saves of an older version** play on ("Where the saves are"); few were from late in a level.
- **The player folders** require 32-bit x86 support ("Another processor: ARM").

## Rules

- **Keep the matching build intact.** Change `src/` or `include/` only if the game
  fails to run or gives a different result. Guard the change with `#if GAME_BUILD`.
- **The platform layer declares only what the game uses.** Each name, field and number comes from
  the game's own calls or from retail's bytes.
- **Nothing comes from the console SDK's headers or documents**, copied, paraphrased or remembered.
- **Libraries are replaced, not decompiled.** Where the port's own differs, this page says so.
- **The port shows and plays what the console did.** What makes the picture finer, the frame rate
  higher or the game another one does not go in. A setting for the player is for what a PC needs
  and the console did not have. An experiment that the maintainer asks for is off by itself, and its
  words begin with "Experimental". A switch that only a test needs is a variable.
- **A setting is one line of `runtime/settings_table.h`.** The player's file, the check of its values
  and the two tables of this page come from there (`settings_test.py --write` puts them here). C code
  reads it with `port_setting` (`runtime/host_settings.h`), Python with `runtime/settings.py`.
- **Your copy of the game is only read.** No file of it, and nothing out of one, is put into the
  repository, a log or a report. Map files go by letters in what is written here.
- Platform headers name 16-bit text `wchar_t` and give every function its calling convention, as
  the convention is part of a name for Microsoft's targets.
