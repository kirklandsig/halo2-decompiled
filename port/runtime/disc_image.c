/* port/runtime/disc_image.c: finds the game's files in an image of the
   player's own disc.

   A player has the game as a disc, and a copy of a disc is one file, its
   image. The game wants the disc's maps folder, its executable and the folder
   with its films. This file says what a file is that a player gives, and
   where in it each of the game's files lies. The Mac app has its own reader
   (port/macos/app/xiso.c). The game plays from an image through this one (disc_files.c), and the
   files are copied out of one through it (port/link/disc_copy.c, and the
   Android app's own copy). It only reads the image, and it asks and says
   nothing itself.

   The image, as tools/xiso_extract.py reads it too. The game's part begins
   at the file's start, or behind the disc's film part in an image of the
   whole disc. File and folder locations count sectors of 2048 bytes. Sizes are in bytes. Sector
   32 has a mark of 20 letters, the place and the size of the first folder,
   and the mark once more at its end. A folder is a tree of entries: the
   places of two more entries in units of 4 bytes, the file's sector and
   size, a byte whose bit 0x10 means a folder, the length of the name and the
   name. An entry whose first two bytes are both 0xff is filling.

   A link outside a folder's table, a table outside the file, an invalid
   name or a tree that comes back to itself all end in "damaged".
   At the top of the disc, the reader skips names it does not take
   without checking them or reading their folders. A file that reaches
   past the image's end is for whoever takes the list to look for
   (port_disc_image_check, port/link/disc_copy.c); reading one gives the
   bytes that are there.

   Start at port_disc_image_read. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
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
	FOLDERS_MOST = 64
};

static const char mark[] = "MICROSOFT*XBOX*MEDIA";
/* What the game has of the disc's top: the rest is for other uses of the disc, and drive d: does not show it. The game plays
   without its films and leaves them out, so an image without them is no fault. */
static const char *const taken_folders[] = {"maps", "bink"}, *const taken_files[] = {"default.xbe"};
/* where the game's part can begin (tools/xiso_extract.py, PARTITION_OFFSETS) */
static const long long parts[] = {0, 0x18300000};

#define GB(bytes) ((double)(bytes) / 1e9)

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

long port_disc_read_at(int descriptor, long long place, void *bytes, size_t size)
{
	size_t used = 0;
	while (used < size)
	{
#ifdef _WIN32
		long got = (long)port_host_read_at(descriptor, (char *)bytes + used, size - used, place + (long long)used);
#else
		long got = (long)pread(descriptor, (char *)bytes + used, size - used, (off_t)(place + (long long)used));
#endif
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

/* the sum of some more bytes after SUM: 64-bit FNV-1a */
#define FIRST_OF_SUM 14695981039346656037ull
static unsigned long long summed(unsigned long long sum, const unsigned char *bytes, size_t size)
{
	size_t i;
	for (i = 0; i < size; i++)
		sum = (sum ^ bytes[i]) * 1099511628211ull;
	return sum;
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

/* Whether the game takes this name at the disc's top: a folder in taken_folders or a file in taken_files. */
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

static int add_file(struct port_disc_image *image, const char *name, const struct entry *entry)
{
	struct port_disc_image_file *file;
	if (image->count == image->room)
	{
		size_t room = image->room ? image->room * 2 : 64;
		struct port_disc_image_file *files = room > FILES_MOST ? NULL : realloc(image->files, room * sizeof(*files));
		if (!files)
			return -1;
		image->files = files;
		image->room = room;
	}
	file = &image->files[image->count++];
	strcpy(file->name, name);
	file->sector = entry->sector;
	file->size = entry->size;
	image->bytes += file->size;
	return 0;
}

static int read_folder(struct port_disc_image *image, const char *folder, unsigned long sector, unsigned long size, int depth);

/* Adds a file to the list or reads a folder and its contents.
   At the top of the disc, skips everything that is_taken does not select.
   Returns 0 on success, including a skipped entry, or -1 on failure. */
static int take_entry(struct port_disc_image *image, const char *folder, const struct entry *entry, int depth)
{
	char name[PORT_DISC_NAME];
	int fits = snprintf(name, sizeof(name), "%s%s%.*s", folder, *folder ? "/" : "", (int)entry->length,
		(const char *)entry->name) < (int)sizeof(name);
	if (depth == 0 && !(fits && is_taken(name, entry->is_folder)))
		return 0;
	if (!fits || !is_plain_name(entry->name, entry->length))
		return -1;
	return entry->is_folder ? read_folder(image, name, entry->sector, entry->size, depth + 1) : add_file(image, name, entry);
}

/* Walks the folder's tree from its first entry and collects the selected files.
   The caller supplies a zeroed array named seen to mark visited entries
   and a stack named next for entries still to visit. Both use offsets
   in units of four bytes from the start of the table.
   Returns 0 on success or -1 on failure, including a repeated visit. */
static int read_table(struct port_disc_image *image, const char *folder, const unsigned char *table, unsigned long size,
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
		if (take_entry(image, folder, &entry, depth) != 0)
			return -1;
	}
	return 0;
}

/* Lists the files of one folder and of those in it. Returns 0 on success
   or -1 on failure, including a damaged or short folder table, a limit exceeded,
   a read error or a lack of memory. */
static int read_folder(struct port_disc_image *image, const char *folder, unsigned long sector, unsigned long size, int depth)
{
	unsigned char *table, *seen;
	unsigned short *next;
	int answer = -1;
	if (size == 0)
		return 0;
	if (size > FOLDER_MOST || depth > DEPTH_MOST || ++image->folders > FOLDERS_MOST)
		return -1;
	table = malloc(size);
	seen = calloc(size / 4 + 1, 1);
	/* each entry is taken once and names two more */
	next = malloc((size / 2 + 4) * sizeof(*next));
	if (table && seen && next &&
		port_disc_read_at(image->descriptor, image->base + (long long)sector * SECTOR, table, size) == (long)size)
	{
		image->list_sum = summed(image->list_sum, table, size);
		answer = read_table(image, folder, table, size, seen, next, depth);
	}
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
	if (errno == ESPIPE)
		snprintf(why, size, "%s can only be read from its beginning to its end, as a file that another program or a cloud "
			"hands over. The game reads its files at every place: keep the image on this device, and choose it there.", path);
	else if (errno == ENOENT || errno == ENOTDIR)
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
static enum port_disc_kind read_game_part(struct port_disc_image *image, const char *name, char *why, size_t size)
{
	unsigned char sector[SECTOR];
	size_t i;
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		long got = port_disc_read_at(image->descriptor, parts[i] + DESCRIPTOR, sector, sizeof(sector));
		if (got < MARK || memcmp(sector, mark, MARK) != 0)
			continue;
		image->base = parts[i];
		if (got < SECTOR)
		{
			snprintf(why, size, "%s is cut short: it ends after %.1f GB, before the game's files. " PORT_DISC_MAKE_AGAIN, name,
				GB(image->length));
			return PORT_DISC_BAD;
		}
		image->first_sum = image->list_sum = summed(FIRST_OF_SUM, sector, sizeof(sector));
		if (memcmp(sector + SECOND_MARK, mark, MARK) == 0 &&
			read_folder(image, "", word_at(sector + MARK), word_at(sector + MARK + 4), 0) == 0)
			return PORT_DISC_IS;
		snprintf(why, size, "%s is cut short or damaged: the list of its files does not read. It has %.1f GB. "
			PORT_DISC_MAKE_AGAIN, name, GB(image->length));
		return PORT_DISC_BAD;
	}
	return PORT_DISC_NOT;
}

/* what a file is that has no part of the game's */
static enum port_disc_kind say_other(const struct port_disc_image *image, const unsigned char *first, const char *name,
	char *why, size_t size)
{
	unsigned char sector[6];
	/* The ISO 9660 mark in the 17th sector. A whole image of this game's
	   disc has it too, in the film part. */
	if (port_disc_read_at(image->descriptor, 16 * SECTOR, sector, sizeof(sector)) == (long)sizeof(sector) &&
		memcmp(sector + 1, "CD001", 5) == 0)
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

/* the order of the files in the list: their names', letters' case aside */
static int compare_names(const void *a, const void *b)
{
	return strcasecmp(((const struct port_disc_image_file *)a)->name, ((const struct port_disc_image_file *)b)->name);
}

/* Lists the game's files in an open file. path is the name in the sentences
   about a file that cannot be read, name the one in all others. */
static enum port_disc_kind read_image(struct port_disc_image *image, int descriptor, const char *path, const char *name,
	char *why, size_t size)
{
	unsigned char first[16] = {0};
	struct stat status;
	enum port_disc_kind kind = PORT_DISC_BAD;
	long got = -1;
	memset(image, 0, sizeof(*image));
	image->descriptor = descriptor;
	if (descriptor < 0 || fstat(descriptor, &status) != 0 ||
		(got = port_disc_read_at(descriptor, 0, first, sizeof(first))) < 0)
		say_unread(path, why, size);
	else if (got == 0)
		snprintf(why, size, "%s is empty. " PORT_DISC_MAKE_AGAIN, name);
	else if (!is_packed(first, name, why, size))
	{
		image->length = status.st_size;
		kind = read_game_part(image, name, why, size);
		if (kind == PORT_DISC_NOT)
			kind = say_other(image, first, name, why, size);
	}
	if (kind == PORT_DISC_IS && image->count)
		qsort(image->files, image->count, sizeof(*image->files), compare_names);
	if (kind != PORT_DISC_IS)
		port_disc_image_close(image);
	return kind;
}

/* the descriptor that a name such as "descriptor:57" gives; -1 for a file's name */
static int descriptor_in(const char *path)
{
	return strncmp(path, PORT_DISC_DESCRIPTOR, sizeof(PORT_DISC_DESCRIPTOR) - 1) == 0 ?
		atoi(path + sizeof(PORT_DISC_DESCRIPTOR) - 1) : -1;
}

/* a descriptor of its own for a file that is open already; -1 with errno set */
static int once_more(int descriptor)
{
#ifdef _WIN32
	(void)descriptor; /* no program hands one over there */
	errno = ENOENT;
	return -1;
#else
	return fcntl(descriptor, F_DUPFD_CLOEXEC, 0);
#endif
}

enum port_disc_kind port_disc_image_open(struct port_disc_image *image, const char *path, char *why, size_t size)
{
	const int given = descriptor_in(path);
	if (given >= 0)
		return read_image(image, once_more(given), "The disc image", "The disc image", why, size);
	return read_image(image, open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK), path, last_part(path), why, size);
}

enum port_disc_kind port_disc_image_read(struct port_disc_image *image, int descriptor, const char *name, char *why,
	size_t size)
{
	return read_image(image, descriptor, name, name, why, size);
}

void port_disc_image_close(struct port_disc_image *image)
{
	if (image->descriptor >= 0)
		close(image->descriptor);
	free(image->files);
	image->descriptor = -1;
	image->files = NULL;
	image->count = image->room = 0;
}

/* ---- its files ---- */

/* whether an open file is the image, by its length and the sector that names its first folder */
static int is_same_image(const struct port_disc_image *image, int descriptor)
{
	unsigned char sector[SECTOR];
	struct stat status;
	return fstat(descriptor, &status) == 0 && status.st_size == image->length &&
		port_disc_read_at(descriptor, image->base + DESCRIPTOR, sector, sizeof(sector)) == (long)sizeof(sector) &&
		summed(FIRST_OF_SUM, sector, sizeof(sector)) == image->first_sum;
}

int port_disc_image_again(const struct port_disc_image *image, const char *path)
{
	int descriptor, error;
	if (descriptor_in(path) >= 0)
		return once_more(image->descriptor);
	descriptor = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (descriptor < 0)
		return -1;
	errno = 0;
	if (is_same_image(image, descriptor))
		return descriptor;
	error = errno ? errno : ENOENT;
	close(descriptor);
	errno = error;
	return -1;
}

const struct port_disc_image_file *port_disc_image_find(const struct port_disc_image *image, const char *name)
{
	size_t i;
	for (i = 0; i < image->count; i++)
		if (strcasecmp(image->files[i].name, name) == 0)
			return &image->files[i];
	return NULL;
}

long long port_disc_image_place(const struct port_disc_image *image, const struct port_disc_image_file *file)
{
	return image->base + (long long)file->sector * SECTOR;
}
