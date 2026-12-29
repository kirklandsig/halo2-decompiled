// @flags /O2 /GL-
// The recorder saves the labels to which the physics library's timing marks refer before copying the marks as a block.
// A timer mark pairs a label address with a time stamp. The first letter identifies the event.
// An opening header and a closing label pointer delimit the block.
#include "physlib_timing_label_store.h"
#include "physlib_timing_buffer.h"
#include "physlib_timer_marks.h"
#include "physlib_string_operations.h"
#include "physlib_memory_copy.h"

// The solver records a value after the M label, such as the number of constraint rows.
// Both forms of P carry just the label pointer.
#define k_physlib_value_mark_tag 'M'
#define k_physlib_uppercase_pointer_tag 'P'
#define k_physlib_lowercase_pointer_tag 'p'

enum
{
	k_physlib_timing_minimum_free_bytes = 0x400,
	k_physlib_value_mark_bytes = 8
};

struct s_physlib_timing_stream_header
{
	char const *label;
	char const *first_label;
	char const *second_label;
	long first_header_data_word;
	long second_header_data_word;
};

// Extends the byte array for the whole block and returns the start of its header.
// The marks occupy length bytes after the header. The closing label pointer takes
// another four bytes after the marks.
__forceinline char *physlib_timing_stream_append_space(s_physlib_bytes &bytes, long length)
{
	long offset = bytes.size;
	long needed = offset + length + (long)sizeof(s_physlib_timing_stream_header) + (long)sizeof(char const *);
	bytes.ensure_capacity(needed);
	char *start = bytes.data + offset;
	bytes.size = needed;
	return start;
}

static char const *g_physlib_timing_stream_open_label = "Ii";
extern char const g_physlib_timing_end_label[] = "Fd";
char const *g_physlib_timing_stream_close_label = g_physlib_timing_end_label;

// Saves the current marks as one block after copying any new labels.
// The first character of each label determines the mark size. An unknown tag, less than 1 KiB free,
// or too little space for the complete block stops the save. Labels already copied remain in the store.
// @retail 0x2d8ab0
void c_physlib_timing_recorder::physlib_timing_save_marks()
{
	char *end = g_physlib_timing_buffer_cursor;
	char *mark = g_physlib_timing_buffer_start;
	while (mark < end)
	{
		if ((bytes.capacity_and_flags & k_physlib_array_capacity_mask) -
			bytes.size < k_physlib_timing_minimum_free_bytes)
		{
			return;
		}
		// Every mark begins with the original label address.
		char const *label = *(char const **)mark;
		switch (*label)
		{
		case k_physlib_timer_end_tag:
		case k_physlib_list_part_tag:
		case k_physlib_timer_start_tag:
		case k_physlib_list_end_tag:
			physlib_timing_keep_label(label, 0);
			mark += (long)sizeof(s_physlib_timer_mark);
			break;
		case k_physlib_list_start_tag:
		{
			// The recorder reads a second string past the terminator even for a single literal, as in the original.
			// The total includes both null terminators. The last two calls each reread the label pointer.
			int total = physlib_string_get_length(label);
			total += physlib_string_get_length(((s_physlib_timer_mark *)mark)->label + total + 1) + 2;
			physlib_timing_keep_label(((s_physlib_timer_mark *)mark)->label, total);
			mark += (long)sizeof(s_physlib_timer_mark);
			break;
		}
		case k_physlib_value_mark_tag:
			physlib_timing_keep_label(label, 0);
			mark += k_physlib_value_mark_bytes;
			break;
		case k_physlib_uppercase_pointer_tag:
			// The P and p cases stay separate to match the original's code. Each mark consists of the label pointer
			// alone.
			physlib_timing_keep_label(label, 0);
			mark += (long)sizeof(char const *);
			break;
		case k_physlib_lowercase_pointer_tag:
			physlib_timing_keep_label(label, 0);
			mark += (long)sizeof(char const *);
			break;
		default:
			return;
		}
	}

	// Save the four labels used by the block itself before measuring the space left for it.
	physlib_timing_keep_label(g_physlib_timing_stream_close_label, 0);
	physlib_timing_keep_label(g_physlib_timing_stream_open_label, 0);
	physlib_timing_keep_label(first_label, 0);
	physlib_timing_keep_label(second_label, 0);

	long room = (bytes.capacity_and_flags & k_physlib_array_capacity_mask) - bytes.size;
	if (room < k_physlib_timing_minimum_free_bytes)
	{
		return;
	}
	long length = g_physlib_timing_buffer_cursor - g_physlib_timing_buffer_start;
	if (room < length + (long)sizeof(s_physlib_timing_stream_header) + (long)sizeof(char const *))
	{
		return;
	}
	s_physlib_timing_stream_header *header = (s_physlib_timing_stream_header *)physlib_timing_stream_append_space(bytes, length);
	header->label = g_physlib_timing_stream_open_label;
	header->first_label = first_label;
	header->second_label = second_label;
	header->first_header_data_word = first_header_data_word;
	header->second_header_data_word = second_header_data_word;
	physlib_memory_copy_bytes(header + 1, g_physlib_timing_buffer_start, length);
	*(char const **)((char *)(header + 1) + length) = g_physlib_timing_stream_close_label;
}
