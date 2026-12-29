# The player's saves

These checks show what the player sees when a save is damaged or the disk fills up, and
whether a save survives a stop in the middle of a write.

Each profile or variant has a folder on the `u` drive. `savename.port` holds its name.
The game also needs the data file to list the save. It checks the signature at the end of
that file when it loads the save.

    python3 port/menus/suite.py 'saves-*'

A program can end in the middle of a save. `disk_test_library.c` goes into a run of the Linux
program, notes every step on the saves' drive, and can keep the state before each, end the program
at one, or make the disk full from one on; `saves.py` then says which saves are whole and which
steps lose one. It prints a letter for each save, never its name. Of the files a runtime may keep
beside a save it takes `NAME.port-whole` as the save, passes over `NAME.port-new-NUMBER` and
`port~saves.room`, and counts a save whose name was put away for another (`savename.old-FOLDER`)
until that other one is whole.

To check each write on Linux, first build the library.

    python3 port/menus/saves.py library

Append the `--play-arg` options it prints to the following command before running it.
To end the program before step N, add `--play-arg=--env=HALO2_MENUS_DISK_STOP=N` too. For a disk
that is full from step N on, add `--play-arg=--env=HALO2_MENUS_DISK_FULL=N`. The log has the
number of each step.

    python3 port/menus/run.py saves-profiles --data copy --ready 90

Use [your data folder](../../README.md#run-it) for `copy`. In the printed options replace
`SAVES` with the absolute path of `build/menus/saves/files`. The script clears that folder
at the start. Use absolute paths outside it for `FILE`, a new log, and `FOLDER`, an empty
folder for the copies before each write.

    python3 port/menus/saves.py steps FOLDER FILE --end SAVES
    python3 port/menus/saves.py judge SAVES

Use the same three paths here. `--end` supplies the state after the last write. Look for
`LOST` and the count of steps that would lose a save. A loss gives status 1. `judge` checks
the final saves and gives status 1 for an incomplete save.

    python3 port/menus/saves.py watch FOLDER PID
    python3 port/menus/saves.py many FROM TO 4096
    python3 port/menus/saves.py harm FROM TO cut

For `watch`, give the saves folder and the Linux process id of the Windows game under Wine.
For `many` and `harm`, give the source folder and a new destination. `many` copies the first
whole save. `harm` damages the save whose folder sorts last by name. The kinds are `cut`,
`empty`, `zero`, `bit`, `gone` and `unnamed`. A seventh, `twin`, damages nothing: it puts a copy
of that save beside it. A script can use `--saves-harm KIND` with `--saves NAME` to play on such a
folder.

During a rename or edit the runtime keeps the old save until the new one is whole.
See [Saved games](../../runtime/docs/saves.md#saved-games) for how it recovers after a stop.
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
| two saves of one name, as a copied folder makes them | the second has a number behind its name; each signs in, is changed and deleted by itself | whole |
