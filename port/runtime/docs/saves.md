# Saves

How the runtime protects a save, when a full disk puts the old save at risk, and how the program ends.
For the folders to back up see [Where the saves are](../../docs/saves.md).

## Saved games

A save is a folder of `u:` named by 8 hex digits, with its display name in `savename.port` beside the game's own
files. A copy that a player made can have a folder of another name (`00000001 - Copy`). It is written and recovered in
the same way, if the game can list it: a folder's name has up to 15 letters. A new save takes the first free number, and
a search gives them in the order of their folders' names, so the game lists the profiles in one order on every system.

- **Replacing a file.** Normally the runtime writes `NAME.port-new-NUMBER` beside the old file. When the game
  closes it the runtime flushes it to disk and renames it to `NAME.port-whole`. From then on a reader can use
  the new file even if the last rename to `NAME` has to wait. If another program holds the old name, the runtime
  retries for a second, then copies the file over the old one; a copy cut off is made again at the next start. A new
  file that a virus scanner holds for longer than six seconds gets its place when the game next opens the save or lists
  the saves. When several files wait the newest whole one counts, by the files' own times (`port_new_is_last`). So a
  `.port-whole` that another program held while a later save took its place does not come back.
- **A disk that goes away meanwhile**, such as a stick that is pulled out. The game saves a campaign once, as the
  player leaves the level, and goes on to the menus whether that worked or not. So the runtime keeps what the new file
  holds in memory until it is closed, unless that is more than 4 MB or there is no memory for it. When the
  [folder of the maps' copies](files.md#when-a-drive-fails) is away too, the game stands still in any case: the save waits
  with it, and is written anew once the disk is back. For one failed write that is tried five times at most, in case the
  disk goes away again and again (`port_save_written_again` in `save_lost_disk.c`).
  A new profile, another name, a delete and the list of the saves wait too, also when the disk goes in the middle of the
  call. A folder that such a call had only begun is removed before it is made again. Saves on a disk of their own
  (`HALO2_PORT_DRIVE_U`) do not wait: the write fails.
  The old save stays as long as the new one goes to a second file. Where the disk has no room for that, the save is
  written over the old one, on either disk: if the disk goes away in the middle and does not come back, neither of the
  two is whole.
- **A mark against writing**, as on files and folders that came back from a backup or a disc. The runtime takes it off
  a save's folder at the first call for a save and off a file when the game writes it. With the mark such a save would
  stay as it was, and where the folder has it too no campaign could begin.
- **A new name.** The game makes a new save, deletes the old one, and only then writes the new one's file. The runtime
  keeps the old one until that is whole: with its name put away (`savename.old-` and the new folder's number), or still
  listed where another program holds the name. After an end in between it has its name back at the next start.
  Before the delete the game copies the campaign to the new save, and it treats a campaign that it cannot open as missing.
  So if the new save has no campaign, the runtime moves the old save's there before the old save goes
  (`port_save_bring_campaign`). Files there that the game does not know move too, such as the player's own copy of a
  campaign.
- **A new save that cannot be made** (a full disk, no room for another open file) leaves nothing, and the game says so.
- **A delete** takes the name first and finishes at the next start when it was cut off or a file was held. The removal of
  an unfinished save goes the same way. While another program holds the
  name the save stays, whole. The game takes no notice, so the runtime tells the player.
- **Two saves of one name.** The game asks for a save and deletes it by its name alone, and offers "Halo0001" to the
  first player on every PC. When the saves of two PCs lie in one folder, the program's start puts a number behind the
  display name of the later one before the game sees it ("Halo0001 2"), and the log says which folder that is (`save_names.c`). Once the game has
  a save it has the name in its memory too and would ask for the save by the old one, so that name stays.
- **A copy that comes while the game runs** gets such a number behind its display name at the next search, before the
  game sees it. That holds for a
  copy whose folder comes first too: the name stands for the save that the game has had longer (`port_save_comes_first`).
  The game remembers a player by the name alone. With that name on the copy it would sign the player in there after the
  next level and write the settings into it. So a copy that cannot have another name yet is not in the game's list. All
  of this holds only if the start could read the name of every save. Else a save that turns up later may have been there
  all the time: until the next start no search gives a number, and none keeps a copy out of the list.
- **A copy whose files are still coming**, one by one and in any order. While it has nothing in its own file, a start and
  a search leave it out of the list if another save has its name (`port_save_leave_unfinished`). Otherwise the copy
  could take the name from the player's own save at a start, if that save's folder is behind the copy's in the order of
  their names. A number for the copy could not go into the file that is still to come, and the game would keep no change
  of the copy until the program's next start. A sync program may write a file under a name of its own until it is whole,
  such as `~syncthing~profile.tmp`. So only the names that the game opens count as a save's own file
  (`port_save_is_own_file`). Any other file is left alone, and counts as the player's when a folder is to be cleared
  away.
- **Links, and folders that OneDrive keeps the same.** Where the player has put a link in the place of a save's file, the
  file it leads to is written in place, since a new one beside it would replace the link. Windows marks the files that
  OneDrive keeps as it marks links. `port_is_link` asks what the mark is for, so that saves there are replaced as safely as
  anywhere else.
- **A save that goes while the game uses it**, as when it is deleted on the other of two PCs that share a synced folder.
  What was played in the level would be lost, since the game says nothing when the campaign cannot be written. So the
  runtime keeps each save's name and own file in memory, as they were last whole on the disk. When the game writes to a
  save whose folder, name or own file is gone, `port_save_known_mend` in `save_known.c` makes these anew, before the
  write and once more after it, and the log says so. A folder that goes during the write takes the new file with it. That
  file is then written again from memory (`port_save_written_again`). The campaign that went is not kept: there is none
  until the game writes one, which it does as a level begins and as the player leaves it. Until the game writes to such
  a save, the menus do not list it. After a match in which nothing was written the game gives the save up
  (`saved_game_refresh_profile_index`). A new save never gets the folder number of one that went, because the game may
  still write there.
- **The name inside a save's file.** The game shows and saves a profile or a game type under the name in its own file.
  Where that is not the name beside it, the next write is a new name for the save, and when that name is taken the game
  deletes the save that has it. So a number goes into both places, and the start gives a save whose two names differ the
  one beside its file. Both new files are written before the first takes its place. If either cannot, both names stay as
  they were until the next start.
- **A delete that may mean another save** takes none, and the log says so (`port_save_delete_is_sure`). That is a delete
  of a name that two saves have, or any delete while the name of another save cannot be read. It is also the one with
  which the game clears up after a new save that it could not make: what has that name is an older save.
- **A full disk.** The game's screen says the same thing whether a campaign was saved or not. The runtime tries
  to keep about 4 MB in `u:\port~saves.room` for a campaign or a replacement of an existing nonempty file.
  It avoids taking free space below the 4.6 MB the game checks for at sign-in. After using the reserve it tries
  to make it again.
  If there is no room for a separate file, the runtime may overwrite the old one. For files up to 4 MB
  `port_save_gather` tries to collect the changes in memory and write them at close. If it cannot, writes go
  straight to the file. An interruption during an overwrite can damage the old save.
- **One call at a time.** `port_save_begin` in `save_folders.c` serialises creates, deletes and searches with a
  lock shared by the program's threads. A folder that the game [holds as long as it
  runs](files.md#when-a-drive-fails) needs no further lock. Any other folder is locked for the call. If another
  program has that lock, the call waits up to two seconds, then goes on without it.
- **Leftovers.** A search hides an unfinished save from another run once the folder's time differs from the
  current time by at least 200 ms (`port_save_half_made`). The name is then free. Cleanup waits a day because a
  folder shared between PCs can get a save's name long before its files. At startup, with the folder locked,
  the runtime removes abandoned save folders that hold only a name, a picture and empty or zero-filled files.
  Such a folder may also hold a copy of another save's campaign, left by a rename, but only beside an empty or
  zero-filled file.
- **Signatures** are SHA-1 of a fixed prefix, the non-roamable flag and the data.

A missing or empty `savename.port` keeps a save out of the list. Its files stay. A nonempty name the game does
not recognise can still reach the game, which calls the save damaged and offers to delete it.

### What cannot be read just now

Another program may hold a file, and a disk or a server may fail for a moment. So each question about a save has three
answers: yes, no, and that it cannot be told now. On the third nothing is renamed, replaced, removed or taken for
missing. The log names the folder, and the next search or the next start asks again. These functions keep to that:

- `port_folder_names` gives all names in a folder or none. No other code about the saves lists a folder.
- `port_is_there` says of a `stat` or an `open` whether nothing is there or only no answer came.
- `port_save_file_signed` and `port_save_name` give -1 for what they could not read, `port_save_state` gives
  `PORT_SAVE_MAIN_UNREAD`.

| What cannot be read | What happens until it can |
| --- | --- |
| a save's display name | the save is not in the game's list, no new save is made, no other save is deleted, and no save gets a number behind its name, which could be that one's. If the start could still read every name, a copy that came while the game runs under the name of another save is not in the list either |
| a save's file, or a newer one beside it | the save is listed, and the game reads the file that has the save's name, if it can. Nothing takes that file's place |
| a save's folder | the same. A delete or a new name that was cut off there waits |
| the folder of all saves | the game shows no saves, and the player is told why |

A folder that the runtime did not name and that nobody may look into (`lost+found`) is no save.
The mode `unread` of `saves_test.cpp` puts each file and folder out of reach at one start, in every state that an ended
program can leave, and compares what the next start makes of it with a start where nothing was.

## The program's end

- **Waiting for writes.** At the window's close, Ctrl+C and the game's own end, `port_files_finish` in `files.c`
  waits for all writes to finish and for 250 ms to pass since the last save write. After one second it stops
  other threads from beginning writes and drops the 250 ms requirement. After three seconds it stops waiting
  even if a write is still running. The rest of shutdown follows.
- **Stopping the motors** is covered in [Rumble](gamepads.md#rumble).
- **An end has 15 seconds.** A library that waits for a thread of its own would keep the program,
  unseen, and with it its folders. So on Windows no library is told of the end (`port_end_process`
  in `windows/start_exit.h`). On a Linux PC the program's own `exit` (`port/link/time_limit.c`) begins the limit, so
  each end that goes through it has it, a closed terminal too. Past it the process ends and says so.
- **The dashboard.** The port has none. When the game asks for it the program logs the page requested and ends
  with status 0. Requests for disk space, network settings or online accounts also tell the player what to do.
  Asking for the dashboard's main menu just leaves the game.

[The statuses](../../docs/trouble.md) that a game ends with are in the page for players.
