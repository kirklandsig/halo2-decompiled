// @flags /O2 /GL-
// The default error handler extracts file names for location checks, looks up report IDs
// and sends text to the error stream.
#include "havok_string_operations.h"
#include "havok_text_stream.h"
#include "havok_default_error_handler.h"

struct c_havok_flushed_text_stream;
c_havok_flushed_text_stream *__cdecl havok_text_stream_flush_and_return(c_havok_flushed_text_stream *writer);

class c_havok_output_stream_source;
extern c_havok_output_stream_source *g_havok_output_streams;

class c_havok_error_stream_source
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual c_havok_text_stream *slot_2() = 0;
};

#include "havok_stream_services.h"

// The result points into the supplied path after the last slash or backslash.
// @retail 0x2d7f70
char const *c_havok_default_error_handler::file_name(char const *path) const
{
	for (int i = 0; i < 2; i++)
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
	c_havok_error_stream_source *reporter = (c_havok_error_stream_source *)g_havok_output_streams;
	havok_text_stream_flush_and_return((c_havok_flushed_text_stream *)reporter->slot_2()->havok_text_stream_write_string(text));
}

// An enabled ID can still be silenced at a particular source location.
// @retail 0x2d7fe0
s_havok_boolean_flag c_havok_default_error_handler::havok_error_handler_is_report_enabled(long id)
{
	return s_havok_boolean_flag(silenced.find(id) == 0);
}
