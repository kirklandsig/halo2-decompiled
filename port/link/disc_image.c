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

   Before anything is written, port_disc_check checks that every listed file
   fits in the image. It requires the executable, the font table, the menu
   map, both shared maps and at least one more map. Each map must have a
   header this program accepts. Its length must match the directory entry,
   and its last 4096 bytes must not all be zero.
   port_disc_copy checks each map against the checksum in its header.
   The game computes the same checksum when it copies a map to its cache
   (state 12 in src/cache_copy_state_machine.cpp, checksum_buffer_mmx).
   At every start, data_folder.c checks the map header, a font and the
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

/* Returns 1 for a nonempty name made of printable ASCII characters
   with no path separators or other characters forbidden here.
   A name cannot end in a period or a space. */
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

/* one entry of a folder's table */
struct entry
{
	unsigned long branches[2]; /* the places of two more, in 4 bytes; 0: none */
	unsigned long sector, size;
	int is_folder;
	const unsigned char *name;
	size_t length;
};

/* Reads the entry at byte offset place in the folder table.
   Returns 1 and fills entry for a file or folder, 0 for padding, or -1
   if the entry extends past the table. */
static int read_entry(const unsigned char *table, unsigned long size, size_t place, struct entry *entry)
{
	const unsigned char *bytes;
	int i;
	if (place + ENTRY > size)
		return -1;
	bytes = table + place;
	for (i = 0; i < 2; i++)
		entry->branches[i] = bytes[2 * i] | (unsigned long)bytes[2 * i + 1] << 8;
	if (entry->branches[0] == 0xffff)
		return 0;
	entry->sector = word_at(bytes + 4);
	entry->size = word_at(bytes + 8);
	entry->is_folder = (bytes[12] & 0x10) != 0;
	entry->length = bytes[13];
	entry->name = bytes + ENTRY;
	return place + ENTRY + entry->length > size ? -1 : 1;
}

static int add_file(struct port_disc *disc, const char *name, const struct entry *entry)
{
	struct port_disc_file *file;
	if (disc->count == disc->room)
	{
		size_t room = disc->room ? disc->room * 2 : 64;
		struct port_disc_file *files = room > FILES_MOST ? NULL : realloc(disc->files, room * sizeof(*files));
		if (!files)
			return -1;
		disc->files = files;
		disc->room = room;
	}
	file = &disc->files[disc->count++];
	strcpy(file->name, name);
	file->sector = entry->sector;
	file->size = entry->size;
	disc->bytes += file->size;
	return 0;
}

static int read_folder(struct port_disc *disc, const char *folder, unsigned long sector, unsigned long size, int depth);

/* Adds a file to the list or reads a folder and its contents.
   At the top of the disc, skips everything that is_taken does not select.
   Returns 0 on success, including a skipped entry, or -1 on failure. */
static int take_entry(struct port_disc *disc, const char *folder, const struct entry *entry, int depth)
{
	char name[PORT_DISC_NAME];
	int fits = snprintf(name, sizeof(name), "%s%s%.*s", folder, *folder ? "/" : "", (int)entry->length,
		(const char *)entry->name) < (int)sizeof(name);
	if (depth == 0 && !(fits && is_taken(name, entry->is_folder)))
		return 0;
	if (!fits || !is_plain_name(entry->name, entry->length))
		return -1;
	return entry->is_folder ? read_folder(disc, name, entry->sector, entry->size, depth + 1) : add_file(disc, name, entry);
}

/* Walks the folder's tree from its first entry and collects the selected files.
   The caller supplies a zeroed array named seen to mark visited entries
   and a stack named next for entries still to visit. Both use offsets
   in units of four bytes from the start of the table.
   Returns 0 on success or -1 on failure, including a repeated visit. */
static int read_table(struct port_disc *disc, const char *folder, const unsigned char *table, unsigned long size,
	unsigned char *seen, unsigned short *next, int depth)
{
	size_t waiting = 0;
	next[waiting++] = 0;
	while (waiting)
	{
		size_t place = (size_t)next[--waiting] * 4;
		struct entry entry;
		int is_one = read_entry(table, size, place, &entry), i;
		/* Reject a second visit to an entry. The branches may form a
			   loop or two branches may point to the same entry. */
		if (is_one < 0 || seen[place / 4]++)
			return -1;
		if (!is_one)
			continue;
		for (i = 0; i < 2; i++)
			if (entry.branches[i] && entry.branches[i] != 0xffff)
				next[waiting++] = (unsigned short)entry.branches[i];
		if (take_entry(disc, folder, &entry, depth) != 0)
			return -1;
	}
	return 0;
}

/* the files of one folder and of those in it: 0, or -1 when the image is
   damaged or cut there */
static int read_folder(struct port_disc *disc, const char *folder, unsigned long sector, unsigned long size, int depth)
{
	unsigned char *table, *seen;
	unsigned short *next;
	int answer = -1;
	if (size == 0)
		return 0;
	if (size > FOLDER_MOST || depth > DEPTH_MOST || ++disc->folders > FOLDERS_MOST)
		return -1;
	table = malloc(size);
	seen = calloc(size / 4 + 1, 1);
	/* each entry is taken once and names two more */
	next = malloc((size / 2 + 4) * sizeof(*next));
	if (table && seen && next && read_at(disc->fd, disc->base + (long long)sector * SECTOR, table, size) == (long)size)
		answer = read_table(disc, folder, table, size, seen, next, depth);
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

/* why a file does not open, or does not read */
static void say_unread(const char *path, char *why, size_t size)
{
	if (errno == ENOENT || errno == ENOTDIR)
		snprintf(why, size, "There is no file %s.", path);
	else if (errno == EACCES)
		snprintf(why, size, "%s may not be opened: your account has no right to read it.", path);
	else
		snprintf(why, size, "%s cannot be read: %s.", path, strerror(errno));
}

/* whether the first bytes are those of a packed file or of an image made
   smaller, and what to do then */
static int is_packed(const unsigned char *first, const char *name, char *why, size_t size)
{
	size_t i;
	for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
		if (memcmp(first, others[i].bytes, others[i].length) == 0)
		{
			snprintf(why, size, others[i].packed == 1 ?
				"%s is a packed file. Unpack it first, then choose the disc image or the default.xbe that was in it." :
				"%s is a disc image that was made smaller, and this program reads only plain ones. Turn it back into a "
				"plain one (.iso) with the program that made it.", name);
			return 1;
		}
	return 0;
}

/* the game's part of an image, and the list of its files; PORT_DISC_NOT
   where no part begins as the game's does */
static enum port_disc_kind read_game_part(struct port_disc *disc, const char *name, char *why, size_t size)
{
	unsigned char sector[SECTOR];
	size_t i;
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		long got = read_at(disc->fd, parts[i] + DESCRIPTOR, sector, sizeof(sector));
		if (got < MARK || memcmp(sector, mark, MARK) != 0)
			continue;
		disc->base = parts[i];
		if (got < SECTOR)
		{
			snprintf(why, size, "%s is cut short: it ends after %.1f GB, before the game's files. " MAKE_AGAIN, name,
				GB(disc->length));
			return PORT_DISC_BAD;
		}
		if (memcmp(sector + SECOND_MARK, mark, MARK) == 0 &&
			read_folder(disc, "", word_at(sector + MARK), word_at(sector + MARK + 4), 0) == 0)
			return PORT_DISC_IS;
		snprintf(why, size, "%s is cut short or damaged: the list of its files does not read. It has %.1f GB. "
			MAKE_AGAIN, name, GB(disc->length));
		return PORT_DISC_BAD;
	}
	return PORT_DISC_NOT;
}

/* what a file is that has no part of the game's */
static enum port_disc_kind say_other(const struct port_disc *disc, const unsigned char *first, const char *name, char *why,
	size_t size)
{
	unsigned char sector[6];
	/* what every other disc has in its 17th sector, and a whole image of
	   this game's disc has too, beside the game's part */
	if (read_at(disc->fd, 16 * SECTOR, sector, sizeof(sector)) == (long)sizeof(sector) && memcmp(sector + 1, "CD001", 5) == 0)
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

enum port_disc_kind port_disc_open(struct port_disc *disc, const char *path, char *why, size_t size)
{
	const char *name = last_part(path);
	unsigned char first[16] = {0};
	struct stat status;
	enum port_disc_kind kind = PORT_DISC_BAD;
	long got = -1;
	memset(disc, 0, sizeof(*disc));
	disc->fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (disc->fd < 0 || fstat(disc->fd, &status) != 0 || (got = read_at(disc->fd, 0, first, sizeof(first))) < 0)
		say_unread(path, why, size);
	else if (got == 0)
		snprintf(why, size, "%s is empty. " MAKE_AGAIN, name);
	else if (!is_packed(first, name, why, size))
	{
		disc->length = status.st_size;
		kind = read_game_part(disc, name, why, size);
		if (kind == PORT_DISC_NOT)
			kind = say_other(disc, first, name, why, size);
	}
	if (kind != PORT_DISC_IS)
		port_disc_close(disc);
	return kind;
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

/* a map file in the image, by its header and its end: 0, or -1 and why */
static int check_map(const struct port_disc *disc, const struct port_disc_file *file, char *why, size_t size)
{
	unsigned char header[PORT_LINK_MAP_HEADER], end[END_BYTES];
	char build[PORT_LINK_MAP_BUILD];
	unsigned long length = 0, wanted = file->size < END_BYTES ? file->size : END_BYTES, i = 0;
	int kind = -1, read = read_at(disc->fd, place_of(disc, file), header, sizeof(header)) == (long)sizeof(header);
	if (read && file->size >= sizeof(header))
		kind = port_link_map_header(header, &length, build);
	if (kind > 0)
	{
		snprintf(why, size, "it is the disc of another build of the game (%s), whose maps this program cannot load.", build);
		return -1;
	}
	if (kind == 0)
	{
		read = read_at(disc->fd, place_of(disc, file) + file->size - wanted, end, wanted) == (long)wanted;
		while (read && i < wanted && end[i] == 0)
			i++;
	}
	if (!read)
		snprintf(why, size, "it cannot be read (%s in it): %s. " MAKE_AGAIN, file->name, strerror(errno));
	else if (kind != 0 || length != file->size || i == wanted)
		snprintf(why, size, "it is damaged: %s in it is not whole. " MAKE_AGAIN, file->name);
	else
		return 0;
	return -1;
}

int port_disc_check(const struct port_disc *disc, char *why, size_t size)
{
	static const char *const needed[] = {"default.xbe", "maps/mainmenu.map", "maps/shared.map",
		"maps/single_player_shared.map", "maps/fonts/font_table.txt"};
	long long reach = 0;
	size_t i, levels = 0;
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
		if (is_map(disc->files[i].name) && check_map(disc, &disc->files[i], why, size) != 0)
			return -1;
	return 0;
}

/* ---- the copy ---- */

/* Updates the game's checksum with one block of map contents.
   XOR the complete 8-byte words together. If their count is odd,
   include the extra word whose two halves appear below.
   XOR both 4-byte halves of the result into the running checksum.
   A full block holds an even number of words, so only the last block
   can have an odd count. */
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

/* one copy of an image's files into a folder */
struct copy
{
	const struct port_disc *disc;
	const char *folder;
	char *path, *part; /* a file's name there, and the one it has until it is whole: name bytes each */
	size_t name;
	unsigned char *block, *other; /* BLOCK bytes each */
	port_disc_said said;
	void *user;
	long long done; /* the bytes of the files that are there */
	char *why;      /* size bytes, for what is wrong */
	size_t size;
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
	return copy->said && copy->said(copy->user, copy->done, copy->disc->bytes) ? COPY_ENDED : COPY_GOES_ON;
}

/* a write that failed: why, by errno */
static int say_unwritten(const struct copy *copy)
{
	if (errno == ENOSPC)
		snprintf(copy->why, copy->size, "The disk of %s is full. Make room on it and start again: what was copied stays.",
			copy->folder);
	else
		snprintf(copy->why, copy->size, "%s cannot be written to: %s. Plug its disk in again if it was taken out, and start "
			"again: what was copied stays.", copy->folder, strerror(errno));
	return COPY_FAILED;
}

/* whether a file of the folder is this one, whole: a map by its header and
   its contents' checksum, any other byte by byte */
static int is_there(const struct copy *copy, const struct port_disc_file *file)
{
	int image = copy->disc->fd, same = 1, fd;
	long long place = place_of(copy->disc, file);
	unsigned char *block = copy->block, *other = copy->other;
	struct stat status;
	unsigned long done = 0;
	if (stat(copy->path, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size != (long long)file->size)
		return 0;
	fd = open(copy->path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return 0;
	if (is_map(file->name))
	{
		same = read_at(fd, 0, block, PORT_LINK_MAP_HEADER) == PORT_LINK_MAP_HEADER &&
			read_at(image, place, other, PORT_LINK_MAP_HEADER) == PORT_LINK_MAP_HEADER &&
			memcmp(block, other, PORT_LINK_MAP_HEADER) == 0 &&
			contents_agree(fd, file->size, word_at(other + CHECKSUM_PLACE), block, 0) == 1;
		done = file->size;
	}
	while (same && done < file->size)
	{
		size_t part = file->size - done < BLOCK ? file->size - done : BLOCK;
		same = read_at(fd, done, block, part) == (long)part && read_at(image, place + done, other, part) == (long)part &&
			memcmp(block, other, part) == 0;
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
static int copy_bytes(struct copy *copy, const struct port_disc_file *file, int fd)
{
	unsigned long at = 0, sum = 0, wanted = 0;
	int map = is_map(file->name), answer;
	while (at < file->size)
	{
		/* a map's header first, by itself: the checksum's blocks begin behind it */
		size_t most = map && at == 0 ? PORT_LINK_MAP_HEADER : BLOCK;
		if (most > file->size - at)
			most = file->size - at;
		if (read_at(copy->disc->fd, place_of(copy->disc, file) + at, copy->block, most) != (long)most)
		{
			snprintf(copy->why, copy->size, "The disc image cannot be read (%s in it). " MAKE_AGAIN, file->name);
			return COPY_FAILED;
		}
		if (map && at == 0)
			wanted = word_at(copy->block + CHECKSUM_PLACE);
		else if (map)
			sum = checksum(sum, copy->block, most);
		if (write_all(fd, copy->block, most) != 0)
			return say_unwritten(copy);
		at += (unsigned long)most;
		answer = say_done(copy, (unsigned long)most);
		if (answer != COPY_GOES_ON)
			return answer;
	}
	if (sum == wanted)
		return COPY_GOES_ON;
	snprintf(copy->why, copy->size, "The disc image is damaged: what is in %s does not agree with that file's own checksum. "
		MAKE_AGAIN, file->name);
	return COPY_FAILED;
}

/* One file. It is on the disk before it has its name: a file of that name is
   a whole one, also after the PC lost its power. */
static int copy_file(struct copy *copy, const struct port_disc_file *file)
{
	int answer, fd = open(copy->part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (fd < 0)
		return say_unwritten(copy);
	answer = copy_bytes(copy, file, fd);
	if (answer == COPY_GOES_ON && fsync(fd) != 0)
		answer = say_unwritten(copy);
	if (close(fd) != 0 && answer == COPY_GOES_ON)
		answer = say_unwritten(copy);
	if (answer == COPY_GOES_ON && rename(copy->part, copy->path) != 0)
		answer = say_unwritten(copy);
	if (answer != COPY_GOES_ON)
		unlink(copy->part);
	return answer;
}

static void name_file(struct copy *copy, const struct port_disc_file *file)
{
	snprintf(copy->path, copy->name, "%s/%s", copy->folder, file->name);
	snprintf(copy->part, copy->name, "%s.part", copy->path);
}

/* which files are there already and whole (kept, a byte a file), and room on
   the disk for the others */
static int look_at_kept(struct copy *copy, char *kept)
{
	const struct port_disc *disc = copy->disc;
	struct statvfs room;
	long long left = 0;
	size_t i;
	for (i = 0; i < disc->count; i++)
	{
		name_file(copy, &disc->files[i]);
		kept[i] = (char)is_there(copy, &disc->files[i]);
		if (!kept[i])
			left += disc->files[i].size;
		else if (say_done(copy, disc->files[i].size) != COPY_GOES_ON)
			return COPY_ENDED;
	}
	if (!left || statvfs(copy->folder, &room) != 0 || (long long)(room.f_bavail * room.f_frsize) >= left)
		return COPY_GOES_ON;
	snprintf(copy->why, copy->size, "The disk of %s has too little room: the game's files need %.1f GB, and %.1f GB are free. "
		"Make room on it.", copy->folder, GB(left), GB(room.f_bavail * room.f_frsize));
	return COPY_FAILED;
}

static int copy_others(struct copy *copy, const char *kept)
{
	const struct port_disc *disc = copy->disc;
	int answer = COPY_GOES_ON;
	size_t i;
	for (i = 0; i < disc->count && answer == COPY_GOES_ON; i++)
	{
		char *last;
		if (kept[i])
			continue;
		name_file(copy, &disc->files[i]);
		last = strrchr(copy->path, '/');
		*last = 0;
		answer = port_disc_folders(copy->path) != 0 ? say_unwritten(copy) : COPY_GOES_ON;
		*last = '/';
		if (answer == COPY_GOES_ON)
			answer = copy_file(copy, &disc->files[i]);
	}
	return answer;
}

int port_disc_copy(const struct port_disc *disc, const char *folder, port_disc_said said, void *user, char *why,
	size_t size)
{
	struct copy copy = {.disc = disc, .folder = folder, .said = said, .user = user, .why = why, .size = size};
	char *kept = calloc(disc->count + 1, 1);
	int answer = COPY_FAILED;
	copy.name = strlen(folder) + PORT_DISC_NAME + sizeof("/.part");
	copy.path = malloc(copy.name);
	copy.part = malloc(copy.name);
	copy.block = malloc(BLOCK);
	copy.other = malloc(BLOCK);
	if (!kept || !copy.path || !copy.part || !copy.block || !copy.other)
		snprintf(why, size, "There is no memory for the copy.");
	else if (port_disc_folders(strcpy(copy.path, folder)) != 0)
		say_unwritten(&copy);
	else
	{
		answer = look_at_kept(&copy, kept);
		if (answer == COPY_GOES_ON)
			answer = copy_others(&copy, kept);
	}
	free(kept);
	free(copy.path);
	free(copy.part);
	free(copy.block);
	free(copy.other);
	return answer;
}
