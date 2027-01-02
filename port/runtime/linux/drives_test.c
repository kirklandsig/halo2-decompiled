/* Drive warnings after a return, on 64-bit Linux. Give the game an empty
   saves folder and a one-byte menu. The clock can advance an hour at once.
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/drives_test.c -o build/drives_test && build/drives_test

   Cases outside this check                         Why a second warning can be missed
   Lose, read on the same open handle, lose again  No name lookup reaches drives.c between the losses.
   Lose a pack or t:, reconnect it, lose it again  Only the map watcher confirms a return, for a map the game gave up.
   Lose d:, read another file, lose d: again       If the menu stays unreadable, the probe cannot confirm recovery. */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>

static long seconds;
static int gone, silent, warnings, notes, copies_away;

/* A visible folder can outlive the disk. Its writes then fail at flush. */
static int flush(int file)
{
	if (!silent)
		return 0;
	errno = EIO;
	return -1;
}

/* Advance only when the test asks. */
static int test_time(clockid_t clock, struct timespec *time)
{
	*time = (struct timespec){seconds, 0};
	return 0;
}

#define clock_gettime test_time
#define fsync flush
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#include "../errors.c"
#include "../paths.c"
#include <sys/statvfs.h>
static int unknown_space;
#define statvfs(path, disk) (unknown_space ? (errno = EIO, -1) : statvfs(path, disk))
#include "../drives.c"
#undef statvfs
#define nanosleep(delay, left) ((void)0)
#include "../lost_files.c"
#include "../../window/window_test_search.h"

/* Use the real path code. Stand in for folder lookups, and let a
   file open even when its reads will fail. */
const struct port_map_copy port_map_copies[PORT_MAP_COPIES];
int port_disc_in_image(const char *path) { return 0; }
int port_disc_look(const char *path, struct port_disc_status *status)
{
	int missing = gone || ((copies_away & 1) && !strcmp(path, "./z")) ||
		((copies_away & 2) && !strcmp(path, "./n"));
	status->is_folder = !missing;
	return missing ? -1 : 0;
}
int port_disc_open(const char *path, struct port_disc_file *file)
{
	file->descriptor = open(path, O_RDONLY);
	return file->descriptor < 0 ? -1 : 0;
}
long port_disc_read(const struct port_disc_file *file, long long at, void *bytes, size_t size)
{
	return silent ? -1 : pread(file->descriptor, bytes, size, at);
}
void port_disc_close(struct port_disc_file *file) { close(file->descriptor); }
void port_host_player_say(const char *prefix, const char *text) { warnings++; }
void port_host_player_note(const char *prefix, const char *text) { notes++; }
void port_player_log_back(void) {}

/* The trial folder has no saves to count. */
long port_saves_count(const char *folder, uint64_t *bytes)
{
	*bytes = 0;
	return 0;
}

/* A successful trial write says nothing about the free space. */
void port_player_say_end(const char *prefix, const char *text)
{
	assert(unknown_space && strstr(text, "could not check") && !strstr(text, "There is room"));
	unknown_space = 0;
}

static char drive;

/* Start each path beyond any previous warning interval. */
static void reset(void)
{
	seconds += 3600;
	memset(port_losses, 0, sizeof(port_losses));
	port_said = gone = silent = 0;
	if (drive == 'd')
		port_drive_back(drive);
	warnings = notes = 0;
}

/* A call that fails while the disk is absent, or while it still has names. */
static void fault(int error)
{
	gone = error == ENOENT;
	silent = 1;
	errno = EBUSY;
	port_drive_fault(drive, error, drive == 'd' ? PORT_DRIVE_READ : PORT_DRIVE_WRITE);
	assert(errno == EBUSY);
}

/* The game looks for a file again. A successful lookup alone proves
   nothing. The map watcher can see d: before a read goes through. */
static void lookup(int works)
{
	char path[] = "d:", folder[1024];
	path[0] = drive;
	gone = 0;
	silent = !works;
	port_set_error(17);
	errno = EBUSY;
	assert(!port_host_path(path, folder, sizeof(folder)));
	assert(errno == EBUSY && port_GetLastError() == 17);
	if (works && (drive == 'n' || drive == 'z'))
	{
		assert(port_drive_answers(drive));
		port_drive_back(drive);
	}
}

/* A reason stays quiet until a working disk intervenes. Time alone
   never suffices. A full disk keeps the old once-per-group rule. */
enum step { lose, fail, full, listed, working, hour, watcher };
static const char *replay(struct path path, unsigned *key)
{
	unsigned said = 0, recent = 0;
	int waiting = drive == 'z' || drive == 'n', due = 0;
	reset();
	for (int i = 0; i < path.length; i++)
	{
		int before = warnings, returns = notes, tell = 0;
		int step = path.steps[i];
		if (step <= full)
		{
			unsigned bit = 1u << step;
			tell = !((said | recent) & bit);
			said |= bit;
			if (tell && !waiting && step != full)
				recent |= bit;
			if (tell && drive != 'u' && step != full)
				due = 1;
			fault(step == lose ? ENOENT : step == fail ? EIO : ENOSPC);
		}
		else if (step == hour)
		{
			seconds += 3600;
			recent = 0;
		}
		else
		{
			if (step == watcher)
				port_drive_back(drive);
			else
				lookup(step == working);
			if (step == working)
				said &= 1u << full;
			if ((waiting && step == working) || (step == watcher && !(said & ((1u << lose) | (1u << fail)))))
			{
				returns += due;
				due = 0;
			}
		}
		if (warnings != before + tell)
			return tell ? "missing warning" : "extra warning";
		if (notes != returns)
			return "wrong return message";
	}
	/* Keep a stale warning distinct even if the model expects a clean drive. */
	unsigned actual = (port_said | port_losses[drive - 'a']) >> (port_group_of(drive) * PORT_KINDS);
	*key = said | (recent << 3) | (due << 5) | (actual << 6);
	return NULL;
}

/* Two losses an hour apart. On u: and d: add ten brief interruptions in three seconds. */
static void twice(void)
{
	reset();
	fault(ENOENT);
	assert(warnings == 1);
	lookup(1);
	if (drive == 'd')
		port_drive_back(drive);
	seconds += 3600;
	fault(ENOENT);
	assert(warnings == 2);
	if (drive == 'u' || drive == 'd')
	{
		for (int i = 1; i <= 10; i++)
		{
			lookup(1);
			if (drive == 'd')
				port_drive_back(drive);
			seconds += i % 3 == 0;
			fault(ENOENT);
		}
		assert(warnings == 2 && notes == (drive == 'd' ? 2 : 0));
		lookup(1);
		seconds += 3600;
		fault(ENOENT);
		assert(warnings == 3);
	}
}

/* The map watcher asks whether reads of a drive have failed in this run. A file that is not there is no such failure, nor
   is a failed write. It tells of a pack's return once, and a second loss has its line again. */
static void failed_reads(void)
{
	assert(!port_drive_make('d', "./d") && !port_drive_make('u', "./u"));
	gone = silent = 0;
	port_drive_fault('d', ENOENT, PORT_DRIVE_READ);
	port_drive_fault('u', EIO, PORT_DRIVE_WRITE);
	assert(!port_drive_read_failed('d') && !port_drive_read_failed('u'));
	port_drive_fault('d', EIO, PORT_DRIVE_READ);
	assert(port_drive_read_failed('d') && !port_drive_read_failed('u') && !port_drive_read_failed('t'));
	gone = 1;
	warnings = notes = 0;
	port_pack_file_fault("elsewhere/pack/a.map", ENOENT);
	assert(port_drive_read_failed('t') && warnings == 1);
	gone = 0;
	port_drive_back('t');
	port_drive_back('t');
	assert(notes == 1);
	seconds += 3600;
	gone = 1;
	port_pack_file_fault("elsewhere/pack/a.map", ENOENT);
	assert(warnings == 2);
	gone = 0;
}

/* A test write from the save retry code can also establish recovery.
   The saves and the game files can be on different disks. */
static void separate_disks(void)
{
	drive = 'd';
	reset();
	fault(ENOENT);
	drive = 'u';
	fault(ENOENT);
	gone = silent = 0;
	assert(port_drive_answers('u'));
	seconds += 3600;
	fault(ENOENT);
	assert(warnings == 3);
	drive = 'd';
	fault(ENOENT);
	assert(warnings == 3);
}

/* Both disks go. The first must have its own return message before
   the other answers, and a fresh warning on its next loss. */
static void copies_return(void)
{
	struct port_disk_wait wait = {0};
	reset();
	copies_away = 3;
	assert(port_host_disc_wait(&wait, EIO) == PORT_DISK_WAITS && warnings == 1);
	copies_away = 2;
	assert(port_host_disc_wait(&wait, EIO) == PORT_DISK_WAITS && notes == 1 && warnings == 2);
	copies_away = 0;
	assert(port_host_disc_wait(&wait, EIO) == PORT_DISK_BACK && notes == 2);
	copies_away = 1;
	assert(port_host_disc_wait(&wait, EIO) == PORT_DISK_WAITS && warnings == 3);
	copies_away = 0;
	assert(port_host_disc_wait(&wait, EIO) == PORT_DISK_BACK && notes == 3);
}

/* A pack can be on another disk than d:, and t: on another than u:.
   A successful probe or a message from the watcher belongs to one drive. */
static const char *mixed(struct path path, unsigned *key)
{
	unsigned said = 0, recent = 0;
	int due = 0, reports = 0, returns = 0;
	reset();
	for (int i = 0; i < path.length; i++)
	{
		int step = path.steps[i];
		if (step < 2)
		{
			unsigned bit = 1u << step;
			if (!((said | recent) & bit))
			{
				reports++;
				due |= !step && drive == 'd';
				recent |= bit;
			}
			said |= bit;
			if (!step)
				fault(ENOENT);
			else
			{
				gone = 1;
				if (drive == 'd')
					port_pack_file_fault("packs/map", ENOENT);
				else
					port_drive_fault('t', ENOENT, PORT_DRIVE_READ);
			}
		}
		else if (step == 2)
		{
			lookup(1);
			said &= ~1u;
		}
		else if (step == 3)
		{
			seconds += 3600;
			recent = 0;
		}
		else
		{
			port_drive_back('d');
			if (due && !(said & 1))
			{
				returns++;
				due = 0;
			}
		}
		if ((said & 2) && !port_losses[drive == 'd' ? PORT_EXTERNAL_PACK : 't' - 'a'])
			return "cleared the other drive's warning";
		if (warnings != reports)
			return "wrong warning count";
		if (notes != returns)
			return "wrong return message";
	}
	*key = said | (recent << 2) | (due << 4);
	return NULL;
}

/* Give each drive the same loss and return, including a cached name. */
int main(void)
{
	const char *steps[] = {"lose", "fail", "full", "listed", "working", "hour", "watcher"};
	char root[] = "build/drives-XXXXXX";
	assert(!clearenv() && mkdtemp(root) && !chdir(root));
	assert(!setenv("HALO2_PORT_ROOT", ".", 1));
	assert(!mkdir("d", 0700) && !mkdir("d/Maps", 0700));
	FILE *menu = fopen("d/Maps/MainMenu.map", "w");
	assert(menu && fputc('x', menu) == 'x' && !fclose(menu));
	int failed = 0;
	failed_reads();
	for (const char *p = "udzn"; *p; p++)
	{
		drive = *p;
		reset();
		char folder[] = "./u";
		folder[2] = drive;
		assert(!port_drive_make(drive, folder));
		printf("%c: ", drive);
		if (search(steps, drive == 'd' ? watcher + 1 : watcher, 10, replay))
			failed = 1;
		else
			twice();
	}
	unknown_space = 1;
	port_drives_want_room('u', 1);
	assert(!unknown_space);
	copies_return();
	gone = silent = 0;
	const int errors[] = {EIO, ENXIO, ENODEV, ESTALE, ETIMEDOUT, EHOSTDOWN, EHOSTUNREACH, ENETDOWN, ENETUNREACH,
		ENOTCONN, ECONNABORTED, ECONNRESET};
	for (int i = 0; i < sizeof(errors) / sizeof(errors[0]); i++)
		assert(port_drive_lost('u', errors[i]));
	assert(!port_drive_lost('u', ENOENT) && !port_drive_lost('u', ENOSPC));
	gone = 1;
	assert(port_drive_lost('u', ENOENT));
	gone = 0;
	assert(!port_drive_make('t', "./t"));
	for (const char *p = "du"; *p; p++)
	{
		drive = *p;
		const char *steps[] = {"lose", drive == 'd' ? "lose pack" : "lose t:", "working", "hour", "watcher"};
		printf("%c: with another disk: ", drive);
		failed |= search(steps, drive == 'd' ? 5 : 4, 8, mixed);
	}
	assert(!rmdir("t"));
	if (!failed)
		separate_disks();
	assert(!unlink("d/Maps/MainMenu.map") && !rmdir("d/Maps") && !rmdir("d"));
	assert(!rmdir("u") && !rmdir("z") && !rmdir("n"));
	assert(!chdir("../..") && !rmdir(root));
	return failed;
}
