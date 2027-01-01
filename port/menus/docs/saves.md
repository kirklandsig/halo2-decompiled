# The player's saves

These checks show what the player sees when a save is damaged or the disk fills up, and
whether a save survives a stop in the middle of a write.

Each profile or variant has a folder on the `u` drive. `savename.port` holds its name.
The game also needs the data file to list the save. On loading, it checks the signature just
after the expected data.

From the project root, [set the data folder](paths.md) and run the [save paths](paths.md#one-copy-no-game---part-menus).

    python3 port/menus/suite.py 'saves-*'

Look for paths that went wrong at the top of the [final table](paths.md#the-whole-set).

On Linux, `disk_test_library.c` logs each operation that can change the saves' drive.
It can copy the drive before each step, stop the program at a chosen step or make the disk
full from that step on.

`saves.py` counts a folder with a name and any correctly signed file as whole. A signed campaign
can hide a damaged profile. It gives each name a letter, or just counts for more than twelve saves.
It takes `NAME.port-whole` in place of `NAME`, ignores `NAME.port-new-NUMBER` and
`port~saves.room`, and counts the old name in `savename.old-FOLDER` until the replacement
in `FOLDER` is whole. It ignores `savename.old-00000000`, the mark of a deletion.

To check each write on Linux, first build the library.

    python3 port/menus/saves.py library

Append the `--play-arg` options it prints to the command below. Before running it, replace
`copy` with [your disc image or data folder](../../README.md#run-it) and `SAVES` with the
absolute path of `build/menus/saves/files`. Leave the `/u` after `SAVES` in the printed
option. The script clears `SAVES` at the start. Use absolute paths outside it for `FILE`,
a new log, and `FOLDER`, an empty folder for the copies before each step.

    python3 port/menus/run.py saves-profiles --data copy --ready 90

The first column of the log gives the step numbers. To repeat the run with a stop before
step N, add `--play-arg=--env=HALO2_MENUS_DISK_STOP=N`. For a disk that is full from step N
on, add `--play-arg=--env=HALO2_MENUS_DISK_FULL=N` instead. Use a new log and an empty
folder for each run.

    python3 port/menus/saves.py steps FOLDER FILE --end SAVES
    python3 port/menus/saves.py judge SAVES

Use the same three paths here. `--end` supplies the state after the last write. Look for
`LOST` and the count of steps that would lose a save. A loss gives status 1. `judge` checks
the final saves and gives status 1 if a folder lacks a name or has no correctly signed file.

    python3 port/menus/saves.py watch FOLDER PID
    python3 port/menus/saves.py many FROM TO 4096
    python3 port/menus/saves.py harm FROM TO cut

For `watch`, `FOLDER` is the saves folder this time. Give the Linux process id of the Windows
game under Wine. `watch` samples the saves until the program ends and gives status 1 if a
stop in any state it saw would lose a save.

For `many` and `harm`, give the source folder and a destination that does not yet exist.
`many` makes 4,096 numbered copies of the first whole save. `harm` copies the folder and
changes the last save folder in name order. `cut`, `empty`, `zero`, `bit` and `gone` affect every
file beside `savename.port`, including the campaign. `unnamed` removes the name alone.
`twin` puts an intact copy of that save beside it. To have the runner make the copy, put `--saves NAME --saves-harm KIND`
on the script's `# menus:` line. First run the script that [makes the saves](measuring.md#a-players-settings)
with `--saves-new NAME`. The runner leaves `NAME` alone and makes `NAME-KIND` afresh each time
(`NAME-windows` and `NAME-KIND-windows` on Windows).

During a rename or edit the runtime normally keeps the old save until the new one is whole.
If the disk has no room for a second file, a stop during an overwrite can damage the old save.
See [Saved games](../../runtime/docs/saves.md#saved-games) for how the runtime recovers after a stop.
The checks above cover a program that ends during a write. They do not simulate a loss of power.

| Case | What the player sees | The saves |
| --- | --- | --- |
| 4,096 saves, the most the game allows | the list has them all; one more opens dialog 0x4a (a profile) or 0x4b (a variant) | whole |
| a name of 17 letters | 16 are taken | whole |
| an empty name, or one that is taken | refused | whole |
| names in letters outside English | listed, sign in, edited, renamed; the English game shows Japanese and Cyrillic letters as boxes | whole |
| the disk can only be read | a new profile ends in dialog 0xc; a rename and an edit change nothing and say nothing | whole |
| the disk is full at the start | start opens dialog 0x20: its first choice asks for the dashboard and ends the program, its second plays without room | whole |
| the disk fills up during a rename | nothing: the save keeps its old name; asked again, dialog 0x4e (a profile) or 0x4f (a variant) says that there is no room, instead of the keyboard; an edit is still kept | whole |
| a file cut in half or with one wrong bit | listed; picking it opens dialog 0x77 (a profile) or 0x79 (a variant), whose first choice deletes it | the others whole |
| the file gone, emptied or all zeros, the name left | not in the list. With a campaign of its own a profile whose file is emptied or all zeros is listed, as in the row above | the others whole |
| two saves of one name, as a copied folder makes them | the port appends a number to the second name. You can sign in with either profile, edit it or delete it independently | whole |
