/* port/link/first_start_tests/stand_in_game.c: the runtime and the game stood in for, for the program that looks for the
   player's copy. main prints what the game would read, a folder or an image, and any settings the test asks for.
   PORT_TEST_LIST=1 has it list every file there, with its length and its checksum (CRC-32).

   On Linux, PORT_TEST_ROOM sets the free space in bytes. For writes of at least 1024 bytes, PORT_TEST_FULL and
   PORT_TEST_KILLED set the byte counts after which writes fail or the process dies. PORT_TEST_OPENED (a file) holds the
   first such write until the file is there, but goes on after two minutes. PORT_TEST_CLOSED gives a byte count and a file
   name separated by a space. Once the total exceeds that count, each such write waits for the process named in the file to
   end, and the program ends with status 99 if that takes more than two minutes.
   On Windows, PORT_TEST_HELD makes the first N attempts to rename u.part fail with EACCES. */
#ifdef _WIN32
#include "port/runtime/host_windows.h"
int __cdecl __real_port_host_rename(const char *from, const char *to);
int __cdecl __wrap_port_host_rename(const char *from, const char *to)
{
	static int refused;
	const char *held = getenv("PORT_TEST_HELD");
	if (held && strstr(from, "u.part") && refused < atoi(held))
	{
		refused++;
		errno = EACCES;
		return -1;
	}
	return __real_port_host_rename(from, to);
}
void port_make_folders(const char *folder);
void port_make_folders(const char *folder)
{ mkdir(folder, 0777); }
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>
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
/* until FILE is there, for two minutes at most */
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
	if (getenv("PORT_TEST_ROOM"))
		room->f_bavail = atoll(getenv("PORT_TEST_ROOM")) / room->f_frsize;
	return status;
}
#endif
#include "port/runtime/disc_files.h"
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
/* Returns the next word of a list with a | between two, or NULL behind the last. It ends the word there and moves *rest behind
   the |, or makes it NULL behind the last word. */
static char *next_word(char **rest)
{
	char *word = *rest, *end = word ? strchr(word, '|') : NULL;
	*rest = end ? end + 1 : NULL;
	if (end)
		*end = 0;
	return word;
}
void port_link_map_given_up(const char *path, int ends);
int main(void)
{
	const char *folder = getenv("HALO2_PORT_DRIVE_D");
	char *settings = getenv("PORT_TEST_SETTINGS"), *maps = getenv("PORT_TEST_GIVEN_UP"), *name;
	printf("main ran [%s]\n", folder ? folder : "");
	if (getenv("PORT_TEST_LIST"))
		list_files(folder, "");
	/* the settings the game was started with, by the names a test asks for */
	while ((name = next_word(&settings)) != NULL)
		printf("%s=%s\n", name, getenv(name) ? getenv(name) : "");
	/* the maps that the game gives up reading */
	while ((name = next_word(&maps)) != NULL)
		port_link_map_given_up(name, !getenv("PORT_TEST_RUNS"));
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
