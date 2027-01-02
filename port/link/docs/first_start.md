# The first start: the player's copy of the game

How the program finds the player's copy, and what it says of one that is not whole. For work on `first_start.c`,
`ask_player.c`, `disc_copy.c`, `map_file.c` and the files `data_*.c` in `port/link/`, and on `disc_image.c` in
`port/runtime/`; a player finds the steps in [Playing](../../docs/playing.md).

Where no setting names the copy, the start files (`play.sh`, `play.cmd`, `halo2-port.exe`) set `HALO2_PORT_DRIVE_D` to
a word in the place of a folder, and `first_start.c` finds the copy, before anything else of the program wants it:

| The setting | What happens |
| --- | --- |
| `ask` | the folder or the image of last time, which `data-folder.txt` with the saves names. Without one, or when it is gone, the player is asked |
| `ask:NAME` | NAME first, a folder or a disc image; when it is of no use the player is told why, and asked |
| the name of a disc image | the game plays from it; when it is of no use the program says why and ends |
| `descriptor:N` | an image that an app has opened already, for programs that hold the game (`port/compat/not_x86/app.h`) |
| a folder, or nothing | nothing of this: only the look at the data below |

- **What the player is asked for** is one file: the image of the disc, or `default.xbe` in the folder that has the
  disc's files. The question says what the game needs, what was wrong with the last answer, and where the files go. It
  comes in Windows's own windows, on Linux in the desktop's (`zenity` or `kdialog`), without a desktop in the terminal,
  also where `play.sh` reads the program's lines there for the log.
  With nobody to ask, the program says how to give the name.
- **An image is played from where it lies.** The program looks at everything the game will need, says in one line that
  the game plays straight from the image and that it has to stay in its place, and starts. Nothing is copied: the game
  reads the image as its disc drive ([Files](../../runtime/docs/files.md#the-disc-drive-as-a-folder-or-an-image)).
  An image without films is taken as it is, with a line that says so.
- **Or its files are copied**, for an image on a slow drive or one that is taken out. A player who has just chosen an
  image in a window or the terminal is asked once which it shall be; Enter means playing from the image. The setting
  `HALO2_PORT_COPY_IMAGE` answers for good: 1 copies, 0 plays from the image. Copied are the `maps` folder,
  `default.xbe` and the films in `bink`, about 4.5 GB, to [one of two places](#where-an-images-files-go). Lines in the text window, or a
  window on a Linux desktop, say how far it is. Then the image is not needed any more, also where the settings still
  name it and ask for the copy: `copied-from.txt` beside the files says whose they are, and each later start plays from
  them. A second start while the first one copies ends and says so.
- **The image of last time** is known by its name, its length and a sum of its lists of files. When it is gone, on a
  drive that is not connected, or another one than before, the player is told so before the game starts, and asked for
  a new one.
- **On another PC or a network disk** the image or the folder is taken as anywhere else, on Windows by a drive's letter or by
  the share's own name (`\\server\share\...`).
- **A folder** is used where it is and never written to. So is a copy that an earlier version made: nothing changes
  for a player who has one.
- **A copy that was broken off** goes on when the same image is chosen again and copied: files that are there and whole
  are kept. So a copy that lacks its films gets them that way. Until all files are there `copy-begun.txt` lies beside
  them, and the start files pass over a folder `game files` that has it.
- **A player who gives none** ends the program, with status 6.

An image is one file with the disc's own list of files in it, of the game's part alone or of the whole disc. The
program reads the list and looks at everything the game needs, and only then starts or copies. What is wrong is said
with what to do:

| The image | What the sentence says |
| --- | --- |
| no such file, or one the account may not open | which |
| empty, or cut short | how much of it is there, and to copy or make it again |
| packed (zip, 7z, rar and others) | to unpack it first |
| made smaller by a program (CSO, CCI, CHD) | to turn it back into a plain image |
| the film part of a disc alone | that a PC's own drive reads only that part, and to make the image in a way that takes the whole disc |
| a list of files that is damaged, or leads outside | that the image is damaged |
| another game's disc, or one that lacks files | what is missing, and to choose a complete Halo 2 Xbox disc image |
| the disc of another build of the game | which build it has, and that this program cannot load its maps |
| that can only be read from its beginning on (a pipe, a file that is still in a cloud) | to keep the file on the PC itself |
| a map file that is not what it was when the disc was made | its name. Every map has a sum of its contents in its head, and each is worked out again as it is copied. Played from the image, the game looks at it itself (below, "A map that is damaged inside") |
| too little room on the disk, for a copy | how much is free, how much is needed, and where |

`port/runtime/disc_image.c` reads the image and trusts nothing in it: names that no PC takes, places outside the file and
lists that lead in a circle are refused, and nothing is written outside the folder that the files go to.

## Where an image's files go

After "Copy the files?" a second question names both places and the free room on their disks:

- **Beside the program**, in the folder `game files`. This is the usual answer. The start files look there at every start,
  right after a `maps` folder beside the program, so a folder that was carried to another disk or PC plays at once.
- **With the saves**, in the folder `d`.

`data-folder.txt` remembers either, so a newer version in another folder finds it too. Where a copy was broken off, its
place is the usual answer and the question says so. Without the second question the files go to

| What is so | The place |
| --- | --- |
| `HALO2_PORT_COPY_IMAGE` is set, or `HALO2_PORT_ROOT`, or a folder `drives` is beside the program | `d` |
| `RECOMPLAUNCHER` is set: that launcher may replace the program's folder | `d` |
| the program's folder takes no new folder, or lies among the saves | `d` |
| one of the two disks alone has room, with what is kept of an earlier copy | that one, and the line in the log says why |

## What the program says of the game's data

On the console the disc is always there and whole, so the game has no words for a file that is not: with a wrong
folder it shows a black picture. `port/link/data_folder.c` looks at the folder, or at the image that the game plays
from, once, before the game's main, and writes a line on the standard error for each thing that is wrong, with what to
do. Each begins "port link: game data:". Where the folder itself is the wrong one, the line gives two ways out: start
`play.sh`, or on Windows `halo2-port.exe`, once with the right folder, which it then remembers; or set
`HALO2_PORT_DRIVE_D`. The same line says what belongs into the folder: `maps`, and beside it `default.xbe` and `bink`.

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
and says that the map failed to load.) Neither message names the file. Before each picture the game's thread lists the
maps it gave up copying. The program checks this list once a second and again at shutdown (`start.cpp`). It reports
each file's fault once in the log and in a message window. The game copies the next map during play, so its line
comes before the level ends.

**A drive that was away for a while, or fails now and then,** would cost the player the end of the level in the same
way: the game's three tries at the next map are over in no time, and it never tries again. On the console that is right,
since a disc that cannot be read stays so. Here a failed read is no fault of the map's. The check waits until the file can
be read, also at the place where a read had failed, and asks for another try (`data_given_up.c`). It goes by reads, since a
system can go on answering for the names on a drive that is gone. Before the next picture the game's thread clears the
failure count for that map, and the game copies it again. The maps of a map pack are treated the same way.

If the level ends while the drive is still away, the game goes to its menu and shows the box about the disc over it. It
never takes that box down. Once the drive can be read, the port does (`close_disc_box` in `start.cpp`), and the player
chooses the level again. Where the menu's own map failed as the game started, there is nothing behind the box, and the
fonts may be missing too. Then the box stays and no map is tried again: the player starts the game anew. If the
menu's map is damaged and no read of its drive has failed, its line comes while the box is up.

| The map the game gave up | What the line says |
| --- | --- |
| does not agree with its checksum | that it is damaged, and to copy it again, or to make the image again |
| is not there, is cut short or cannot be read to its end | that, and to copy it, or the image |
| is of another build, or was made for other shared files than those beside it | which build; or which two files are of two discs, and to copy the whole folder from one |
| is read too slowly to be looked at in 8 seconds | to copy it, or the image, to a disk of this PC. If a read of its drive had failed, the game first tries again, up to ten times |
| cannot be read, because its drive is away or fails | nothing: the runtime has said that, and the game tries again once the file can be read. A single place that stays unreadable for ten seconds has a line: that the file cannot be read to its end |
| has nothing wrong with it | nothing. If a read of its drive had failed, the game tries again, up to ten times. If not, its copy could not be written, and the runtime has said why ([When a drive fails](../../runtime/docs/files.md#when-a-drive-fails)) |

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
