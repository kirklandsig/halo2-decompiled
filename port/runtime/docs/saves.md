# Saves

How the runtime protects a save, when a full disk puts the old save at risk, and how the program ends.
[`port_drive_folder`](../paths.c) maps `u:` to the [folder to back up](../../docs/saves.md).

## Saved games

A save is a folder under `u:`. The main file holds a profile, a game type or a playlist.
A profile's campaign goes in `auxilary.bin`. The [checkpoint files](files.md#console-paths) on `n:`
serve only the loaded map.

### Checking a copy

Close the game and copy the whole save folder. Open the copy read-only in binary mode.
Even [listing saves](../save_search.c) through the runtime can rename them or finish a delete.
Leave files such as `profile.port-whole` and `profile.port-new-NUMBER` alone. Report any pending replacement.
Keep the player's names and saved game data private.

- [`savename.port`](../save_folders.c) holds the display name in UTF-16LE without a final zero or signature.
  It can include a [translated type prefix](../../../src/saves/saved_game_file_names.cpp) such as `Profile: `.
  Use the name inside the profile or variant for the player's own text.
- For a profile, variant or saved campaign, read the [expected record length](../../../docs/notes/saving_and_checkpoints.md#reading-a-save)
  and the next 20 bytes. Reject a short read. The [game](../../../src/saves/saved_game_file_tasks.cpp)
  ignores any later bytes. [Recovery](../save_signatures.c) checks the last 20 bytes instead.
- To check a port file, compare those 20 bytes after the record with the SHA-1 digest of the ASCII text
  `port save signature`, one zero byte ending the text, one zero byte for the flag, then the whole record.
  Even to show just the difficulty, check the campaign header **and** body.
  This check belongs to the port. The console can tie a save to one console with the non-roamable flag.
  The port keeps the flag in the calculation without tying a save to a device.
- Neither `has_saved_campaign` (bit 1 at offset 4 in `profile`) nor the length of `auxilary.bin` proves a save succeeded.
  [Reserving space](../../../src/saves/game_state_profile_file.cpp) can leave a full-length file with a blank signature.
  Report a failed check. Never try to fix the player's file.

### How the port protects a save

A new save takes the first free number from `00000001` up, written as eight uppercase hex digits.
When a search first finds a signed save in a Windows copy folder such as `00000001 - Copy`, it tries to move
the folder to the first free number after resolving duplicate display names. If the move fails, the copy
keeps its path. Other folder names stay as the player chose them. To appear in the list a folder name must fit in
15 bytes and must not begin with a dot (`port_save_is_listed` in `save_folders.c`).
A search sorts saves by folder name, byte by byte, so the profiles appear in the same order on every system.

- **Replacing a file.** Normally the runtime writes `NAME.port-new-NUMBER` beside the old file. When the game
  closes it the runtime flushes it to disk and renames it to `NAME.port-whole`. From then on a reader can use
  the new file even if the last rename to `NAME` has to wait. If another program holds the old name, the runtime
  retries for up to a second, then tries to copy the file over the old one. If interrupted, it can repeat the copy.
  While the new file still has its numbered name, the runtime makes up to six attempts, each with a one-second
  limit on rename retries. If the file still waits, the runtime tries again when the game opens the file or lists
  the saves.

  A failed seek counts as a failed write. At close the runtime discards the side file.
  A program can stop after signing a numbered file but before flushing it. During recovery
  `port_new_is_last` checks the signature and the runtime flushes the file before renaming it.
  The `.port-whole` name already marks a complete file. Either can replace a missing file or one with a bad
  signature. A signed file keeps its place if its timestamp is later than the replacement's.
- **A disk removed during a save.** When the player quits a solo campaign, the game tries once to save and goes
  on to the menus even if the write fails. The runtime keeps a copy of the new file in memory until close,
  unless the file exceeds 4 MiB or there is too little memory. If the disk with the
  [working copies of the maps](files.md#when-a-drive-fails) is also missing, the game waits for it.
  When the disk returns the runtime writes the save again from memory. It makes up to five attempts if the disk
  keeps going away (`port_save_written_again` in `save_lost_disk.c`).
  Creating, renaming, deleting and listing saves also wait, even if the disk goes away during the call.
  The runtime removes a partly created folder before trying again. If only the separate disk for saves
  (`HALO2_PORT_DRIVE_U`) goes away, the write fails and the player is told.
  On either disk an interruption during an overwrite can cost the old save (see **A full disk** below).
- **Read-only files and folders.** A save restored from a backup or a disc may be read-only. The runtime makes
  the folder writable at the first save call and the file writable when the game writes it. A read-only folder
  would prevent the game from reserving space for a campaign.
- **A new name.** The game creates a new save with a zero-filled main file, copies the campaign if it can open
  it, deletes the old save and finally writes the new main file (`saved_game_file_copy_update`).
  The delete gives a name and no more, so the runtime cannot tell this old save from one that the player deletes.
  `port_save_is_sure_to_go` in `save_renames.c` has the rule: a save goes at once only if no new save, of any player,
  still waits for its main file. Else the runtime keeps it and hides it by renaming `savename.port` to `savename.old-`
  followed by the new folder's number. A new save also waits if its file could not keep the length that the game gave it
  and is empty, since the game does not hear of a fault at the close.
  If another program holds the old save's name, the old save stays listed until the new one
  is whole and the name can go. If two new saves could be meant, the old one stays listed for good and the log names
  its folder.

  If the new main file cannot be opened or its write fails, the old save gets its name back at once
  (`port_save_file_failed`). If what was written cannot be read just then, it could still be whole. Then each later call
  for a save looks again (`port_save_finish_pair`). The broken new save stays listed beside the old one until the next
  start, since the game may still write to it. If a part of it was written in place and could not be cut off again, that
  part counts as player data, and the broken save stays listed until the player deletes it.

  No other save gets a folder number that a `savename.old-` file names, or the old save would go once that other one is
  whole. Where a save's folder cannot be asked for such a file just now, no number is given and the new save is not made.

  After an interruption the runtime checks the new main file. If it is complete, the runtime finishes the delete.
  Otherwise it restores the old name and removes the unfinished replacement if the old save still holds player data.
  Before removing the old save it moves any campaign the game failed to copy (`port_save_bring_campaign`) and
  files the game does not know, such as the player's own copy of a campaign.
- **If a new save fails**, the game says so. The runtime tries to remove the unfinished folder.
- **A delete** first renames `savename.port` to `savename.old-00000000`. The zeros mean there is no replacement.
  If the delete stops halfway, the next start can finish it when the marker is there. If that rename fails, a save
  with a whole main file stays as it is and the runtime tells the player. Only an unfinished save can lose
  `savename.port` without a marker, for which a full disk may have no room.

  To delete just the campaign, the runtime first removes any `.port-whole` file and its own numbered file.
  If either removal fails, it stops. After deleting the campaign it flushes the folder where the system allows it.
- **Two saves of one name.** The game finds and deletes saves by display name alone. It offers "Halo0001" to the
  first player on every PC. At startup the first folder in name order keeps the name. The runtime tries to add
  a number to the other save's name ("Halo0001 2") and logs the folder (`save_names.c`). If the rename fails
  at startup, both saves stay listed until the next start tries again.
- **A copy added while the game runs.** If the runtime read every save's name at startup, each later search
  tries to number new duplicates. The save the game already knows keeps its name, even if the copy's folder
  sorts first (`port_save_comes_first`). Otherwise the game could sign the player into the copy after the next
  level and write the player's settings there. A new duplicate stays out of the list until it can be renamed.

  If any name was unreadable at startup, the runtime cannot tell a new copy from a save it missed.
  Until the next start, searches neither number duplicates nor hide them for sharing a name.
- **A copy still arriving.** Before numbering duplicates, `port_save_leave_unfinished` leaves out a new
  duplicate whose main file is missing, empty or filled with zeros. Otherwise a copy that sorts first could
  take the original's name at startup. A copy that sorts second could get a number in `savename.port` before
  the runtime can put it in the main file too.

  A sync program may use a temporary name such as `~syncthing~profile.tmp`. `port_save_is_own_file` recognizes
  the game's main files by name, including their `.port-` versions. A temporary file with another name cannot
  stand in for the main file.
- **Links, and folders that OneDrive keeps the same.** Where the player has put a link in the place of a save's file, the
  file it leads to is written in place, since a new one beside it would replace the link. Windows marks the files that
  OneDrive keeps as it marks links. `port_is_link` asks what the mark is for, so that saves there are replaced as safely as
  anywhere else.
- **A save that goes while the game uses it**, as when it is deleted on the other of two PCs that share a synced folder.
  What was played in the level would be lost, since the game says nothing when the campaign cannot be written. So the
  runtime keeps display names and verified profile and game type files in memory. `port_save_known_mend` in
  `save_known.c` checks for missing parts before a write and after a successful one, restoring them from memory.
  The log records each repair. If the folder disappears during the write, the runtime writes the new file again
  from memory (`port_save_written_again`). It keeps no copy of the old campaign. Choosing a level can reserve
  space in `auxilary.bin` (`game_state_profile_reserve_file`). The game writes the actual state when the player
  quits a solo campaign (`game_state_save_to_profile`). Until the game writes to a missing save, the menus
  do not list it. After a match in which nothing was written the game gives the save up
  (`saved_game_refresh_profile_index`). A new save never gets the folder number of one that went, because the game may
  still write there.
- **The name inside a save's file.** The game shows and saves a profile or a game type under the name in its own file.
  If the two names differ, the game treats the next write as a rename. When the name is taken, the game
  asks to delete the save that has it. The runtime numbers duplicates in both places when the main file is intact.
  At startup it uses `savename.port` to correct a different name in an intact main file.

  `port_save_name_change` writes both new files before replacing either old one. It replaces the main file first.
  If replacing `savename.port` fails, it tries to restore the old main file. If that fails too, or the program
  stops between replacements, the names can still differ. The next start tries again.
- **An uncertain delete.** `port_save_is_the_one_meant` refuses to delete a save if two saves share the name
  or another save's name cannot be read. It also refuses the game's request to clean up a save it just failed
  to create. An older save may have that name. The log says why nothing was deleted.
- **A full disk.** Before choosing the difficulty, the game checks for room for a campaign. It can write
  near the end of `auxilary.bin` at offset `0x3f6000` while the file is still short.
  On Linux and Android [the runtime](../files.c) asks for space through the end of that write, including
  the gap. If the disk or quota cannot cover it, the write fails with error 112 and the game can show
  its own dialog. Windows allocates the space on write. On the Mac or a file system without support
  for reserving space, the write can still succeed without securing the gap.

  When the player quits a level, the game's screen says the same thing whether the save succeeds or fails.
  The runtime tries to keep about 4 MB in `u:\port~saves.room` for a campaign or a replacement of an existing nonempty file.
  The runtime keeps the reserve only if doing so does not prevent sign-in, which needs 4.6 MB free.
  After using the reserve it tries to make it again.
  If there is no room for a separate file, the runtime may overwrite the old one. For files up to 4 MiB
  `port_save_gather` tries to collect the changes in memory and write them at close. If it cannot, writes go
  straight to the file. Even one write can stop halfway and leave neither save whole.
  The runtime reports a full disk or an exhausted quota when flushing a folder or opening `settings.txt`
  to add new lines.
- **Interruptions.** With a separate file and a single writer, an interruption normally leaves the old save
  or a complete new one. When two saves of the same campaign overlap, the later save can be lost.
  If a virus scanner holds the first replacement through the next save, the first can win a timestamp tie.
- **One call at a time.** `port_save_begin` in `save_folders.c` serializes creates, deletes and searches with a
  lock shared by the program's threads. A folder that the game [holds as long as it
  runs](files.md#when-a-drive-fails) needs no further lock. Any other folder is locked for the call. If another
  program has that lock, the call waits up to two seconds, then goes on without it.
- **Leftovers.** Hiding and cleanup here apply only to folders named with eight uppercase hex digits.
  A search immediately hides an unfinished save unknown to the game (`port_save_half_made`).
  Its name is free to use again. Cleanup waits a day because a folder shared between PCs can get a save's
  name long before its files. At startup, with the folder locked,
  the runtime removes abandoned save folders that hold only a name, a picture and empty or zero-filled files.
  Such a folder may also hold a copy of another save's campaign, left by a rename, but only beside an empty or
  zero-filled file.

A missing or empty `savename.port` keeps a save out of the list. A nonempty name the game does
not recognize can still reach the game, which calls the save damaged and offers to delete it.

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
| a save's display name | The game omits the save from its list. The port blocks save creation and deletion and avoids appending numbers to other names, since a numbered name could match the unreadable one. If the start could still read every name, a copy that came while the game runs under the name of another save is not in the list either |
| a save's file, or a newer one beside it | the save stays listed. A read tries the pending `.port-whole` first and falls back to the original only if the replacement is missing |
| a save's folder | the same. A delete or a new name that was cut off there waits |
| the folder of all saves | the game shows no saves, and the player is told why |

A folder that the runtime did not name and that nobody may look into (`lost+found`) is no save.
The `unread` mode of `saves_test.cpp` tries the states listed in `saves_test_unread.h`. It makes one file or
folder inaccessible at the first start and restores access at the second. The result must match a run in which
everything was accessible throughout.

## The program's end

- **Waiting for writes.** At the window's close, Ctrl+C and the game's own end, `port_files_finish` in `files.c`
  waits for all writes to finish and for 250 ms to pass since the last save write. After one second it stops
  other threads from beginning writes and drops the 250 ms requirement. After three seconds it stops waiting
  even if a write is still running. The rest of shutdown follows.
- **Stopping the motors** is covered in [Rumble](gamepads.md#rumble).
- **Normal shutdown allows 15 seconds.** A stalled shutdown can leave the program running with its window gone
  and its folders locked. On Windows `exit` starts the timer and `port_end_process` skips the final DLL shutdown
  calls, where a driver could wait for a stopped thread (`windows/start_exit.h`). On Linux the program's own
  `exit` starts the timer, including when the terminal closes (`port/link/time_limit.c`, `program_end_linux.h`).
  If shutdown takes too long, the runtime logs the delay and ends the process.
- **The dashboard.** The port has none. When the game asks for it the program logs the page requested and ends
  with status 0. Requests for disk space, network settings or online accounts also tell the player what to do.
  Asking for the dashboard's main menu just leaves the game.

[The statuses](../../docs/trouble.md) that a game ends with are in the page for players.
