/* port/runtime/save_folders.h: what the files about the folders of the saves
   share. Include after the host file and thread declarations and runtime.h.

   A saved game is a folder under the save root. The port gives new
   folders names of eight uppercase hex digits. A copied folder can
   have a different name if its console path fits the game's limit
   (PORT_SAVE_DIRECTORY_KEPT). Each folder holds the game's files and
   savename.port, which stores the display name as the game supplies
   it in 16-bit text.

     save_folders.c     the game's calls that make, find and delete a save
     save_search.c      the game's search for saves
     save_names.c       their display names, and two saves of one name
     save_contents.c    what a save's folder holds
     save_known.c       the saves that the game has, and one that goes meanwhile
     save_renames.c     a save that takes another's place, and one that goes
     saves.c            the files inside a save, written and mended
     save_full_disk.c   the same on a disk with no room for a second file
     save_lost_disk.c   the same on a disk that goes away meanwhile
     save_signatures.c  the signature the main file and campaign end in */
#ifndef PORT_RUNTIME_SAVE_FOLDERS_H
#define PORT_RUNTIME_SAVE_FOLDERS_H

#include "save_files.h"

#define PORT_SAVE_NAME_LENGTH (sizeof(((XGAME_FIND_DATA *)0)->szSaveGameName) / sizeof(WCHAR))

/* ---- save_folders.c ---- */

/* one save made, renamed or deleted at a time */
extern pthread_mutex_t port_save_lock;

/* Begin takes port_save_lock, tries to lock the root against other programs
   and checks for interrupted deletes and renames. End releases the locks held. */
void port_save_begin(const char *root);
void port_save_end(void);
/* the host folder of a root ("u:\"): 0, or -1 with the last error set */
int port_save_root(const char *root, char *host_root, size_t size);
/* the console directory of a save: the root, the folder and a backslash. 0,
   or -1 when it does not fit */
int port_save_directory(const char *root, const char *folder_name, char *path, size_t size);

/* the game keeps this many characters of a save's directory
   (k_saved_game_directory_capacity) and finds no file by a part of a longer one. A
   copy that a file manager made beside its original is a save for the game
   where that fits ("00000001 - Copy"), and else none ("00000001 - Kopie") */
#define PORT_SAVE_DIRECTORY_KEPT 19
/* Whether the game can list a save in a folder of this name under ROOT; if so, its console directory is in DIRECTORY.
   The game asks for no other save. */
int port_save_is_listed(const char *root, const char *folder_name, char directory[PORT_SAVE_DIRECTORY_KEPT + 1]);

/* Give a newly listed Windows copy the first free folder number.
   Update both paths in SAVE and return 1 if the folder moved, else 0. */
int port_save_number_copy(const char *root, const char *host_root, XGAME_FIND_DATA *save);

/* ---- save_names.c ---- */

int port_save_same_name(const WCHAR *a, const WCHAR *b);
size_t port_save_name_length(const WCHAR *name);
/* Write and flush FILE_NAME in the save's folder. A power cut could
   otherwise leave the save's data on disk without its name.
   Return 0 on success or -1 with errno set on failure. If the file
   opens but the write, flush or close fails, try to remove it. */
int port_save_file_make(const char *folder, const char *file_name, const void *bytes, size_t size);
/* Whether NAME, of a file in a save's folder, matches FILE or FILE followed by a suffix that starts with ".port-".
   The comparison ignores case in FILE because the game can open the file under another spelling.
   The suffix must start with lowercase ".port-". */
int port_save_is_file(const char *name, const char *file);
/* whether that file is the save's own: its profile, game type or playlist, by the names that the game opens */
int port_save_is_own_file(const char *name);
/* a save's own file, as it is on the disk now: the one with the name inside */
struct port_save_own
{
	char path[PORT_PATH_SIZE + 512];
	size_t name_at; /* where the name begins in it */
	ssize_t size;   /* 0 for a save without one */
	unsigned char bytes[0x400]; /* more than a profile or a game type has */
};
/* Reads the own file of the save in FOLDER: 0, or -1 when it cannot be read
   just now, or is a link (save_names.c) */
int port_save_own_read(const char *folder, struct port_save_own *own);
/* Of two saves with one name, whether the name stands for the one in FOLDER_A:
   the one that the game has had longer, else the first by folder name; under
   the lock. */
int port_save_comes_first(const char *folder_a, const char *folder_b);
/* Tries to give the second of two saves of one name a name of its own, and
   mends a save whose two names differ: the one in savename.port then goes into
   the save's main file too. Changes the files on the disk and the list. Call it
   under the lock.
   The saves that the game has keep their names, which it remembers. ALL_READ:
   these are all saves, with none whose name cannot be read now. Else none gets
   a new name.
   Returns how many saves are left in the list. At the start that is all of
   them: one that still has the name of another keeps it until the next start,
   since the game has it from then on. Once the game runs (LATE) a new save that
   still has the name of another is taken out of the list, and each later search
   tries again to give it a name. */
size_t port_save_names_apart(XGAME_FIND_DATA *saves, size_t count, int all_read, int late, const char *host_root);

/* ---- save_folders.c ---- */

/* Whether a call for a save on this root is to be made once more, since its disk was lost in the middle of it and is back.
   FAULT is errno's number for what failed, ENOENT if only a save or its name was not found, or 0 if nothing was amiss. Not
   under the lock, because it waits for the disk.
   *TRIES is 0 at first (lost_files.h). */
int port_save_again(const char *root, int fault, int *tries);

/* ---- save_search.c ---- */

/* Has port_save_names_apart look at all saves of u:, whose folder on the PC is HOST_ROOT. The game has them from then on. */
void port_save_search_start(const char *host_root);

/* ---- save_contents.c; all under the lock ---- */

/* Read the display name into name, with room for count WCHARs including
   the terminator. Return 1 for a usable name, 0 for a missing or empty name,
   an unfinished save or a folder that is none, and -1 with errno set where it
   cannot be read just now. */
int port_save_name(const char *folder, WCHAR *name, size_t count);
/* whether the game has no use for a file of this name in a save's folder */
int port_save_file_is_unknown(const char *name);
/* Whether the folder contains player data. Ignore the display name and
   picture. A campaign copied during a rename may belong to another save.
   What cannot be read just now counts as player data. */
int port_save_has_files(const char *folder);
/* whether a save's folder may go: it holds nothing of the player's, and was
   not changed for a day (0 too for one that cannot be looked at) */
int port_save_is_bare(const char *folder);
/* What a save's main file is, leaving out the campaign and numbered side files:
   not to be read just now, none or an empty one, a damaged one, a file of
   zeros that awaits a rename's final write or the rest of a copy, or one with
   a valid signature. A file that the game does not know is none: a sync
   program may have it there, the first part of one that is still to come or
   the other PC's form of one. */
enum port_save_main { PORT_SAVE_MAIN_UNREAD = -1, PORT_SAVE_MAIN_MISSING, PORT_SAVE_MAIN_DAMAGED, PORT_SAVE_MAIN_ZERO_FILLED,
	PORT_SAVE_MAIN_SIGNED };
int port_save_state(const char *folder);
/* The size of a save's campaign and the signature it ends in, which is not checked. Returns 1; 0 where there is none or one
   too short, such as the empty file that the game makes as it looks for one; or -1 where it cannot be read just now. */
int port_save_campaign_mark(const char *folder, long long *size, unsigned char mark[PORT_SAVE_SIGNATURE]);
/* how far a folder's last change is from now, in milliseconds */
int64_t port_save_change_apart(const struct stat *status);

/* ---- save_known.c; under the lock, but for port_save_bring_back (save_files.h) ---- */

/* The saves the runtime tracks by folder name include those it finds at
   startup and those the game creates. Later searches add saves only if
   startup reads every name. The game keeps display names in its memory. */
int port_save_known(const char *folder_name);
size_t port_save_known_place(const char *folder_name);
void port_save_known_note(const char *folder_name);
/* Keeps the name and the own file of a save that the game has, as they are on
   the disk now, to bring it back should it go while the game uses it. CHANGED:
   the folder's time, for a search, which reads nothing if it is as before; or
   NULL */
void port_save_known_keep(const char *folder, const FILETIME *changed);
/* Tries to restore a missing name or main file in FOLDER from the saved copies.
   Returns 1 if the repair reports no failure, or 0 if it fails or is skipped.
   A file whose existence cannot be checked is treated as present. */
int port_save_known_mend(const char *folder);
void port_save_known_forget(const char *folder_name);
void port_save_known_forget_all(void);

/* ---- save_renames.c; all under the lock ---- */

/* the name file of a save that is to go: this and the folder of the save that
   takes its place, or "00000000" for a delete */
#define PORT_SAVE_OLD "savename.old-"

/* Asks the system to flush the folder's entries to the disk. Does nothing on
   Windows, which has no such call. */
void port_save_folder_flush(const char *folder);
/* Delete a save. Its name goes before its files, and a marker in the
   place of the name lets the next start finish if another program holds a file.
   Return 0 once the name is gone, even if some files remain. Return errno's
   number if the name cannot go. The save stays whole then, and so does a
   whole save whose marker cannot be made. */
int port_save_delete(const char *folder);
/* Register a newly created folder as a possible replacement for an old save. */
void port_save_pair_begin(const char *folder);
/* Do what the game asks with a delete. The save goes at once only if it
   is certain that the player wants that (port_save_is_sure_to_go). Else it
   stays until the new save that takes its place is whole, out of the list if
   its name can be put away, or for good where that one cannot be told.
   Return 0, or errno's number if the name cannot be changed or a new save
   cannot be read. The caller can ask again after a lost disk. */
int port_save_put_away(const char *folder);
/* Whether one of these SAVES (port_folder_names) still waits for a save in
   the folder of this number: 1, 0, or -1 with errno set where one of them
   cannot be asked just now. That folder can be gone. No other save may have
   its number unless the answer is 0, or the old save would go once that one
   is whole. */
int port_save_is_waited_for(const char *host_root, const char *saves, const char *number);
/* Forget a recovery scan made while only the folders were visible. */
void port_save_scan_again(void);
/* Recover interrupted deletes and renames. Retry deferred work on a later
   call. When locked is zero, another program may still be changing the saves. */
void port_save_put_right(const char *host_root, int locked);

#endif
