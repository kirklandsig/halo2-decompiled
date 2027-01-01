/* Check that a checkpoint still holds the bytes written before its disk
   went away. Search retries, waits and cancellation without sleeping.
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/lost_test.c -o build/lost_test && build/lost_test */
#define _GNU_SOURCE
#include <assert.h>
#include <time.h>
#define nanosleep(delay, left) ((void)0)
#include "../lost_files.c"
#include "../../window/window_test_search.h"

/* The checkpoint disk and the other copies can go away independently. */
static int away, z_away, warned, bad_return;
int port_drive_lost(char drive, int e) { return e == EIO || (drive == 'n' && away) || (drive == 'z' && z_away); }
int port_drive_answers(char drive) { return 1; }
void port_drive_back(char drive)
{
	int bit = drive == 'z' ? 2 : 1;
	bad_return |= !(warned & bit) || port_drive_lost(drive, 0);
	warned &= ~bit;
}
void port_drive_fault(char drive, int e, enum port_drive_use use)
{
	if (drive == 'n' || drive == 'z')
		warned |= drive == 'z' ? 2 : 1;
}

/* Wait for both disks in either order. Each warning needs its own return,
   even when the window stays paused for the other disk. */
static const char *two_disks(struct path path, unsigned *key)
{
	struct port_disk_wait wait = {0};
	away = z_away = warned = bad_return = 0;
	for (int i = 0; i < path.length; i++)
	{
		switch (path.steps[i])
		{
		case 0: away = !away; break;
		case 1: z_away = !z_away; break;
		case 2:
		{
			int waiting = away || z_away;
			if (port_host_disc_wait(&wait, EIO) != (waiting ? PORT_DISK_WAITS : PORT_DISK_BACK) ||
				port_host_disk_away() != waiting)
				return "wrong wait";
			if (bad_return || (warned & ~(away + 2 * z_away)))
				return "wrong drive reported back";
			if (!waiting)
				wait.tries = 0; /* The next read is a new call. */
			break;
		}
		}
	}
	*key = away + 2 * z_away + 4 * warned;
	port_host_disc_wait_left(&wait);
	away = z_away = 0;
	return port_host_disk_away() ? "wait left at end" : NULL;
}

/* The first two immediate retries cost a turn each. Waiting for a disk
   costs none. Leaving a wait must release the window even on cancellation. */
enum step { lose, restore, read_again, cancel };
static const char *replay(struct path path, unsigned *key)
{
	struct port_disk_wait wait = {0};
	int waiting = 0, retries = 0;
	away = 0;
	for (int i = 0; i < path.length; i++)
	{
		switch (path.steps[i])
		{
		case lose: away = 1; break;
		case restore: away = 0; break;
		case cancel:
			port_host_disc_wait_left(&wait);
			if (wait.away_drive)
				return "still waiting after cancel";
			wait = (struct port_disk_wait){0};
			waiting = retries = 0;
			break;
		case read_again:
		{
			enum port_disk_answer want = retries == 2 ? PORT_DISK_FAILS : away ? PORT_DISK_WAITS : PORT_DISK_BACK;
			if (want == PORT_DISK_BACK && !waiting)
				retries++;
			waiting = want == PORT_DISK_WAITS;
			errno = ENOSPC;
			if (port_host_disc_wait(&wait, EIO) != want || errno != ENOSPC)
				return "wrong retry or lost error";
			break;
		}
		}
		if (port_host_disk_away() != waiting)
			return "window and reader disagree";
	}
	*key = away + 2 * waiting + 4 * retries;
	port_host_disc_wait_left(&wait);
	return port_host_disk_away() ? "wait left at end" : NULL;
}

/* Write either word, tear the first, change it behind the game's
   back or lose the tail. Only the consecutive prefix since the last
   start counts. Each bit of intact stands for one unchanged word. */
static int disk;
enum edit { first, second, partial, damage, shorten };
static const char *writes(struct path path, unsigned *key)
{
	struct port_file file = {.descriptor = disk, .lasting_path = "checkpoint"};
	int intact = 0, words = 0;
	assert(!ftruncate(disk, 0));
	for (int i = 0; i < path.length; i++)
	{
		int step = path.steps[i];
		if (step == shorten)
		{
			assert(!ftruncate(disk, 8));
			intact &= 1;
		}
		else if (step == damage)
		{
			assert(pwrite(disk, "x", 1, 0) == 1);
			intact &= 2;
		}
		else
		{
			uint64_t word = step + 1;
			int size = step == partial ? 1 : 8;
			int at = step == second ? 8 : 0;
			assert(lseek(disk, at, SEEK_SET) == at && write(disk, &word, size) == size);
			port_file_wrote(&file, &word, size);
			if (step == partial)
				intact &= 2;
			else
				intact |= 1 << step;
			words = step == first ? 1 : step == second && words == 1 ? 2 : -1;
		}
	}
	*key = 4 * (words + 1) + intact;
	int whole = words == 0 || (words == 1 && (intact & 1)) || (words == 2 && intact == 3);
	return port_file_is_whole(&file, disk) == whole ? NULL : "wrong checkpoint accepted or refused";
}

/* A doubtful checkpoint must be rewritten from the beginning.
   A lost flush blocks even reads until the disk is found again. */
static void checkpoint(void)
{
	struct port_file file = {.descriptor = disk, .lasting_path = "checkpoint", .drive = 'n', .in_doubt = 1};
	assert(lseek(disk, 8, SEEK_SET) == 8 && !port_file_usable(&file, PORT_DRIVE_WRITE) && errno == EBADF);
	assert(lseek(disk, 0, SEEK_SET) == 0 && !port_file_usable(&file, PORT_DRIVE_READ));
	assert(port_file_usable(&file, PORT_DRIVE_WRITE));
	port_file_flush_failed(&file, EIO);
	assert(!port_file_usable(&file, PORT_DRIVE_READ) && errno == EIO);
}

int main(void)
{
	static const char *const names[] = {"lose", "restore", "retry", "cancel"};
	static const char *const edits[] = {"first", "second", "partial", "damage", "shorten"};
	char path[] = "build/lost-XXXXXX";
	disk = mkstemp(path);
	assert(disk >= 0 && !unlink(path));
	checkpoint();
	int failed = search(edits, 5, 6, writes);
	close(disk);
	failed |= search(names, 4, 7, replay);
	const char *const disks[] = {"toggle n", "toggle z", "read"};
	return failed | search(disks, 3, 12, two_disks);
}
