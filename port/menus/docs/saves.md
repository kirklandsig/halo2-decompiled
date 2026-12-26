# The player's saves

The port keeps each profile and each variant in a folder of its own on the saves' drive: a file with
the save's name, which makes the folder a save, and the game's file, which ends in a signature over
the rest. The game lists every save that has a name and takes only one whose signature is right.

    python3 port/menus/suite.py 'saves-*'

A program can end in the middle of a save. `disk_test_library.c` goes into a run of the Linux
program, notes every step on the saves' drive, and can keep the state before each, end the program
at one, or make the disk full from one on; `saves.py` then says which saves are whole and which
steps lose one. It prints a letter for each save, never its name. Of the files a runtime may keep
beside a save it takes `NAME.port-whole` as the save, passes over `NAME.port-new-NUMBER` and
`port~saves.room`, and counts a save whose name was put away for another (`savename.old-FOLDER`)
until that other one is whole.

    python3 port/menus/saves.py library          # builds the library and says how to use it
    python3 port/menus/saves.py steps KEEP LOG   # every step, and what a program ended before it leaves
    python3 port/menus/saves.py judge FOLDER     # the saves of a folder
    python3 port/menus/saves.py watch FOLDER PID # the same while the Windows program PID runs
    python3 port/menus/saves.py many FROM TO 4096    # a folder with so many copies of FROM's first save
    python3 port/menus/saves.py harm FROM TO cut    # a copy whose newest save is damaged (the kinds of --saves-harm)

The game renames a save by making a new one, deleting the old one and only then writing the new
one's file, and it edits one by writing over its file, the signature last. On the console a program
that ends in those few milliseconds loses that save. The port's runtime keeps the old one until the
new one is whole ([Saved games](../../runtime/docs/saves.md#saved-games): none of the 565 steps these paths make on
the saves' drive loses a save to a program that ends there.

| Case | What the player sees | The saves |
| --- | --- | --- |
| 4,096 saves, the most the game allows | the list has them all; one more opens dialog 0x4a (a profile) or 0x4b (a variant) | whole |
| a name of 17 letters | 16 are taken | whole |
| a name with no letters, or one that is taken | refused | whole |
| names in letters outside English | listed, sign in, edited, renamed; the English game shows Japanese and Cyrillic letters as boxes | whole |
| the folder is read-only | a new profile ends in dialog 0xc; a rename and an edit change nothing and say nothing | whole |
| the disk is full at the start | start opens dialog 0x20: its first choice asks for the dashboard and ends the program, its second plays without room | whole |
| the disk fills up during a rename | nothing: the save keeps its old name; asked again, dialog 0x4e (no room) opens instead of the keyboard; an edit is still kept | whole |
| a file cut in half, emptied, all zeros or with one wrong bit | listed; picking it opens dialog 0x77 (a profile) or 0x79 (a variant), whose first choice deletes it | the others whole |
| the file gone, the name left | not in the sign-in list | the others whole |
