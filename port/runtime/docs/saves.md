# Saves

How a save is written so that a crash, a power cut or a full disk does not cost it, and how the program ends. Where the
saves lie is in [Where the saves are](../../docs/saves.md).

## Saved games

A save is a folder of `u:` named by 8 hex digits, with its display name in `savename.port` beside the game's own
files. A new save takes the first free number, and a search gives them in the order of their folders' names, so the
game lists the profiles in one order on every system.

- **Whole or not at all.** The game writes a save's file over the old one. The runtime gives it a file beside that
  (`NAME.port-new-NUMBER`), puts it on the disk as the game closes it, and renames it to `NAME.port-whole`, from where
  on it is the save, and then to `NAME`. So a crash or a power cut leaves the save before or the new one, and once the
  game was told that a save is done, that one. A name another program holds is tried again for a second, then the file
  is copied over the old one; a copy cut off is made again at the next start. A new file that a virus scanner holds for
  longer than six seconds gets its place when the game next opens the save or lists the saves.
- **A new name.** The game makes a new save, deletes the old one, and only then writes the new one's file. The runtime
  keeps the old one until that is whole: with its name put away (`savename.old-` and the new folder's number), or still
  listed where another program holds the name. After an end in between it has its name back at the next start.
- **A new save that cannot be made** (a full disk, no room for another open file) leaves nothing, and the game says so.
- **A delete** takes the name first and finishes at the next start when it was cut off. While another program holds the
  name the save stays, whole. The game takes no notice, so the runtime tells the player.
- **A full disk.** The game does not say when a campaign could not be saved: its screen shows the same words. So the
  runtime keeps the room for one more campaign beside the saves (`port~saves.room`, 4 MB) and gives it up when a save
  finds none. The old save's room then takes its place. It never takes the 4.6 MB that the game wants to find free as
  a player signs in. Where it has none and the disk is full, a save is gathered in memory and written over the old
  one in one go at its close. Only an end in that write costs the save.
- **One call at a time.** Making, deleting and searching lock the folder against other threads and programs, and wait
  two seconds at most for a lock.
- **Leftovers.** A save that a program ended in the middle of making is not listed, and its name is free. The start
  takes away each folder of `u:` that is named as a save, has not changed for a day (a folder kept the same on two PCs
  may get a save's name long before its files) and holds nothing of the player's: a name, a picture, empty files or
  zeros, or a new name's copy of another save's campaign.
- **Signatures** are SHA-1 of a fixed prefix, the non-roamable flag and the data.

A save whose bytes the disk itself has spoiled is listed, and the game calls it damaged and offers to delete it. One
whose name is spoiled is not listed, and its files stay.

## The program's end

- **A save under way is waited for** (`port_files_finish` in `files.c`), at the window's close, Ctrl+C and the game's
  own end: until no call that writes one is running and none has ended in the last 250 ms. After one second no other
  thread may begin one; after three the program ends all the same, since Windows gives five, and the save before stays.
- **The motors stop**, on every way out ([Rumble](gamepads.md#rumble)).
- **An end has 15 seconds.** A library that waits for a thread of its own would keep the program,
  unseen, and with it its folders. So on Windows no library is told of the end (`port_end_process`
  in `windows/start.c`). On Linux the program's own `exit` (`port/link/time_limit.c`) begins the limit, so
  each end that goes through it has it, a closed terminal too. Past it the process ends and says so.
- **The dashboard.** The port has none. Where the game asks for it the program ends with status 0. One line says which
  page it wanted, and a second, in a message too, what the player can do instead.

[The statuses](../../docs/trouble.md) that a game ends with are in the page for players.
