// @flags /O2 /GL-
// Three small services of the default error handler. It finds the file name at the end of a path for the
// comparison of source locations, tells whether a report ID is enabled and writes text to the error stream.
#include "physlib_string_operations.h"
#include "physlib_text_stream.h"
#include "physlib_default_error_handler.h"
#include "physlib_text_stream_flush_chained.h"
#include "physlib_output_streams.h"
#include "physlib_stream_services.h"

enum
{
	k_path_separator_count = 2
};

// Returns the file name at the end of a path.
// The result points into the supplied path after the last slash or backslash.
// @retail 0x2d7f70
char const *c_physlib_default_error_handler::file_name(char const *path) const
{
	for (int i = 0; i < k_path_separator_count; i++)
	{
		char const *separator = physlib_string_find_last_character(path, "/\\"[i]);
		if (separator)
		{
			path = separator + 1;
		}
	}
	return path;
}

// Writes the text to the error stream, the second of the two standard streams. Each write flushes the stream
// immediately.
// @retail 0x2d7fb0
void c_physlib_default_error_handler::physlib_error_handler_write_text(char const *text) const
{
	// The global has the type that the tree queries need, which declares only the first stream.
	c_physlib_standard_streams *streams = (c_physlib_standard_streams *)g_physlib_output_streams;
	physlib_text_stream_flush_and_return(streams->second_stream()->physlib_text_stream_write_string(text));
}

// Returns true if the ID is not in the list of silenced report IDs.
// An enabled ID can still be silenced at a particular source location.
// @retail 0x2d7fe0
s_physlib_boolean_flag c_physlib_default_error_handler::physlib_error_handler_is_report_enabled(long id)
{
	return s_physlib_boolean_flag(silenced_ids.find(id) == 0);
}
