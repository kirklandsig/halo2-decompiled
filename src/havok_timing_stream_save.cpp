// @flags /O2 /GL-
// The recorder saves the labels referenced by Havok timing marks before copying the marks as a block.
// An opening header and a closing label pointer delimit the block.
#include "havok_growable_array.h"
#include "havok_timing_buffer.h"
#include "havok_string_operations.h"
#include "havok_memory_copy.h"

struct s_havok_kept_label
{
	char const *text;
	char const *key;
};

HAVOK_GROWABLE_ARRAY(s_havok_labels, s_havok_kept_label);
HAVOK_GROWABLE_ARRAY(s_havok_bytes, char);

struct s_havok_timing_stream_header
{
	char const *label;
	char const *first_label;
	char const *second_label;
	long first_recorder_word;
	long second_recorder_word;
};

// Reserve four bytes after the marks for the closing label pointer.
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

static char const *g_havok_timing_stream_open_label = "Ii";
extern char const g_havok_timing_end_label[] = "Fd";
char const *g_havok_timing_stream_close_label = g_havok_timing_end_label;

class c_havok_timing_recorder : public c_havok_timing_label_store
{
public:
	long field_18;
	long field_1c;
	char const *first_label;
	char const *second_label;

	void havok_timing_save_marks();
};

// The first character of each label determines the mark size. An unknown tag, less than 1 KiB free,
// or too little space for the complete block stops the save. Labels already copied remain in the store.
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
			// An L mark points to two consecutive strings. Their combined length includes both terminators.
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
			// The P and p cases stay separate to match the original's code. Each mark consists of the label pointer
			// alone.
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

	// Save the four labels used by the block itself before measuring the space left for it.
	havok_timing_keep_label(g_havok_timing_stream_close_label, 0);
	havok_timing_keep_label(g_havok_timing_stream_open_label, 0);
	havok_timing_keep_label(first_label, 0);
	havok_timing_keep_label(second_label, 0);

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
	header->first_label = first_label;
	header->second_label = second_label;
	header->first_recorder_word = field_18;
	header->second_recorder_word = field_1c;
	havok_memory_copy_bytes(header + 1, g_havok_timing_buffer_start, length);
	*(char const **)((char *)(header + 1) + length) = g_havok_timing_stream_close_label;
}
