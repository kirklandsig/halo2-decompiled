// @flags /O2 /GL-
// The default error handler extracts file names for location checks, looks up report IDs
// and sends text to the error stream.
#include "havok_string_operations.h"
#include "havok_text_stream.h"
#include "havok_default_error_handler.h"
#include "havok_text_stream_flush_chained.h"
#include "havok_output_streams.h"

// This view of c_havok_standard_streams in havok_stream_services.h gives the second stream, the one for errors.
// slot_0 stands for the destructor.
class c_havok_error_stream_source
{
public:
	virtual void slot_0() = 0;
	virtual c_havok_text_stream *first_stream() = 0;
	virtual c_havok_text_stream *second_stream() = 0;
};

#include "havok_stream_services.h"

enum
{
	k_path_separator_count = 2
};

// Returns the file name at the end of a path.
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

// Writes the text to the error stream. Each write flushes the stream immediately.
// @retail 0x2d7fb0
void c_havok_default_error_handler::havok_error_handler_write_text(char const *text) const
{
	c_havok_error_stream_source *streams = (c_havok_error_stream_source *)g_havok_output_streams;
	havok_text_stream_flush_and_return(streams->second_stream()->havok_text_stream_write_string(text));
}

// Returns true if the ID is not in the list of silenced report IDs.
// An enabled ID can still be silenced at a particular source location.
// @retail 0x2d7fe0
s_havok_boolean_flag c_havok_default_error_handler::havok_error_handler_is_report_enabled(long id)
{
	return s_havok_boolean_flag(silenced_ids.find(id) == 0);
}
