/* port/graphics/graphics_shapes.c saves the shapes used by earlier runs so the Vulkan backend can
   build pipelines before their first draw. A shape is the set of draw states that determines the
   shaders and pipeline. Each fixed-size record contains their keys (struct port_vk_shape_record in vulkan/shapes_ahead.h).

   Start with port_shapes_open to see how the list is read and repaired.
   port_shapes_choose selects and orders the records to keep. port_shapes_add appends
   records as this run uses them.

   HALO2_PORT_SHAPES names the file. Set it to 0 to disable the list. The default is shapes.bin
   in the port's own folder if that folder exists. The keys include the game's pixel program words. */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_shapes.h"

#define PORT_SHAPES_NAME "halo2 port shapes\n"
#define PORT_SHAPES_VERSION 2u           /* one more when a key's numbers change their meaning */
#define PORT_SHAPES_BYTES 1024           /* a record's at most */

/* Compact the list when its entry count exceeds this allowance for repeated records. */
#define PORT_SHAPES_ENTRIES_PER_RECORD 2
#define PORT_SHAPES_EXTRA_ENTRIES 64

/* A file header precedes the entries. Each entry contains a hash, a run number and the record bytes.
   Append and flush each entry in one piece so concurrent runs can share the file and an interrupted
   run keeps its earlier entries. The last valid entry for a record determines its run and position.

   Rebuild damaged or oversized lists from the good records. Start afresh if the version or record
   size differs. Only replace an unrecognized file if port_shapes_begun takes it for an incomplete list. */
struct port_shapes_head
{
	char name[20];
	uint32_t version, bytes;             /* bytes: the size of one record */
};

struct port_shapes_entry
{
	uint32_t hash;                       /* of the run and the record */
	uint32_t run;                        /* the number of the run that used it */
};

static char port_shapes_path[1024];
static FILE *port_shapes_file;           /* NULL disables appends. Previously read records remain available. */
static unsigned char *port_shapes_records;   /* those read, in the order they are given */
static size_t port_shapes_size;          /* a record's bytes */
static int port_shapes_count;
static uint32_t port_shapes_run;         /* this run's number */

/* Mix the whole run number in one FNV-1a step, then hash the record byte by byte. */
static uint32_t port_shapes_hash(uint32_t run, void const *record, size_t size)
{
	uint32_t const fnv_prime = 16777619u;
	return port_hash32((PORT_HASH32 ^ run) * fnv_prime, record, size);
}

int port_shapes_wanted(void)
{
	char const *value = getenv("HALO2_PORT_SHAPES");
	return !(value && value[0] == '0' && !value[1]);
}

/* Set port_shapes_path and return 1 if the list is enabled and its path is available.
   Return 0 if the list is disabled or the path cannot be set. */
static int port_shapes_named(void)
{
	char const *value = getenv("HALO2_PORT_SHAPES");
	if (!port_shapes_wanted())
		return 0;
	if (value && *value)
		return (size_t)snprintf(port_shapes_path, sizeof(port_shapes_path), "%s", value) < sizeof(port_shapes_path);
	return port_own_file(port_shapes_path, sizeof(port_shapes_path), "shapes.bin");
}

/* an entry read: its run and its number in the file */
struct port_shapes_place
{
	uint32_t run;
	int at;
};

/* (for qsort) newest run first, in file order within each run */
static int port_shapes_order(void const *a, void const *b)
{
	struct port_shapes_place const *x = a, *y = b;
	if (x->run != y->run)
		return x->run > y->run ? -1 : 1;
	return x->at < y->at ? -1 : x->at > y->at;
}

/* Write one entry and flush the file. Return 1 if both operations succeed,
   or 0 if the write is short or the flush fails. */
static int port_shapes_put(FILE *file, uint32_t run, void const *record)
{
	unsigned char bytes[sizeof(struct port_shapes_entry) + PORT_SHAPES_BYTES];
	struct port_shapes_entry entry;
	size_t size = sizeof(entry) + port_shapes_size;
	entry.run = run;
	entry.hash = port_shapes_hash(run, record, port_shapes_size);
	memcpy(bytes, &entry, sizeof(entry));
	memcpy(bytes + sizeof(entry), record, port_shapes_size);
	/* Write the whole entry in one fwrite call and flush it before the next entry.
	   This reduces the chance that concurrent appends split an entry. */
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

/* Checks whether the file looks like an interrupted first write and can be replaced.
   The whole file must be empty, all zeros or at most one header long with the available name bytes correct. */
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
		named = named && at < (long)sizeof(struct port_shapes_head) &&
			(at >= (long)sizeof(name) || c == (unsigned char)name[at]);
	}
	/* (a read that failed ended before the file does) */
	return at == size && (zero || named);
}

/* Removes extra headers at entry boundaries in place and returns the remaining byte count.
   Two runs can each write a header when both find an empty file. */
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
	unsigned char *bytes;    /* its entries, one after another */
	int entries;             /* how many whole ones */
	int needs_rewrite;       /* replace the file with just the records kept */
	int foreign;             /* the file belongs to something else */
	int unread;              /* allocation failed, so allow appends but skip the rewrite */
};

/* Reads the shape list in entries of step bytes each, keeping complete entries from a short read.
   A missing file counts as an empty list ready for appends. Return 0 for
   any other open failure because the file may belong to something else. */
static int port_shapes_read(struct port_shapes_list *list, size_t step)
{
	struct port_shapes_head head;
	long end;
	FILE *file;
	memset(list, 0, sizeof(*list));
	file = fopen(port_shapes_path, "rb");
	if (!file)
		return errno == ENOENT;
	if (fread(&head, 1, sizeof(head), file) != sizeof(head) ||
		memcmp(head.name, PORT_SHAPES_NAME, sizeof(PORT_SHAPES_NAME)))
	{
		list->foreign = !port_shapes_begun(file);
		list->needs_rewrite = !list->foreign;
	}
	else if (head.version != PORT_SHAPES_VERSION || head.bytes != (uint32_t)port_shapes_size)
		list->needs_rewrite = 1;
	else if (fseek(file, 0, SEEK_END) == 0 && (end = ftell(file)) > (long)sizeof(head) &&
		fseek(file, (long)sizeof(head), SEEK_SET) == 0)
	{
		size_t const length = (size_t)end - sizeof(head);
		size_t good = 0;
		list->bytes = malloc(length);
		list->unread = !list->bytes;
		if (list->bytes)
			good = port_shapes_heads_out(list->bytes, fread(list->bytes, 1, length, file), step);
		list->entries = (int)(good / step);
		list->needs_rewrite = good != length || good % step != 0;
	}
	fclose(file);
	return 1;
}

/* Keeps the last valid entry for each record, newest run first and in file order within each run.
   Sets the next run number and returns the number of distinct records. */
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
			list->needs_rewrite = 1;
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

/* no more are added */
static void port_shapes_end_file(void)
{
	if (port_shapes_file)
		fclose(port_shapes_file);
	port_shapes_file = NULL;
}

/* the file as it is, open to add to; one that is not there yet is begun */
static void port_shapes_open_for_append(void)
{
	port_shapes_file = fopen(port_shapes_path, "ab");
	if (port_shapes_file && fseek(port_shapes_file, 0, SEEK_END) == 0 && ftell(port_shapes_file) == 0 &&
		!port_shapes_put_head(port_shapes_file))
		port_shapes_end_file();
}

/* Rewrite the list from the records kept in memory. Write a separate file
   beside the original and replace the original only when the new file is
   complete. An interruption then leaves either the old list or the new one.
   After replacement, try to reopen the list for appends. If the rewrite
   or reopening fails, the records in memory remain available without appends. */
static void port_shapes_write_again(struct port_shapes_place const *places)
{
	char beside[sizeof(port_shapes_path) + 24];
	FILE *file;
	int write_ok, i;
	if (!port_cache_path(beside, sizeof(beside), port_shapes_path))
		return;
	file = fopen(beside, "wb");
	write_ok = file && port_shapes_put_head(file);
	for (i = 0; i < port_shapes_count && write_ok; i++)
		write_ok = port_shapes_put(file, places[i].run, port_shapes_records + (size_t)i * port_shapes_size);
	if (file && fclose(file) != 0)
		write_ok = 0;
	if (write_ok && port_file_replace(beside, port_shapes_path))
		port_shapes_file = fopen(port_shapes_path, "ab");
	else if (file && !write_ok)
		remove(beside);
}

/* Reads the shape list and tries to open it for appends. Keeps up to room distinct records of size bytes each
   for port_shapes_at, favoring the most recent runs. Returns the number kept, zero for a new file.
   It also returns zero if the list is off or the file belongs to something else.
   port_shapes_add then adds nothing. */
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
	if (!port_shapes_read(&list, step))
		return 0;
	if (list.foreign)
	{
		port_graphics_note(
			"graphics: the file named for the shapes holds something else: no shapes kept. Delete shapes.bin in "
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
		list.needs_rewrite = 1;
	}
	if (list.entries > PORT_SHAPES_ENTRIES_PER_RECORD * port_shapes_count + PORT_SHAPES_EXTRA_ENTRIES)
		list.needs_rewrite = 1;
	port_shapes_records = port_shapes_count ? malloc((size_t)port_shapes_count * size) : NULL;
	if (port_shapes_count && !port_shapes_records)
	{
		port_shapes_count = 0;
		list.unread = 1;
	}
	for (i = 0; i < port_shapes_count; i++)
		memcpy(port_shapes_records + (size_t)i * size,
			list.bytes + (size_t)places[i].at * step + sizeof(struct port_shapes_entry), size);
	if (list.needs_rewrite && !list.unread)
		port_shapes_write_again(places);
	else
		port_shapes_open_for_append();
	free(list.bytes);
	free(places);
	return port_shapes_count;
}

void const *port_shapes_at(int i)
{
	return i >= 0 && i < port_shapes_count ? port_shapes_records + (size_t)i * port_shapes_size : NULL;
}

/* Appends a shape record for this run. The caller handles duplicate records.
   Nothing is added with no open list or after a failed write. */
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
