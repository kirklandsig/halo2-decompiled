/* port/link/disc_copy.c: looks whether an image of the player's own disc has
   all that the game wants, whole, and copies the game's files out of it.

   The list of the files comes from port/runtime/disc_image.c. This file asks
   and says nothing itself: first_start.c does that, and on a phone the app.

   port_disc_image_check comes before the first use of an image. For the image
   of last time first_start.c only compares its length and the sum of its lists
   of files. port_disc_image_check checks
   that every listed file fits in the image. It requires the executable, the
   font table, the menu map, both shared maps and at least one more map. Each
   map must have a header this program accepts. Its length must match the
   directory entry, and its last 4096 bytes must not all be zero.
   port_disc_image_copy checks each map against the checksum in its header
   too, as the game does when it copies a map to its cache.
   One program at a time copies into a folder: a second start of the game
   would write into the file that the first is writing. (On Windows nothing is
   locked here: a second start from the same folder ends, since it cannot open
   log.txt. See log_take in port/runtime/launch_windows.c.)
   At every start, data_folder.c checks the map headers, the fonts and the
   executable again. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#endif

#include "data_looks.h"
#include "disc_copy.h"
#include "map_file.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define GB(bytes) ((double)(bytes) / 1e9)
#define MAP_SUFFIX ".map"

/* An image lists paths, so check for a leading dot on the last component. */
static int is_map(const char *name)
{
	const size_t length = strlen(name), suffix = sizeof(MAP_SUFFIX) - 1;
	const char *last = strrchr(name, '/');
	return length > suffix && strcasecmp(name + length - suffix, MAP_SUFFIX) == 0 && (last ? last[1] : name[0]) != '.';
}

/* ---- whether all of it is there ---- */

/* up to size bytes at a place of a file in the image, as port_disc_read_at answers */
static long read_image(const struct port_disc_image *image, const struct port_disc_image_file *file, unsigned long place,
	void *bytes, size_t size)
{
	return port_disc_read_at(image->descriptor, port_disc_image_place(image, file) + place, bytes, size);
}

/* a map file in the image, by its header and its end: 0, or -1 and why */
static int check_map(const struct port_disc_image *image, const struct port_disc_image_file *file, char *why, size_t size)
{
	unsigned char header[PORT_MAP_HEADER], end[PORT_MAP_END];
	char build[PORT_MAP_BUILD];
	unsigned long length = 0, wanted = file->size < sizeof(end) ? file->size : sizeof(end), i;
	enum port_map_kind kind;
	if (file->size < sizeof(header))
		snprintf(why, size, "%s has an incomplete map header. " PORT_DISC_MAKE_AGAIN " (File size %lu bytes, header %d.)",
			file->name, (unsigned long)file->size, PORT_MAP_HEADER);
	else if (read_image(image, file, 0, header, sizeof(header)) != (long)sizeof(header))
		snprintf(why, size, "the header of %s cannot be read. " PORT_DISC_MAKE_AGAIN, file->name);
	else if ((kind = port_map_file_kind(header, &length, build)) == PORT_MAP_OF_OTHER_BUILD)
		snprintf(why, size, "%s needs another build of the game. Choose a compatible Xbox disc image "
			"(map build %s, supported build %s).", file->name, build, port_map_game_build);
	else if (kind != PORT_MAP_LOADS)
		snprintf(why, size, "%s has an invalid map header. " PORT_DISC_MAKE_AGAIN, file->name);
	/* The copy and its checksum cover the full directory entry, while data_maps.c only checks through the declared end. */
	else if (length != file->size)
		snprintf(why, size, "the size of %s disagrees with its map header. " PORT_DISC_MAKE_AGAIN
			" (Directory %lu bytes, header %lu.)", file->name, (unsigned long)file->size, length);
	else if (read_image(image, file, file->size - wanted, end, wanted) != (long)wanted)
		snprintf(why, size, "the end of %s cannot be read. " PORT_DISC_MAKE_AGAIN, file->name);
	else
	{
		for (i = 0; i < wanted; i++)
			if (end[i])
				return 0;
		snprintf(why, size, "%s ends in empty data. " PORT_DISC_MAKE_AGAIN " (Last %lu bytes are zero.)", file->name, wanted);
	}
	return -1;
}

int port_disc_image_check(const struct port_disc_image *image, char *why, size_t size)
{
	static const char *const needed[] = {"default.xbe", "maps/mainmenu.map", "maps/shared.map",
		"maps/single_player_shared.map", "maps/fonts/font_table.txt"};
	long long reach = 0;
	size_t i, maps = 0;
	for (i = 0; i < image->count; i++)
	{
		long long last = port_disc_image_place(image, &image->files[i]) + (long long)image->files[i].size;
		if (last > reach)
			reach = last;
		maps += is_map(image->files[i].name);
	}
	for (i = 0; i < sizeof(needed) / sizeof(needed[0]); i++)
		if (!port_disc_image_find(image, needed[i]))
		{
			snprintf(why, size, "the image is missing %s. Choose a complete Halo 2 Xbox disc image.", needed[i]);
			return -1;
		}
	if (maps <= PORT_DATA_NEEDED)
	{
		snprintf(why, size, "the image has no level maps. Choose a complete Halo 2 Xbox disc image.");
		return -1;
	}
	if (reach > image->length)
	{
		snprintf(why, size, "it is cut short. " PORT_DISC_MAKE_AGAIN " (Image size %lld bytes, need at least %lld.)",
			image->length, reach);
		return -1;
	}
	for (i = 0; i < image->count; i++)
		if (is_map(image->files[i].name) && check_map(image, &image->files[i], why, size) != 0)
			return -1;
	return 0;
}

/* ---- the copy ---- */

/* one copy of an image's files into a folder */
struct copy
{
	const struct port_disc_image *image;
	const char *folder;
	char *path, *part; /* the final and temporary paths */
	size_t path_size;  /* bytes in each path buffer */
	unsigned char *block, *other; /* PORT_MAP_BLOCK bytes each */
	port_disc_said said;
	void *user;
	long long done; /* the bytes of the files that are there */
	char *why;      /* what went wrong */
	size_t why_size;
};

/* what a step of a copy answers */
enum
{
	COPY_FAILED = -1, /* and why says so */
	COPY_GOES_ON = 0,
	COPY_ENDED = 1 /* said ended it */
};

/* Adds bytes to the completed count and reports progress if the caller
   supplies a callback. Returns COPY_ENDED if the callback asks to stop,
   otherwise COPY_GOES_ON. */
static int say_done(struct copy *copy, unsigned long bytes)
{
	copy->done += bytes;
	return copy->said && copy->said(copy->user, copy->done, copy->image->bytes) ? COPY_ENDED : COPY_GOES_ON;
}

/* a write that failed: why, by errno */
static int say_unwritten(const struct copy *copy)
{
	if (errno == ENOSPC)
		snprintf(copy->why, copy->why_size, "The disk of %s is full. Make room on it and start again: what was copied stays.",
			copy->folder);
	else
		snprintf(copy->why, copy->why_size, "%s cannot be written to: %s. Plug its disk in again if it was taken out, and start "
			"again: what was copied stays.", copy->folder, strerror(errno));
	return COPY_FAILED;
}

/* whether a file of the folder is this one, whole: a map by its header and
   its contents' checksum, any other byte by byte */
static int is_there(const struct copy *copy, const struct port_disc_image_file *file)
{
	const int map = is_map(file->name);
	unsigned long done = 0, all = map ? PORT_MAP_HEADER : file->size;
	unsigned char *block = copy->block, *other = copy->other;
	struct stat status;
	int same = 1, fd;
	if (stat(copy->path, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size != (long long)file->size)
		return 0;
	fd = open(copy->path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return 0;
	while (same && done < all)
	{
		const size_t part = all - done < PORT_MAP_BLOCK ? all - done : PORT_MAP_BLOCK;
		same = port_disc_read_at(fd, done, block, part) == (long)part &&
			read_image(copy->image, file, done, other, part) == (long)part && memcmp(block, other, part) == 0;
		done += (unsigned long)part;
	}
	close(fd);
	return same && (!map || port_map_file_agrees(copy->path, 0, NULL) == 1);
}

static int make_folder(const char *path)
{
	struct stat status;
	return mkdir(path, 0777) == 0 || (stat(path, &status) == 0 && S_ISDIR(status.st_mode)) ? 0 : -1;
}

#ifdef _WIN32
static int folder_separator(const char *at) { return (*at == '/' || *at == '\\') && at[-1] != ':'; }
#else
static int folder_separator(const char *at) { return *at == '/'; }
#endif

int port_disc_folders(char *path)
{
	char *at;
	for (at = path + 1; *at; at++)
		if (folder_separator(at))
		{
			char was = *at;
			*at = 0;
			make_folder(path);
			*at = was;
		}
	return make_folder(path);
}

/* Writes all size bytes and returns 0 on success.
   Returns -1 with errno set on failure. A write that returns zero
   counts as a full disk. */
static int write_all(int fd, const unsigned char *bytes, size_t size)
{
	size_t used = 0;
	while (used < size)
	{
		long put = (long)write(fd, bytes + used, size - used);
		if (put < 0 && errno == EINTR)
			continue;
		if (put == 0)
			errno = ENOSPC;
		if (put <= 0)
			return -1;
		used += (size_t)put;
	}
	return 0;
}

/* a file's bytes; a map's are held to the checksum in its header on the way */
static int copy_bytes(struct copy *copy, const struct port_disc_image_file *file, int fd)
{
	unsigned long at = 0, sum = 0, wanted = 0;
	int map = is_map(file->name), answer;
	while (at < file->size)
	{
		/* Read the map header separately. The checksum starts with the first block after it. */
		size_t most = map && at == 0 ? PORT_MAP_HEADER : PORT_MAP_BLOCK;
		if (most > file->size - at)
			most = file->size - at;
		if (read_image(copy->image, file, at, copy->block, most) != (long)most)
		{
			snprintf(copy->why, copy->why_size, "Cannot read %s from the disc image. " PORT_DISC_MAKE_AGAIN, file->name);
			return COPY_FAILED;
		}
		if (map && at == 0)
			wanted = port_map_word(copy->block + PORT_MAP_CHECKSUM);
		else if (map)
			sum = port_map_checksum(sum, copy->block, most);
		if (write_all(fd, copy->block, most) != 0)
			return say_unwritten(copy);
		at += (unsigned long)most;
		answer = say_done(copy, (unsigned long)most);
		if (answer != COPY_GOES_ON)
			return answer;
	}
	if (sum == wanted)
		return COPY_GOES_ON;
	snprintf(copy->why, copy->why_size, "%s does not match its checksum. The disc image may be damaged. " PORT_DISC_MAKE_AGAIN,
		file->name);
	return COPY_FAILED;
}

int port_disc_flushed(int file)
{
	return fsync(file) == 0 || errno == EINVAL || errno == EBADF;
}

/* Gives a whole file its name. A virus scanner or a sync program can open a new file and block its rename on Windows.
   This loop waits up to about 20 seconds in all between attempts. Each Windows rename can also retry and wait.
   Before this loop retries, it calls the callback, if given, with no new bytes
   to ask whether the copy is to stop. */
static int name_whole_file(struct copy *copy)
{
	enum { DELAY_NS = 100000000, TRIES = 200 };
	const struct timespec moment = {0, DELAY_NS};
	int tries;
	for (tries = 1; rename(copy->part, copy->path) != 0; tries++)
	{
		if ((errno != EACCES && errno != EBUSY) || tries == TRIES)
			return say_unwritten(copy);
		if (say_done(copy, 0) != COPY_GOES_ON)
			return COPY_ENDED;
		nanosleep(&moment, NULL);
	}
	return COPY_GOES_ON;
}

/* Copies one file and asks the disk to store its bytes before giving it its
   final name. The copy accepts EINVAL or EBADF from fsync. In that case
   a power failure can leave an incomplete file. */
static int copy_file(struct copy *copy, const struct port_disc_image_file *file)
{
	int answer, fd = open(copy->part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (fd < 0)
		return say_unwritten(copy);
	answer = copy_bytes(copy, file, fd);
	if (answer == COPY_GOES_ON && !port_disc_flushed(fd))
		answer = say_unwritten(copy);
	if (close(fd) != 0 && answer == COPY_GOES_ON)
		answer = say_unwritten(copy);
	if (answer == COPY_GOES_ON)
		answer = name_whole_file(copy);
	if (answer != COPY_GOES_ON)
		unlink(copy->part);
	return answer;
}

static void name_file(struct copy *copy, const struct port_disc_image_file *file)
{
	snprintf(copy->path, copy->path_size, "%s/%s", copy->folder, file->name);
	snprintf(copy->part, copy->path_size, "%s.part", copy->path);
}

/* which files are there already and whole (kept, a byte a file), and room on
   the disk for the others */
static int look_at_kept(struct copy *copy, char *kept)
{
	const struct port_disc_image *image = copy->image;
	struct statvfs room;
	long long left = 0;
	size_t i;
	for (i = 0; i < image->count; i++)
	{
		name_file(copy, &image->files[i]);
		kept[i] = (char)is_there(copy, &image->files[i]);
		if (!kept[i])
			left += image->files[i].size;
		else if (say_done(copy, image->files[i].size) != COPY_GOES_ON)
			return COPY_ENDED;
	}
	if (!left || statvfs(copy->folder, &room) != 0 || (long long)(room.f_bavail * room.f_frsize) >= left)
		return COPY_GOES_ON;
	snprintf(copy->why, copy->why_size, "The disk of %s has too little room: the game's files need %.1f GB, and %.1f GB are free. "
		"Make room on it.", copy->folder, GB(left), GB(room.f_bavail * room.f_frsize));
	return COPY_FAILED;
}

static int copy_others(struct copy *copy, const char *kept)
{
	const struct port_disc_image *image = copy->image;
	int answer = COPY_GOES_ON;
	size_t i;
	for (i = 0; i < image->count && answer == COPY_GOES_ON; i++)
	{
		char *last;
		if (kept[i])
			continue;
		name_file(copy, &image->files[i]);
		last = strrchr(copy->path, '/');
		*last = 0;
		answer = port_disc_folders(copy->path) != 0 ? say_unwritten(copy) : COPY_GOES_ON;
		*last = '/';
		if (answer == COPY_GOES_ON)
			answer = copy_file(copy, &image->files[i]);
	}
	return answer;
}

/* take_folder locks a folder, so that no other program copies into it until let_go. Returns the lock, NO_LOCK for a folder
   that takes none, or OTHERS_LOCK while another program copies into it. On Windows it locks nothing and returns NO_LOCK. */
enum { NO_LOCK = -1, OTHERS_LOCK = -2 };
#ifdef _WIN32
static int take_folder(const char *folder)
{
	(void)folder;
	return NO_LOCK;
}
#else
static int take_folder(const char *folder)
{
	const int lock = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) == 0)
		return lock;
	close(lock);
	return errno == EWOULDBLOCK ? OTHERS_LOCK : NO_LOCK;
}
#endif

static void let_go(int lock)
{
	if (lock >= 0)
		close(lock);
}

int port_disc_image_copy(const struct port_disc_image *image, const char *folder, port_disc_said said, void *user, char *why,
	size_t size)
{
	struct copy copy = {.image = image, .folder = folder, .said = said, .user = user, .why = why, .why_size = size};
	char *kept = calloc(image->count + 1, 1);
	int answer = COPY_FAILED, lock = NO_LOCK;
	copy.path_size = strlen(folder) + PORT_DISC_NAME + sizeof("/.part");
	copy.path = malloc(copy.path_size);
	copy.part = malloc(copy.path_size);
	copy.block = malloc(PORT_MAP_BLOCK);
	copy.other = malloc(PORT_MAP_BLOCK);
	if (!kept || !copy.path || !copy.part || !copy.block || !copy.other)
		snprintf(why, size, "There is no memory for the copy.");
	else if (port_disc_folders(strcpy(copy.path, folder)) != 0)
		say_unwritten(&copy);
	else if ((lock = take_folder(folder)) == OTHERS_LOCK)
		snprintf(why, size, "The game was started before, and that start is copying the disc's files to %s just now. Wait until "
			"it is done, and start the game again then.", folder);
	else
	{
		answer = look_at_kept(&copy, kept);
		if (answer == COPY_GOES_ON)
			answer = copy_others(&copy, kept);
	}
	let_go(lock);
	free(kept);
	free(copy.path);
	free(copy.part);
	free(copy.block);
	free(copy.other);
	return answer;
}
