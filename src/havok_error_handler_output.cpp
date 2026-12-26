// @flags /O2 /GL-
// The default error handler extracts file names for location checks, looks up report IDs
// and sends text to the error stream.
#include "havok_string_operations.h"
#include "havok_text_stream.h"
#include "havok_default_error_handler.h"
#include "havok_text_stream_flush_chained.h"
#include "havok_output_streams.h"

class c_havok_error_stream_source
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual c_havok_text_stream *slot_2() = 0;
};

#include "havok_stream_services.h"

enum
{
	k_path_separator_count = 2
};

// The result points into the supplied path after the last slash or backslash.
// @retail 0x2d7f70
char const *c_havok_default_error_handler::file_name(char const *path) const
{
	for (int i = 0; i < k_path_separator_count; i++)
	{
		char const *separator = havok_string_find_last_character(path, "/\\"[i]);
		if (separator)
		{
			path = separator + 1;
		}
	}
	return path;
}

// Each write flushes the error stream immediately.
// @retail 0x2d7fb0
void c_havok_default_error_handler::havok_error_handler_write_text(char const *text) const
{
	c_havok_error_stream_source *streams = (c_havok_error_stream_source *)g_havok_output_streams;
	havok_text_stream_flush_and_return((c_havok_flushed_text_stream *)streams->slot_2()->havok_text_stream_write_string(text));
}

// An enabled ID can still be silenced at a particular source location.
// @retail 0x2d7fe0
s_havok_boolean_flag c_havok_default_error_handler::havok_error_handler_is_report_enabled(long id)
{
	return s_havok_boolean_flag(silenced.find(id) == 0);
}
