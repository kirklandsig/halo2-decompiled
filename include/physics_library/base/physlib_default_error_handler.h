/* The default physics error handler suppresses reports by ID or by source file and line number.
   The game formats reports that pass both filters and then discards the text. */

#ifndef PHYSLIB_DEFAULT_ERROR_HANDLER_H
#define PHYSLIB_DEFAULT_ERROR_HANDLER_H
#include "physlib_growable_array.h"
#include "physlib_sized_reference.h"
#include "physlib_text_stream.h"

#define k_physlib_error_handler_tag 0x13

/* The handler looks up the file name without its directory and the line within the file. */
struct s_physlib_source_location
{
	char const *file;
	long line;
};

/* The handler keeps a borrowed file name and a suppression count for each silenced line. */
struct s_physlib_location_silence_count
{
	char const *file;
	long line;
	long count;
};

/* Locations match when their line numbers agree and their file names match regardless of ASCII case. */
struct s_physlib_silenced_locations
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(s_physlib_location_silence_count)

	~s_physlib_silenced_locations()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_location_silence_count),
				k_physlib_array_block_tag);
		}
	}

	/* Return the count by address, or null if the location is absent. */
	long *find(s_physlib_source_location const &location);

	/* Return the count by address. For a new location, keep the file pointer and let the caller set the count. */
	long *get(s_physlib_source_location const &location);

	/* Removal returns zero on success and one if the entry is absent. */
	int remove(s_physlib_source_location const &location);
};

/* An entry in the default handler disables this ID at every location. */
struct s_physlib_silenced_report_id
{
	long id;
	long value; /* Disabling an ID sets this to one. Only the presence of the entry matters. */
};

/* The handler owns the list of disabled IDs. */
struct s_physlib_silenced_report_ids
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(s_physlib_silenced_report_id)

	~s_physlib_silenced_report_ids()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_silenced_report_id *owned = data;
			g_physlib_block_allocator->release_block(owned,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_silenced_report_id),
				k_physlib_array_block_tag);
		}
	}

	/* Return the stored value by address, or null if the ID is enabled. */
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

	/* Removal returns zero on success and one if the entry is absent. */
	int remove(long const &id);

	/* Find or append an ID and return its value by address. The caller initializes new values. */
	long *get(long const &id);
};

/* physlib_start_up constructs the handler with both lists empty and no storage allocated. */
class c_physlib_default_error_handler : public c_sized_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_error_handler_tag)

	c_physlib_default_error_handler();

	/* A report is held back if its place or its ID is in one of these lists. */
	s_physlib_silenced_locations silenced_locations; /* Each with a count of its silence_location calls. */
	s_physlib_silenced_report_ids silenced_ids;

	/* Report a message unless its ID or source location is silenced.
	   The three methods call show at levels 2, 0 and 3 respectively.
	   Level 0 reports an error. The difference between levels 2 and 3 is unknown. */
	virtual void physlib_error_handler_report_level2(
		char const *title, long id, char const *message, char const *file, long line);
	virtual void physlib_error_handler_report_error(
		char const *title, long id, char const *message, char const *file, long line);
	virtual void physlib_error_handler_report_level3(
		char const *title, long id, char const *message, char const *file, long line);

	/* Enable or disable reports with this ID. Enabling an ID leaves location filters in force. */
	virtual void set_enabled(long id, bool enabled);
	/* Return true if the ID is absent from the disabled ID list. This test ignores source locations. */
	virtual s_physlib_boolean_flag physlib_error_handler_is_report_enabled(long id);

	/* Silence the reports from a source location by adding one to its count. All three levels share the count.
	   A new location starts at one. Virtual table slots 6 through 8 share this operation.
	   The suffixes identify the slots. */
	virtual void silence_location(char const *file, long line);
	virtual void silence_location_7(char const *file, long line);
	virtual void silence_location_8(char const *file, long line);

	/* Subtract one from the shared count of a source location.
	   An absent location is ignored. A location stays silenced at zero.
	   Only a decrement that starts at zero removes the entry.
	   Virtual table slots 9 through 11 share this operation. */
	virtual void unsilence_location(char const *file, long line);
	virtual void unsilence_location_10(char const *file, long line);
	virtual void unsilence_location_11(char const *file, long line);

	/* Write the text to the error stream and flush it immediately. */
	virtual void physlib_error_handler_write_text(char const *text) const;

	/* Return a pointer into path after the last slash or backslash, or path itself if neither occurs. */
	virtual char const *file_name(char const *path) const;

	/* True if either the ID or the file name and line have an entry. */
	s_physlib_boolean_flag is_silenced(char const *file, long line, long id);

	/* Format the report and call the output function for its level.
	   Levels 0 through 3 receive the text and discard it. Other levels receive no text.
	   The final flag has no effect. */
	void show(
		long level, char const *title, long id, char const *message, char const *file, long line,
		s_physlib_boolean_flag unused_flag);
};

/* Compare two strings without regard to ASCII letter case.
   Return -1 if left comes first, 0 if the strings match and 1 if right comes first. */
int __cdecl physlib_string_compare_ignore_case(char const *left, char const *right);

/* Write the formatted text and return its length without the terminator, or a negative value on failure.
   The caller provides enough space for the text and its terminating zero. */
int __cdecl physlib_string_format(char *buffer, char const *format, ...);

#endif
