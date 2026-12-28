// @flags /O2 /GL- /GX
// The default Havok error handler filters reports by ID and source location before dispatch.
// Each location has a count shared by all report levels. The game formats reports
// that pass both filters, then discards the formatted text.
// The first argument of show is the level. It selects the output function in havok_report_dispatch.cpp.
// Level 0 is an error. What sets levels 2 and 3 apart is unknown, because no output function writes anything.
// The last argument of show has no effect.
#include "havok_default_error_handler.h"

enum
{
	_havok_report_level_error = 0
};

// Reports at level 2 unless the ID or the source location is silenced.
// @retail 0x2d8030
void c_havok_default_error_handler::havok_error_handler_report_level2(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(2, title, id, message, file, line, s_havok_boolean_flag(true));
	}
}

// Returns true if the report's ID or its source location is in the list of silenced ones.
// The location check ignores directories and the case of ASCII letters.
// @retail 0x2d81f0
s_havok_boolean_flag c_havok_default_error_handler::is_silenced(char const *file, long line, long id)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) != 0 || silenced_ids.find(id) != 0)
	{
		return s_havok_boolean_flag(true);
	}
	return s_havok_boolean_flag(false);
}

// Reports an error unless the ID or the source location is silenced.
// @retail 0x2d82e0
void c_havok_default_error_handler::havok_error_handler_report_error(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(_havok_report_level_error, title, id, message, file, line, s_havok_boolean_flag(true));
	}
}

// Reports at level 3 unless the ID or the source location is silenced.
// @retail 0x2d8330
void c_havok_default_error_handler::havok_error_handler_report_level3(char const *title, long id, char const *message, char const *file, long line)
{
	if (!is_silenced(file, line, id).value)
	{
		show(3, title, id, message, file, line, s_havok_boolean_flag(false));
	}
}

// Silences a report ID, or lets its reports through again.
// A disabled ID has an entry with the value 1. Only the presence of the entry matters.
// Enabling an ID leaves any filters on source locations in effect.
// @retail 0x2d8380
void c_havok_default_error_handler::set_enabled(long id, bool enabled)
{
	if (enabled)
	{
		if (silenced_ids.find(id) != 0)
		{
			silenced_ids.remove(id);
		}
	}
	else
	{
		if (silenced_ids.find(id) == 0)
		{
			*silenced_ids.get(id) = 1;
		}
	}
}

// Silences reports from a source location. Increments its silence count, adding an entry with count 1 if absent.
// A new entry keeps the caller's file name pointer.
// @retail 0x2d8640
void c_havok_default_error_handler::silence_location(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) == 0)
	{
		*silenced_locations.get(location) = 1;
	}
	else
	{
		++*silenced_locations.get(location);
	}
}

// Takes back one call of silence_location. Decrements the silence count for a source location and ignores an
// absent one.
// The location stays silenced at zero until another decrement removes the entry.
// @retail 0x2d86a0
void c_havok_default_error_handler::unsilence_location(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) != 0)
	{
		long *count = silenced_locations.get(location);
		if ((*count)-- == 0)
		{
			silenced_locations.remove(location);
		}
	}
}

// The silence_location methods increment the shared silence count for a source location.
// The unsilence_location methods decrement it. A decrement removes the entry only if the count is already zero.
// In the original virtual table, slots 6 through 8 share the implementation of silence_location,
// and slots 9 through 11 share unsilence_location. The number at the end of a name below is its slot.
void c_havok_default_error_handler::silence_location_7(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) == 0)
	{
		*silenced_locations.get(location) = 1;
	}
	else
	{
		++*silenced_locations.get(location);
	}
}

void c_havok_default_error_handler::silence_location_8(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) == 0)
	{
		*silenced_locations.get(location) = 1;
	}
	else
	{
		++*silenced_locations.get(location);
	}
}

void c_havok_default_error_handler::unsilence_location_10(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) != 0)
	{
		long *count = silenced_locations.get(location);
		if ((*count)-- == 0)
		{
			silenced_locations.remove(location);
		}
	}
}

void c_havok_default_error_handler::unsilence_location_11(char const *file, long line)
{
	s_havok_source_location location;
	location.file = file_name(file);
	location.line = line;
	if (silenced_locations.find(location) != 0)
	{
		long *count = silenced_locations.get(location);
		if ((*count)-- == 0)
		{
			silenced_locations.remove(location);
		}
	}
}
