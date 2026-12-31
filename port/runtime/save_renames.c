/* port/runtime/save_renames.c: delete saves and recover interrupted renames.

   To rename a save, the game creates a zero-filled main file, copies any
   campaign, deletes the old save and finally writes the new main file
   (saved_game_file_copy_update in saved_game_file_tasks.cpp). An interruption
   after the delete could lose the save.

   Keep the old save until the replacement is complete. Rename its display
   name file to savename.old- followed by the new folder's number. This hides
   the old save and records which replacement to check after an interruption.
   An ordinary delete uses 00000000 in place of a replacement number.

   Recovery finishes a delete or removes the old save if its replacement
   is complete. Otherwise it restores the old name and removes the unfinished
   replacement, provided the old save still has player data.

   The game renames a save without its campaign where it could not open that
   one. The old save's campaign then moves to the replacement before the old
   save goes (port_save_bring_campaign).

   Start with port_save_pair_begin, which records a possible replacement.
   port_save_put_away handles the game's delete request. port_save_file_done
   checks whether a write completes the rename. For recovery after an
   interruption, start with port_save_put_right. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_folders.h"

#define PORT_SAVE_NO_NEXT "00000000"
#define PORT_SAVE_PAIRS 4 /* one for each player */

/* the host folders of new saves still waiting for a whole main file,
   and of the old one that waits for each; empty for none */
static struct port_save_pair
{
	char next[PORT_PATH_SIZE + 64], old[PORT_PATH_SIZE + 64];
} port_save_pairs[PORT_SAVE_PAIRS];

/* The host folder of the root whose last recovery scan left nothing to
   retry, or empty. port_save_put_right does not scan that root again.
   Active pairs are handled separately. Cleanup can still leave files
   for the next start. */
static char port_save_all_right[PORT_PATH_SIZE];

/* Asks the system to flush the folder's entries to disk.
   Windows keeps its names in a journal and has no such call. */
void port_save_flush_names(const char *folder, char drive)
{
#ifndef _WIN32
	const int file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (file >= 0)
	{
		if (fsync(file) != 0 && (errno == ENOSPC || errno == EDQUOT))
			port_drive_fault(drive, errno, PORT_DRIVE_WRITE);
		close(file);
	}
#else
	(void)folder;
	(void)drive;
#endif
}

void port_save_folder_flush(const char *folder)
{
	port_save_flush_names(folder, 'u');
}

/* ---- a folder away ---- */

/* Removes a folder with all that is in it, the file LAST after everything else. Where something cannot be removed or listed
   now LAST stays, so that the next start can find the mark of a delete. Whether nothing is left. */
static int port_remove_tree(const char *folder, const char *last)
{
	char path[PORT_PATH_SIZE + 256], *const names = port_folder_names(folder);
	const char *name;
	int left = !names;
	for (name = names; names && *name; name = port_next_name(name))
	{
		struct stat status;
		int gone;
		if (last && strcmp(name, last) == 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		if (lstat(path, &status) == 0 && S_ISDIR(status.st_mode))
			gone = port_remove_tree(path, NULL);
		else
			gone = unlink(path) == 0 || errno == ENOENT;
		left |= !gone;
	}
	free(names);
	if (last && !left)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, last);
		unlink(path);
	}
	return rmdir(folder) == 0;
}

/* Move files the game does not know, such as the player's own copy of a campaign.
   Return 0 if the folder could not be listed or a file still needs to move. */
static int port_save_unknown_files_move(const char *folder, const char *next)
{
	char *const names = port_folder_names(folder);
	const char *name;
	int moved = 0, complete = 1;
	if (!names)
		return 0;
	for (name = names; *name; name = port_next_name(name))
	{
		char from[PORT_PATH_SIZE + 256], to[PORT_PATH_SIZE + 320];
		if (!port_save_file_is_unknown(name))
			continue;
		snprintf(from, sizeof(from), "%s/%s", folder, name);
		snprintf(to, sizeof(to), "%s/%s", next, name);
		if (rename(from, to) != 0)
		{
			complete = 0;
			break;
		}
		moved = 1;
	}
	free(names);
	if (moved)
		port_save_folder_flush(next);
	return complete;
}

/* Try to remove the save, LAST at the end, then forget it.
   NEXT is the replacement save's folder, or NULL for a delete. For a rename,
   keep the old folder and any marker and return 0 if a move must wait.
   Files already moved stay in the replacement folder. */
static int port_save_remove(const char *folder, const char *last, const char *next)
{
	if (next && !port_save_unknown_files_move(folder, next))
		return 0;
	port_remove_tree(folder, last);
	port_save_known_forget(strrchr(folder, '/') + 1);
	return 1;
}

/* Marks a save for removal: renames its display name file to PORT_SAVE_OLD and NEXT_NAME, the folder of the save that takes
   its place. MARK gets that new file name. Returns 1 if the rename worked, else 0. */
static int port_save_mark(const char *folder, const char *next_name, char mark[32])
{
	char from[PORT_PATH_SIZE + 96], to[PORT_PATH_SIZE + 96];
	snprintf(mark, 32, "%s%.8s", PORT_SAVE_OLD, next_name);
	snprintf(from, sizeof(from), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	snprintf(to, sizeof(to), "%s/%s", folder, mark);
	if (rename(from, to) != 0)
		return 0;
	port_save_folder_flush(folder);
	return 1;
}

int port_save_delete(const char *folder)
{
	char mark[32], name[PORT_PATH_SIZE + 96];
	const int marked = port_save_mark(folder, PORT_SAVE_NO_NEXT, mark);
	/* If the marker rename failed, try removing the name directly.
	   A full disk may have no room for the longer marker name. */
	snprintf(name, sizeof(name), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	if (!marked && unlink(name) != 0 && errno != ENOENT)
		return errno;
	port_save_remove(folder, marked ? mark : NULL, NULL);
	return 0;
}

/* ---- the new save and the old one ---- */

/* Restore the display name from its marker. Return 1 after a successful rename
   and an attempt to flush the folder, or 0 if the rename fails. */
static int port_save_restore_name(const char *folder, const char *next_name)
{
	char from[PORT_PATH_SIZE + 320], to[PORT_PATH_SIZE + 288];
	snprintf(from, sizeof(from), "%s/" PORT_SAVE_OLD "%s", folder, next_name);
	snprintf(to, sizeof(to), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	if (rename(from, to) != 0)
		return 0;
	port_save_folder_flush(folder);
	return 1;
}

/* Tries to restore the old save's name and drops the old save from the pair. Where another program holds the name now, the
   next call for a save tries again (port_save_put_right). */
static void port_save_give_back(struct port_save_pair *pair)
{
	if (!*pair->old)
		return;
	if (!port_save_restore_name(pair->old, strrchr(pair->next, '/') + 1))
		*port_save_all_right = 0;
	*pair->old = 0;
}

/* Records a new save as a possible replacement for an old one during a rename. */
void port_save_pair_begin(const char *folder)
{
	static unsigned int next_to_replace;
	int i;
	for (i = 0; i < PORT_SAVE_PAIRS && *port_save_pairs[i].next; i++)
		;
	if (i == PORT_SAVE_PAIRS)
	{
		/* All slots are in use. Restore any old name before reusing a slot. */
		i = (int)(next_to_replace++ % PORT_SAVE_PAIRS);
		port_save_give_back(&port_save_pairs[i]);
	}
	snprintf(port_save_pairs[i].next, sizeof(port_save_pairs[i].next), "%s", folder);
	*port_save_pairs[i].old = 0;
}

/* Looks for a replacement for the save being deleted and returns its pair or NULL.
   The replacement must be unpaired and in the same root. Its main file must be zero-filled, or the runtime must be
   unable to check the folder or main file. The old save stays then until the new one is whole.
   If folder is itself a replacement, it cancels that pairing and tries to restore the old save's name. */
static struct port_save_pair *port_save_pair_for(const char *folder)
{
	const size_t root = (size_t)(strrchr(folder, '/') + 1 - folder);
	struct port_save_pair *found = NULL;
	int i;
	for (i = 0; i < PORT_SAVE_PAIRS; i++)
	{
		struct port_save_pair *pair = &port_save_pairs[i];
		if (strcmp(pair->next, folder) == 0)
		{
			port_save_give_back(pair);
			*pair->next = 0;
		}
		else if (*pair->next && !*pair->old && strncmp(pair->next, folder, root) == 0)
		{
			const int state = port_save_state(pair->next);
			if (state == PORT_SAVE_MAIN_ZERO_FILLED || state == PORT_SAVE_MAIN_UNREAD)
				found = pair;
		}
	}
	return found;
}

int port_save_put_away(const char *folder)
{
	struct port_save_pair *pair = port_save_pair_for(folder);
	char mark[32];
	if (!pair)
		return port_save_delete(folder);
	/* Defer deletion even if the name cannot be put away. In that case the
	   old save remains visible until its replacement is complete. */
	port_save_mark(folder, strrchr(pair->next, '/') + 1, mark);
	snprintf(pair->old, sizeof(pair->old), "%s", folder);
	return 0;
}

/* Moves the old save's campaign into the save that takes its place, if that one has none. The game renames a save without its
   campaign if it cannot open that file, and another program may have held the file just then. Returns 1 if the old save may
   go, or 0 if its campaign cannot be moved now. */
static int port_save_bring_campaign(const char *old, const char *next)
{
	char from[PORT_PATH_SIZE + 288], to[PORT_PATH_SIZE + 288];
	unsigned char mark[PORT_SAVE_SIGNATURE];
	long long size;
	const int there = port_save_campaign_mark(next, &size, mark);
	if (there)
		return there > 0;
	if (port_save_settle(old) != 0)
		return 0;
	/* (a file that still waits under its second name is an older one now, and goes with the old save) */
	snprintf(from, sizeof(from), "%s/" PORT_SAVE_CAMPAIGN_FILE, old);
	snprintf(to, sizeof(to), "%s/" PORT_SAVE_CAMPAIGN_FILE, next);
	if (rename(from, to) != 0)
		return errno == ENOENT;
	port_save_folder_flush(next);
	return 1;
}

/* Whether the path of a file of the game's leads into this save's folder. The names of the two folders are enough, as all
   saves lie in one. The paths differ where that one is a whole disk: "E:/00000002/profile" and "E://00000002". */
static int port_save_is_in(const char *host_path, const char *folder)
{
	const char *const name = strrchr(folder, '/'), *const end = strrchr(host_path, '/');
	const size_t length = strlen(name);
	return (size_t)(end - host_path) >= length && strncmp(end - length, name, length) == 0;
}

void port_save_file_done(const char *host_path)
{
	const char *end = strrchr(host_path, '/');
	char mark[32], folder[PORT_PATH_SIZE];
	int i;
	if (!end)
		return;
	pthread_mutex_lock(&port_save_lock);
	snprintf(folder, sizeof(folder), "%.*s", (int)(end - host_path), host_path);
	port_save_known_mend(folder); /* (the rest may have gone during the write) */
	port_save_known_keep(folder, NULL);
	for (i = 0; i < PORT_SAVE_PAIRS; i++)
	{
		struct port_save_pair *pair = &port_save_pairs[i];
		/* Closing a campaign file alone does not complete a rename. */
		if (!*pair->next || !port_save_is_in(host_path, pair->next) || port_save_state(pair->next) != PORT_SAVE_MAIN_SIGNED)
			continue;
		if (*pair->old)
		{
			snprintf(mark, sizeof(mark), "%s%s", PORT_SAVE_OLD, strrchr(pair->next, '/') + 1);
			if (!port_save_bring_campaign(pair->old, pair->next) || !port_save_remove(pair->old, mark, pair->next))
				*port_save_all_right = 0; /* Scan again so a later save call can retry marked saves. */
		}
		*pair->next = *pair->old = 0;
	}
	pthread_mutex_unlock(&port_save_lock);
}

/* ---- what an ended program left ---- */

/* Where the root's folder cannot be locked, recovery leaves a marked save alone
   until the last change of its folder is this far from now. Another program may
   be renaming or deleting the save just now. */
#define PORT_SAVE_PAIR_MS 3000

/* the name file that a program has put away in a save's folder, in MARK: 1; 0
   when there is none, or it is this program's own, under way; -1 where the
   folder cannot be read just now */
static int port_save_find_mark(const char *folder, char mark[32])
{
	const size_t begin = sizeof(PORT_SAVE_OLD) - 1;
	char *const names = port_folder_names(folder);
	const char *name;
	int i, found = names ? 0 : port_is_there(-1);
	for (name = names; names && *name && !found; name = port_next_name(name))
		if (strncmp(name, PORT_SAVE_OLD, begin) == 0 && port_save_folder_named(name + begin))
		{
			strcpy(mark, name);
			found = 1;
		}
	free(names);
	for (i = 0; i < PORT_SAVE_PAIRS; i++)
		if (strcmp(port_save_pairs[i].old, folder) == 0)
			found = 0;
	return found;
}

/* Recover the delete or rename recorded in mark. Return 0 to retry if
   the old name cannot be restored, a required move from the old save fails or the
   replacement may be complete but cannot be checked yet. Another program may
   hold it.
   Return 1 when this scan needs no retry, even if cleanup leaves files
   behind. */
static int port_save_recover_marker(const char *host_root, const char *folder, const char *mark)
{
	const char *next_name = mark + sizeof(PORT_SAVE_OLD) - 1;
	char next[PORT_PATH_SIZE + 64];
	const int deleted = strcmp(next_name, PORT_SAVE_NO_NEXT) == 0;
	int state = PORT_SAVE_MAIN_MISSING;
	snprintf(next, sizeof(next), "%s/%.8s", host_root, next_name);
	if (!deleted)
	{
		/* (its file may still have the name it was written under) */
		const int waits = port_save_settle(next) != 0;
		state = port_save_state(next);
		if (state == PORT_SAVE_MAIN_UNREAD || (waits && state != PORT_SAVE_MAIN_SIGNED))
			return 0;
		if (state == PORT_SAVE_MAIN_SIGNED && !port_save_bring_campaign(folder, next))
			return 0;
	}
	/* Remove only the old folder here. There is nothing to restore if
	   it has no player data, even when the replacement is incomplete. */
	if (deleted || state == PORT_SAVE_MAIN_SIGNED || !port_save_has_files(folder))
		return port_save_remove(folder, mark, state == PORT_SAVE_MAIN_SIGNED ? next : NULL);
	if (!port_save_restore_name(folder, next_name))
		return 0;
	port_save_delete(next);
	return 1;
}

/* Recovers interrupted deletes and renames before a save call uses the root.
   If the folder could not be locked, recent changes wait for a later call
   because another program may still be making them.
   It also makes each save's folder writable (port_make_writable). */
void port_save_put_right(const char *host_root, int locked)
{
	const char *entry;
	char *names;
	int all = 1;
	if (strcmp(port_save_all_right, host_root) == 0 || !(names = port_folder_names(host_root)))
		return;
	for (entry = names; *entry; entry = port_next_name(entry))
	{
		char folder[PORT_PATH_SIZE + 256], name[PORT_PATH_SIZE + 288], mark[32];
		struct stat status;
		int marked, done;
		if (entry[0] == '.')
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, entry);
		snprintf(name, sizeof(name), "%s/%s", folder, PORT_SAVE_NAME_FILE);
		marked = port_save_find_mark(folder, mark);
		/* (a folder that is no save is the player's own) */
		if (marked <= 0 && !port_save_folder_named(entry) && port_is_there(stat(name, &status)) <= 0)
			continue;
		port_make_writable(folder);
		if (!marked)
			continue;
		if (!locked && (stat(folder, &status) != 0 || port_save_change_apart(&status) < PORT_SAVE_PAIR_MS))
			done = 0; /* (nothing is wrong: another program may be at it) */
		else
		{
			done = marked > 0 && port_save_recover_marker(host_root, folder, mark);
			if (!done)
				port_save_say(folder, "may have a delete or a new name to finish, and a file of it or of the new save cannot be "
					"read or renamed now. Both stay. The game tries again when it next asks for a save.");
		}
		all &= done;
	}
	free(names);
	if (all)
		snprintf(port_save_all_right, sizeof(port_save_all_right), "%s", host_root);
}
