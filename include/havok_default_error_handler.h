#ifndef HAVOK_DEFAULT_ERROR_HANDLER_H
#define HAVOK_DEFAULT_ERROR_HANDLER_H
// Havok (third-party physics library): the bookkeeping of its default error
// handler (vtable 0x411da4): counts of reports per source location, and the
// report ids switched off.
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "havok_text_stream.h"

// compares two strings ignoring the case of ASCII letters: <0, 0 or >0
int __cdecl havok_string_compare_ignore_case(char const *left, char const *right);
// formats into `buffer`
int __cdecl havok_string_format(char *buffer, char const *format, ...);

// a source location: a file name and a line in it
struct s_havok_source_location
{
	char const *file;
	long line;
};

struct s_havok_location_silence_count
{
	char const *file;
	long line;
	long count;
};

// the count kept for each location
struct s_havok_silenced_locations
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_location_silence_count)

	~s_havok_silenced_locations()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_location_silence_count), 0x12);
		}
	}

	// the count of `location`, or none
	long *find(s_havok_source_location const &location);
	// the count of `location`, added (uncounted) when missing
	long *get(s_havok_source_location const &location);
	// removes `location`: 0 when it was there, 1 when it was not
	int remove(s_havok_source_location const &location);
};

struct s_havok_silenced_report_id
{
	long id;
	long value;
};

// a value kept for each report id
struct s_havok_silenced_report_ids
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_silenced_report_id)

	~s_havok_silenced_report_ids()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_silenced_report_id *owned = data;
			g_havok_block_allocator->release_block(owned, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_silenced_report_id), 0x12);
		}
	}

	__forceinline long *find(long id)
	{
		for (long i = 0; i < size; i++)
		{
			if (data[i].id == id)
			{
				return &data[i].value;
			}
		}
		return 0;
	}
	// removes `id`: 0 when it was there, 1 when it was not
	int remove(long const &id);
	// the value of `id`, added (unset) when missing
	long *get(long const &id);
};

// the default error handler (vtable 0x411da4), the class havok_library_start_up constructs.
// Retail's table repeats 0x2d8640 in slots 6-8 and 0x2d86a0 in slots 9-11:
// three members with one body each, which the linker folded.
class c_havok_default_error_handler : public c_sized_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x13)

	// both lists start empty, with no storage of their own (defined where the
	// handler is constructed)
	c_havok_default_error_handler();

	s_havok_silenced_locations counts;
	s_havok_silenced_report_ids silenced;

	// reports at three levels, unless silenced
	virtual void havok_error_handler_report_level2(char const *title, long id, char const *message, char const *file, long line);
	virtual void havok_error_handler_report_error(char const *title, long id, char const *message, char const *file, long line);
	virtual void havok_error_handler_report_level3(char const *title, long id, char const *message, char const *file, long line);
	// switches report `id` on or off
	virtual void set_enabled(long id, bool enabled);
	virtual s_havok_boolean_flag havok_error_handler_is_report_enabled(long id);
	// counts a silenced location up, or down (forgotten at zero)
	virtual void count_location(char const *file, long line);
	virtual void count_location_7(char const *file, long line);
	virtual void count_location_8(char const *file, long line);
	virtual void uncount_location(char const *file, long line);
	virtual void uncount_location_10(char const *file, long line);
	virtual void uncount_location_11(char const *file, long line);
	// writes `text` to the reporter's stream
	virtual void havok_error_handler_write_text(char const *text) const;
	// the name kept for a source file
	virtual char const *file_name(char const *path) const;

	// whether a report from `file` at `line` with `id` is silenced
	s_havok_boolean_flag is_silenced(char const *file, long line, long id);
	// writes and shows one report
	void show(long level, char const *title, long id, char const *message, char const *file, long line, s_havok_boolean_flag flag);
};

#endif
