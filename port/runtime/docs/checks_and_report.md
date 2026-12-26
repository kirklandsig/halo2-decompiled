# The checks a player starts first, and the report

**`check-pc.exe`** (`windows/pc_check.c`). `pc_check.py FOLDER` builds it into a player's folder, with `by-hand.txt`,
the list of what a person has to look at. Both lists are in [What only a Windows PC can
show](../../docs/windows_by_hand.md); `pc_check.py` reads the second one there, so that heading and the form of its
lines have to stay. Each part has a process of its own, so a driver that crashes ends its part only. No microphone is
opened, no setting changed. `pc-check.txt` holds fixed words and numbers, and a card's or a library's name through a
filter. What is wrong with the player's copy names folders, so it stands at the end of the window alone.

**The build's name.** A program that was built with one says it first in its log, `port build: NAME`, and its start file
has the same (`HALO2_PORT_START_FILE` in `play.cmd`, `build=` in `play.sh`). Where the two differ, one of the files
stayed from another version: the start file then starts nothing and says so. Both checks and `report.txt` tell it too.

**The file for a helper**, `report.txt`. `check-pc.exe --report` (`windows/report.c`) and `check-pc.sh --report`, each
behind its double click, write the check's text with the build (`version.txt`, the program's size and `cksum` number,
its name), the settings that are not the game's own, and the last two logs, of a long one the first 96 KB and the last
384 KB. Where the folder takes no file it goes to the temporary folder, on Linux to the folder of the saves. All of it
goes through one filter, whose rules are at the head of `windows/report.c`: below a known folder only the port's own
folders and a plain file name can stay, and below the home folder nothing. `report_cases.py` lists what the file must
never hold, each kind with the lines that test it on both systems. A new line of the log that quotes something gets its
case there first.

**`linux/check-pc.sh`** is a script, since a program of the port's own would not start just where it is needed. It looks
at 32-bit programs and each 32-bit library the game needs, the graphics driver, the sound, the decoders, the gamepads,
the folder of the saves and its room, how the last game went, the lines of the settings file that are of no use, and the
player's copy of the game. It ends with one command that installs what is missing, for the families of Debian, Fedora,
Arch and openSUSE (only Ubuntu's names were looked up in its own lists), and leaves the same words in `pc-check.txt`.
