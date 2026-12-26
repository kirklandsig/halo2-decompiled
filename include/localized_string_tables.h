/* The globals tag holds a UTF-8 string table for each language. */

#ifndef LOCALIZED_STRING_TABLES_H
#define LOCALIZED_STRING_TABLES_H

#include "base_definitions.h"
#include "layout_checks.h"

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
	long count;
	long data_size;
	long references_offset;
	long data_offset;
	bool loaded;
	byte unknown19[3];
};
CHECK_SIZE(s_string_table, 0x1c);

/* The part of the globals tag with a table for each language */
struct s_string_table_globals
{
	byte unknown000[0x188];
	s_string_table tables[1];
};

/* A string list: its range in the table of each language */
struct s_unicode_string_list
{
	byte unknown00[0x10];
	struct
	{
		short first;
		short count;
	} languages[1];
};

/* Search only the list's range in a loaded table. A missing handle yields an empty string. */
const char *__fastcall string_table_find(s_string_table *table, long first, long count, long string_handle);

/* Check the list in the current language only. */
bool __fastcall unicode_string_list_has_string(long tag_index, long string_handle);

/* Copies the current translation into a buffer of k_localized_text_capacity characters. A missing handle gives an
   empty string, but a tag index of NONE or an unloaded table leaves the buffer untouched. */
void __fastcall localized_text_copy(long tag_index, long string_handle, word *buffer);

/* Read the references and text into fixed physical memory in whole 512-byte sectors. The game marks the
   table as loaded without checking either read result. */
bool __fastcall string_table_load(s_string_table *table);

#endif
