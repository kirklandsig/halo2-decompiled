// @flags /O2 /GL- /GX
#include "error_handler_2d8030.h"

void __cdecl report_level_zero_2d8080(char const *text);
void __cdecl report_level_one_2d8080(char const *text);
void __cdecl report_level_two_2d8080(char const *text);
void __cdecl report_level_three_2d8080(char const *text);
void __cdecl report_unknown_level_2d8080();

// Format a source location, report id, title and message, then dispatch by
// level. The retail output callbacks all share an empty implementation.
// @retail 0x2d8080
void c_havok_default_error_handler::show(long level, char const *title, long id,
	char const *message, char const *file, long line, s_havok_boolean_flag flag)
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
	case 0: report_level_zero_2d8080(buffer); break;
	case 1: report_level_one_2d8080(buffer); break;
	case 2: report_level_two_2d8080(buffer); break;
	case 3: report_level_three_2d8080(buffer); break;
	default: report_unknown_level_2d8080(); break;
	}
}
