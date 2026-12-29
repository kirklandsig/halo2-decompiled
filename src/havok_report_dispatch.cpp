// @flags /O2 /GL- /GX
// The default physics error handler formats reports even though the game discards them.

#include "havok_default_error_handler.h"
#include "havok_report_output_stubs.h"

// Writes the report as one line of text (file, line number, ID, title and message) and calls the function
// for its level. Level 0 reports an error. Levels 0 through 3 receive the text.
// Other levels call a function without it.
// Passing true to the stream constructor clears the buffer and reserves the last byte for a terminating zero.
// The stream discards text beyond the first 511 bytes.
// @retail 0x2d8080
void c_havok_default_error_handler::show(long level, char const *title, long id,
	char const *message, char const *file, long line, s_havok_boolean_flag unused_flag)
{
	char id_text[12];
	havok_string_format(id_text, "0x%x", id);
	char buffer[0x200];
	c_havok_text_stream stream(buffer, sizeof(buffer), true);
	stream.havok_text_stream_write_string(file)->append_character('(')->havok_text_stream_write_integer(line)
		->havok_text_stream_write_string("): [")->havok_text_stream_write_string(id_text)->havok_text_stream_write_string("] ")
		->havok_text_stream_write_string(title)->havok_text_stream_write_string(" : '")->havok_text_stream_write_string(message)
		->havok_text_stream_write_string("'\n");
	switch (level)
	{
	case 0: havok_ignore_level_zero_report(buffer); break;
	case 1: havok_ignore_level_one_report(buffer); break;
	case 2: havok_ignore_level_two_report(buffer); break;
	case 3: havok_ignore_level_three_report(buffer); break;
	default: havok_ignore_unknown_report_level(); break;
	}
}
