/* port/runtime/drives.c: says what is wrong with the folders the game's
   drives are on, in words for the player.

   On the console the drives are always there and the game's alone, so the
   game has few words for a drive that fails, and on a PC they are the
   wrong ones: when a copy of a map cannot be written, because the disk is
   full or the folder may not be written to, it says that the disc is dirty
   or damaged, or in a lobby that a player failed to load the map (the same
   words as for a map that cannot be read), and when a profile cannot be made
   for one of those reasons, that there are too many profiles. This file
   writes the true reason, a line for the player (host_player.h): on the
   standard error, on Windows in the text window too, and on Linux in a
   message window where the game was started with no terminal:

   - port_drives_start, at the game's start (its call for the utility
     drive): whether the drives' folders can be made and written to,
     whether the copies of the maps still have room, and whether another
     copy of the game has one of the same folders. Two would write over
     each other's maps and saved games (the console's game opens those files
     for itself alone, and the runtime does not enforce that), so the second
     one ends. It also has the saves that were ended in the middle of their
     making taken away (save_folders.c, port_saves_start), and the copy of the
     menu's map and those of maps the player has no longer emptied
     (port_menu_copy_empty, port_copies_compare);
   - port_drive_fault, as a call on a file fails: a full disk, a folder the
     game may not write in, a file held by another program, a folder that
     has gone (a drive unplugged, a network down), a disk that fails. Each
     reason is said once for the game's data, for the copies of the maps
     and for the saved games;
   - port_drives_want_room, as the game asks for the console's page on
     which a player made room for saves. The port has no such page and
     ends (console.c), so the player is told which folder it is about, how
     much is free there and how much is missing.

   With HALO2_PORT_DATA_CHECK set (port/link/data_folder.c: the program ends
   after a look at the player's data) the look is made before that one, so a
   start file shows both before the game starts.

   Nothing here changes what the game's call returns. A folder with nothing
   wrong gets no line. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "host_player.h"
#include "host_paths.h"

#define PREFIX "port runtime: drives: "
#define PORT_PATH_SIZE 1024
#define PORT_LINE_SIZE (PORT_PATH_SIZE + 1024)

/* the exit status of a second copy of the game on the same folders */
#define PORT_DRIVES_IN_USE_STATUS 2

/* the game's copies of the maps and the size each file is given
   (g_cache_file_limits_table and cache_file_path_from_slot, src/cache_file_slots.cpp) */
static const struct
{
	char drive;
	const char *name;
	unsigned long size;
} port_copies[] = {
	{'z', "cache000.map", 0xb400000ul},
	{'z', "cache001.map", 0x20800000ul},
	{'n', "cache002.map", 0x5000000ul},
	{'n', "cache003.map", 0x5000000ul},
	{'n', "cache004.map", 0x11800000ul},
	{'n', "cache005.map", 0x11800000ul}
};
#define PORT_COPIES (sizeof(port_copies) / sizeof(port_copies[0]))

unsigned long port_copy_length(const char *path)
{
	const char drive = port_path_drive(path);
	size_t i;
	if (!path || path[0] == 0 || path[1] != ':' || path[2] != '\\')
		return 0;
	for (i = 0; i < PORT_COPIES; i++)
		if (port_copies[i].drive == drive && strcasecmp(path + 3, port_copies[i].name) == 0)
			return port_copies[i].size;
	return 0;
}

/* what a drive holds: the player's own copy of the game (d:), the game's
   settings and its copies of the maps (z:, n:), or profiles, saved games
   and downloads (the rest) */
enum port_drive_group { PORT_GROUP_DATA, PORT_GROUP_COPIES, PORT_GROUP_SAVES, PORT_GROUPS };

enum port_drive_kind
{
	PORT_KIND_NONE,
	PORT_KIND_FULL,
	PORT_KIND_FORBIDDEN, /* nothing may be written in the folder */
	PORT_KIND_HELD,      /* one file may not be opened, others may */
	PORT_KIND_GONE,
	PORT_KIND_FAILS,
	PORT_KINDS
};

/* ---- the folders ---- */

/* the folder each drive was last found at, as a number made of its name
   (0: none yet): a setting may name another one while the program runs */
static uint32_t port_drive_found[26];

static uint32_t port_folder_number(const char *folder)
{
	uint32_t number = 2166136261u;
	for (; *folder; folder++)
		number = (number ^ (unsigned char)*folder) * 16777619u;
	return number ? number : 1;
}

/* A folder that was there and has gone is not made again: its disk was
   unplugged, and one made in its place would take what the game writes from
   then on. The game's own disc is only ever read, so a folder that
   $HALO2_PORT_DRIVE_D names is never made. A program that only looks
   (HALO2_PORT_DATA_CHECK) makes none: a folder "drives" left beside a
   player's start file would be taken for the one with the saves. */
int port_drive_make(char drive, const char *folder)
{
	const uint32_t number = port_folder_number(folder);
	const char *named = drive == 'd' ? port_setting("HALO2_PORT_DRIVE_D") : NULL;
	struct stat status;
	int e;
	if (__atomic_load_n(&port_drive_found[drive - 'a'], __ATOMIC_RELAXED) == number)
		return 0;
	errno = 0;
	if (!named && !port_setting("HALO2_PORT_DATA_CHECK"))
		port_make_folders(folder);
	e = errno;
	if (stat(folder, &status) != 0)
		return e && e != EEXIST ? e : ENOENT;
	if (!S_ISDIR(status.st_mode))
		return ENOTDIR;
	__atomic_store_n(&port_drive_found[drive - 'a'], number, __ATOMIC_RELAXED);
	return 0;
}

/* whether the drive's folder has been there since the program started */
static int port_drive_was_there(char drive, const char *folder)
{
	return __atomic_load_n(&port_drive_found[drive - 'a'], __ATOMIC_RELAXED) == port_folder_number(folder);
}

/* ---- the reasons ---- */

static unsigned port_said; /* the reasons said, a bit for each group and kind */

static enum port_drive_group port_group_of(char drive)
{
	return drive == 'd' ? PORT_GROUP_DATA : drive == 'z' || drive == 'n' ? PORT_GROUP_COPIES : PORT_GROUP_SAVES;
}

/* one line for the player (host_player.h) */
static void port_say(const char *line)
{
	port_host_player_say(PREFIX, line);
}

/* a folder's name as the player knows it */
static void port_shown(const char *folder, char *shown, size_t size)
{
	snprintf(shown, size, "%s", folder);
#ifdef _WIN32
	for (; *shown; shown++)
		if (*shown == '/')
			*shown = '\\';
#endif
}

/* whether a file can be made and written in a folder: 0, or errno's number.
   The file has the program's own name for it and is gone again */
static int port_folder_trial(const char *folder)
{
	static unsigned long count;
	char path[PORT_PATH_SIZE + 64];
	int file, e = 0;
#ifdef _WIN32
	unsigned long program = port_host_process_id();
#else
	unsigned long program = (unsigned long)getpid();
#endif
	/* A background flush can fail while the game tries the same folder. */
	snprintf(path, sizeof(path), "%s/port~trial-%lx-%lx.tmp", folder, program, __atomic_add_fetch(&count, 1, __ATOMIC_RELAXED));
	errno = 0;
	file = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	if (file < 0)
		return errno ? errno : EIO;
	errno = 0;
	if (write(file, "port", 4) != 4)
		e = errno ? errno : ENOSPC;
	if (close(file) != 0 && !e)
		e = errno;
	unlink(path);
	return e;
}

/* which reason a failed call has; PORT_KIND_NONE for one that is no fault
   of the disk's (a file that is not there, a name that exists) */
static enum port_drive_kind port_kind_of(char drive, const char *folder, int e, enum port_drive_use use)
{
	struct stat status;
	if (stat(folder, &status) != 0 || !S_ISDIR(status.st_mode))
		return port_drive_was_there(drive, folder) ? PORT_KIND_GONE : PORT_KIND_NONE;
	switch (e)
	{
	case ENOSPC:
#ifdef EDQUOT
	case EDQUOT:
#endif
		return PORT_KIND_FULL;
	case EACCES:
	case EPERM:
	case EROFS:
		if (use == PORT_DRIVE_READ)
			return PORT_KIND_HELD;
		e = port_folder_trial(folder);
		return !e ? PORT_KIND_HELD : e == ENOSPC ? PORT_KIND_FULL : PORT_KIND_FORBIDDEN;
	case EIO:
#ifdef ENXIO
	case ENXIO:
#endif
#ifdef ENODEV
	case ENODEV:
#endif
#ifdef ESTALE
	case ESTALE:
#endif
		return PORT_KIND_FAILS;
	default:
		return PORT_KIND_NONE;
	}
}

/* a reason's line, the first time it is met */
static void port_say_fault(enum port_drive_group group, enum port_drive_kind kind, const char *folder, int e,
	enum port_drive_use use)
{
	char line[PORT_LINE_SIZE], shown[PORT_PATH_SIZE];
	unsigned bit = 1u << (group * PORT_KINDS + kind);
	if (__atomic_fetch_or(&port_said, bit, __ATOMIC_RELAXED) & bit)
		return;
	port_shown(folder, shown, sizeof(shown));
	line[0] = 0;
	switch (kind)
	{
	case PORT_KIND_FULL:
		if (group == PORT_GROUP_SAVES)
			snprintf(line, sizeof(line), "the disk of %s is full: the profile or the saved game could not be "
				"written, whatever reason the game gives. Make room and save again.", shown);
		else
			snprintf(line, sizeof(line), "the disk of %s is full: the game could not write its copy of a map, "
				"its settings or a level's checkpoint there. Its own words for the first are a dirty or damaged disc, "
				"or in a lobby that you failed to load the map; your copy of the game is not to blame. Without the "
				"checkpoint a death begins the level anew. Make room (it keeps up to 1.5 GB there) and start it "
				"again.", shown);
		break;
	case PORT_KIND_FORBIDDEN:
		if (group == PORT_GROUP_SAVES)
			snprintf(line, sizeof(line), "the game may not write in %s, so it can keep no profile and no saved "
				"game, whatever reason it gives (too many profiles). Give your account the right to write there, or "
				"move the game's folder to a place of your own.", shown);
		else
			snprintf(line, sizeof(line), "the game may not write in %s, where it keeps its settings and its "
				"copies of the maps. Its own words for that are a dirty or damaged disc; your copy of the game is "
				"not to blame. Give your account the right to write there, or move the game's folder to a place of "
				"your own.", shown);
		break;
	case PORT_KIND_HELD:
		snprintf(line, sizeof(line), "a file in %s could not be opened for %s: another program holds it, or "
			"your account has no right to it. End programs that copy or sync that folder (but leave a virus scanner "
			"on). If it comes again, give your account the right to the folder.", shown,
			use == PORT_DRIVE_READ ? "reading" : "writing");
		break;
	case PORT_KIND_GONE:
		if (group == PORT_GROUP_DATA)
			snprintf(line, sizeof(line), "the folder of your copy of the game, %s, is no longer there: its "
				"drive was unplugged, or its network is down. Plug it in again, and start the game again if it does "
				"not go on.", shown);
		else
			snprintf(line, sizeof(line), "the folder %s is no longer there: its drive was unplugged, or its "
				"network is down. The game cannot save anything until it is back: plug it in again, then save "
				"again.", shown);
		break;
	case PORT_KIND_FAILS:
		snprintf(line, sizeof(line), "%s %s: %s. The drive was unplugged, its network is down, or it is "
			"failing. Plug it in again and start the game again. If it comes again, copy what is on it to another "
			"drive.", shown, use == PORT_DRIVE_READ ? "cannot be read" : "cannot be written to", strerror(e));
		break;
	default:
		return;
	}
	port_say(line);
}

void port_drive_fault(char drive, int e, enum port_drive_use use)
{
	char folder[PORT_PATH_SIZE];
	int saved = errno;
	if (port_drive_folder(drive, folder, sizeof(folder)) == 0)
	{
		enum port_drive_kind kind = port_kind_of(drive, folder, e, use);
		if (kind != PORT_KIND_NONE)
			port_say_fault(port_group_of(drive), kind, folder, e, use);
	}
	errno = saved;
}

/* the bytes a copy of a map may still take from its disk: the file has its
   whole length from the start, and on most Linux disks takes the room only
   as it is written. Windows gives a file its room with its length */
static uint64_t port_copy_wants(const char *folder, const char *name, unsigned long size)
{
	char path[PORT_PATH_SIZE + 64];
	struct stat status;
	uint64_t has;
	snprintf(path, sizeof(path), "%s/%s", folder, name);
	if (stat(path, &status) != 0)
		return size;
#ifdef _WIN32
	has = (uint64_t)status.st_size;
#else
	has = (uint64_t)status.st_blocks * 512;
#endif
	return has >= size ? 0 : size - has;
}

/* a size for the player: tenths of a GB, or MB below one */
static void port_size_shown(uint64_t bytes, char *text, size_t size)
{
	unsigned long tenths = (unsigned long)(bytes / 100000000);
	if (tenths >= 10)
		snprintf(text, size, "%lu.%lu GB", tenths / 10, tenths % 10);
	else
		snprintf(text, size, "%lu MB", (unsigned long)(bytes / 1000000));
}

/* a small one: megabytes with a tenth, rounded down, or up for what is wanted */
static void port_small_size_shown(uint64_t bytes, int up, char *text, size_t size)
{
	unsigned long tenths = (unsigned long)((bytes + (up ? 99999 : 0)) / 100000);
	snprintf(text, size, "%lu.%lu MB", tenths / 10, tenths % 10);
}

/* the folder itself, or the nearest one above it that is there: where it
   would be made */
static void port_nearest_folder(const char *folder, char *nearest, size_t size)
{
	struct stat status;
	snprintf(nearest, size, "%s", folder);
	while (stat(nearest, &status) != 0 && port_folder_above(nearest))
		;
}

/* the room the copies of the maps may still take, and what is free, for z:
   and n:; 0, or -1 where that cannot be told. The two drives are one disk's
   unless a setting puts one elsewhere, and all is under the first then: two
   disks of one size count as one */
static int port_copies_room(char shown[2][PORT_PATH_SIZE], uint64_t wants[2], uint64_t room[2])
{
	static const char drives[2] = {'z', 'n'};
	char folder[PORT_PATH_SIZE], nearest[PORT_PATH_SIZE];
	uint64_t whole[2];
	size_t i;
	int drive;
	for (drive = 0; drive < 2; drive++)
	{
		struct statvfs disk;
		if (port_drive_folder(drives[drive], folder, sizeof(folder)) != 0)
			return -1;
		port_nearest_folder(folder, nearest, sizeof(nearest));
		if (statvfs(nearest, &disk) != 0)
			return -1;
		port_shown(folder, shown[drive], PORT_PATH_SIZE);
		wants[drive] = 0;
		room[drive] = (uint64_t)disk.f_bavail * disk.f_frsize;
		whole[drive] = (uint64_t)disk.f_blocks * disk.f_frsize;
		for (i = 0; i < PORT_COPIES; i++)
			if (port_copies[i].drive == drives[drive])
				wants[drive] += port_copy_wants(folder, port_copies[i].name, port_copies[i].size);
	}
	if (whole[0] == whole[1])
	{
		wants[0] += wants[1];
		wants[1] = 0;
	}
	return 0;
}

int port_copies_fit(void)
{
	char shown[2][PORT_PATH_SIZE];
	uint64_t wants[2], room[2];
	return port_copies_room(shown, wants, room) != 0 || (room[0] >= wants[0] && room[1] >= wants[1]);
}

/* the line about it, at the start */
static void port_look_at_room(void)
{
	char line[PORT_LINE_SIZE], shown[2][PORT_PATH_SIZE], free_text[32], wants_text[32];
	uint64_t wants[2], room[2];
	int drive;
	if (port_copies_room(shown, wants, room) != 0)
		return;
	for (drive = 0; drive < 2; drive++)
	{
		if (room[drive] >= wants[drive])
			continue;
		port_size_shown(room[drive], free_text, sizeof(free_text));
		port_size_shown(wants[drive], wants_text, sizeof(wants_text));
		snprintf(line, sizeof(line), "the disk of %s has %s free, and the game may take %s more there for its "
			"copies of the maps. If it runs full the game says that the disc is dirty or damaged and ends. Make room "
			"first.", shown[drive], free_text, wants_text);
		/* no window for it: the game may never need as much, and what
		   happens when it does has a line of its own */
		port_host_player_note(PREFIX, line);
	}
}

/* The game counts a save's size in blocks of this many bytes, and refuses a
   new save when there are as many as it can list (saved_game_file_allocate_disk_slot,
   src/saved_game_catalog.cpp). */
#define PORT_BLOCK_SIZE 0x4000u

/* The game's page about a disk with too little room has two choices, and the
   first, which has the focus, opens the console's own page for making room
   (src/dialog_callbacks.cpp). BLOCKS is the room the game wants for a save
   of the kind it could not make; 0 where the room is not the matter, but the
   number of saves. The game cannot go on after this call, so the line says
   that it has ended, and why. */
void port_drives_want_room(char drive, unsigned long blocks)
{
	char folder[PORT_PATH_SIZE], nearest[PORT_PATH_SIZE], shown[PORT_PATH_SIZE], line[PORT_LINE_SIZE];
	char free_text[32], wants_text[32], missing_text[32], saves_text[32], saves_words[96];
	const uint64_t wants = (uint64_t)blocks * PORT_BLOCK_SIZE;
	uint64_t room = 0, saves_size;
	struct statvfs disk;
	unsigned long saves;
	int counted, trial;
	if (drive < 'a' || drive > 'z' || port_drive_folder(drive, folder, sizeof(folder)) != 0)
		return;
	port_shown(folder, shown, sizeof(shown));
	port_nearest_folder(folder, nearest, sizeof(nearest));
	counted = statvfs(nearest, &disk) == 0;
	if (counted)
		room = (uint64_t)disk.f_bavail * disk.f_frsize;
	saves = port_saves_count(folder, &saves_size);
	port_small_size_shown(room, 0, free_text, sizeof(free_text));
	port_small_size_shown(wants, 1, wants_text, sizeof(wants_text));
	port_small_size_shown(saves_size, 0, saves_text, sizeof(saves_text));
	saves_words[0] = 0;
	if (saves)
		snprintf(saves_words, sizeof(saves_words), " (the %lu profile%s and other saves in that folder take %s)", saves,
			saves == 1 ? "" : "s", saves_text);
	if (counted && room < wants)
	{
		/* the difference of the two as they are shown: the reader's own sum */
		port_small_size_shown((wants + 99999) / 100000 * 100000 - room / 100000 * 100000, 0, missing_text, sizeof(missing_text));
		snprintf(line, sizeof(line), "the disk of %s is full: the game wants %s for what it saves and %s are free there, so "
			"%s are missing. The console had a page of its own for making room; a PC has none, so the game has ended. Make "
			"room on that disk%s and start the game again, or take the page's other choice, which goes on without saving.", shown,
			wants_text, free_text, missing_text, saves_words);
	}
	else if (!blocks)
		snprintf(line, sizeof(line), "there are as many profiles and other saves in %s as the game can list: %lu. The console "
			"had a page of its own for deleting some; a PC has none, so the game has ended. Start it again and delete those you "
			"no longer need in its own menus, or take the oldest folders out of that one.", shown, saves);
	else if ((trial = port_folder_trial(nearest)) != 0)
		snprintf(line, sizeof(line), "the game cannot write in %s (%s), so it can keep no profile and no saved game, and it has "
			"ended. Give your account the right to write there, or move the game's folder to a place of your own.", shown,
			strerror(trial));
	else
		snprintf(line, sizeof(line), "the game could not save in %s, and has ended. There is room now (%s free) and it may "
			"write there: start it again.", shown, free_text);
	port_player_say_end(PREFIX, line);
}

#ifndef _WIN32
int port_host_folder_take(const char *folder, intptr_t *lock)
{
	int file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC), held;
	if (file < 0)
		return -1;
	if (flock(file, LOCK_EX | LOCK_NB) == 0)
	{
		*lock = file;
		return 1;
	}
	held = errno == EWOULDBLOCK || errno == EINTR;
	close(file);
	return held ? 0 : -1;
}

void port_host_folder_let_go(intptr_t lock)
{
	close((int)lock);
}

int port_host_folder_identity(const char *folder, uint64_t identity[2])
{
	struct stat status;
	if (stat(folder, &status) != 0)
		return -1;
	identity[0] = status.st_dev;
	identity[1] = status.st_ino;
	return 0;
}
#endif

/* the folders this program writes in as it runs, each locked until it ends:
   the copies of the maps and the settings (z:, n:) and the saved games (u:).
   The system lets the locks go when it ends, however it ends */
static const char port_drives_own[] = {'z', 'n', 'u'};
#define PORT_DRIVES_OWN (int)sizeof(port_drives_own)
static struct
{
	intptr_t lock; /* -1: none */
	uint32_t number; /* the folder, by its name and by what it is */
	int identified;
	uint64_t identity[2];
} port_drives_locks[PORT_DRIVES_OWN] = {{.lock = -1}, {.lock = -1}, {.lock = -1}};

/* whether a folder is one this program has for as long as it runs */
static int port_drives_have(const char *folder)
{
	const uint32_t number = port_folder_number(folder);
	uint64_t identity[2];
	int i, identified = port_host_folder_identity(folder, identity) == 0;
	for (i = 0; i < PORT_DRIVES_OWN; i++)
	{
		if (__atomic_load_n(&port_drives_locks[i].lock, __ATOMIC_ACQUIRE) == -1)
			continue;
		if (identified && port_drives_locks[i].identified ? memcmp(identity, port_drives_locks[i].identity, sizeof(identity)) == 0 :
			number == port_drives_locks[i].number)
			return 1;
	}
	return 0;
}

/* a save call's lock on its folder (save_folders.c). A second lock on a folder
   this program has already would wait for the program itself */
#define PORT_LOCK_OWN ((intptr_t)-2)

int port_host_folder_lock(const char *folder, intptr_t *lock)
{
	if (port_drives_have(folder))
	{
		*lock = PORT_LOCK_OWN;
		return 1;
	}
	return port_host_folder_take(folder, lock);
}

void port_host_folder_unlock(intptr_t lock)
{
	if (lock != PORT_LOCK_OWN)
		port_host_folder_let_go(lock);
}

static void port_drives_let_go(void)
{
	int i;
	for (i = 0; i < PORT_DRIVES_OWN; i++)
	{
		if (port_drives_locks[i].lock == -1)
			continue;
		port_host_folder_let_go(port_drives_locks[i].lock);
		port_drives_locks[i].lock = -1;
	}
}

/* takes the folders: 0, or the drive whose folder another program has, and
   still has 3 seconds later (a copy that was closed a moment ago may still
   be ending). A folder that cannot be made or locked counts as free; without
   make, one that is not there does too */
static char port_drives_in_use(int make)
{
	static const struct timespec pause = {0, 100000000};
	int i, tries = 0;
	for (i = 0; i < PORT_DRIVES_OWN; i++)
	{
		char folder[PORT_PATH_SIZE];
		struct stat status;
		intptr_t lock = -1;
		int answer;
		if (port_drive_folder(port_drives_own[i], folder, sizeof(folder)) != 0 ||
			(make ? port_drive_make(port_drives_own[i], folder) : stat(folder, &status)) != 0 || port_drives_have(folder))
			continue;
		while ((answer = port_host_folder_take(folder, &lock)) == 0)
		{
			if (tries++ == 30)
				return port_drives_own[i];
			nanosleep(&pause, NULL);
		}
		if (answer != 1)
			continue;
		port_drives_locks[i].number = port_folder_number(folder);
		port_drives_locks[i].identified = port_host_folder_identity(folder, port_drives_locks[i].identity) == 0;
		__atomic_store_n(&port_drives_locks[i].lock, lock, __ATOMIC_RELEASE);
	}
	return 0;
}

static void port_say_in_use(char drive, int ends)
{
	char folder[PORT_PATH_SIZE], line[PORT_LINE_SIZE], shown[PORT_PATH_SIZE], setting[] = "HALO2_PORT_DRIVE_Z";
	const char *named;
	if (port_drive_folder(drive, folder, sizeof(folder)) != 0)
		return;
	port_shown(folder, shown, sizeof(shown));
	/* the setting that rules where this folder is */
	setting[sizeof(setting) - 2] = (char)(drive - 'a' + 'A');
	named = port_setting(setting);
	snprintf(line, sizeof(line), "another copy of the game runs with %s: two would write over each other's maps "
		"and saved games, so this one does not start. Close the other one first. If you see none, it is still ending: "
		"wait a minute, or restart the PC. To play with two copies, give this one a folder of its own with the setting "
		"%s.", shown, named ? setting : "HALO2_PORT_ROOT");
	if (ends)
		port_player_say_end(PREFIX, line);
	else
		port_say(line);
}

/* the folders themselves; the room only where they can be written to.
   Without make a folder that is not there yet stays so, and the one it
   would be made in is tried */
static void port_look_at_drives(int make)
{
	static const char drives[] = {'z', 'n', 'u'};
	int faults = 0, e;
	size_t i;
	for (i = 0; i < sizeof(drives); i++)
	{
		char folder[PORT_PATH_SIZE], nearest[PORT_PATH_SIZE];
		if (port_drive_folder(drives[i], folder, sizeof(folder)) != 0)
			continue;
		e = make ? port_drive_make(drives[i], folder) : 0;
		port_nearest_folder(folder, nearest, sizeof(nearest));
		if (!e)
			e = port_folder_trial(nearest);
		if (!e)
			continue;
		port_say_fault(port_group_of(drives[i]), e == ENOSPC ? PORT_KIND_FULL : e == EIO ? PORT_KIND_FAILS :
			PORT_KIND_FORBIDDEN, folder, e, PORT_DRIVE_WRITE);
		faults++;
	}
	if (!faults)
		port_look_at_room();
}

/* ---- the menu's copy ---- */

#define PORT_MENU_COPY "n:\\cache002.map"

/* the game's header of a map, at the start of a copy: written last, so one of
   zeros is no copy to the game (cache_files_open_slots,
   src/disc_error_overlay.cpp) */
#define PORT_COPY_HEADER 0x800
/* what a copy's header has of its own beside the map's: the map's path, and
   when the copy was last used (s_copy_header_view, include/cache_copy_globals.h) */
#define PORT_COPY_PATH 0x20
#define PORT_COPY_PATH_SIZE 0x100
#define PORT_COPY_USED 0x14c
#define PORT_COPY_USED_SIZE 8

/* no copy any more, to the game: its header goes and its length stays. With
   another length the game takes all copies after it for wrong ones too, and
   deletes them */
static void port_copy_empty(const char *host_path)
{
	static const char none[PORT_COPY_HEADER];
	struct stat status;
	int file, done;
	if (stat(host_path, &status) != 0)
		return;
	file = open(host_path, O_WRONLY | O_CLOEXEC);
	done = file >= 0 && (status.st_size < PORT_COPY_HEADER ? ftruncate(file, 0) == 0 :
		write(file, none, sizeof(none)) == (ssize_t)sizeof(none));
	if (file >= 0)
		close(file);
	if (!done)
		unlink(host_path); /* one that may not be written to */
}

/* the header of a map or of a copy, by its console path: 1, or 0 where there
   is none to read */
static int port_copy_header(const char *path, char *host_path, char *header)
{
	int file, good;
	if (port_host_path(path, host_path, PORT_PATH_SIZE) != 0 || (file = open(host_path, O_RDONLY | O_CLOEXEC)) < 0)
		return 0;
	good = read(file, header, PORT_COPY_HEADER) == PORT_COPY_HEADER && memcmp(header, "daeh", 4) == 0;
	close(file);
	return good;
}

/* The game knows a kept copy by its map's path alone: a console's disc is
   always the same one. A PC's player may put other files in its place,
   another language's or mended ones, and a copy of the old ones would then be
   played with the new ones. So a copy whose header is not that of the
   player's own map is none any more. Where that map cannot be read now, the
   copy stays. */
static void port_copies_compare(void)
{
	static char copy[PORT_COPY_HEADER], map[PORT_COPY_HEADER];
	char host_path[PORT_PATH_SIZE], map_path[PORT_PATH_SIZE], path[PORT_COPY_PATH_SIZE];
	size_t i;
	for (i = 0; i < PORT_COPIES; i++)
	{
		snprintf(path, sizeof(path), "%c:\\%s", port_copies[i].drive, port_copies[i].name);
		if (!port_copy_header(path, host_path, copy))
			continue;
		memcpy(path, copy + PORT_COPY_PATH, sizeof(path));
		path[sizeof(path) - 1] = 0;
		if (!port_copy_header(path, map_path, map))
			continue;
		memcpy(map + PORT_COPY_PATH, copy + PORT_COPY_PATH, PORT_COPY_PATH_SIZE);
		memcpy(map + PORT_COPY_USED, copy + PORT_COPY_USED, PORT_COPY_USED_SIZE);
		if (memcmp(copy, map, sizeof(map)) != 0)
			port_copy_empty(host_path);
	}
}

/* Every start begins without a copy of the menu's map.

   The game shows the opening film in one of two places. Where the menu's
   map has no copy yet, the film plays while the map is copied, and the map
   is opened when the copy is there and the film is over (map_request_and_wait,
   src/loading.cpp): the three seconds the game keeps the menu black, its
   fade and the start of its music all come after the film. Where a copy is
   there, the map is opened first and the film in front of it
   (main_play_intro_movie, src/main_requests.cpp): the menu fades in and
   its music plays unseen behind the film. A console shows the first of
   these at every start, so its second utility drive, where this copy is,
   has none by then.

   The levels' copies stay: whether a console's start finds them is not
   known, and without them each start would copy them again, and the opening
   scene of a level could not be skipped until the next level is copied.
   HALO2_PORT_KEEP_COPIES keeps the menu's too, for test runs that start the
   game many times. */
static void port_menu_copy_empty(void)
{
	const char *keep = port_setting("HALO2_PORT_KEEP_COPIES");
	char host_path[PORT_PATH_SIZE];
	if ((!keep || strcmp(keep, "0") == 0) && port_host_path(PORT_MENU_COPY, host_path, sizeof(host_path)) == 0)
		port_copy_empty(host_path);
}

void port_drives_start(void)
{
	static int started;
	int saved = errno;
	char taken;
	if (__atomic_exchange_n(&started, 1, __ATOMIC_RELAXED))
		return;
#ifndef _WIN32
	port_player_keep(); /* the game begins: from here on its lines have a file (player.c) */
#endif
	if ((taken = port_drives_in_use(1)) != 0)
	{
		port_drives_let_go();
		port_say_in_use(taken, 1);
		fflush(NULL);
		exit(PORT_DRIVES_IN_USE_STATUS);
	}
	port_log_watch(); /* log_limit.c */
	port_player_settings();
	port_menu_copy_empty(); /* the folder is this program's by now */
	port_copies_compare();
	port_look_at_drives(1);
	port_saves_start(); /* save_folders.c */
	port_settings_start(); /* settings.c: the player's file, once the folder is this game's own */
	errno = saved;
}

/* the look alone, before the look at the player's data ends the program: it
   makes no folder, since a program that only looks (check-pc.exe starts the
   game's so) must leave nothing on the PC */
static void __attribute__((constructor(205))) port_drives_check(void)
{
	const char *check = port_setting("HALO2_PORT_DATA_CHECK");
	int saved = errno;
	char taken;
	if (check)
	{
		port_look_at_drives(0);
		if ((taken = port_drives_in_use(0)) != 0)
			port_say_in_use(taken, 0);
		port_drives_let_go();
	}
	errno = saved;
}

#ifdef PORT_APP
void port_app_drives_close(void)
{
	port_drives_let_go();
}
#endif
