// @flags /O2 /GL-
// Havok (third-party physics library): the timing stream saved: the label of
// every mark is kept once (havok_timing_keep_label), and the stream itself is then copied
// whole, between a header and an end label, after the kept strings.
#include "havok_growable_array.h"
#include "havok_timing_buffer.h"
#include "havok_string_operations.h"

struct s_havok_kept_label
{
	char const *text;
	char const *key;
};

ELEMENTS_2D91D0(s_havok_labels, s_havok_kept_label);
ELEMENTS_2D91D0(s_havok_bytes, char);

// what comes before the saved stream
struct s_havok_timing_stream_header
{
	char const *label;
	char const *field_20;
	char const *field_24;
	long field_18;
	long field_1c;
};

// room for the header and the `length` bytes that follow it, and where they
// start
__forceinline char *havok_timing_stream_append_space(s_havok_bytes &bytes, long length)
{
	long offset = bytes.size;
	long needed = offset + length + (long)sizeof(s_havok_timing_stream_header) + 4;
	bytes.ensure_capacity(needed);
	char *start = bytes.data + offset;
	bytes.size = needed;
	return start;
}

class c_havok_timing_label_store
{
public:
	s_havok_labels names;
	s_havok_bytes bytes;

	void havok_timing_keep_label(char const *text, unsigned int length);
};

// the labels that open and close a saved stream
static char const *g_havok_timing_stream_open_label = "Ii";
extern char const g_havok_timing_end_label[] = "Fd";
char const *g_havok_timing_stream_close_label = g_havok_timing_end_label;

class c_havok_timing_recorder : public c_havok_timing_label_store
{
public:
	long field_18;
	long field_1c;
	char const *field_20;
	char const *field_24;

	void havok_timing_save_marks();
};

// each mark's label kept, a mark's size read from its label's first letter;
// a full block, or a label not known, ends the saving
// @retail 0x2d8ab0
void c_havok_timing_recorder::havok_timing_save_marks()
{
	char *end = g_havok_timing_buffer_cursor;
	char *mark = g_havok_timing_buffer_start;
	while (mark < end)
	{
		if ((bytes.capacity_and_flags & 0x7fffffff) - bytes.size < 0x400)
		{
			return;
		}
		char const *label = *(char const **)mark;
		switch (*label)
		{
		case 'E':
		case 'S':
		case 'T':
		case 'l':
			havok_timing_keep_label(label, 0);
			mark += 12;
			break;
		case 'L':
		{
			// two strings, one after the other: the length of both and of
			// the two bytes between them
			int total = havok_string_get_length(label);
			total += havok_string_get_length(*(char const **)mark + total + 1) + 2;
			havok_timing_keep_label(*(char const **)mark, total);
			mark += 12;
			break;
		}
		case 'M':
			havok_timing_keep_label(label, 0);
			mark += 8;
			break;
		case 'P':
			// a push mark (retail has a block of its own for each of the two)
			havok_timing_keep_label(label, 0);
			mark += 4;
			break;
		case 'p':
			havok_timing_keep_label(label, 0);
			mark += 4;
			break;
		default:
			return;
		}
	}
	havok_timing_keep_label(g_havok_timing_stream_close_label, 0);
	havok_timing_keep_label(g_havok_timing_stream_open_label, 0);
	havok_timing_keep_label(field_20, 0);
	havok_timing_keep_label(field_24, 0);
	long room = (bytes.capacity_and_flags & 0x7fffffff) - bytes.size;
	if (room < 0x400)
	{
		return;
	}
	long length = g_havok_timing_buffer_cursor - g_havok_timing_buffer_start;
	if (room < length + (long)sizeof(s_havok_timing_stream_header) + 4)
	{
		return;
	}
	s_havok_timing_stream_header *header = (s_havok_timing_stream_header *)havok_timing_stream_append_space(bytes, length);
	header->label = g_havok_timing_stream_open_label;
	header->field_20 = field_20;
	header->field_24 = field_24;
	header->field_18 = field_18;
	header->field_1c = field_1c;
	havok_memory_copy_bytes(header + 1, g_havok_timing_buffer_start, length);
	*(char const **)((char *)(header + 1) + length) = g_havok_timing_stream_close_label;
}
