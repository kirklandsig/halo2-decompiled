/* port/link/first_start_tests/stand_in_game.c: stands in for the game and the runtime in the tests of the first start. It is
   linked with the port's own code that looks for the player's copy. main prints what the game would read, a folder or an image.
   PORT_TEST_LIST=1 has it list every file there, with its length and its checksum (CRC-32).
   PORT_TEST_SETTINGS names settings, a | between two, and main prints the value of each. PORT_TEST_GIVEN_UP names in the same
   way the maps that the game gives up: as the program ends, or with PORT_TEST_RUNS while it runs. PORT_TEST_ENDS is explained
   at end_early. PORT_TEST_UNPLUGGED is another name for the copy: main moves it there before the game gives up a map, as if
   the copy's drive had been taken out. With PORT_TEST_RUNS too the copy gets its own name back, and the game gives the maps up
   twice more. main prints those that it is to try again. PORT_TEST_PASSES is how often the game gives its maps up.
   PORT_TEST_UNREAD, such as "2048 3", has a place in a file and a number: each read that begins there fails until the game
   has given its maps up so often. A third number is how many such reads fail at most. PORT_TEST_READ_FAILED=1: a read of
   the drive failed before, as the runtime knows it.

   On Linux, for writes of at least 1024 bytes, PORT_TEST_FULL and
   PORT_TEST_KILLED set the byte counts after which writes fail or the process dies. PORT_TEST_OPENED (a file) holds the
   first such write until the file is there, but goes on after two minutes. PORT_TEST_CLOSED gives a byte count and a file
   name separated by a space. Once the total exceeds that count, each such write waits for the process named in the file to
   end, and the program ends with status 99 if that takes more than two minutes.
   PORT_TEST_CANCEL_RENAME=1 makes a rename blocked by PORT_TEST_HELD signal the progress window and wait for it
   to close before returning failure.
   PORT_TEST_NO_FLUSH=1: the disk knows no call that flushes a file.
   PORT_TEST_MAP_SECONDS sets the seconds between clock readings while checking a map the game gave up.

   On both systems PORT_TEST_HELD, such as "5 a.map.part", has a number and a part of a name. The first renames of a file or
   a folder whose path has that part in it fail, up to that number, as if another program had it open. With a number alone
   the part is u.part.
   PORT_TEST_ROOM, such as "5000 the program", sets the free space in bytes of the folders whose path has that part in it. With
   a number alone it is every folder's. */
#ifdef _WIN32
#include "port/runtime/host_windows.h"
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#endif
#include "port/runtime/disc_files.h"
/* Whether a rename of this path has to fail now, by PORT_TEST_HELD. Counts each rename that it refuses. */
static int is_held(const char *path)
{
	static int refused;
	const char *held = getenv("PORT_TEST_HELD"), *name = held ? strchr(held, ' ') : NULL;
	if (!held || !strstr(path, name ? name + 1 : "u.part") || refused >= atoi(held))
		return 0;
	refused++;
	return 1;
}
/* whether PORT_TEST_ROOM sets the free space of this folder, and how much */
static int test_room(const char *path, long long *bytes)
{
	const char *room = getenv("PORT_TEST_ROOM"), *name = room ? strchr(room, ' ') : NULL;
	*bytes = room ? atoi(room) : 0;
	return room && (!name || strstr(path, name + 1));
}
#ifdef _WIN32
int __cdecl __real_port_host_statvfs(const char *path, struct statvfs *room);
int __cdecl __wrap_port_host_statvfs(const char *path, struct statvfs *room)
{
	const int status = __real_port_host_statvfs(path, room);
	long long bytes;
	if (test_room(path, &bytes))
		room->f_bavail = (uint64_t)bytes;
	return status;
}
int __cdecl __real_port_host_rename(const char *from, const char *to);
int __cdecl __wrap_port_host_rename(const char *from, const char *to)
{
	if (is_held(from))
	{
		errno = EACCES;
		return -1;
	}
	return __real_port_host_rename(from, to);
}
void port_make_folders(const char *folder);
void port_make_folders(const char *folder)
{ mkdir(folder, 0777); }
#else
/* Advance the checksum clock only after main starts. The initial folder check has its own time limit. */
static int map_seconds;
int __real_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	static time_t elapsed;
	if (!map_seconds || clock != CLOCK_MONOTONIC)
		return __real_clock_gettime(clock, now);
	now->tv_sec = elapsed;
	now->tv_nsec = 0;
	elapsed += map_seconds;
	return 0;
}
static int wait_for_end(const char *file);
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to)
{
	if (is_held(from))
	{
		if (getenv("PORT_TEST_CANCEL_RENAME"))
		{
			FILE *marker = fopen("bin/rename", "w");
			if (!marker || fclose(marker) != 0 || wait_for_end("bin/closed"))
				_exit(99);
		}
		errno = EBUSY;
		return -1;
	}
	return __real_rename(from, to);
}
int __real_fsync(int fd);
int __wrap_fsync(int fd)
{
	if (getenv("PORT_TEST_NO_FLUSH"))
	{
		errno = EINVAL;
		return -1;
	}
	return __real_fsync(fd);
}
enum { POLL_US = 10000, TWO_MINUTES_OF_POLLS = 120 * 1000000 / POLL_US };
/* Wait for the process whose ID is in the file to end.
   Return 0 when its process record cannot be opened or it is a zombie.
   A zombie has closed its pipes. Return 1 if the two-minute wait expires. */
static int wait_for_end(const char *file)
{
	int i;
	for (i = 0; i < TWO_MINUTES_OF_POLLS; i++)
	{
		char name[64], state = 0;
		int process, ended = 0;
		FILE *in = fopen(file, "r");
		if (in && fscanf(in, "%d", &process) == 1)
		{
			FILE *stat;
			snprintf(name, sizeof(name), "/proc/%d/stat", process);
			stat = fopen(name, "r");
			ended = !stat || (fscanf(stat, "%*d %*s %c", &state) == 1 && state == 'Z');
			if (stat)
				fclose(stat);
		}
		if (in)
			fclose(in);
		if (ended)
			return 0;
		usleep(POLL_US);
	}
	return 1;
}
/* Waits until FILE is there, for two minutes at most. */
static void wait_for_file(const char *file)
{
	int i;
	for (i = 0; i < TWO_MINUTES_OF_POLLS && access(file, F_OK) != 0; i++)
		usleep(POLL_US);
}
ssize_t __real_write(int fd, const void *bytes, size_t size);
ssize_t __wrap_write(int fd, const void *bytes, size_t size)
{
	static long long all;
	const char *full = getenv("PORT_TEST_FULL"), *closed = getenv("PORT_TEST_CLOSED"), *killed = getenv("PORT_TEST_KILLED"),
		*opened = getenv("PORT_TEST_OPENED");
	if (size >= 1024)
	{
		if (opened && !all)
			wait_for_file(opened);
		all += (long long)size;
		if (closed && all > atoll(closed) && wait_for_end(strchr(closed, ' ') + 1))
			_exit(99);
		if (killed && all > atoll(killed))
			raise(SIGKILL);
		if (full && all > atoll(full))
		{
			errno = ENOSPC;
			return -1;
		}
	}
	return __real_write(fd, bytes, size);
}
int __real_statvfs64(const char *path, struct statvfs64 *room);
int __wrap_statvfs64(const char *path, struct statvfs64 *room)
{
	int status = __real_statvfs64(path, room);
	long long bytes;
	if (test_room(path, &bytes))
	{
		room->f_bavail = bytes;
		room->f_frsize = 1;
	}
	return status;
}
int port_host_program_folder(char *folder, size_t size);
int port_host_program_folder(char *folder, size_t size)
{
	const ssize_t length = readlink("/proc/self/exe", folder, size - 1);
	if (length <= 0)
		return -1;
	folder[length] = 0;
	*strrchr(folder, '/') = 0;
	return 0;
}
#endif
/* every file of a folder on drive d:, by the calls of the port's own readers: its name from the drive's top, its length
   and its checksum (CRC-32) */
static void list_files(const char *drive, const char *inner)
{
	static unsigned char block[65536];
	char path[4096], name[1024];
	const char *entry;
	struct port_disc_folder *folder;
	snprintf(path, sizeof(path), "%s/%s", drive, inner);
	folder = port_disc_folder_open(path);
	while (folder && (entry = port_disc_folder_next(folder)) != NULL)
	{
		struct port_disc_status status;
		struct port_disc_file file;
		unsigned long sum = 0xffffffff;
		long long at = 0;
		long got, i;
		int bit;
		if (strcmp(entry, ".") == 0 || strcmp(entry, "..") == 0)
			continue;
		snprintf(name, sizeof(name), "%s%s%s", inner, *inner ? "/" : "", entry);
		snprintf(path, sizeof(path), "%s/%s", drive, name);
		if (port_disc_look(path, &status) == 0 && status.is_folder)
		{
			list_files(drive, name);
			continue;
		}
		if (port_disc_open(path, &file) != 0)
			continue;
		for (; (got = port_disc_read(&file, at, block, sizeof(block))) > 0; at += got)
			for (i = 0; i < got; i++)
				for (sum ^= block[i], bit = 0; bit < 8; bit++)
					sum = sum >> 1 ^ (sum & 1 ? 0xedb88320 : 0);
		port_disc_close(&file);
		printf("file %s %ld %08lx%s\n", name, (long)at, sum ^ 0xffffffff, at == status.size ? "" : ", and its status has another length");
	}
	if (folder)
		port_disc_folder_close(folder);
}
#include "port/runtime/host_player.h"
/* A line for the player. SAY| or END| in front tells the test which call it came by. A note's has no mark. */
static void write_line(const char *mark, const char *prefix, const char *text)
{ fprintf(stderr, "%s%s%s\n", mark, prefix, text); fflush(stderr); }
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text) { write_line("SAY|", prefix, text); }
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text) { write_line("", prefix, text); }
void port_player_say_end(const char *prefix, const char *text);
void port_player_say_end(const char *prefix, const char *text) { write_line("END|", prefix, text); }
int port_root_folder(char *folder, size_t size);
int port_root_folder(char *folder, size_t size)
{
	const char *root = getenv("HALO2_PORT_ROOT");
	if (root && *root)
		snprintf(folder, size, "%s", root);
	else
		snprintf(folder, size, "%s/halo2-port", getenv("LOCALAPPDATA"));
	return 0;
}
int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size)
{
	const char *folder = getenv("HALO2_PORT_DRIVE_D");
	char *at;
	snprintf(host_path, size, "%s/%s", folder ? folder : "none", console_path + sizeof("d:"));
	for (at = host_path + strlen(host_path); at > host_path && at[-1] != ':'; at--)
		if (at[-1] == '\\')
			at[-1] = '/';
	return 0;
}
/* Return the next word, or NULL when none remain. If a | follows the word, replace it with a zero and
   advance *rest past it. Set *rest to NULL on the last word. */
static char *next_word(char **rest)
{
	char *word = *rest, *end = word ? strchr(word, '|') : NULL;
	*rest = end ? end + 1 : NULL;
	if (end)
		*end = 0;
	return word;
}
void port_drive_back(char drive);
void port_drive_back(char drive) { fprintf(stderr, "drive %c is back\n", drive); }
int port_drive_lost(char drive, int e);
int port_drive_lost(char drive, int e) { return (void)drive, e == EIO; }
int port_drive_read_failed(char drive);
int port_drive_read_failed(char drive) { return (void)drive, getenv("PORT_TEST_READ_FAILED") != NULL; }
static int passes; /* how often the game has given its maps up */
/* A read that begins at the place PORT_TEST_UNREAD names fails, until the game has given its maps up often enough. */
long __real_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size);
long __wrap_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size);
long __wrap_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size)
{
	static int failed;
	const char *unread = getenv("PORT_TEST_UNREAD");
	char *until = NULL, *most = NULL;
	if (passes && unread && strtol(unread, &until, 10) == place && passes <= strtol(until, &most, 10) &&
		(!*most || failed < atoi(most)))
	{
		failed++;
		errno = EIO;
		return -1;
	}
	return __real_port_disc_read(file, place, bytes, size);
}
int port_link_map_given_up(const char *path, int ends);
/* The game gives up each map that PORT_TEST_GIVEN_UP names. */
static void give_maps_up(void)
{
	char *maps = getenv("PORT_TEST_GIVEN_UP"), *copy = maps ? strdup(maps) : NULL, *rest = copy, *name;
#ifndef _WIN32
	const char *seconds = getenv("PORT_TEST_MAP_SECONDS");
	map_seconds = seconds ? atoi(seconds) : 0;
#endif
	passes++;
	while ((name = next_word(&rest)) != NULL)
		if (port_link_map_given_up(name, !getenv("PORT_TEST_RUNS")))
			printf("to be tried again: %s\n", name);
	free(copy);
}
int main(void)
{
	const char *folder = getenv("HALO2_PORT_DRIVE_D"), *unplugged = getenv("PORT_TEST_UNPLUGGED");
	char *settings = getenv("PORT_TEST_SETTINGS"), *name;
	const int more_passes = getenv("PORT_TEST_PASSES") ? atoi(getenv("PORT_TEST_PASSES")) : 1;
	printf("main ran [%s]\n", folder ? folder : "");
	if (getenv("PORT_TEST_LIST"))
		list_files(folder, "");
	/* the settings the game was started with, by the names a test asks for */
	while ((name = next_word(&settings)) != NULL)
		printf("%s=%s\n", name, getenv(name) ? getenv(name) : "");
	/* the maps that the game gives up reading, with the copy's drive taken out before that if a test asks for it */
	if (unplugged && rename(folder, unplugged) != 0)
		return 1;
	do
		give_maps_up();
	while (passes < more_passes);
	if (unplugged && getenv("PORT_TEST_RUNS"))
	{
		if (rename(unplugged, folder) != 0)
			return 1;
		give_maps_up();
		give_maps_up();
	}
	return 0;
}
/* Simulate a message or an exit before first_start runs for player_folder_test.py.
   PORT_TEST_ENDS contains a status, a space and a message. Print the message.
   Exit with that status unless it is "-", in which case startup continues. */
static void __attribute__((constructor(120))) end_early(void)
{
	const char *ends = getenv("PORT_TEST_ENDS");
	if (!ends)
		return;
	fprintf(stderr, "%s\n", strchr(ends, ' ') + 1);
	fflush(stderr);
	if (strncmp(ends, "- ", 2) != 0)
		_exit((int)strtol(ends, NULL, 10));
}
