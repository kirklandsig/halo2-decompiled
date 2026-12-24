/* port/link/disc_image.c: takes the game's files out of an image of the
   player's own disc.

   A player has the game as a disc, and a copy of a disc is one file, its
   image. The game wants the disc's maps folder, its executable and the folder
   with its films as files of their own. This file finds them in the image, looks whether they are
   all there and whole, and copies them. It only reads the image, and it
   asks and says nothing itself: first_start.c does that.

   The image, as tools/xiso_extract.py reads it too. The game's part begins
   at the file's start, or behind the disc's film part in an image of the
   whole disc. Everything in it is counted in sectors of 2048 bytes. Sector
   32 has a mark of 20 letters, the place and the size of the first folder,
   and the mark once more at its end. A folder is a tree of entries: the
   places of two more entries in units of 4 bytes, the file's sector and
   size, a byte whose bit 0x10 means a folder, the length of the name and the
   name. An entry whose first word is 0xffff is filling.

   Nothing in the image is believed: a place outside the folder's table, a
   table outside the file, a name that is none on a PC or leads elsewhere, a
   tree that comes back to itself all end in "damaged".

   What "whole" means here. port_disc_check, before anything is written: every
   file lies inside the image, the files the menus and every level take are
   there, and each map's header is one this program loads, with the length the
   image gives the file and an end that is not empty. port_disc_copy: the
   contents of each map give the checksum in its header, the one the game
   itself works out when it copies a map to its cache (state 12 in
   src/cache_copy_state_machine.cpp, checksum_buffer_mmx). What a map's header, a font
   and the executable hold is looked at again at every start (data_folder.c). */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#endif

#include "disc_image.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif

enum
{
	SECTOR = 0x800,
	DESCRIPTOR = 32 * SECTOR, /* from the start of the game's part */
	MARK = 20,
	SECOND_MARK = SECTOR - MARK,
	ENTRY = 14, /* an entry's bytes before its name */
	FOLDER_MOST = 0x40000, /* 16 bits of 4-byte units */
	FILES_MOST = 4096,
	DEPTH_MOST = 4,
	FOLDERS_MOST = 64,
	/* the checksum's place in a map's header (include/cache_copy_globals.h) */
	CHECKSUM_PLACE = 0x2d0,
	END_BYTES = 0x1000,
	BLOCK = 0x100000 /* a multiple of 16: the checksum's blocks are even */
};

static const char mark[] = "MICROSOFT*XBOX*MEDIA";
/* What is taken from the disc's top. The game plays without its films and leaves them out, so an image without them is no
   fault. */
static const char *const taken_folders[] = {"maps", "bink"}, *const taken_files[] = {"default.xbe"};
/* where the game's part can begin (tools/xiso_extract.py, PARTITION_OFFSETS) */
static const long long parts[] = {0, 0x18300000};

#define GB(bytes) ((double)(bytes) / 1e9)
#define MAKE_AGAIN "Copy it again, or make it again from your disc."

static unsigned long word_at(const unsigned char *p)
{
	return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

static const char *last_part(const char *path)
{
	const char *at, *last = path;
	for (at = path; *at; at++)
#ifdef _WIN32
		if ((*at == '/' || *at == '\\') && at[1])
#else
		if (*at == '/' && at[1])
#endif
			last = at + 1;
	return last;
}

/* the bytes at a place of a file, as many as are there; -1 on an error */
static long read_at(int fd, long long place, void *bytes, size_t size)
{
	size_t used = 0;
	while (used < size)
	{
		long got = (long)pread(fd, (char *)bytes + used, size - used, (off_t)(place + (long long)used));
		if (got < 0 && errno == EINTR)
			continue;
		if (got < 0)
			return -1;
		if (got == 0)
			break;
		used += (size_t)got;
	}
	return (long)used;
}

static int is_map(const char *name)
{
	size_t length = strlen(name);
	return length > 4 && strcasecmp(name + length - 4, ".map") == 0 && last_part(name)[0] != '.';
}

/* a name every PC takes for a file inside its folder, and for no other */
static int is_plain_name(const unsigned char *name, size_t length)
{
	size_t i;
	if (length == 0 || name[length - 1] == '.' || name[length - 1] == ' ')
		return 0;
	for (i = 0; i < length; i++)
		if (name[i] < ' ' || name[i] > '~' || strchr("<>:\"/\\|?*", name[i]))
			return 0;
	return 1;
}

/* ---- the folders ---- */

/* whether a name at the disc's top is one of the above */
static int is_taken(const char *name, int is_folder)
{
	const char *const *names = is_folder ? taken_folders : taken_files;
	size_t count = is_folder ? sizeof(taken_folders) / sizeof(taken_folders[0]) : sizeof(taken_files) / sizeof(taken_files[0]);
	size_t i;
	for (i = 0; i < count && strcasecmp(name, names[i]) != 0; i++)
		;
	return i < count;
}

/* one folder's entries, of the first folder only what is_taken names. 0, or
   -1 when the image is damaged or cut there. */
static int read_folder(struct port_disc *disc, const char *folder, unsigned long sector, unsigned long size, int depth)
{
	unsigned char *table = NULL, *seen = NULL;
	unsigned short *next = NULL;
	size_t waiting = 0;
	int answer = -1;
	if (size == 0)
		return 0;
	if (size > FOLDER_MOST || depth > DEPTH_MOST || ++disc->folders > FOLDERS_MOST)
		return -1;
	table = malloc(size);
	seen = calloc(size / 4 + 1, 1);
	/* each entry is taken once and names two more */
	next = malloc((size / 2 + 4) * sizeof(*next));
	if (!table || !seen || !next)
		goto done;
	if (read_at(disc->fd, disc->base + (long long)sector * SECTOR, table, size) != (long)size)
		goto done;
	next[waiting++] = 0;
	while (waiting)
	{
		size_t place = (size_t)next[--waiting] * 4, length;
		const unsigned char *entry = table + place;
		unsigned long branches[2], from, bytes;
		char name[PORT_DISC_NAME];
		int is_folder, i;
		if (place + ENTRY > size)
			goto done;
		if (seen[place / 4]++)
			goto done;
		branches[0] = entry[0] | (unsigned long)entry[1] << 8;
		branches[1] = entry[2] | (unsigned long)entry[3] << 8;
		if (branches[0] == 0xffff)
			continue;
		from = word_at(entry + 4);
		bytes = word_at(entry + 8);
		is_folder = (entry[12] & 0x10) != 0;
		length = entry[13];
		if (place + ENTRY + length > size)
			goto done;
		for (i = 0; i < 2; i++)
			if (branches[i] && branches[i] != 0xffff)
				next[waiting++] = (unsigned short)branches[i];
		if (strlen(folder) + length + 2 > sizeof(name))
			snprintf(name, sizeof(name), "?");
		else
			snprintf(name, sizeof(name), "%s%s%.*s", folder, *folder ? "/" : "", (int)length,
				(const char *)entry + ENTRY);
		/* what the disc has beside these is not looked at */
		if (depth == 0 && !is_taken(name, is_folder))
			continue;
		if (name[0] == '?' || !is_plain_name(entry + ENTRY, length))
			goto done;
		if (is_folder)
		{
			if (read_folder(disc, name, from, bytes, depth + 1) != 0)
				goto done;
			continue;
		}
		if (disc->count == disc->room)
		{
			size_t room = disc->room ? disc->room * 2 : 64;
			struct port_disc_file *files = room > FILES_MOST ? NULL : realloc(disc->files, room * sizeof(*files));
			if (!files)
				goto done;
			disc->files = files;
			disc->room = room;
		}
		strcpy(disc->files[disc->count].name, name);
		disc->files[disc->count].sector = from;
		disc->files[disc->count].size = bytes;
		disc->count++;
		disc->bytes += bytes;
	}
	answer = 0;
done:
	free(table);
	free(seen);
	free(next);
	return answer;
}

/* ---- what a file is ---- */

/* the first bytes of the files a player may take for an image */
static const struct
{
	const char *bytes;
	size_t length;
	int packed; /* 1, a packed file; 2, an image made smaller */
} others[] = {
	{"PK\3\4", 4, 1},
	{"7z\xbc\xaf\x27\x1c", 6, 1},
	{"Rar!", 4, 1},
	{"\x1f\x8b", 2, 1},
	{"BZh", 3, 1},
	{"\xfd" "7zXZ", 5, 1},
	{"CISO", 4, 2},
	{"CCIM", 4, 2},
	{"MComprHD", 8, 2}
};

enum port_disc_kind port_disc_open(struct port_disc *disc, const char *path, char *why, size_t size)
{
	const char *name = last_part(path);
	unsigned char first[16] = {0}, sector[SECTOR];
	struct stat status;
	size_t i;
	long got;
	memset(disc, 0, sizeof(*disc));
	disc->fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (disc->fd < 0 || fstat(disc->fd, &status) != 0 || (got = read_at(disc->fd, 0, first, sizeof(first))) < 0)
	{
		if (errno == ENOENT || errno == ENOTDIR)
			snprintf(why, size, "There is no file %s.", path);
		else if (errno == EACCES)
			snprintf(why, size, "%s may not be opened: your account has no right to read it.", path);
		else
			snprintf(why, size, "%s cannot be read: %s.", path, strerror(errno));
		port_disc_close(disc);
		return PORT_DISC_BAD;
	}
	disc->length = status.st_size;
	if (got == 0)
	{
		snprintf(why, size, "%s is empty. " MAKE_AGAIN, name);
		port_disc_close(disc);
		return PORT_DISC_BAD;
	}
	for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
		if (memcmp(first, others[i].bytes, others[i].length) == 0)
		{
			snprintf(why, size, others[i].packed == 1 ?
				"%s is a packed file. Unpack it first, then choose the disc image or the default.xbe that was in it." :
				"%s is a disc image that was made smaller, and this program reads only plain ones. Turn it back into a "
				"plain one (.iso) with the program that made it.", name);
			port_disc_close(disc);
			return PORT_DISC_BAD;
		}
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		got = read_at(disc->fd, parts[i] + DESCRIPTOR, sector, sizeof(sector));
		if (got < MARK || memcmp(sector, mark, MARK) != 0)
			continue;
		disc->base = parts[i];
		if (got < SECTOR)
			snprintf(why, size, "%s is cut short: it ends after %.1f GB, before the game's files. " MAKE_AGAIN, name,
				GB(disc->length));
		else if (memcmp(sector + SECOND_MARK, mark, MARK) != 0 ||
			read_folder(disc, "", word_at(sector + MARK), word_at(sector + MARK + 4), 0) != 0)
			snprintf(why, size, "%s is cut short or damaged: the list of its files does not read. It has %.1f GB. "
				MAKE_AGAIN, name, GB(disc->length));
		else
			return PORT_DISC_IS;
		port_disc_close(disc);
		return PORT_DISC_BAD;
	}
	/* what every other disc has in its 17th sector, and a whole image of
	   this game's disc has too, beside the game's part */
	got = read_at(disc->fd, 16 * SECTOR, sector, 6);
	port_disc_close(disc);
	if (got == 6 && memcmp(sector + 1, "CD001", 5) == 0)
	{
		snprintf(why, size, "%s is the image of a disc, but the game is not in it. A PC's own drive reads only the small film "
			"part of an Xbox disc: the image has to be made in a way that takes the whole disc. (Or it is cut short, or "
			"of another disc.)", name);
		return PORT_DISC_BAD;
	}
	if (memcmp(first, "XBEH", 4) == 0)
		snprintf(why, size, "%s is a program of the console's, not a disc image.", name);
	else if (memcmp(first, "daeh", 4) == 0)
		snprintf(why, size, "%s is a single map file, not a disc image.", name);
	else
		snprintf(why, size, "%s is no image of an Xbox disc.", name);
	return PORT_DISC_NOT;
}

void port_disc_close(struct port_disc *disc)
{
	if (disc->fd >= 0)
		close(disc->fd);
	free(disc->files);
	disc->fd = -1;
	disc->files = NULL;
	disc->count = disc->room = 0;
}

/* ---- whether all of it is there ---- */

static const struct port_disc_file *find(const struct port_disc *disc, const char *name)
{
	size_t i;
	for (i = 0; i < disc->count; i++)
		if (strcasecmp(disc->files[i].name, name) == 0)
			return &disc->files[i];
	return NULL;
}

static long long place_of(const struct port_disc *disc, const struct port_disc_file *file)
{
	return disc->base + (long long)file->sector * SECTOR;
}

int port_disc_check(const struct port_disc *disc, char *why, size_t size)
{
	static const char *const needed[] = {"default.xbe", "maps/mainmenu.map", "maps/shared.map",
		"maps/single_player_shared.map", "maps/fonts/font_table.txt"};
	unsigned char header[PORT_LINK_MAP_HEADER], end[END_BYTES];
	char build[PORT_LINK_MAP_BUILD];
	long long reach = 0;
	size_t i, j, levels = 0;
	for (i = 0; i < disc->count; i++)
	{
		long long last = place_of(disc, &disc->files[i]) + (long long)disc->files[i].size;
		if (last > reach)
			reach = last;
		levels += is_map(disc->files[i].name);
	}
	for (i = 0; i < sizeof(needed) / sizeof(needed[0]); i++)
		if (!find(disc, needed[i]))
		{
			snprintf(why, size, "it is not the disc of Halo 2 for the Xbox: %s is not in it.", needed[i]);
			return -1;
		}
	if (levels <= 3)
	{
		snprintf(why, size, "it has no level in it: only the maps of the menu and of what the levels share.");
		return -1;
	}
	if (reach > disc->length)
	{
		snprintf(why, size, "it is cut short: it has %.1f GB, and the game's files reach to %.1f GB. " MAKE_AGAIN,
			GB(disc->length), GB(reach));
		return -1;
	}
	for (i = 0; i < disc->count; i++)
	{
		const struct port_disc_file *file = &disc->files[i];
		unsigned long length = 0, wanted;
		int kind;
		if (!is_map(file->name))
			continue;
		if (read_at(disc->fd, place_of(disc, file), header, sizeof(header)) != (long)sizeof(header))
			goto unread;
		kind = file->size < sizeof(header) ? -1 : port_link_map_header(header, &length, build);
		if (kind > 0)
		{
			snprintf(why, size, "it is the disc of another build of the game (%s), whose maps this program cannot load.",
				build);
			return -1;
		}
		wanted = file->size < END_BYTES ? file->size : END_BYTES;
		if (kind == 0 && read_at(disc->fd, place_of(disc, file) + file->size - wanted, end, wanted) != (long)wanted)
			goto unread;
		for (j = 0; kind == 0 && j < wanted && end[j] == 0; j++)
			;
		if (kind != 0 || length != file->size || j == wanted)
		{
			snprintf(why, size, "it is damaged: %s in it is not whole. " MAKE_AGAIN, file->name);
			return -1;
		}
	}
	return 0;
unread:
	snprintf(why, size, "it cannot be read (%s in it): %s. " MAKE_AGAIN, disc->files[i].name, strerror(errno));
	return -1;
}

/* ---- the copy ---- */

/* the game's checksum: the exclusive-or of the contents' 8-byte words, with
   a word of its own when their number is odd, folded to 4 bytes. Of a
   whole number of blocks only the last can be odd. */
static unsigned long checksum(unsigned long sum, const unsigned char *bytes, size_t size)
{
	unsigned int words[2] = {0, 0}, block[2];
	size_t i, count = size / 8;
	if (count & 1)
	{
		words[0] = 0x08040201;
		words[1] = 0x80402010;
	}
	for (i = 0; i < count; i++)
	{
		memcpy(block, bytes + i * 8, 8);
		words[0] ^= block[0];
		words[1] ^= block[1];
	}
	return sum ^ words[0] ^ words[1];
}

static unsigned long seconds_now(void)
{
	struct timespec now;
	return clock_gettime(CLOCK_MONOTONIC, &now) == 0 ? (unsigned long)now.tv_sec : 0;
}

/* whether the contents of a map file agree with the checksum in its header
   (disc_image.h, port_link_map_sum) */
static int contents_agree(int fd, unsigned long size, unsigned long wanted, unsigned char *block, unsigned seconds)
{
	unsigned long done = PORT_LINK_MAP_HEADER, sum = 0, began = seconds_now();
	while (done < size)
	{
		size_t part = size - done < BLOCK ? size - done : BLOCK;
		if (seconds && seconds_now() - began > seconds)
			return 2;
		errno = 0;
		if (read_at(fd, done, block, part) != (long)part)
			return -1;
		sum = checksum(sum, block, part);
		done += part;
	}
	return sum == wanted;
}

int port_link_map_sum(const char *path, unsigned seconds)
{
	unsigned char *block = malloc(BLOCK);
	struct stat status;
	int answer = -1, fd = open(path, O_RDONLY | O_CLOEXEC), error;
	if (block && fd >= 0 && fstat(fd, &status) == 0 &&
		read_at(fd, 0, block, PORT_LINK_MAP_HEADER) == PORT_LINK_MAP_HEADER)
		answer = contents_agree(fd, (unsigned long)status.st_size, word_at(block + CHECKSUM_PLACE), block, seconds);
	error = errno;
	if (fd >= 0)
		close(fd);
	free(block);
	errno = error;
	return answer;
}

/* whether a file of the folder is this one, whole: a map by its header and
   its contents' checksum, any other byte by byte */
static int is_there(const struct port_disc *disc, const struct port_disc_file *file, const char *path,
	unsigned char *block, unsigned char *other)
{
	struct stat status;
	unsigned long done = 0;
	int same = 1, fd;
	if (stat(path, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size != (long long)file->size)
		return 0;
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return 0;
	if (is_map(file->name))
	{
		same = read_at(fd, 0, block, PORT_LINK_MAP_HEADER) == PORT_LINK_MAP_HEADER &&
			read_at(disc->fd, place_of(disc, file), other, PORT_LINK_MAP_HEADER) == PORT_LINK_MAP_HEADER &&
			memcmp(block, other, PORT_LINK_MAP_HEADER) == 0 &&
			contents_agree(fd, file->size, word_at(other + CHECKSUM_PLACE), block, 0) == 1;
		done = file->size;
	}
	while (same && done < file->size)
	{
		size_t part = file->size - done < BLOCK ? file->size - done : BLOCK;
		same = read_at(fd, done, block, part) == (long)part &&
			read_at(disc->fd, place_of(disc, file) + done, other, part) == (long)part && memcmp(block, other, part) == 0;
		done += part;
	}
	close(fd);
	return same;
}

static int make_folder(const char *path)
{
	struct stat status;
	return mkdir(path, 0777) == 0 || (stat(path, &status) == 0 && S_ISDIR(status.st_mode)) ? 0 : -1;
}

int port_disc_folders(char *path)
{
	char *at;
	for (at = path + 1; *at; at++)
#ifdef _WIN32
		if ((*at == '/' || *at == '\\') && at[-1] != ':')
#else
		if (*at == '/')
#endif
		{
			char was = *at;
			*at = 0;
			make_folder(path);
			*at = was;
		}
	return make_folder(path);
}

/* why a write failed */
static void say_unwritten(const char *folder, char *why, size_t size)
{
	if (errno == ENOSPC)
		snprintf(why, size, "The disk of %s is full. Make room on it and start again: what was copied stays.", folder);
	else
		snprintf(why, size, "%s cannot be written to: %s. Plug its disk in again if it was taken out, and start again: what was copied stays.", folder, strerror(errno));
}

/* one file to PATH: 0; -1 and why; 1, said ended it */
static int copy_file(const struct port_disc *disc, const struct port_disc_file *file, const char *folder,
	const char *path, unsigned char *block, port_disc_said said, void *user, long long *done, char *why, size_t size)
{
	size_t name = strlen(path) + sizeof(".part");
	char *part = malloc(name);
	unsigned long at = 0, sum = 0, wanted = 0;
	int map = is_map(file->name), answer = -1, fd;
	if (!part)
	{
		snprintf(why, size, "There is no memory for the copy.");
		return -1;
	}
	snprintf(part, name, "%s.part", path);
	fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (fd < 0)
	{
		say_unwritten(folder, why, size);
		free(part);
		return -1;
	}
	while (at < file->size)
	{
		/* a map's header first, by itself: the checksum's blocks begin behind it */
		size_t most = map && at == 0 ? PORT_LINK_MAP_HEADER : BLOCK, used = 0;
		if (most > file->size - at)
			most = file->size - at;
		if (read_at(disc->fd, place_of(disc, file) + at, block, most) != (long)most)
		{
			snprintf(why, size, "The disc image cannot be read (%s in it). " MAKE_AGAIN, file->name);
			goto failed;
		}
		if (map && at == 0)
			wanted = word_at(block + CHECKSUM_PLACE);
		else if (map)
			sum = checksum(sum, block, most);
		while (used < most)
		{
			long put = (long)write(fd, block + used, most - used);
			if (put < 0 && errno == EINTR)
				continue;
			if (put <= 0)
			{
				if (put == 0)
					errno = ENOSPC;
				say_unwritten(folder, why, size);
				goto failed;
			}
			used += (size_t)put;
		}
		at += (unsigned long)most;
		*done += (long long)most;
		if (said && said(user, *done, disc->bytes))
		{
			answer = 1;
			goto failed;
		}
	}
	if (sum != wanted)
	{
		snprintf(why, size, "The disc image is damaged: what is in %s does not agree with that file's own checksum. "
			MAKE_AGAIN, file->name);
		goto failed;
	}
	/* on the disk before it has its name: a file of that name is a whole one,
	   also after the PC lost its power */
	if (fsync(fd) != 0)
	{
		say_unwritten(folder, why, size);
		goto failed;
	}
	answer = close(fd);
	fd = -1;
	if (answer != 0 || rename(part, path) != 0)
	{
		say_unwritten(folder, why, size);
		answer = -1;
		goto failed;
	}
	free(part);
	return 0;
failed:
	if (fd >= 0)
		close(fd);
	unlink(part);
	free(part);
	return answer;
}

int port_disc_copy(const struct port_disc *disc, const char *folder, port_disc_said said, void *user, char *why,
	size_t size)
{
	size_t name = strlen(folder) + PORT_DISC_NAME + 2, i;
	char *path = malloc(name), *kept = calloc(disc->count + 1, 1);
	unsigned char *block = malloc(BLOCK), *other = malloc(BLOCK);
	long long done = 0, left = 0;
	struct statvfs room;
	int answer = -1;
	if (!path || !kept || !block || !other)
	{
		snprintf(why, size, "There is no memory for the copy.");
		goto done;
	}
	strcpy(path, folder);
	if (port_disc_folders(path) != 0)
	{
		say_unwritten(folder, why, size);
		goto done;
	}
	for (i = 0; i < disc->count; i++)
	{
		snprintf(path, name, "%s/%s", folder, disc->files[i].name);
		kept[i] = (char)is_there(disc, &disc->files[i], path, block, other);
		if (!kept[i])
			left += disc->files[i].size;
		else if ((done += disc->files[i].size) && said && said(user, done, disc->bytes))
		{
			answer = 1;
			goto done;
		}
	}
	if (left && statvfs(folder, &room) == 0 && (long long)(room.f_bavail * room.f_frsize) < left)
	{
		snprintf(why, size, "The disk of %s has too little room: the game's files need %.1f GB, and %.1f GB are free. Make room "
			"on it.", folder, GB(left), GB(room.f_bavail * room.f_frsize));
		goto done;
	}
	for (i = 0; i < disc->count; i++)
	{
		char *last;
		if (kept[i])
			continue;
		snprintf(path, name, "%s/%s", folder, disc->files[i].name);
		last = strrchr(path, '/');
		*last = 0;
		if (port_disc_folders(path) != 0)
		{
			say_unwritten(folder, why, size);
			goto done;
		}
		*last = '/';
		answer = copy_file(disc, &disc->files[i], folder, path, block, said, user, &done, why, size);
		if (answer != 0)
			goto done;
	}
	answer = 0;
done:
	free(path);
	free(kept);
	free(block);
	free(other);
	return answer;
}
