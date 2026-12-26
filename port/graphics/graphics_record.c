/* port/graphics/graphics_record.c: the push recorder. It keeps a table of the words that the game writes into the push
   buffer itself, past every call of the device: which of its functions wrote which method, how often and with how many
   words. Off unless HALO2_PORT_PUSH_RECORD names a file for the table.

   How each block of words is caught: while recording, every pointer the device hands out for the push buffer lies 0x80
   words above the buffer's start, and the limit lies at the start. So the game's own space checks always ask the device
   (immediate_primitive_end and immediate_draw_line_strip test the pointer against the limit; push_buffer_reserve and the
   visibility tests in render_filters_and_visibility.cpp need pointer + count + 1 < limit + 0x80 words), and
   push_buffer_draw_vertices asks every time anyway. Each block then follows a space request, whose return address names
   the function that wrote it. It is read when the next request comes, at each presented frame and when the device goes.

   How a block is read, as the graphics unit reads it: a header word (bits 0 and 1 clear) gives the method's address in
   bits 2 to 12, the subchannel in bits 13 to 15, the number of data words in bits 18 to 28, and in bit 30 that every data
   word goes to the same method (the game sets it with its inline vertex array); the data words follow. A word with bit 0,
   1, 29 or 31 set is no header the game writes, and the rest of the block is counted as unread.

   The table has a row for each writer, method, subchannel and flag: the counts of data words seen, how many times, in how
   many frames, and the small values of one-word methods (a bit for each value below 32). Writers are code addresses in the
   running image; the image's symbols name the functions. The file is written anew at most once a second, when the device
   goes and at the end. */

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
	unsigned long dropped_rows;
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

/* at each push buffer's creation. The recorder starts with the first one, and goes on with the later ones */
void port_record_open(void)
{
	static int registered;
	char const *path = getenv("HALO2_PORT_PUSH_RECORD");
	if (!path || !*path || strlen(path) >= sizeof port_record.path)
		return;
	if (!port_record.active)
	{
		memset(&port_record, 0, sizeof port_record);
		strcpy(port_record.path, path);
		port_record.active = 1;
	}
	if (!registered)
	{
		registered = 1;
		atexit(port_record_at_exit);
	}
}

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
		port_record.dropped_rows++;
		return NULL;
	}
	memset(&port_record.row[port_record.rows], 0, sizeof port_record.row[0]);
	port_record.row[port_record.rows].writer = writer;
	port_record.row[port_record.rows].method = method;
	port_record.row[port_record.rows].same_method = same_method;
	port_record.row[port_record.rows].last_frame = (unsigned long)-1;
	return &port_record.row[port_record.rows++];
}

/* one block of the game's words, counted (the bits: the head of this file) */
static void port_record_read(uintptr_t writer, DWORD const *word, DWORD const *end)
{
	port_record.blocks++;
	while (word < end)
	{
		DWORD header = *word;
		DWORD count = (header >> 18) & 0x7ff;
		struct port_record_row *row;
		if ((header & 0xa0000003) || word + 1 + count > end)
		{
			port_record.unread_words += (unsigned long long)(end - word);
			return;
		}
		row = port_record_row_for(writer, header & 0xfffc, header & 0x40000000);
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

/* the words written since the block began, counted for its writer */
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

/* a pointer with room for that many words, for the writer at that return address */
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
	device->push = PORT_STORE(port_graphics.push_start + PORT_RECORD_HEADROOM_WORDS);
	device->push_limit = PORT_STORE(port_graphics.push_start);
	port_record.block = PORT_LOAD(DWORD *, device->push);
	port_record.writer = (uintptr_t)writer;
	return PORT_LOAD(DWORD *, device->push);
}

/* the push buffer has just been made: a block starts, with no request seen yet (writer 0) */
void port_record_start(void)
{
	struct port_device_words *device = port_device_words();
	if (!port_record.active || !device || !port_graphics.push_start)
		return;
	device->push = PORT_STORE(port_graphics.push_start + PORT_RECORD_HEADROOM_WORDS);
	device->push_limit = PORT_STORE(port_graphics.push_start);
	port_record.block = PORT_LOAD(DWORD *, device->push);
	port_record.writer = 0;
}

/* a presented frame: the words so far belong to it */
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

/* the device goes: the last words, and the table */
void port_record_close(void)
{
	if (!port_record.active)
		return;
	port_record_flush();
	port_record.block = NULL;
	port_record_write();
}

/* the table's lines; 0 where one did not go through */
static int port_record_table(FILE *file)
{
	int i, whole;
	whole = fprintf(file, "# what the game wrote into the push buffer itself (port/graphics/graphics_record.c)\n") > 0;
	whole &= fprintf(file, "# frames %lu, space requests %llu, blocks %llu, words read %llu, words not read %llu, "
		"rows dropped %lu\n", port_record.frame, port_record.requests, port_record.blocks, port_record.words,
		port_record.unread_words, port_record.dropped_rows) > 0;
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

/* the table written beside the one before, whose name and place it takes only when all of it is on the disk: a full disk
   shows in a line or at the close alone */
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
		if (fclose(file) == 0 && whole && port_file_replace(beside, port_record.path))
			return;
		remove(beside);
	}
	port_graphics_note("graphics: the table of HALO2_PORT_PUSH_RECORD could not be written");
}
