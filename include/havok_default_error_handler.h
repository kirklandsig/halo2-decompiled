// The default physics error handler suppresses reports by ID or by source file and line number.
#ifndef HAVOK_DEFAULT_ERROR_HANDLER_H
#define HAVOK_DEFAULT_ERROR_HANDLER_H
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "havok_text_stream.h"

// The sign gives the string order after folding ASCII case. Equal strings return zero.
int __cdecl havok_string_compare_ignore_case(char const *left, char const *right);
int __cdecl havok_string_format(char *buffer, char const *format, ...);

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

// Locations match when their line numbers agree and their file names match regardless of ASCII case.
struct s_havok_silenced_locations
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_location_silence_count)

	~s_havok_silenced_locations()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_location_silence_count), 0x12);
		}
	}

	// The lookup returns a null pointer if the location is absent.
	long *find(s_havok_source_location const &location);

	// The caller supplies the initial count for a new location.
	long *get(s_havok_source_location const &location);

	// Removal returns zero on success and one if the entry is absent.
	int remove(s_havok_source_location const &location);
};

struct s_havok_silenced_report_id
{
	long id;
	long value;
};

struct s_havok_silenced_report_ids
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_silenced_report_id)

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

	// Removal returns zero on success and one if the entry is absent.
	int remove(long const &id);

	// The caller supplies the initial value for a new ID.
	long *get(long const &id);
};

// havok_library_start_up constructs the handler with both lists empty and no storage allocated.
class c_havok_default_error_handler : public c_sized_reference_base
{
public:
	HAVOK_REFERENCED_NEW(0x13)

	c_havok_default_error_handler();

	s_havok_silenced_locations counts;
	s_havok_silenced_report_ids silenced;

	// All three report levels check the disabled IDs and silenced locations.
	virtual void havok_error_handler_report_level2(char const *title, long id, char const *message, char const *file, long line);
	virtual void havok_error_handler_report_error(char const *title, long id, char const *message, char const *file, long line);
	virtual void havok_error_handler_report_level3(char const *title, long id, char const *message, char const *file, long line);
	virtual void set_enabled(long id, bool enabled);
	virtual s_havok_boolean_flag havok_error_handler_is_report_enabled(long id);

	// Slots 6 through 8 share one counting function and slots 9 through 11 share one decrement function.
	// A location stays silenced at zero until another decrement removes it.
	virtual void count_location(char const *file, long line);
	virtual void count_location_7(char const *file, long line);
	virtual void count_location_8(char const *file, long line);
	virtual void uncount_location(char const *file, long line);
	virtual void uncount_location_10(char const *file, long line);
	virtual void uncount_location_11(char const *file, long line);

	// The handler flushes the error stream after each write.
	virtual void havok_error_handler_write_text(char const *text) const;

	// Both slash styles separate the file name from its directories.
	virtual char const *file_name(char const *path) const;

	s_havok_boolean_flag is_silenced(char const *file, long line, long id);

	// Levels 0 through 3 pass the formatted report to functions that discard it.
	// The fallback for unknown levels receives no text.
	void show(long level, char const *title, long id, char const *message, char const *file, long line, s_havok_boolean_flag flag);
};

#endif
