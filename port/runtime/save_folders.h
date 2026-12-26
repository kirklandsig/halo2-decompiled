/* port/runtime/save_folders.h: what the files about the folders of the saves
   share. Include after the host file and thread declarations and runtime.h.

   A saved game is a folder in the root's drive, named by 8 hex digits (the
   port's choice), holding the game's files and one more, savename.port, with
   the display name (the game's 16-bit text, as given).

     save_folders.c     the game's calls that make, find and delete a save
     save_search.c      the game's search for saves
     save_contents.c    what a save's folder holds
     save_renames.c     a save that takes another's place, and one that goes
     saves.c            the files inside a save, written and mended
     save_signatures.c  the signature each of them ends in */
#ifndef PORT_RUNTIME_SAVE_FOLDERS_H
#define PORT_RUNTIME_SAVE_FOLDERS_H

#include "save_files.h"

#define PORT_SAVE_NAME_LENGTH (sizeof(((XGAME_FIND_DATA *)0)->szSaveGameName) / sizeof(WCHAR))

/* ---- save_folders.c ---- */

/* one save made, renamed or deleted at a time */
extern pthread_mutex_t port_save_lock;

/* around each save call of a root: the lock, and the folder locked against
   other programs */
void port_save_begin(const char *root);
void port_save_end(void);
/* the host folder of a root ("u:\"): 0, or -1 with the last error set */
int port_save_root(const char *root, char *host_root, size_t size);
/* the console directory of a save: the root, the folder and a backslash. 0,
   or -1 when it does not fit */
int port_save_directory(const char *root, const char *folder_name, char *path, size_t size);

/* ---- save_contents.c; all under the lock ---- */

/* the display name stored in a save's folder: 1; 0 when it has none, as a
   save that was being made when the program ended; -1 (errno set) when it
   could not be read just now (another program holds it, the disk failed, or
   there is no room for another open file) */
int port_save_name(const char *folder, WCHAR *name, size_t count);
/* whether the folder holds something of the player's: a file of the game's
   with something in it, its picture apart (yes too where that cannot be
   seen) */
int port_save_has_files(const char *folder);
/* whether a save's folder may go: it holds nothing of the player's, and was
   not changed for a day (0 too for one that cannot be looked at) */
int port_save_is_bare(const char *folder);
/* a save's own file, whole: 2 for one that ends in its signature, 1 for one
   with nothing but zeros in it, as a new name for a save has it at first; 0 */
int port_save_state(const char *folder);
/* how far a folder's last change is from now, in milliseconds */
int64_t port_save_change_apart(const struct stat *status);
/* the folders of the saves this program made last and has not deleted */
void port_save_made_note(const char *folder_name);
void port_save_made_forget(const char *folder_name);

/* ---- save_renames.c; all under the lock ---- */

/* the folder's entries on the disk */
void port_save_folder_flush(const char *folder);
/* a save's folder and all in it, away, the name file LAST after all others */
void port_save_remove(const char *folder, const char *last);
/* a save was made in FOLDER: from now on an old one may wait for it */
void port_save_pair_begin(const char *folder);
/* the save in FOLDER goes, at once or when the one that takes its place is
   whole. 0, or errno's number: another program holds its name, and it stays,
   whole */
int port_save_put_away(const char *folder);
/* what an ended program left of either is put right, once for each root.
   LOCKED: no other program can be in the middle of its steps */
void port_save_put_right(const char *host_root, int locked);

#endif
