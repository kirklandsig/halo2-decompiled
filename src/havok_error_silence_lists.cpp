// @flags /O2 /GL-
// Report-id values and report counts keyed by file name and line number.
#include "havok_default_error_handler.h"

// @retail 0x2d8410
int s_havok_silenced_report_ids::remove(long const &id)
{
	for (long i = size - 1; i >= 0; i--)
	{
		if (data[i].id == id)
		{
			remove_at(i);
			return 0;
		}
	}
	return 1;
}
// @retail 0x2d8460
long *s_havok_silenced_report_ids::get(long const &id)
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
	s_havok_silenced_report_id &entry = data[index];
	entry.id = id;
	return &entry.value;
}
// @retail 0x2d8280
long *s_havok_silenced_locations::find(s_havok_source_location const &location)
{
	for (long i = 0; i < size; i++)
	{
		if (data[i].line == location.line && havok_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			return &data[i].count;
		}
	}
	return 0;
}
// @retail 0x2d85a0
long *s_havok_silenced_locations::get(s_havok_source_location const &location)
{
	for (long i = 0; i < size; i++)
	{
		if (data[i].line == location.line && havok_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			return &data[i].count;
		}
	}
	long index = size;
	resize(index + 1);
	s_havok_location_silence_count &entry = data[index];
	entry.file = location.file;
	entry.line = location.line;
	return &entry.count;
}
// @retail 0x2d8700
int s_havok_silenced_locations::remove(s_havok_source_location const &location)
{
	for (long i = size - 1; i >= 0; i--)
	{
		if (data[i].line == location.line && havok_string_compare_ignore_case(data[i].file, location.file) == 0)
		{
			remove_at(i);
			return 0;
		}
	}
	return 1;
}
