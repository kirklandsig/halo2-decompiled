/* The game steps and checks for save_renames_order_test.py. A and B
   become a and b. C belongs to somebody else. The first free number
   changes during the search. Only the initial saves have fixed paths. */
#include "save_renames_test_host.h"
#include <limits.h>
#define TEST __attribute__((visibility("default")))

static const char root[] = "u:\\";
static const char *const originals[] = {"u/00000002", "u/00000004", "u/00000006"};
static const WCHAR names[][2] = {{'A'}, {'B'}, {'C'}, {'a'}, {'b'}};
static unsigned char profiles[5][SIZE], campaigns[3][SIZE];
static char folders[2][32];
static HANDLE writer;
static int written;
static int erased; /* the originals that their players asked to delete, a bit for each, */
static int waiting; /* and the new saves that have their length and await their bytes */
static int fills; /* The disk is full as soon as the last write has its file. */

/* A profile has its own name inside. The campaign has a different
   pattern for each player, so even a signed mix-up fails the check. */
static void records(void)
{
	for (int i = 0; i < 5; i++)
	{
		profiles[i][0] = i % 3 + 1;
		profiles[i][8] = names[i][0];
		port_signature_bytes(profiles[i], BODY, profiles[i] + BODY);
		if (i < 3)
		{
			memset(campaigns[i], '0' + i, BODY);
			port_signature_bytes(campaigns[i], BODY, campaigns[i] + BODY);
		}
	}
}

/* Build a name for an immediate lookup on the raw disk. */
static const char *path(const char *folder, const char *name)
{
	static char result[56];
	snprintf(result, sizeof(result), "%s/%s", folder, name);
	return result;
}

/* Install one file without running any save code. */
static void seed(const char *folder, const char *name, const void *data, int size)
{
	struct entry *file = add(path(folder, name), 0);
	memcpy(file->data, data, size);
	file->size = size;
}

/* A wait ends with the disk. Another one has a whole save with the
   number of the folder that was just made. */
static int come_back(void)
{
	if (swapped && away && find("u/00000001"))
	{
		struct entry *name = find(path("u/00000001", PORT_SAVE_NAME_FILE));
		if (name)
			memset(name, 0, sizeof(*name));
		seed("u/00000001", PORT_SAVE_NAME_FILE, names[4], sizeof(WCHAR));
		seed("u/00000001", "profile", profiles[2], SIZE);
		swapped = 0;
	}
	return away = 0;
}

/* Forget the process, including its active pairs. Closing a live writer
   here is only to free memory. A kill leaves the disk as it was before close. */
static void forget(void)
{
	if (writer)
	{
		struct entry before[ENTRIES];
		memcpy(before, disk, sizeof(disk));
		port_handle_close(writer);
		memcpy(disk, before, sizeof(disk));
		writer = NULL;
	}
	port_save_known_forget_all();
	port_save_not_made_forget();
	memset(port_save_pairs, 0, sizeof(port_save_pairs));
	*port_save_all_right = 0;
	port_saves_all_seen = 0;
	port_returns = 0;
	waiting = 0;
}

/* Start with three complete saves and gaps between their numbers. */
static void seed_disk(void)
{
	forget();
	full = written = erased = 0;
	held = NULL;
	memset(folders, 0, sizeof(folders));
	memset(disk, 0, sizeof(disk));
	add("u", 1);
	for (int i = 0; i < 3; i++)
	{
		add(originals[i], 1);
		seed(originals[i], PORT_SAVE_NAME_FILE, names[i], sizeof(WCHAR));
		seed(originals[i], "profile", profiles[i], SIZE);
		seed(originals[i], PORT_SAVE_CAMPAIGN_FILE, campaigns[i], SIZE);
	}
	port_saves_start();
}

/* Open through the same calls as the game. */
static HANDLE file_in(const char *folder, const char *name, DWORD access, DWORD how)
{
	char file[56];
	snprintf(file, sizeof(file), "%s/%s", folder, name);
	return port_CreateFileA(file, access, 0, NULL, how, 0, NULL);
}

/* Extend the new file as the game does before it writes any bytes. */
static int reserve(HANDLE file, DWORD size)
{
	return port_SetFilePointer(file, size, NULL, FILE_BEGIN) == size && port_SetEndOfFile(file);
}

/* Follow saved_game_file_copy_create. It excludes the signature from
   the initial length and closes this file before copying the campaign. */
static int length(const char *folder)
{
	HANDLE file = file_in(folder, "profile", GENERIC_WRITE, CREATE_ALWAYS);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	port_handle_close(file);
	file = file_in(folder, "profile", GENERIC_WRITE, OPEN_EXISTING);
	int good = reserve(file, BODY);
	port_handle_close(file);
	return good;
}

/* A failed source open still leads to the delete. The port then has
   to bring the campaign across when it finishes the rename. */
static int copy(int i)
{
	unsigned char data[SIZE];
	DWORD got, put;
	HANDLE old = file_in(originals[i], PORT_SAVE_CAMPAIGN_FILE, GENERIC_READ, OPEN_EXISTING);
	if (old == INVALID_HANDLE_VALUE)
		return 1;
	HANDLE file = file_in(folders[i], PORT_SAVE_CAMPAIGN_FILE, GENERIC_WRITE, CREATE_ALWAYS);
	int good = reserve(file, SIZE) && port_ReadFile(old, data, SIZE, &got, NULL) && got == SIZE &&
		port_SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0 && port_WriteFile(file, data, SIZE, &put, NULL) && put == SIZE;
	port_handle_close(old);
	port_handle_close(file);
	return good;
}

/* Compare all bytes including the signature. */
static int matches(const struct entry *file, const unsigned char *data)
{
	return file && file->size == SIZE && !memcmp(file->data, data, SIZE);
}

/* Read the actual list, checking the contents under every name. */
static int list(void)
{
	XGAME_FIND_DATA data;
	HANDLE search = port_XFindFirstSaveGame(root, &data);
	int mask = 0;
	if (search == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		char folder[32];
		int i = 0;
		while (i < 5 && !port_save_same_name(names[i], data.szSaveGameName))
			i++;
		snprintf(folder, sizeof(folder), "u/%s", data.wfd.cFileName);
		if (i == 5 || (mask & (1 << i)))
			mask |= 128;
		else if (matches(find(path(folder, "profile")), profiles[i]) &&
			matches(find(path(folder, PORT_SAVE_CAMPAIGN_FILE)), campaigns[i % 3]))
			mask |= 1 << i;
		else
			mask |= 32 << (i % 3);
	} while (port_XFindNextSaveGame(search, &data));
	port_XFindClose(search);
	return mask;
}

/* Return the players whose profile or campaign has no whole copy left
   anywhere. Check C separately at its own path, including its name. */
static int lost(void)
{
	int result = 0;
	for (int i = 0; i < 3; i++)
	{
		int profile = 0, campaign = 0;
		for (int j = 0; j < ENTRIES; j++)
		{
			profile |= matches(&disk[j], profiles[i]) || (i < 2 && matches(&disk[j], profiles[i + 3]));
			campaign |= matches(&disk[j], campaigns[i]);
		}
		if (!profile || !campaign)
			result |= 1 << i;
	}
	const struct entry *name = find(path(originals[2], PORT_SAVE_NAME_FILE));
	if (!name || name->size != sizeof(WCHAR) || memcmp(name->data, names[2], sizeof(WCHAR)) ||
		!matches(find(path(originals[2], "profile")), profiles[2]) ||
		!matches(find(path(originals[2], PORT_SAVE_CAMPAIGN_FILE)), campaigns[2]))
		result |= 4;
	return result;
}

/* Delete an original and return whether it is gone. It may stay, or only
   leave the list (1), while a new save waits, another program holds its files
   or the disk is full or fails. Without such a reason the answer is -1. The
   reasons come from the steps played, never from what the runtime noted. */
static int delete_original(int i)
{
	int listed = !!find(path(originals[i], PORT_SAVE_NAME_FILE));
	port_XDeleteSaveGame(root, names[i]);
	if (!find(originals[i]))
		return 1;
	if (!full && held != originals[i] && !pull && !disk_error && !waiting)
		return -1;
	return listed && !find(path(originals[i], PORT_SAVE_NAME_FILE));
}

/* Return success to the game or the observation for a list or restart. */
static int step(char action, int i)
{
	char directory[32];
	DWORD put;
	switch (action)
	{
	case 'M':
		if (port_XCreateSaveGame(root, names[i + 3], CREATE_NEW, 0, directory, sizeof(directory)))
			return 0;
		snprintf(folders[i], sizeof(folders[i]), "u/%.8s", directory + 3);
		return 1;
	case 'L':
		waiting |= length(folders[i]) << i;
		return waiting >> i & 1;
	case 'C': return copy(i);
	case 'D': return delete_original(i);
	case 'X':
		port_XDeleteSaveGame(root, names[i + 3]);
		waiting &= ~(1 << i);
		*folders[i] = 0; /* The number can be reused by the other player. */
		break;
	case 'W':
		writer = file_in(folders[i], "profile", GENERIC_WRITE, OPEN_EXISTING);
		full |= fills;
		written = port_WriteFile(writer, profiles[i + 3], BODY, &put, NULL) && put == BODY &&
			port_WriteFile(writer, profiles[i + 3] + BODY, SIZE - BODY, &put, NULL) && put == SIZE - BODY;
		return written;
	case 'F':
		port_handle_close(writer);
		writer = NULL;
		waiting &= ~(1 << i); /* Whole or failed, it waits no more. */
		return written;
	case '?': return list();
	case 'I':
	case 'R':
		fresh = action == 'I';
		port_saves_start();
		fresh = 0;
		if (action == 'I')
		{
			/* How many of the survivors would be bare after a day? */
			int bare = 0;
			for (int j = 0; j < ENTRIES; j++)
				if (disk[j].folder && child("u", disk[j].path))
					bare += port_save_is_bare(disk[j].path);
			return bare;
		}
		break;
	case '+': full = 1; break;
	case '-': full = 0; break;
	default: abort();
	}
	return 1;
}

/* Save only what can affect the next step. The disk includes directory
   order and side files. A known record is determined by its folder,
   name, whether it kept a signed file, and whether its time matches. */
static int state(unsigned char *key)
{
	unsigned char *p = key;
	memcpy(p, disk, sizeof(disk));
	p += sizeof(disk);
	for (int i = 0; i < PORT_SAVE_PAIRS; i++)
	{
		strcpy((char *)p, port_save_pairs[i].next);
		p += strlen((char *)p) + 1;
		strcpy((char *)p, port_save_pairs[i].old);
		p += strlen((char *)p) + 1;
	}
	*p++ = held ? held[9] : 0;
	*p++ = erased | waiting << 2;
	*p++ = *port_save_all_right;
	*p++ = *port_save_not_made;
	*p++ = port_saves_all_seen;
	*p++ = port_known_saves_count;
	for (int i = 0; i < port_known_saves_count; i++)
	{
		struct port_kept_save *kept = port_known_saves[i].kept;
		*p++ = port_known_saves[i].folder_name[7];
		*p++ = kept ? *kept->name : 0;
		*p++ = kept ? kept->own.size : 0;
		*p++ = kept ? kept->changed.dwLowDateTime : 0;
	}
	struct port_file *file = writer ? port_handle_object(writer, PORT_HANDLE_FILE) : NULL;
	*p++ = writer && written;
	*p++ = !writer ? 0 : !file ? 1 : file->side_target ? 2 : 3;
	if (file)
	{
		*p++ = file->failed;
		*p++ = file->before;
		*p++ = file->kept_size;
		*p++ = file->gathered_size;
		*p++ = opened[file->descriptor].dead;
	}
	return p - key;
}

/* Branches from one prefix share the same disk and known saves. Keep
   their values once. For a live writer replay from the write instead of
   trying to clone a file handle, its buffers and locks. A restart
   only needs the disk. */
static struct entry before[ENTRIES];
static struct port_save_pair pairs[PORT_SAVE_PAIRS];
static struct port_known_save known[6];
static struct port_kept_save copies[6];
static int count, all_right, all_seen, not_made, prefix, was_full, was_erased, was_waiting;
static const char *was_held;
static char made[2][32];

/* A failed marker must not turn into permission to unlink a signed save. */
TEST int refused(int error)
{
	seed_disk();
	interrupted = warning = 0;
	disk_error = error;
	fail_mark = 1;
	step('D', 0);
	disk_error = missing_name = 0;
	return !fail_mark && warning == error && !lost() && !interrupted && find(path(originals[0], PORT_SAVE_NAME_FILE));
}

/* Interrupt a delete at the marker, releasing the lock so the other
   player can act before the retry. H is a refusal without a disk loss. */
static int interrupt_mark(int i, int error, int retry)
{
	disk_error = error;
	fail_mark = 1;
	int fault = 0;
	if (retry)
		fault = port_save_put_away(originals[i]);
	else
		step('D', i);
	disk_error = missing_name = 0;
	int tried = !fail_mark;
	fail_mark = 0;
	return !tried ? -1 : !retry || fault == error;
}

/* A replacement must never get the other player's campaign or be
   paired with the other player's original, even for a single step.
   A save that its player deletes may wait for any new one and leave
   it a campaign. The other original stays listed then. */
static int wrong_player(void)
{
	for (int i = 0; i < 2; i++)
	{
		const struct entry *campaign = find(path(folders[i], PORT_SAVE_CAMPAIGN_FILE));
		if (campaign && !matches(campaign, campaigns[i]) && !(erased & (1 << (1 - i))))
			return 1;
		for (int j = 0; j < PORT_SAVE_PAIRS; j++)
		{
			const struct port_save_pair *pair = &port_save_pairs[j];
			/* (the number of an original can go to a new save later) */
			if (matches(find(path(pair->old, "profile")), profiles[i]) && strcmp(pair->next, folders[i]) &&
				!(erased & (1 << i)))
				return 1;
		}
	}
	return 0;
}

/* Set the disk fault for this step only. Dead handles stay dead. */
static int play(const short *move)
{
	if (move[0] == 'R' || move[0] == 'I')
	{
		forget();
		interrupted = 0; /* Ignore the discarded close in forget. */
	}
	calls = 0;
	if (move[0] == 'H' || move[0] == 'T')
		return interrupt_mark(move[1], move[2], move[0] == 'T');
	if (move[0] == 'S' || move[0] == 'P')
	{
		/* On a full disk even the truncation at close can fail. */
		int before_it = full;
		torn = move[0] == 'P';
		full |= torn;
		step('W', move[1]);
		int result = step('F', move[1]);
		torn = 0;
		full = before_it;
		return result;
	}
	if (move[0] == 'O')
	{
		/* Another program has the new main file, so the last write cannot even open it. */
		scanned = folders[move[1]];
		scan_again = 0;
		step('W', move[1]);
		int result = step('F', move[1]);
		scanned = NULL;
		return result;
	}
	if (move[0] == 'N')
	{
		/* The disk does not answer one look for an old save that waits. */
		fail_look = 1;
		int result = step('M', move[1]), looked = !fail_look;
		fail_look = 0;
		return looked ? result : -1;
	}
	if (move[0] == 'K')
	{
		/* Another program takes hold of the original's files, or lets go. */
		if (!held && !matches(find(path(originals[move[1]], "profile")), profiles[move[1]]))
			return -1;
		held = held ? NULL : originals[move[1]];
		return 1;
	}
	if (move[0] == 'E' || move[0] == 'Q')
	{
		erased |= 1 << move[1];
		return delete_original(move[1]);
	}
	pull = abs(move[2]);
	slow = move[2] < 0;
	int result = step(move[0], move[1]);
	away = pull = 0;
	return result;
}

/* Reach a branch point by playing the shortest way there. */
static void replay(const short *order, int length)
{
	seed_disk();
	for (int i = 0; i < length; i++)
		play(order + 3 * i);
}

/* Tell the search how much of a state survives a restart. */
TEST int setup(void)
{
	records();
	port_writing_registered = 1;
	return sizeof(disk);
}

/* Save the shared prefix, ending just before any still-open write. */
TEST void prepare(const short *order, int length)
{
	prefix = length;
	for (int i = 0; i < length; i++)
	{
		if (order[3 * i] == 'W')
			prefix = i;
		if (order[3 * i] == 'F' || order[3 * i] == 'R' || order[3 * i] == 'I')
			prefix = length;
	}
	replay(order, prefix);
	memcpy(before, disk, sizeof(disk));
	memcpy(made, folders, sizeof(folders));
	was_full = full;
	was_held = held;
	was_erased = erased;
	was_waiting = waiting;
	memcpy(pairs, port_save_pairs, sizeof(pairs));
	all_right = *port_save_all_right;
	all_seen = port_saves_all_seen;
	not_made = *port_save_not_made;
	count = port_known_saves_count;
	assert(count <= 6);
	for (int i = 0; i < count; i++)
	{
		known[i] = port_known_saves[i];
		if (known[i].kept)
		{
			copies[i] = *known[i].kept;
			known[i].kept = copies + i;
		}
	}
}

/* Recreate the prefix in a fresh process. Each record owns its copy. */
static void restore(void)
{
	memcpy(folders, made, sizeof(made));
	memcpy(port_save_pairs, pairs, sizeof(pairs));
	*port_save_all_right = all_right;
	port_save_all_right[1] = 0;
	port_saves_all_seen = all_seen;
	port_save_not_made[0] = not_made;
	for (int i = 0; i < count; i++)
	{
		port_save_known_note(known[i].folder_name);
		if (known[i].kept)
		{
			port_known_saves[i].kept = malloc(sizeof(*copies));
			*port_known_saves[i].kept = copies[i];
		}
	}
}

/* Play one choice and return its observations and the next state. */
TEST int advance(const short *order, int length, int *out, unsigned char *key)
{
	const short *move = order + length * 3;
	forget();
	memcpy(disk, before, sizeof(disk));
	full = was_full;
	held = was_held;
	erased = was_erased;
	waiting = was_waiting;
	restore();
	for (int i = prefix; i < length; i++)
		play(order + 3 * i);
	/* Look between disk changes too, in case a later repair hides a loss. */
	interrupted = 0;
	out[0] = play(move);
	out[1] = calls;
	out[2] = (lost() | interrupted) & ~erased;
	out[4] = wrong_player();
	out[3] = 0;
	for (int j = 0; j < ENTRIES; j++)
		out[3] += disk[j].folder;
	return state(key);
}

/* An invalid root must not turn a stale disk error into a warning or
   send a trial write to the default drive. */
TEST int bad_root(int which, int error)
{
	const char *roots[] = {NULL, "", "u/00000002/profile"};
	seed_disk();
	trials = warning = 0;
	errno = error;
	port_XDeleteSaveGame(roots[which], names[0]);
	return warning || trials;
}

/* Lose the disk at the root, second name search or marker. On a quick
   return the original must be hidden and intact. A longer absence
   must leave the original intact and tell the player about the disk. */
TEST int retry(int where, int error, int remains_away)
{
	seed_disk();
	assert(step('M', 0) && step('L', 0));
	disk_error = error;
	stay = remains_away;
	busy = warning = 0;
	fail_root = where == 2;
	fail_mark = where == 1;
	fail_search = where == 0 ? 2 : 0;
	step('D', 0);
	disk_error = missing_name = stay = disconnected = 0;
	if (fail_root || fail_search || fail_mark || busy || lost())
		return 0;
	if (remains_away)
		return warning == error && find(path(originals[0], PORT_SAVE_NAME_FILE));
	return !warning && find(path(originals[0], PORT_SAVE_OLD "00000001"));
}

/* Lose the disk while finishing a rename for which the game could
   not open the campaign. Try both close and recovery after a kill. */
TEST int finish(int restart, int error, int at, int upper)
{
	seed_disk();
	assert(step('M', 0) && step('L', 0));
	step('D', 0);
	if (upper)
	{
		/* A copied campaign can have another spelling on the disk. */
		struct entry *file = find(path(originals[0], PORT_SAVE_CAMPAIGN_FILE));
		strrchr(file->path, '/')[1] = 'A';
	}
	assert(step('W', 0));
	short move[] = {restart ? 'R' : 'F', 0, at};
	interrupted = 0;
	disk_error = error;
	play(move);
	disk_error = 0;
	return at ? !lost() && !interrupted : calls;
}

/* Pull the disk during inspection of the zero-filled profile. Let the
   next lookup fail too, then return it before the old name is removed. */
TEST int inspect(int error, int at, int extra)
{
	seed_disk();
	assert(step('M', 0) && step('L', 0));
	calls = interrupted = 0;
	pull = at;
	disk_error = error;
	through = at + extra;
	int fault = port_save_put_away(originals[0]);
	disk_error = pull = through = away = 0;
	return !at ? calls : !lost() && !interrupted && (fault || *port_save_pairs[0].old);
}

/* A disk lost at the marker, and again at the retry. In between the other
   player has begun a rename. The save keeps its own new one, and the
   player hears of the disk. */
TEST int twice(int error, int remains_away)
{
	seed_disk();
	assert(step('M', 0) && step('L', 0));
	disk_error = error;
	fail_mark = 1;
	int first = port_save_put_away(originals[0]);
	disk_error = missing_name = 0;
	fail_mark = 99;
	assert(step('M', 1) && step('L', 1));
	warning = missing_name = 0;
	disk_error = error;
	stay = remains_away;
	fail_mark = remains_away ? 99 : 0;
	step('D', 0);
	disk_error = missing_name = stay = disconnected = fail_mark = 0;
	if (first != error || lost() || wrong_player())
		return 0;
	return remains_away ? warning == error : !!find(path(originals[0], PORT_SAVE_OLD "00000001"));
}

/* Pull the disk while the game gives up a new save. Either its name goes,
   or the caller learns of the fault and can ask again. */
TEST int give_up(int error, int at, int extra)
{
	seed_disk();
	assert(step('M', 0) && step('L', 0));
	calls = interrupted = 0;
	pull = at;
	disk_error = error;
	through = at + extra;
	int fault = port_save_put_away(folders[0]);
	disk_error = pull = through = away = 0;
	return !at ? calls : !lost() && !interrupted && (fault || !find(path(folders[0], PORT_SAVE_NAME_FILE)));
}

/* The empty main file of a new save cannot be flushed, as on a full disk, and
   the game does not hear of it. A save that the player then deletes to make
   room goes at once, since the game has set no length for a rename yet. */
TEST int empty_file_fails(int error)
{
	seed_disk();
	assert(step('M', 0));
	scanned = folders[0];
	scan_from = 0;
	scan_until = INT_MAX;
	flush_fault = error;
	port_handle_close(file_in(folders[0], "profile", GENERIC_WRITE, CREATE_ALWAYS));
	scanned = NULL;
	flush_fault = 0;
	return !find(path(folders[0], "profile")) && delete_original(1) > 0;
}

/* Lose the disk in the middle of a create, and have another one back in
   its place, with a whole save in the folder that was only begun. */
TEST int other_disk(int at)
{
	seed_disk();
	calls = 0;
	pull = at;
	slow = swapped = 1;
	step('M', 0);
	int result = at ? swapped || matches(find(path("u/00000001", "profile")), profiles[2]) : calls;
	pull = slow = swapped = away = 0;
	return result;
}

/* Play a step of A's. If it is the one that HOLD names, another program has
   the main file of A's new save for itself from host call FROM up to UNTIL
   and from AGAIN on. With a FAULT the disk fails that file's flushes then. */
static int scanned_step(char action, const int hold[5])
{
	calls = 0;
	scanned = action == hold[0] ? folders[0] : NULL;
	flush_fault = hold[4];
	scan_from = hold[1];
	scan_until = hold[2];
	scan_again = hold[3];
	int result = step(action, 0);
	scanned = NULL;
	flush_fault = 0;
	scan_calls = action == hold[0] ? calls : scan_calls;
	return result;
}

/* Hold the new main file as the game sets its length (ACTION L), opens it for
   the last write (W) or closes it (F). With NO_ROOM the disk is full once that
   write has its file. BESIDE: B renames a save at the same time, so that the
   delete of A's original names no new save and the old one stays. Let go, the
   list has to show the new save, alone or with BESIDE the old one too, or the
   old one whole beside what is left of the new. B's rename may cost A nothing.
   And once A's player asks for it, the old one has to go at once. */
TEST int held_write(char action, int from, int until, int again, int fault, int no_room, int beside)
{
	const int hold[5] = {action, from, until, again, fault};
	seed_disk();
	assert(!beside || (step('M', 1) && step('L', 1) && step('C', 1)));
	assert(step('M', 0));
	interrupted = 0;
	if (!scanned_step('L', hold) || !step('C', 0))
		step('X', 0);
	else
	{
		step('D', 0);
		fills = no_room;
		scanned_step('W', hold);
		scanned_step('F', hold);
		fills = full = 0;
	}
	if (!until)
		return scan_calls;
	int shown = list() & (1 | 8);
	int good = !lost() && !interrupted && (shown == 1 || shown == (beside ? 1 | 8 : 8));
	if (beside)
	{
		step('D', 1);
		good &= step('W', 1) && step('F', 1) && !lost();
	}
	return good && delete_original(0) > 0 && !find(originals[0]) && !(lost() & ~1);
}
