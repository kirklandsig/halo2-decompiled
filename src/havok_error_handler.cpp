// @flags /O2 /GL- /GX
// Havok (third-party physics library): its default error handler, which
// counts silenced source locations and switches report ids off.
#include "havok_default_error_handler.h"

// Shows a report of level two, unless its id or its place in the source is silenced.
// @retail 0x2d8030
void c_havok_default_error_handler::havok_error_handler_report_level2(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(2, title, id, message, file, line, s_havok_boolean_flag(true));
	}
}

// @retail 0x2d81f0
s_havok_boolean_flag c_havok_default_error_handler::is_silenced(char const *file, long line, long id)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) != 0 || silenced.find(id) != 0)
	{
		return s_havok_boolean_flag(true);
	}
	return s_havok_boolean_flag(false);
}

// Shows an error, unless its id or its place in the source is silenced.
// @retail 0x2d82e0
void c_havok_default_error_handler::havok_error_handler_report_error(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(0, title, id, message, file, line, s_havok_boolean_flag(true));
	}
}

// Shows a report of level three, unless its id or its place in the source is silenced.
// @retail 0x2d8330
void c_havok_default_error_handler::havok_error_handler_report_level3(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(3, title, id, message, file, line, s_havok_boolean_flag(false));
	}
}

// @retail 0x2d8380
void c_havok_default_error_handler::set_enabled(long id, bool enabled)
{
	if (enabled)
	{
		if (silenced.find(id) != 0)
		{
			silenced.remove(id);
		}
	}
	else
	{
		if (silenced.find(id) == 0)
		{
			*silenced.get(id) = 1;
		}
	}
}
// @retail 0x2d8640
void c_havok_default_error_handler::count_location(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) == 0)
	{
		*counts.get(location) = 1;
	}
	else
	{
		++*counts.get(location);
	}
}

// @retail 0x2d86a0
void c_havok_default_error_handler::uncount_location(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) != 0)
	{
		long *count = counts.get(location);
		if ((*count)-- == 0)
		{
			counts.remove(location);
		}
	}
}

// slots 7 and 8 of retail's table are 0x2d8640 again, and slots 10 and 11 are
// 0x2d86a0 again: members with the same bodies, folded by the linker.
void c_havok_default_error_handler::count_location_7(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) == 0)
	{
		*counts.get(location) = 1;
	}
	else
	{
		++*counts.get(location);
	}
}

void c_havok_default_error_handler::count_location_8(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) == 0)
	{
		*counts.get(location) = 1;
	}
	else
	{
		++*counts.get(location);
	}
}

void c_havok_default_error_handler::uncount_location_10(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) != 0)
	{
		long *count = counts.get(location);
		if ((*count)-- == 0)
		{
			counts.remove(location);
		}
	}
}

void c_havok_default_error_handler::uncount_location_11(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (counts.find(location) != 0)
	{
		long *count = counts.get(location);
		if ((*count)-- == 0)
		{
			counts.remove(location);
		}
	}
}
