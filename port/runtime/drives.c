/* port/runtime/drives.c: makes the folders the game's drives are on, tries
   to lock z:, n: and u: while the game runs, and tells the player in plain
   words what is wrong with them.

   The game has few words for a drive that fails, and on a PC they can be
   the wrong ones. When a copy of a map cannot be written, because the disk is
   full or the folder may not be written to, it says that the disc is dirty
   or damaged, or in a lobby that a player failed to load the map (the same
   words as for a map that cannot be read), and when a profile cannot be made
   for one of those reasons, that there is no room or the profile was not saved. This file
   gives the likely reason, a line for the player (host_player.h): on the
   standard error and on Windows in the text window too. On Linux, urgent
   messages can also appear in a window when the runtime keeps the log
   itself or holds the lines in memory:

   - port_drives_start, at the game's start (its call for the utility
     drive): whether the drives' folders can be made and written to,
     whether the copies of the maps still have room, and whether another
     copy of the game has one of the same folders. Two would write over
     each other's maps and saved games (the console's game opens those files
     for itself alone, and the runtime does not enforce that), so the second
     one ends. It prepares the saves for the game (save_folders.c,
     port_saves_start). It normally invalidates the menu map copy unless
     HALO2_PORT_KEEP_COPIES requests otherwise. It also invalidates copies
     when both headers have the map signature but differ apart from the
     path and copy time (map_copies.c, port_copies_start).
   - port_drive_fault, as a call on a file fails: a full disk, a folder the
     game may not write in, a file held by another program, a folder that
     has gone (a drive unplugged, a network down), a disk that fails. Each
     group gets one report per reason, except for a loss or disk failure.
     The groups are the game's data, the copies of the maps and the saved
     games. Drives in a group can be on different disks. Warnings of loss
     or failure are kept by drive. They can repeat for z: and n: after a
     wait, for u: after a successful write trial and for d: after a menu
     read. Outside z: and n: repeats within ten seconds are suppressed.
   - port_pack_file_fault, the same for a map pack's file. A pack in a folder of
     the player's own counts with the game's data. Packs outside t: share
     one record of losses for the run.
   - port_drive_back, after a wait for z: or n: (lost_files.c) or when the
     map watcher can read a map on d: or in a pack again, before the game
     tries it once more (port/link/data_given_up.c).
   - port_drives_want_room, as the game asks for the console's page on
     which a player made room for saves. The port has no such page and
     ends (console.c), so the player is told which folder it is about.
     If the disk is short of space, the message gives the space available
     and the amount missing.

   port_drive_make makes a drive's folder; paths.c calls it for the paths
   on that drive. The locks begin at port_host_folder_take. A save call
   gets its folder from port_save_root and asks port_host_folder_lock
   for its lock (save_folders.c).

   With HALO2_PORT_DATA_CHECK set the look at the drives is made before
   main, so a start file can show what is wrong before the game starts.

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
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "disc_files.h"
#include "host_settings.h"
#include "host_player.h"
#include "host_paths.h"
#include "map_copies.h"
#include "monotonic.h"

#define PREFIX "port runtime: drives: "
#define PORT_PATH_SIZE 1024
#define PORT_LINE_SIZE (PORT_PATH_SIZE + 1024)

/* the exit status of a second copy of the game on the same folders */
#define PORT_DRIVES_IN_USE_STATUS 2

/* what a drive holds: the player's own copy of the game (d:), the game's
   settings and its copies of the maps (z:, n:), or profiles, saved games
   and downloads (the rest) */
enum port_drive_group { PORT_GROUP_DATA, PORT_GROUP_COPIES, PORT_GROUP_SAVES, PORT_GROUPS };

enum port_drive_kind
{
	PORT_KIND_NONE,
	PORT_KIND_FULL,
	PORT_KIND_FORBIDDEN, /* nothing may be written in the folder */
	PORT_KIND_HELD,      /* access to a file is denied. A failed read does not test other files. */
	PORT_KIND_MISSING,   /* the folder is not there at the start, and cannot be made */
	PORT_KIND_GONE,
	PORT_KIND_FAILS,
	PORT_KINDS
};

/* ---- the folders ---- */

/* Remember the last folder found for each drive by the 32-bit FNV-1a
   hash of its name. A setting can change the folder while the program
   runs. Zero means no folder yet, so use 1 when the hash is zero. */
static uint32_t port_drive_found[26];
static void port_check_return(char drive);

static uint32_t port_folder_number(const char *folder)
{
	uint32_t number = 2166136261u;
	for (; *folder; folder++)
		number = (number ^ (unsigned char)*folder) * 16777619u;
	return number ? number : 1;
}

/* Create the drive's folder and its parents if needed and remember the
   folder when found. Return 0 if it exists or matches the last folder
   found for this drive. Otherwise return an errno value.
   Leave a missing folder alone if it matches the last one found. Its disk
   may be unplugged, and a replacement would receive the game's later writes.
   The game only reads its own disc, so never create a folder named by
   $HALO2_PORT_DRIVE_D. HALO2_PORT_DATA_CHECK creates no folders. A "drives"
   folder left beside the player's start file would be mistaken for the
   folder containing the saves. */
int port_drive_make(char drive, const char *folder)
{
	const uint32_t number = port_folder_number(folder);
	const char *named = drive == 'd' ? port_setting("HALO2_PORT_DRIVE_D") : NULL;
	struct port_disc_status status;
	int e;
	if (__atomic_load_n(&port_drive_found[drive - 'a'], __ATOMIC_RELAXED) == number)
	{
		if (drive == 'u' || drive == 'd')
			port_check_return(drive);
		return 0;
	}
	errno = 0;
	if (!named && !port_setting("HALO2_PORT_DATA_CHECK"))
		port_make_folders(folder);
	e = errno;
	if (port_disc_look(folder, &status) != 0)
		return e && e != EEXIST ? e : ENOENT;
	if (!status.is_folder) /* (the disc's image counts as one) */
		return ENOTDIR;
	__atomic_store_n(&port_drive_found[drive - 'a'], number, __ATOMIC_RELAXED);
	return 0;
}

/* whether this is the folder the drive was last found at */
static int port_drive_was_there(char drive, const char *folder)
{
	return __atomic_load_n(&port_drive_found[drive - 'a'], __ATOMIC_RELAXED) == port_folder_number(folder);
}

/* ---- the reasons ---- */

static unsigned port_said; /* reasons other than a loss or failure, a bit for each group and kind */

/* Losses by drive letter, with one more place for packs outside t:. */
enum { PORT_EXTERNAL_PACK = 26 };
static unsigned port_losses[PORT_EXTERNAL_PACK + 1];
static int port_data_away; /* The map watcher still owes the player a line when it retries a map. */
static unsigned port_reads_failed; /* a bit for each drive a read of which failed in this run, by its letter */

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
void port_shown(const char *folder, char *shown, size_t size)
{
	snprintf(shown, size, "%s", folder);
#ifdef _WIN32
	for (; *shown; shown++)
		if (*shown == '/')
			*shown = '\\';
#endif
}

/* Returns errno's number E, but ENOSPC for EDQUOT: a user whose share of the disk (quota) is used up has a full disk. */
static int port_room_error(int e)
{
#ifdef EDQUOT
	if (e == EDQUOT)
		return ENOSPC;
#endif
	return e;
}

/* Test whether the program can create, write and close a file in the
   folder, and with FLUSHED whether the disk takes it. Return 0 on success
   or an errno value on failure, ENOSPC where the user has no room left. Use
   a name of the program's own and try to remove the file after closing it.
   A failure to remove it does not change the result. */
static int port_folder_trial(const char *folder, int flushed)
{
	static unsigned long count;
	char path[PORT_PATH_SIZE + 64];
	int file, e = 0;
	const unsigned long program = port_host_process_id();
	/* Each trial has a file name of its own, since two threads can try one
	   folder at the same moment: the game's, and the one that flushes a
	   map's copy (map_copies.c). */
	snprintf(path, sizeof(path), "%s/port~trial-%lx-%lx.tmp", folder, program, __atomic_add_fetch(&count, 1, __ATOMIC_RELAXED));
	errno = 0;
	file = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	if (file < 0)
		return errno ? port_room_error(errno) : EIO;
	errno = 0;
	if (write(file, "port", 4) != 4)
		e = errno ? errno : ENOSPC;
	else if (flushed && fsync(file) != 0)
		e = errno;
	if (close(file) != 0 && !e)
		e = errno;
	unlink(path);
	return port_room_error(e);
}

#ifdef _WIN32
#include "windows/drive_errors.h"
#else
#include "drive_errors_posix.h"
#endif

/* Has the device or the connection to a remote folder failed? */
static int port_disk_error(int e)
{
	switch (e)
	{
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
		return 1;
	default:
		return port_network_disk_error(e);
	}
}

/* which reason a failed call has; PORT_KIND_NONE for one that is no fault
   of the disk's (a file that is not there, a name that exists) */
static enum port_drive_kind port_kind_of(char drive, const char *folder, int e, enum port_drive_use use)
{
	struct port_disc_status status;
	if ((use == PORT_DRIVE_WRITE || e == EROFS) && port_disc_in_image(folder))
		return PORT_KIND_NONE; /* nobody writes on a disc: that is no fault of the image's */
	if (port_disc_look(folder, &status) != 0 || !status.is_folder)
		return port_drive_was_there(drive, folder) ? PORT_KIND_GONE : PORT_KIND_NONE;
	switch (port_room_error(e))
	{
	case ENOSPC:
		return PORT_KIND_FULL;
	case EACCES:
	case EPERM:
	case EROFS:
		if (use == PORT_DRIVE_READ)
			return PORT_KIND_HELD;
		e = port_folder_trial(folder, 0);
		return !e ? PORT_KIND_HELD : e == ENOSPC ? PORT_KIND_FULL : PORT_KIND_FORBIDDEN;
	default:
		return port_disk_error(e) ? PORT_KIND_FAILS : PORT_KIND_NONE;
	}
}

/* The bit in port_said or port_losses that stands for this reason and this kind of folder. */
static unsigned port_said_bit(enum port_drive_group group, enum port_drive_kind kind)
{
	return 1u << (group * PORT_KINDS + kind);
}

/* Only these two reasons end when a lost drive comes back. */
static unsigned port_lost_bits(enum port_drive_group group)
{
	return port_said_bit(group, PORT_KIND_GONE) | port_said_bit(group, PORT_KIND_FAILS);
}

/* A loose contact can let a file through between two failures. For drives
   the game does not wait for, leave at least ten seconds between warnings
   of the same kind. Time alone never clears a warning. */
static int port_warned_recently(int source, enum port_drive_kind kind)
{
	static unsigned last[PORT_EXTERNAL_PACK + 1][2];
	unsigned *stamp = &last[source][kind == PORT_KIND_FAILS];
	const unsigned now = (unsigned)port_monotonic_ms() | 1;
	unsigned before = __atomic_load_n(stamp, __ATOMIC_RELAXED);
	return (before && now - before < 10000) ||
		!__atomic_compare_exchange_n(stamp, &before, now, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
}

/* what the player reads of a reason that needs only the folder's name (%s), by what the folder holds. A row that has no
   words of its own for the player's copy of the game has those for the copies of the maps */
static const char *const port_fault_words[PORT_KINDS][PORT_GROUPS] = {
	[PORT_KIND_FULL] = {
		[PORT_GROUP_COPIES] = "the disk of %s is full: the game could not write its copy of a map, its settings or a level's "
			"checkpoint there. Its own words for the first are a dirty or damaged disc, or in a lobby that you failed to load the "
			"map; your copy of the game is not to blame. Without the checkpoint a death begins the level anew. Make room (it keeps "
			"up to 1.5 GB there) and start it again.",
		[PORT_GROUP_SAVES] = "the disk of %s is full: the profile or the saved game could not be written, whatever reason the game "
			"gives. Make room and save again."},
	[PORT_KIND_FORBIDDEN] = {
		[PORT_GROUP_COPIES] = "the game may not write in %s, where it keeps its settings and its copies of the maps. Its own words "
			"for that are a dirty or damaged disc; your copy of the game is not to blame. Give your account the right to write "
			"there, or move the game's folder to a place of your own.",
		[PORT_GROUP_SAVES] = "the game may not write in %s, so it can keep no profile and no saved game, whatever reason it gives "
			"(too many profiles). Give your account the right to write there, or move the game's folder to a place of your own."},
	[PORT_KIND_MISSING] = {
		[PORT_GROUP_COPIES] = "the folder %s is not there and cannot be made, and the game keeps its settings and its copies of "
			"the maps in it. Its own words for that are a dirty or damaged disc; your copy of the game is not to blame. Plug in "
			"the drive it is on, or bring its network back, and start the game again. If neither is away, give your account the "
			"right to make the folder.",
		[PORT_GROUP_SAVES] = "the folder %s is not there and cannot be made, so the game can keep no profile and no saved game, "
			"whatever reason it gives (too many profiles). Plug in the drive it is on, or bring its network back, and start the "
			"game again. If neither is away, give your account the right to make the folder."},
	[PORT_KIND_GONE] = { /* (for the player's copy of the game see port_own_copy_gone_words) */
		[PORT_GROUP_COPIES] = "the folder %s is no longer there: its drive was unplugged, or its network is down. The game waits "
			"for it: plug it in again, and it goes on.",
		[PORT_GROUP_SAVES] = "the folder %s is no longer there: its drive was unplugged, or its network is down. The game cannot "
			"save anything until it is back: plug it in again, then save again."}
};
/* the same for the player's own copy of the game: whether it is a folder or an image, or a map pack's folder, then its name */
static const char port_own_copy_gone_words[] = "the %s, %s, is no longer there: its drive was unplugged, or its network is "
	"down. Plug it in again, and start the game again if it does not go on.";

/* Tells the player of a reason unless already reported or too soon to repeat.
   FOLDER_WORDS says in words what the folder is, such as "folder of a map pack". Only the line for one of the player's
   own folders that is gone has these words, so they may be NULL for the other groups.
   A pack outside t: has no drive letter here (0). */
static void port_say_fault(char drive, enum port_drive_kind kind, const char *folder,
	const char *folder_words, int e, enum port_drive_use use)
{
	char line[PORT_LINE_SIZE], shown[PORT_PATH_SIZE];
	const enum port_drive_group group = drive ? port_group_of(drive) : PORT_GROUP_DATA;
	const int source = drive ? drive - 'a' : PORT_EXTERNAL_PACK;
	const char *const *const row = port_fault_words[kind];
	const char *words = row[group] ? row[group] : row[PORT_GROUP_COPIES];
	const unsigned bit = port_said_bit(group, kind);
	const int lost = (bit & port_lost_bits(group)) != 0;
	unsigned *said = lost ? &port_losses[source] : &port_said;
	if (__atomic_fetch_or(said, bit, __ATOMIC_RELAXED) & bit)
		return;
	if (group != PORT_GROUP_COPIES && lost && port_warned_recently(source, kind))
		return;
	if (drive == 'd' && lost)
		__atomic_store_n(&port_data_away, 1, __ATOMIC_RELAXED);
	port_shown(folder, shown, sizeof(shown));
	if (kind == PORT_KIND_GONE && group == PORT_GROUP_DATA)
		snprintf(line, sizeof(line), port_own_copy_gone_words, folder_words, shown);
	else if (words)
		snprintf(line, sizeof(line), words, shown);
	else if (kind == PORT_KIND_HELD)
		snprintf(line, sizeof(line), "a file in %s could not be opened for %s: another program holds it, or your account has no "
			"right to it. End programs that copy or sync that folder (but leave a virus scanner on). If it comes again, give your "
			"account the right to the folder.", shown, use == PORT_DRIVE_READ ? "reading" : "writing");
	else if (kind == PORT_KIND_FAILS)
		snprintf(line, sizeof(line), "%s %s: %s. The drive was unplugged, its network is down, or it is failing. Plug it in again, "
			"and start the game again if it does not go on. If it comes again, copy what is on it to another drive.", shown,
			use == PORT_DRIVE_READ ? "cannot be read" : "cannot be written to", strerror(e));
	else
		return;
	port_say(line);
}

static void port_note_failed_read(char drive, enum port_drive_kind kind, enum port_drive_use use)
{
	if (use == PORT_DRIVE_READ && (kind == PORT_KIND_GONE || kind == PORT_KIND_FAILS))
		__atomic_fetch_or(&port_reads_failed, 1u << (drive - 'a'), __ATOMIC_RELAXED);
}

int port_drive_read_failed(char drive)
{
	return (__atomic_load_n(&port_reads_failed, __ATOMIC_RELAXED) >> (drive - 'a')) & 1;
}

void port_drive_fault(char drive, int e, enum port_drive_use use)
{
	char folder[PORT_PATH_SIZE];
	int saved = errno;
	if (port_drive_folder(drive, folder, sizeof(folder)) == 0)
	{
		enum port_drive_kind kind = port_kind_of(drive, folder, e, use);
		port_note_failed_read(drive, kind, use);
		if (kind != PORT_KIND_NONE)
			port_say_fault(drive, kind, folder,
				port_disc_in_image(folder) ? "image of your disc" : "folder of your copy of the game", e, use);
	}
	errno = saved;
}

/* Return true if the path names the drive folder itself or something inside it.
   A drive root such as C:/ already ends in the separator. */
static int port_in_drive_folder(const char *path, const char *folder)
{
	const size_t length = strlen(folder);
	return length && strncmp(path, folder, length) == 0 &&
		(folder[length - 1] == '/' || path[length] == '/' || !path[length]);
}

void port_pack_file_fault(const char *host_path, int e)
{
	char folder[PORT_PATH_SIZE];
	struct port_disc_status status;
	enum port_drive_kind kind;
	const char *const end = strrchr(host_path, '/');
	const int saved = errno;
	if (!end || (port_drive_folder('t', folder, sizeof(folder)) == 0 && port_in_drive_folder(host_path, folder)))
	{
		port_drive_fault('t', e, PORT_DRIVE_READ);
		return;
	}
	snprintf(folder, sizeof(folder), "%.*s", (int)(end - host_path), host_path);
	/* (the search has found the pack there, so a folder that is missing now has gone. port_kind_of can tell that only of the
	   drives' own folders) */
	kind = port_disc_look(folder, &status) != 0 ? PORT_KIND_GONE : port_kind_of('t', folder, e, PORT_DRIVE_READ);
	port_note_failed_read('t', kind, PORT_DRIVE_READ);
	if (kind != PORT_KIND_NONE)
		port_say_fault(0, kind, folder, "folder of a map pack", e, PORT_DRIVE_READ);
	errno = saved;
}

/* Returns 1 if a call that failed with errno's number e shows that the drive's disk is away or fails.
   Says nothing to the player and leaves errno alone. */
int port_drive_lost(char drive, int e)
{
	char folder[PORT_PATH_SIZE];
	const int saved = errno;
	const enum port_drive_kind kind = port_drive_folder(drive, folder, sizeof(folder)) == 0 ?
		port_kind_of(drive, folder, e, PORT_DRIVE_READ) : PORT_KIND_NONE;
	errno = saved;
	return kind == PORT_KIND_GONE || kind == PORT_KIND_FAILS;
}

/* Returns 1 if the disk of a drive that the game writes on takes a small file now. Also if the file fails for a reason that
   is not the disk's: there is no room, nobody may write there, or the program has too many files open. And if the game has
   not used the drive yet, since nothing of it can be lost then. A successful trial on u: clears its loss warnings. */
int port_drive_answers(char drive)
{
	char folder[PORT_PATH_SIZE];
	const int saved = errno;
	int e;
	if (port_drive_folder(drive, folder, sizeof(folder)) != 0 || !port_drive_was_there(drive, folder))
		return 1;
	e = port_folder_trial(folder, 1);
	if (!e && drive == 'u')
		__atomic_store_n(&port_losses[drive - 'a'], 0, __ATOMIC_RELAXED);
	errno = saved;
	return e != ENOENT && !port_disk_error(e);
}

/* The game need not wait for u: or d:. Outside a data check, on the next
   lookup after a loss, try a flushed write on u: or read a byte of the menu
   on d:. Resolving the menu name calls port_drive_make again, so allow
   one menu read at a time.
   Leave both errors as the caller had them. */
static void port_check_return(char drive)
{
	static int reading;
	const int saved = errno;
	if (!__atomic_load_n(&port_losses[drive - 'a'], __ATOMIC_RELAXED) || port_setting("HALO2_PORT_DATA_CHECK"))
		return;
	if (drive == 'u')
		port_drive_answers(drive);
	else if (!__atomic_exchange_n(&reading, 1, __ATOMIC_ACQUIRE))
	{
		const DWORD error = port_GetLastError();
		char path[PORT_PATH_SIZE], byte;
		struct port_disc_file file;
		if (!port_host_path("d:\\maps\\mainmenu.map", path, sizeof(path)) && !port_disc_open(path, &file))
		{
			if (port_disc_read(&file, 0, &byte, 1) == 1)
				__atomic_store_n(&port_losses[drive - 'a'], 0, __ATOMIC_RELAXED);
			port_disc_close(&file);
		}
		port_set_error(error);
		__atomic_store_n(&reading, 0, __ATOMIC_RELEASE);
	}
	errno = saved;
}

/* ---- the room on the disks ---- */

#ifdef _WIN32
static uint64_t port_allocated_bytes(const struct stat *status) { return (uint64_t)status->st_size; }
#else
static uint64_t port_allocated_bytes(const struct stat *status) { return (uint64_t)status->st_blocks * 512; }
#endif

/* Estimate how many more bytes a map copy may take on disk.
   The runtime can report the full length to the game while the file
   on disk is shorter (map_copies.c).
   Windows reserves space for the file's actual length. Most Linux disks
   allocate space as the file is written, so count the blocks already
   allocated in units of 512 bytes. */
static uint64_t port_copy_wants(const char *folder, const char *name, unsigned long size)
{
	char path[PORT_PATH_SIZE + 64];
	struct stat status;
	uint64_t has;
	snprintf(path, sizeof(path), "%s/%s", folder, name);
	if (stat(path, &status) != 0)
		return size;
	has = port_allocated_bytes(&status);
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

/* Return tenths of a decimal megabyte, rounding up for space needed and down for space available or used. */
static unsigned long port_tenths_mb(uint64_t bytes, int round_up)
{
	const unsigned long unit = 100000;
	return (unsigned long)((bytes + (round_up ? unit - 1 : 0)) / unit);
}

/* Format a size already rounded to tenths of a megabyte. */
static void port_small_size_shown(unsigned long tenths, char *text, size_t size)
{
	snprintf(text, size, "%lu.%lu MB", tenths / 10, tenths % 10);
}

/* Find a path to use for checking the disk where the folder would be made.
   Start with the folder itself and try its parents until stat succeeds.
   If none succeeds, leave the last path tried in nearest. */
static void port_nearest_folder(const char *folder, char *nearest, size_t size)
{
	struct stat status;
	snprintf(nearest, size, "%s", folder);
	while (stat(nearest, &status) != 0 && port_folder_above(nearest))
		;
}

/* Finds the room for the copies of the maps on z: (index 0) and n: (index 1).
   Puts the folder's name for the player in shown, the bytes the copies may
   still take in wants, and the bytes free on the disk in room. Returns 0, or
   -1 where that cannot be told.
   Compare the total sizes the disks report. Two disks of the same size
   count as one. For one disk wants[0] has the sum of both drives and
   wants[1] is 0. */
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
		for (i = 0; i < PORT_MAP_COPIES; i++)
			if (port_map_copies[i].drive == drives[drive])
				wants[drive] += port_copy_wants(folder, port_map_copies[i].name, port_map_copies[i].length);
	}
	if (whole[0] == whole[1])
	{
		wants[0] += wants[1];
		wants[1] = 0;
	}
	return 0;
}

/* Return 1 if each disk has room for all the map copies it may still
   need to hold. Also return 1 if the available space is unknown. */
int port_copies_fit(void)
{
	char shown[2][PORT_PATH_SIZE];
	uint64_t wants[2], room[2];
	return port_copies_room(shown, wants, room) != 0 || (room[0] >= wants[0] && room[1] >= wants[1]);
}

/* Warn at startup if the remaining map copies may need more disk space
   than is free. Give no warning if the available space is unknown. */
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
   src/saves/saved_game_catalog.cpp). */
#define PORT_BLOCK_SIZE 0x4000u

/* Tells the player why the game ends and how to make room for saves.
   The first of the disk space dialog's two choices opens the console's
   storage page (src/menus_and_screens/dialog_callbacks.cpp). The game cannot resume
   after that request. BLOCKS gives the size of a save or the minimum space
   needed to play, in 16 KB blocks. Zero means the number of saves is at the limit. */
void port_drives_want_room(char drive, unsigned long blocks)
{
	char folder[PORT_PATH_SIZE], nearest[PORT_PATH_SIZE], shown[PORT_PATH_SIZE], line[PORT_LINE_SIZE];
	char free_text[32], wants_text[32], missing_text[32], saves_text[32], saves_words[96], count_text[24];
	const uint64_t wants = (uint64_t)blocks * PORT_BLOCK_SIZE;
	uint64_t room = 0, saves_size;
	struct statvfs disk;
	unsigned long free_tenths, wanted_tenths;
	long saves; /* -1 where the folder cannot be read: then no number is told */
	int counted, trial;
	if (drive < 'a' || drive > 'z' || port_drive_folder(drive, folder, sizeof(folder)) != 0)
		return;
	port_shown(folder, shown, sizeof(shown));
	port_nearest_folder(folder, nearest, sizeof(nearest));
	counted = statvfs(nearest, &disk) == 0;
	if (counted)
		room = (uint64_t)disk.f_bavail * disk.f_frsize;
	saves = port_saves_count(folder, &saves_size);
	free_tenths = port_tenths_mb(room, 0);
	wanted_tenths = port_tenths_mb(wants, 1);
	port_small_size_shown(free_tenths, free_text, sizeof(free_text));
	port_small_size_shown(wanted_tenths, wants_text, sizeof(wants_text));
	port_small_size_shown(port_tenths_mb(saves_size, 0), saves_text, sizeof(saves_text));
	saves_words[0] = count_text[0] = 0;
	if (saves > 0)
	{
		snprintf(saves_words, sizeof(saves_words), " (the %ld profile%s and other saves in that folder take %s)", saves,
			saves == 1 ? "" : "s", saves_text);
		snprintf(count_text, sizeof(count_text), ": %ld", saves);
	}
	if (strcmp(nearest, folder) != 0)
		snprintf(line, sizeof(line), "the folder %s is not there, so the game can keep no profile and no saved game, and it has "
			"ended. Plug in the drive it is on, or bring its network back, and start the game again.", shown);
	else if (counted && room < wants)
	{
		/* the difference of the two as they are shown: the reader's own sum */
		port_small_size_shown(wanted_tenths - free_tenths, missing_text, sizeof(missing_text));
		snprintf(line, sizeof(line), "the disk of %s is full: the game wants %s for what it saves and %s are free there, so "
			"%s are missing. The console had a page of its own for making room; a PC has none, so the game has ended. Make "
			"room on that disk%s and start the game again, or take the page's other choice, which goes on without saving.", shown,
			wants_text, free_text, missing_text, saves_words);
	}
	else if (!blocks)
		snprintf(line, sizeof(line), "there are as many profiles and other saves in %s as the game can list%s. The console "
			"had a page of its own for deleting some; a PC has none, so the game has ended. Start it again and delete those you "
			"no longer need in its own menus, or take the oldest folders out of that one.", shown, count_text);
	else if ((trial = port_folder_trial(nearest, 0)) != 0)
		snprintf(line, sizeof(line), "the game cannot write in %s (%s), so it can keep no profile and no saved game, and it has "
			"ended. Give your account the right to write there, or move the game's folder to a place of your own.", shown,
			strerror(trial));
	else if (!counted)
		snprintf(line, sizeof(line), "the game could not save in %s and has ended. It could not check the free space. "
			"Check that the disk has at least %s free and start the game again.", shown, wants_text);
	else
		snprintf(line, sizeof(line), "the game could not save in %s, and has ended. There is room now (%s free) and it may "
			"write there: start it again.", shown, free_text);
	port_player_say_end(PREFIX, line);
}

/* ---- the folders' locks ---- */

/* These calls take and release a folder lock, get the process ID and
   identify a folder. See runtime.h for their contracts. On Windows,
   host_windows_folders.c handles locks and folder identity.
   host_windows.c supplies the process ID. */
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

unsigned long port_host_process_id(void)
{
	return (unsigned long)getpid();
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

/* the folders the program tries to lock while the game runs:
   the copies of the maps and the settings (z:, n:) and the saved games (u:).
   The app releases the locks at the end of a game. A process exit releases them too. */
static const char port_drives_own[] = {'z', 'n', 'u'};
#define PORT_DRIVES_OWN (int)sizeof(port_drives_own)
static struct
{
	intptr_t lock; /* -1: none */
	uint32_t number; /* Hash of the folder name. Use it if either folder's identity is unknown. */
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

/* Notes the lock that this program has on one of its folders, for port_drives_have. */
static void port_drives_record_lock(int i, const char *folder, intptr_t lock)
{
	port_drives_locks[i].number = port_folder_number(folder);
	port_drives_locks[i].identified = port_host_folder_identity(folder, port_drives_locks[i].identity) == 0;
	__atomic_store_n(&port_drives_locks[i].lock, lock, __ATOMIC_RELEASE);
}

/* takes the folders: 0, or the drive whose folder another program has after
   3 seconds of waiting in all (a copy that was closed a moment ago may still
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
		if (answer == 1)
			port_drives_record_lock(i, folder, lock);
	}
	return 0;
}

/* Once a disk is back, tries to lock the current folder of each drive that has a lock,
   since a lock goes with its disk. Where that fails the old lock is
   kept: it may still hold, if the folder's disk was never away. Else another copy of the game was faster, or the disk
   takes no lock. */
static void port_drives_lock_again(void)
{
	int i;
	for (i = 0; i < PORT_DRIVES_OWN; i++)
	{
		char folder[PORT_PATH_SIZE];
		const intptr_t before = port_drives_locks[i].lock;
		intptr_t lock;
		if (before == -1 || port_drive_folder(port_drives_own[i], folder, sizeof(folder)) != 0 ||
			port_host_folder_take(folder, &lock) != 1)
			continue;
		port_drives_record_lock(i, folder, lock);
		port_host_folder_let_go(before);
	}
}

/* Once a lost drive is back, try to lock the folders again. For d: report the return only
   if a warning went out and a menu read cleared the loss. For the other drives report
   it once per recorded loss. For t: the map watcher calls this, after it has read a pack's
   map. Ask port_player_log_back to reopen the runtime's own log. */
void port_drive_back(char drive)
{
	char folder[PORT_PATH_SIZE], line[PORT_LINE_SIZE], shown[PORT_PATH_SIZE];
	/* (the packs beside the maps folder lie on no drive's folder) */
	if (drive == 't' && __atomic_exchange_n(&port_losses[PORT_EXTERNAL_PACK], 0, __ATOMIC_RELAXED))
		port_host_player_note(PREFIX, "the folder of the map pack is there again, and the game goes on.");
	if (port_drive_folder(drive, folder, sizeof(folder)) != 0)
		return;
	port_drives_lock_again();
	/* The map watcher has read its map. The loss itself ends with a read of the menu (port_check_return). */
	if (drive == 'd')
	{
		if (__atomic_load_n(&port_losses[drive - 'a'], __ATOMIC_RELAXED) ||
			!__atomic_exchange_n(&port_data_away, 0, __ATOMIC_RELAXED))
			return;
	}
	/* should it go away once more, the player is to hear of it again. Of two calls that waited one tells of the return */
	else if (!__atomic_exchange_n(&port_losses[drive - 'a'], 0, __ATOMIC_RELAXED))
		return;
	port_player_log_back(); /* the runtime's log is in the root folder */
	port_shown(folder, shown, sizeof(shown));
	snprintf(line, sizeof(line), "%s is there again, and the game goes on.", shown);
	port_host_player_note(PREFIX, line);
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

/* ---- the start ---- */

/* Test whether the game can write to the z:, n: and u: folders and report failures.
   With make set, create missing folders first. Otherwise test the nearest
   existing parent of a missing folder. Check space for map copies only
   if no write or creation test fails. */
static void port_look_at_drives(int make)
{
	int i, faults = 0, e;
	for (i = 0; i < PORT_DRIVES_OWN; i++)
	{
		char folder[PORT_PATH_SIZE], nearest[PORT_PATH_SIZE];
		if (port_drive_folder(port_drives_own[i], folder, sizeof(folder)) != 0)
			continue;
		e = make ? port_drive_make(port_drives_own[i], folder) : 0;
		port_nearest_folder(folder, nearest, sizeof(nearest));
		if (!e)
			e = port_folder_trial(nearest, 0);
		if (!e)
			continue;
		port_say_fault(port_drives_own[i], e == ENOSPC ? PORT_KIND_FULL : e == EIO ? PORT_KIND_FAILS :
			e == ENOENT ? PORT_KIND_MISSING : PORT_KIND_FORBIDDEN, folder, NULL, e, PORT_DRIVE_WRITE);
		faults++;
	}
	if (!faults)
		port_look_at_room();
}

void port_drives_start(void)
{
	static int started;
	int saved = errno;
	char taken;
	if (__atomic_exchange_n(&started, 1, __ATOMIC_RELAXED))
		return;
#ifndef _WIN32
	port_player_keep(); /* try to move unread lines from memory to a file (player.c) */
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
	port_copies_start(); /* map_copies.c: after the attempt to lock the drive folders */
	port_look_at_drives(1);
	port_saves_start(); /* save_folders.c */
	port_settings_start(); /* settings_written.h: create or update the settings file if it has a path */
	errno = saved;
}

/* Check whether the drive folders are writable, have room for map copies
   and are in use by another copy of the game. Priority 205 runs this
   before the check of the map packs (206, map_packs.c) and the check of the
   player's files (210, port/link/data_folder.c), which ends the program. Create no folders because
   check-pc.exe starts the game in this mode and must leave nothing on
   the PC. */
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
	port_app_disc_close();
}
#endif
