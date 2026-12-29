// @flags /O2 /GL-
// The default error handler keeps separate lists of silenced report IDs and source locations.
// Locations match by line number and file name, ignoring the case of ASCII letters.
#include "physlib_default_error_handler.h"

enum
{
	_physlib_list_remove_success = 0,
	_physlib_list_remove_missing = 1
};

// Stops silencing reports by this ID. A silenced source location can still suppress them.
// Both removal routines search backwards and return zero on success or one if the entry is missing.
// @retail 0x2d8410
int s_physlib_silenced_report_ids::remove(long const &id)
{
	for (long i = size - 1; i >= 0; i--)
	{
		if (data[i].id == id)
		{
			remove_at(i);
			return _physlib_list_remove_success;
		}
	}
	return _physlib_list_remove_missing;
}

// Finds the ID's entry, or adds one, and returns the address of its value.
// The caller sets the value of a new entry.
// @retail 0x2d8460
long *s_physlib_silenced_report_ids::get(long const &id)
{
	for (long i = 0; i < size; i++)
	{
		if (data[i].id == id)
		{
			return &data[i].value;
		}
	}
	long index = size;
	resize(index + 1);
	s_physlib_silenced_report_id &entry = data[index];
	entry.id = id;
	return &entry.value;
}

// Finds a source location and returns the address of its silence count.
// The result is null only when the location is absent. A count of zero still has an entry.
// @retail 0x2d8280
long *s_physlib_silenced_locations::find(s_physlib_source_location const &location)
{
	for (long i = 0; i < size; i++)
	{
		if (data[i].line == location.line && physlib_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			return &data[i].count;
		}
	}
	return 0;
}

// Finds the location's entry, or adds one, and returns the address of its silence count.
// A new entry keeps the file name pointer. The caller initializes the count.
// @retail 0x2d85a0
long *s_physlib_silenced_locations::get(s_physlib_source_location const &location)
{
	for (long i = 0; i < size; i++)
	{
		if (data[i].line == location.line && physlib_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			return &data[i].count;
		}
	}
	long index = size;
	resize(index + 1);
	s_physlib_location_silence_count &entry = data[index];
	entry.file = location.file;
	entry.line = location.line;
	return &entry.count;
}

// Takes a source location out of the list, whatever its silence count is.
// @retail 0x2d8700
int s_physlib_silenced_locations::remove(s_physlib_source_location const &location)
{
	for (long i = size - 1; i >= 0; i--)
	{
		if (data[i].line == location.line && physlib_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			remove_at(i);
			return _physlib_list_remove_success;
		}
	}
	return _physlib_list_remove_missing;
}
