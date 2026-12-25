/* port/graphics/graphics_shapes.c: the shapes a run drew with, kept in a
   file for the next run.

   A shape of pixel stage is made into a shader and a pipeline when a draw
   first needs it, and the frame waits for that: seconds in a level's first
   frames, a hundred milliseconds and more for each new shape after them.
   The host device's own cache of compiled code does not help with most of
   it. So the backend keeps each shape's key (numbers of its own: which
   steps the shader takes, the blend, the tests) in a file, and the next
   run makes them on a thread of its own while the game starts
   (vulkan/shapes_ahead.h, port_vk_shapes_main); a draw then finds its shape
   made. This file reads and writes the list; it knows a record as bytes.

   HALO2_PORT_SHAPES: a file's name; 0, no list; unset, shapes.bin in the
   port's own folder (paths.c's root: HALO2_PORT_ROOT, else the user's
   data folder's halo2-port) where that folder is there already. The file
   is the user's own and holds nothing the port ships.

   The file: a line that names it, a version, the record's size; then one
   entry after another: a hash of the rest of it, the number of the run
   that used it, the record. Each run adds the records it uses, once each,
   as it first uses them, so a run that is stopped keeps what it had. A
   record found again in a later entry has the later one's run and place.
   Read back, the last run's records come first, in the order that run
   first used them, then the run's before it. A file that has twice the
   entries it needs, or a damaged one, is written again from the good
   entries; a file of another version is started again; a file that does
   not begin with the line is not this list's, and is left alone (no list
   then). Two games at once may add to one file: an entry is written in one
   piece at the file's end. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_shapes.h"

#define PORT_SHAPES_NAME "halo2 port shapes\n"
#define PORT_SHAPES_VERSION 2u           /* one more when a key's numbers change their meaning */
#define PORT_SHAPES_BYTES 1024           /* a record's at most */

struct port_shapes_head
{
	char name[20];
	uint32_t version, bytes;
};

struct port_shapes_entry
{
	uint32_t hash, run;
	/* the record's bytes follow */
};

static char port_shapes_path[1024];
static FILE *port_shapes_file;           /* open to add to; NULL: no list */
static unsigned char *port_shapes_records;   /* those read, in the order they are given */
static size_t port_shapes_size;          /* a record's bytes */
static int port_shapes_count;
static uint32_t port_shapes_run;         /* this run's number */

static uint32_t port_shapes_hash(uint32_t run, void const *record, size_t size)
{
	return port_hash32((PORT_HASH32 ^ run) * 16777619u, record, size);
}

int port_shapes_wanted(void)
{
	char const *value = getenv("HALO2_PORT_SHAPES");
	return !(value && value[0] == '0' && !value[1]);
}

/* the file's name; 0 for no list */
static int port_shapes_named(void)
{
	char const *value = getenv("HALO2_PORT_SHAPES");
	if (!port_shapes_wanted())
		return 0;
	if (value && *value)
		return (size_t)snprintf(port_shapes_path, sizeof(port_shapes_path), "%s", value) < sizeof(port_shapes_path);
	return port_own_file(port_shapes_path, sizeof(port_shapes_path), "shapes.bin");
}

/* the entries read, for their order */
struct port_shapes_place
{
	uint32_t run;
	int at;
};

static int port_shapes_order(void const *a, void const *b)
{
	struct port_shapes_place const *x = a, *y = b;
	if (x->run != y->run)
		return x->run > y->run ? -1 : 1;
	return x->at < y->at ? -1 : x->at > y->at;
}

static int port_shapes_put(FILE *file, uint32_t run, void const *record)
{
	unsigned char bytes[sizeof(struct port_shapes_entry) + PORT_SHAPES_BYTES];
	struct port_shapes_entry entry;
	size_t size = sizeof(entry) + port_shapes_size;
	entry.run = run;
	entry.hash = port_shapes_hash(run, record, port_shapes_size);
	memcpy(bytes, &entry, sizeof(entry));
	memcpy(bytes + sizeof(entry), record, port_shapes_size);
	/* (given to the host at once, in one piece: the buffer is empty) */
	return fwrite(bytes, 1, size, file) == size && fflush(file) == 0;
}

static int port_shapes_put_head(FILE *file)
{
	struct port_shapes_head head;
	memset(&head, 0, sizeof(head));
	memcpy(head.name, PORT_SHAPES_NAME, sizeof(PORT_SHAPES_NAME));
	head.version = PORT_SHAPES_VERSION;
	head.bytes = (uint32_t)port_shapes_size;
	return fwrite(&head, 1, sizeof(head), file) == sizeof(head) && fflush(file) == 0;
}

/* whether a file that is not a whole list is one that was begun and never
   got its first line whole: cut off in it, or nothing but zeros (what some
   file systems leave of a file when the power goes). It holds nothing, and
   taken for somebody else's it would keep the list from ever being kept */
static int port_shapes_begun(FILE *file)
{
	static char const name[] = PORT_SHAPES_NAME;
	int c, named = 1, zero = 1;
	long at, size;
	if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0)
		return 0;
	for (at = 0; (c = fgetc(file)) != EOF && (named || zero); at++)
	{
		zero = zero && c == 0;
		named = named && at < (long)sizeof(struct port_shapes_head) && (at >= (long)sizeof(name) || c == (unsigned char)name[at]);
	}
	/* (a read that failed ended before the file does) */
	return at == size && (zero || named);
}

/* the entries without a first line that stands among them: two games that both
   find no file each begin it, and the second line would put every entry after
   it out of its place. How many bytes are left */
static size_t port_shapes_heads_out(unsigned char *bytes, size_t length, size_t step)
{
	size_t at = 0;
	while (length - at >= sizeof(struct port_shapes_head))
		if (!memcmp(bytes + at, PORT_SHAPES_NAME, sizeof(PORT_SHAPES_NAME)))
		{
			length -= sizeof(struct port_shapes_head);
			memmove(bytes + at, bytes + at + sizeof(struct port_shapes_head), length - at);
		}
		else if (length - at > step)
			at += step;
		else
			break;
	return length;
}

/* a list's file as it was read */
struct port_shapes_list
{
	unsigned char *bytes;    /* its entries, one after another, */
	int entries;             /* so many whole ones */
	int whole;               /* nothing in it is damaged, or of another version: it can be added to as it is */
	int foreign;             /* it is not the list's */
	int unread;              /* no memory for it: the file stays as it is */
};

/* the file's entries, STEP bytes each. No file yet is a whole list of none */
static void port_shapes_read(struct port_shapes_list *list, size_t step)
{
	struct port_shapes_head head;
	long end;
	FILE *file = fopen(port_shapes_path, "rb");
	memset(list, 0, sizeof(*list));
	list->whole = !file;
	if (!file)
		return;
	if (fread(&head, 1, sizeof(head), file) != sizeof(head) || memcmp(head.name, PORT_SHAPES_NAME, sizeof(PORT_SHAPES_NAME)))
		/* an empty file is taken, and one that was begun; any other is not the list's */
		list->foreign = !port_shapes_begun(file);
	else if (head.version != PORT_SHAPES_VERSION || head.bytes != (uint32_t)port_shapes_size)
		list->whole = 0;
	else if (fseek(file, 0, SEEK_END) != 0 || (end = ftell(file)) <= (long)sizeof(head) ||
		fseek(file, (long)sizeof(head), SEEK_SET) != 0)
		list->whole = 1;
	else
	{
		size_t const length = (size_t)end - sizeof(head);
		list->bytes = malloc(length);
		list->unread = !list->bytes;
		if (list->bytes && fread(list->bytes, 1, length, file) == length)
		{
			size_t const good = port_shapes_heads_out(list->bytes, length, step);
			list->entries = (int)(good / step);
			list->whole = good == length && good % step == 0;
		}
	}
	fclose(file);
}

/* the good entries, each record once, at its last place, the last run's first: how many */
static int port_shapes_choose(struct port_shapes_list *list, struct port_shapes_place *places, size_t step)
{
	size_t const size = port_shapes_size;
	int count = 0, i, k;
	for (i = list->entries - 1; i >= 0; i--)
	{
		unsigned char const *at = list->bytes + (size_t)i * step;
		struct port_shapes_entry entry;
		memcpy(&entry, at, sizeof(entry));
		if (entry.hash != port_shapes_hash(entry.run, at + sizeof(entry), size))
		{
			list->whole = 0;
			continue;
		}
		if (entry.run >= port_shapes_run)
			port_shapes_run = entry.run + 1;
		for (k = 0; k < count; k++)
			if (!memcmp(list->bytes + (size_t)places[k].at * step + sizeof(entry), at + sizeof(entry), size))
				break;
		if (k < count)
			continue;
		places[count].run = entry.run;
		places[count++].at = i;
	}
	if (count)
		qsort(places, (size_t)count, sizeof(*places), port_shapes_order);
	return count;
}

/* the file as it is, open to add to; one that is not there yet is begun */
static void port_shapes_go_on(void)
{
	port_shapes_file = fopen(port_shapes_path, "ab");
	if (port_shapes_file && fseek(port_shapes_file, 0, SEEK_END) == 0 && ftell(port_shapes_file) == 0 &&
		!port_shapes_put_head(port_shapes_file))
		port_shapes_end_file();
}

/* the file written again from the records kept, beside it and then put in its place, so that a run stopped here leaves
   the one or the other; open to add to then */
static void port_shapes_write_again(struct port_shapes_place const *places)
{
	char beside[sizeof(port_shapes_path) + 8];
	FILE *file;
	int put, i;
	snprintf(beside, sizeof(beside), "%s.new", port_shapes_path);
	file = fopen(beside, "wb");
	put = file && port_shapes_put_head(file);
	for (i = 0; i < port_shapes_count && put; i++)
		put = port_shapes_put(file, places[i].run, port_shapes_records + (size_t)i * port_shapes_size);
	if (file && fclose(file) != 0)
		put = 0;
	if (put && port_file_replace(beside, port_shapes_path))
		port_shapes_file = fopen(port_shapes_path, "ab");
	else if (file && !put)
		remove(beside);
}

/* the list read and opened to add to: the number of its records, size
   bytes each (port_shapes_at gives them), 0 with no list or an empty one.
   At most room of them, those used last */
int port_shapes_open(size_t size, int room)
{
	size_t const step = sizeof(struct port_shapes_entry) + size;
	struct port_shapes_list list;
	struct port_shapes_place *places;
	int i;
	port_shapes_close();
	if (size > PORT_SHAPES_BYTES || room <= 0 || !port_shapes_named())
		return 0;
	port_shapes_size = size;
	port_shapes_run = 1;
	port_shapes_read(&list, step);
	if (list.foreign)
	{
		port_graphics_note("graphics: the file named for the shapes holds something else: no shapes kept. Delete shapes.bin in "
			"the folder of the saves, or give HALO2_PORT_SHAPES another name");
		return 0;
	}
	places = malloc(((size_t)list.entries + 1) * sizeof(*places));
	if (places)
		port_shapes_count = port_shapes_choose(&list, places, step);
	else
		list.unread = 1;
	if (port_shapes_count > room)
	{
		port_shapes_count = room;
		list.whole = 0;
	}
	if (list.entries > 2 * port_shapes_count + 64)
		list.whole = 0;
	port_shapes_records = port_shapes_count ? malloc((size_t)port_shapes_count * size) : NULL;
	if (port_shapes_count && !port_shapes_records)
	{
		port_shapes_count = 0;
		list.unread = 1;
	}
	for (i = 0; i < port_shapes_count; i++)
		memcpy(port_shapes_records + (size_t)i * size,
			list.bytes + (size_t)places[i].at * step + sizeof(struct port_shapes_entry), size);
	if (list.whole || list.unread)
		port_shapes_go_on();
	else
		port_shapes_write_again(places);
	free(list.bytes);
	free(places);
	return port_shapes_count;
}

void port_shapes_end_file(void)
{
	if (port_shapes_file)
		fclose(port_shapes_file);
	port_shapes_file = NULL;
}

/* a record read, 0 the first to make */
void const *port_shapes_at(int i)
{
	return i >= 0 && i < port_shapes_count ? port_shapes_records + (size_t)i * port_shapes_size : NULL;
}

/* a record this run uses for the first time (the caller gives each once);
   nothing with no list, and no more after a write that failed */
void port_shapes_add(void const *record)
{
	if (port_shapes_file && !port_shapes_put(port_shapes_file, port_shapes_run, record))
		port_shapes_end_file();
}

void port_shapes_close(void)
{
	port_shapes_end_file();
	free(port_shapes_records);
	port_shapes_records = NULL;
	port_shapes_count = 0;
}
