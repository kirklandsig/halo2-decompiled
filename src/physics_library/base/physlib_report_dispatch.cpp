// @flags /O2 /GL- /GX
// The default physics error handler formats reports even though the game discards them.

#include "physlib_default_error_handler.h"
#include "physlib_report_output_stubs.h"

// Writes the report as one line of text (file, line number, ID, title and message) and calls the function
// for its level. Level 0 reports an error. Levels 0 through 3 receive the text.
// Other levels call a function without it.
// Passing true to the stream constructor clears the buffer and reserves the last byte for a terminating zero.
// The stream discards text beyond the first 511 bytes.
// @retail 0x2d8080
void c_physlib_default_error_handler::show(long level, char const *title, long id,
	char const *message, char const *file, long line, s_physlib_boolean_flag unused_flag)
{
	char id_text[12];
	physlib_string_format(id_text, "0x%x", id);
	char buffer[0x200];
	c_physlib_text_stream stream(buffer, sizeof(buffer), true);
	stream.physlib_text_stream_write_string(file)->append_character('(')->physlib_text_stream_write_integer(line)
		->physlib_text_stream_write_string("): [")->physlib_text_stream_write_string(id_text)->physlib_text_stream_write_string("] ")
		->physlib_text_stream_write_string(title)->physlib_text_stream_write_string(" : '")->physlib_text_stream_write_string(message)
		->physlib_text_stream_write_string("'\n");
	switch (level)
	{
	case 0: physlib_ignore_level_zero_report(buffer); break;
	case 1: physlib_ignore_level_one_report(buffer); break;
	case 2: physlib_ignore_level_two_report(buffer); break;
	case 3: physlib_ignore_level_three_report(buffer); break;
	default: physlib_ignore_unknown_report_level(); break;
	}
}
