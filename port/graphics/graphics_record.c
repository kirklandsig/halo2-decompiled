/* port/graphics/graphics_record.c: the device's optional recorder for methods
   the game writes directly into the push buffer. HALO2_PORT_PUSH_RECORD
   names the output file. Recording is off by default.

   Start with port_record_reserve to see how the recorder separates writers.
   port_record_read counts the headers and data in each block.
   port_record_write saves the counts.

   To identify each writer, set the limit at the buffer's start and the
   push pointer 0x80 words beyond it. This forces a space request even
   for push_buffer_reserve, which allows writes past the limit. The return
   address of the request identifies the caller in the image's symbols.
   Read the words at the next request, at each present and on buffer release.

   A block can contain several headers, each followed by its data words.
   Bits 2 to 12 give the method address, 13 to 15 the subchannel and
   18 to 28 the data word count. Bit 30 sends every word to the same
   method, as for an inline vertex array. If bit 0, 1, 29 or 31 is set,
   or the data would run past the block, count the header and the rest
   of the block as unread.

   Each row groups headers by writer, starting method, subchannel and
   bit 30. It counts occurrences, data words and frames, and records the
   values of one-word writes below 32 as a bit mask. Write the table on
   presents at most once per clock second, on buffer release and at exit. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_core.h"

#define PORT_RECORD_ROWS 1024

struct port_record_row
{
	uintptr_t writer;
	DWORD method;         /* the address, with the subchannel in bits 13 to 15 */
	DWORD same_method;    /* bit 30 of the header */
	DWORD count_min, count_max;
	unsigned long long times, data_words;
	unsigned long frames, last_frame, in_frame, most_in_frame;
	DWORD small_values;   /* one-word methods: a bit per value below 32 */
	int large_values;     /* one-word methods: a value of 32 or more was seen */
};

static struct
{
	int active;
	char path[1024];
	uintptr_t writer;     /* the writer of the current block */
	DWORD *block;         /* where it starts */
	unsigned long frame;
	unsigned long long requests, words, unread_words, blocks;
	time_t written;
	int rows;
	struct port_record_row row[PORT_RECORD_ROWS];
	unsigned long missed_lookups;
} port_record;

int port_record_active(void)
{
	return port_record.active;
}

static void port_record_write(void);

static void port_record_at_exit(void)
{
	if (port_record.active)
		port_record_write();
}

/* Starts recording when HALO2_PORT_PUSH_RECORD names an output file and the path fits in the recorder's buffer.
   Later push buffers share the first recording's file and counts. */
void port_record_open(void)
{
	char const *path = getenv("HALO2_PORT_PUSH_RECORD");
	if (!path || !*path || strlen(path) >= sizeof port_record.path)
		return;
	if (!port_record.active)
	{
		memset(&port_record, 0, sizeof port_record);
		strcpy(port_record.path, path);
		port_record.active = 1;
		atexit(port_record_at_exit);
	}
}

/* Return the matching row or create one. METHOD includes the subchannel.
   If no row matches and the table is full, count the missed lookup and return NULL. */
static struct port_record_row *port_record_row_for(uintptr_t writer, DWORD method, DWORD same_method)
{
	int i;
	for (i = 0; i < port_record.rows; i++)
	{
		struct port_record_row *row = &port_record.row[i];
		if (row->writer == writer && row->method == method && row->same_method == same_method)
			return row;
	}
	if (port_record.rows == PORT_RECORD_ROWS)
	{
		port_record.missed_lookups++;
		return NULL;
	}
	memset(&port_record.row[port_record.rows], 0, sizeof port_record.row[0]);
	port_record.row[port_record.rows].writer = writer;
	port_record.row[port_record.rows].method = method;
	port_record.row[port_record.rows].same_method = same_method;
	port_record.row[port_record.rows].last_frame = (unsigned long)-1;
	return &port_record.row[port_record.rows++];
}

/* Counts the method headers and their data in WRITER's block [WORD, END).
   The file header describes the bit fields. */
static void port_record_read(uintptr_t writer, DWORD const *word, DWORD const *end)
{
	port_record.blocks++;
	while (word < end)
	{
		DWORD header = *word;
		DWORD count = port_push_word_count(header);
		struct port_record_row *row;
		if ((header & PORT_PUSH_UNSUPPORTED) || word + 1 + count > end)
		{
			port_record.unread_words += (unsigned long long)(end - word);
			return;
		}
		row = port_record_row_for(writer, header & 0xfffc, header & D3DPUSH_NOINCREMENT_FLAG);
		if (row)
		{
			if (!row->times || count < row->count_min)
				row->count_min = count;
			if (count > row->count_max)
				row->count_max = count;
			row->times++;
			row->data_words += count;
			if (row->last_frame != port_record.frame)
			{
				row->last_frame = port_record.frame;
				row->frames++;
				row->in_frame = 0;
			}
			if (++row->in_frame > row->most_in_frame)
				row->most_in_frame = row->in_frame;
			if (count == 1)
			{
				if (word[1] < 32)
					row->small_values |= 1u << word[1];
				else
					row->large_values = 1;
			}
		}
		port_record.words += 1 + count;
		word += 1 + count;
	}
}

/* Counts the current writer's words up to the device's push pointer.
   Advances BLOCK so the next flush cannot count them twice. */
static void port_record_flush(void)
{
	struct port_device_words *device = port_device_words();
	DWORD *end;
	if (!device || !port_record.block || !port_graphics.push_start)
		return;
	end = PORT_LOAD(DWORD *, device->push);
	if (end > port_record.block && end <= port_graphics.push_start + port_graphics.push_words)
		port_record_read(port_record.writer, port_record.block, end);
	port_record.block = end;
}

/* Start WRITER's block beyond the limit so the next writer must request space. */
static inline __attribute__((always_inline)) DWORD *port_record_begin_block(struct port_device_words *device, void *writer)
{
	device->push = PORT_STORE(port_graphics.push_start + PORT_RECORD_HEADROOM_WORDS);
	device->push_limit = PORT_STORE(port_graphics.push_start);
	port_record.block = PORT_LOAD(DWORD *, device->push);
	port_record.writer = (uintptr_t)writer;
	return port_record.block;
}

/* Finishes the previous block and reserves WORDS for the caller whose
   return address is WRITER. The buffer may move. Returns the new push pointer or NULL.
   The buffer has room for the headroom before the words. After them it has room for
   the one word that push_buffer_reserve checks beyond its request
   (PORT_PUSH_CHECK_WORDS in graphics_push.c) and for two slack regions. */
DWORD *port_record_reserve(void *writer, DWORD words)
{
	struct port_device_words *device = port_device_words();
	DWORD need;
	if (!device || !port_graphics.push_start)
		return NULL;
	port_record_flush();
	port_record.requests++;
	need = PORT_RECORD_HEADROOM_WORDS + words + 1 + 2 * PORT_PUSH_SLACK_WORDS;
	if (need > port_graphics.push_words)
	{
		DWORD *bigger = calloc(need, sizeof(DWORD));
		if (!bigger)
			return NULL;
		free(port_graphics.push_start);
		port_graphics.push_start = bigger;
		port_graphics.push_words = need;
	}
	return port_record_begin_block(device, writer);
}

/* the push buffer has just been made: a block starts, with no request seen yet (writer 0) */
void port_record_start(void)
{
	struct port_device_words *device = port_device_words();
	if (!port_record.active || !device || !port_graphics.push_start)
		return;
	port_record_begin_block(device, NULL);
}

/* Counts the words written so far in the frame being presented and starts the
   next frame. Writes the table too, at most once in a clock second. */
void port_record_frame(void)
{
	time_t now;
	if (!port_record.active)
		return;
	port_record_flush();
	port_record.frame++;
	now = time(NULL);
	if (now != port_record.written)
	{
		port_record.written = now;
		port_record_write();
	}
}

/* Counts the last words and writes the table before the push buffer is freed.
   Keeps the table for later buffers. */
void port_record_close(void)
{
	if (!port_record.active)
		return;
	port_record_flush();
	port_record.block = NULL;
	port_record_write();
}

/* Write the table to FILE. Return 0 if any fprintf fails. */
static int port_record_table(FILE *file)
{
	int i, whole;
	whole = fprintf(file, "# what the game wrote into the push buffer itself (port/graphics/graphics_record.c)\n") > 0;
	whole &= fprintf(file, "# frames %lu, space requests %llu, blocks %llu, words read %llu, words not read %llu, "
		"headers with no row left %lu\n", port_record.frame, port_record.requests, port_record.blocks, port_record.words,
		port_record.unread_words, port_record.missed_lookups) > 0;
	whole &= fprintf(file, "writer\tmethod\tsubchannel\tsame_method\tcount_min\tcount_max\ttimes\tdata_words\tframes\t"
		"most_in_a_frame\tsmall_values\tlarge_values\n") > 0;
	for (i = 0; i < port_record.rows; i++)
	{
		struct port_record_row const *row = &port_record.row[i];
		whole &= fprintf(file, "0x%08lx\t0x%04lx\t%lu\t%d\t%lu\t%lu\t%llu\t%llu\t%lu\t%lu\t0x%08lx\t%d\n",
			(unsigned long)row->writer, (unsigned long)(row->method & 0x1ffc), (unsigned long)((row->method >> 13) & 7),
			row->same_method ? 1 : 0, (unsigned long)row->count_min, (unsigned long)row->count_max, row->times,
			row->data_words, row->frames, row->most_in_frame, (unsigned long)row->small_values, row->large_values) > 0;
	}
	return whole;
}

/* Write to a temporary file. Replace the previous table only if every
   write and the close succeed. A full disk may show up only at close. */
static void port_record_write(void)
{
	char beside[sizeof port_record.path + 8];
	FILE *file;
	int whole;
	snprintf(beside, sizeof beside, "%s.new", port_record.path);
	file = fopen(beside, "w");
	if (file)
	{
		whole = port_record_table(file);
		if (fclose(file) != 0 || !whole)
			remove(beside);
		else if (port_file_replace(beside, port_record.path))
			return;
	}
	port_graphics_note("graphics: the table of HALO2_PORT_PUSH_RECORD could not be written");
}
