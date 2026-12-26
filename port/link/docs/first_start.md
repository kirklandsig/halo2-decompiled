# The first start: the player's copy of the game

How the program finds the player's copy, and what it says of one that is not whole. For work on `first_start.c`,
`disc_image.c` and `data_folder.c` in `port/link/`; a player finds the steps in [Playing](../../docs/playing.md).

The start files (`play.sh`, `play.cmd`, `halo2-port.exe`) set `HALO2_PORT_DRIVE_D` to a word in the place of a folder,
and `first_start.c` finds the copy, before anything else of the program wants it:

| The setting | What happens |
| --- | --- |
| `ask` | the folder of last time, which `data-folder.txt` with the saves names. Without one, or when it is gone, the player is asked |
| `ask:NAME` | NAME first, a folder or a disc image; when it is of no use the player is told why, and asked |
| the name of a disc image | its files are taken; when that fails the program says why and ends |
| a folder, or nothing | nothing of this: only the look at the data below |

- **What the player is asked for** is one file: the image of the disc, or `default.xbe` in the folder that has the
  disc's files. The question says what the game needs, what was wrong with the last answer, and where the files go. It
  comes in Windows's own windows, on Linux in the desktop's (`zenity` or `kdialog`), without a desktop in the terminal,
  also where `play.sh` reads the program's lines there for the log.
  With nobody to ask, the program says how to give the name.
- **Of an image** the `maps` folder, `default.xbe` and the films in `bink` are copied, about 4.5 GB, to the folder `d`
  with the saves. An image without films is taken as it is. Lines in the text window, or a window on a Linux desktop,
  say how far it is. Then the image is not needed any more.
- **A folder** is used where it is and never written to.
- **A copy that was broken off** goes on at the next try: files that are there and whole are kept. So a copy that lacks
  its films gets them when the same image is chosen again.
- **A player who gives none** ends the program, with status 6.

An image is one file with the disc's own list of files in it, of the game's part alone or of the whole disc. The program
reads the list, looks at everything it will take, and only then copies. What is wrong is said with what to do:

| The image | What the sentence says |
| --- | --- |
| no such file, or one the account may not open | which |
| empty, or cut short | how much of it is there, and to copy or make it again |
| packed (zip, 7z, rar and others) | to unpack it first |
| made smaller by a program (CSO, CCI, CHD) | to turn it back into a plain image |
| the film part of a disc alone | that a PC's own drive reads only that part, and to make the image in a way that takes the whole disc |
| a list of files that is damaged, or leads outside | that the image is damaged |
| another game's disc, or another build's | which build it has, and that this program cannot load its maps |
| a map file that is not what it was when the disc was made | its name. Every map has a sum of its contents in its head, and each is worked out again as it is copied |
| too little room on the disk | how much is free, how much is needed, and where |

`port/link/disc_image.c` reads the image and trusts nothing in it: names that no PC takes, places outside the file and
lists that lead in a circle are refused, and nothing is written outside the folder `d`.

## What the program says of the game's data

On the console the disc is always there and whole, so the game has no words for a file that is not: with a wrong
folder it shows a black picture. `port/link/data_folder.c` looks at the folder once, before the game's main, and
writes a line on the standard error for each thing that is wrong, with what to do. Each begins "port link: game
data:". Where the folder itself is the wrong one, the line gives two ways out: start `play.sh`, or on Windows
`halo2-port.exe`, once with the right folder, which it then remembers; or set `HALO2_PORT_DRIVE_D`. The same line says
what belongs into the folder: `maps`, and beside it `default.xbe` and `bink`.

| The folder | What the line says |
| --- | --- |
| none named, and none in the drives' folder | to start `play.sh` or `halo2-port.exe` with the folder that has `maps` in it, or to set `HALO2_PORT_DRIVE_D` |
| not there, or a file | which, and the same advice |
| there, but for a quotation mark or a space at an end of the name | which name has it, and that the folder is there without it |
| one the account may not open, or a `maps` or `fonts` folder so | that the account has no right to read it |
| the `maps` folder itself | to give the folder it is in |
| without a `maps` folder, or with a file of that name | which, and what to do |
| no map file at all | to copy the whole folder |
| `mainmenu.map`, `shared.map` or `single_player_shared.map` missing | which one, and what needs it |
| those three there and no level's map | that the menus work and no game can start |
| maps of another build of the game | how many (or which one), their build, and the build this program loads |
| a map file cut short | its name, how many of its bytes are there, and to copy it again |
| a map file of its full length with an empty end | its name, and to copy it again |
| a file with a map's ending that is no map of this game | its name |
| the `fonts` folder missing, empty, a file, or without its table | that the game has no text without it |
| a font missing that a table names, or one that is not whole | its name |
| `default.xbe` not beside `maps`, or `HALO2_PORT_XBE` naming no file | that the menus play and a level or a match stops as it begins, and where to copy it |
| that file there, and the account may not open it | to give the account the right to read it, or to copy it again |
| that file there, and not the console game's own, whole and unchanged | to copy it again |
| files that come slowly | how many were looked at in 20 seconds, and to keep the folder on the PC |

The game loads build 02.09.27.09809 of the maps and no other. The look reads each map's header and its last 4 KB,
takes 2 to 5 milliseconds for a whole copy, and ends after 20 seconds: a synced folder may fetch a file whole when
its first byte is read. Eight files are named, then only counted. The case of the letters in a name does not matter. A
whole folder gets no line, and neither do missing films.

**A map that is damaged inside** has its line only once the game has met it. The look above reads no map whole, that
would be 4 GB, but the game does: it plays from a copy on its own drive and holds the copy to the checksum in the map's
header. After three tries in vain it gives the map up, goes back to its menu and shows a box that speaks of a dirty or
damaged disc. (Where it was the next level's map, the A button on that box ends the program. A system link lobby stays,
and says that the map failed to load.) Which file it was it says nowhere. So the program looks at the game's table of
failed copies once a second and once more at its end (`start.cpp`), finds out what is wrong with such a file, and says
it, each file once: in the log and in a message window. The next level's map is copied during a level, so its line comes
before the level ends.

| The map the game gave up | What the line says |
| --- | --- |
| does not agree with its checksum | that it is damaged, and to copy it again |
| is not there, is cut short or cannot be read to its end | that, and to copy it |
| is of another build, or was made for other shared files than those beside it | which build; or which two files are of two discs, and to copy the whole folder from one |
| is read too slowly to be looked at in 8 seconds | to copy it to a disk of this PC |
| has nothing wrong with it | nothing: its copy could not be written, and the runtime has said why ([When a drive fails](../../runtime/docs/files.md#when-a-drive-fails)) |

## Where a player reads the lines

- **All of them** are in the game's log. A player who started the game with no terminal gets the first one in a message
  window.
- **On Windows** a start begins with the look alone: `HALO2_PORT_DATA_CHECK=1` has the program look, write its lines and
  end, with status 1 when there was one and 0 when there was none. With any other status the game would not start
  either, and the text window says why: a copy of the disc's files that was broken off, memory another program holds, a
  library that is missing, a program that Windows did not let run. The game itself then starts with
  `HALO2_PORT_DATA_SAID=1`, so that no second message window comes.
- **Under `port/link.py` and `port/window/demo.py`** the lines are printed as they come and again after the game. They
  are also the `data` rows of `run.txt`, in the folder of the build.
