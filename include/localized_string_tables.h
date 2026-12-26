/* The globals tag holds a UTF-8 string table for each language. */

#ifndef LOCALIZED_STRING_TABLES_H
#define LOCALIZED_STRING_TABLES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* UTF-16 code units including the terminator. */
enum { k_localized_text_capacity = 0x100 };

/* The offset counts bytes from the start of the table's UTF-8 data. */
struct s_string_reference
{
	long string_handle;
	long offset;
};

/* The strings of one language, with separate cache offsets for the references and the text */
struct s_string_table
{
	s_string_reference *references;
	char *data;
	long count;  /* Number of string references. */
	long data_size;  /* Bytes of UTF-8 text. */
	long references_offset;  /* Byte offsets in the cache file. */
	long data_offset;
	bool loaded;
	byte unknown19[3];
};
CHECK_SIZE(s_string_table, 0x1c);

/* The globals tag has one table per language. The one-element array marks the start of the tables. */
struct s_string_table_globals
{
	byte unknown000[0x188];
	s_string_table tables[1];
};

/* A list tag stores a range of references per language, starting with the first range shown here. */
struct s_unicode_string_list
{
	byte unknown00[0x10];
	struct
	{
		short first;
		short count;
	} languages[1];
};

/* Searches count references starting at first. Returns a pointer into the loaded UTF-8 data or an empty string
   on a miss. The caller checks that the table is loaded. */
const char *__fastcall string_table_find(s_string_table *table, long first, long count, long string_handle);

/* Checks for the handle in the current language. An empty translation counts as present.
   A tag index of NONE or an unloaded table returns false. */
bool __fastcall unicode_string_list_has_string(long tag_index, long string_handle);

/* Copies the current translation into k_localized_text_capacity UTF-16 code units, including the terminator.
   A missing handle gives an empty string. A tag index of NONE or an unloaded table leaves the buffer untouched. */
void __fastcall localized_text_copy(long tag_index, long string_handle, word *buffer);

/* Reads references and text in whole cache sectors into fixed physical memory. Marks the table loaded and
   returns true without checking either read result. */
bool __fastcall string_table_load(s_string_table *table);

#endif
