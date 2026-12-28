/* Looks up the game's translated text by string handle and loads the tables that hold it.
   The globals tag holds a UTF-8 string table for each language. A string list tag selects a range of
   references in each table. localized_text_copy fetches a text in the current language. */

#ifndef LOCALIZED_STRING_TABLES_H
#define LOCALIZED_STRING_TABLES_H

#include "localized_string_table_records.h"

/* UTF-16 code units including the terminator. */
enum { k_localized_text_capacity = 0x100 };

struct s_string_table;  /* See localized_string_table_records.h for the tables in the globals tag. */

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

/* Reads references and text into fixed physical memory and always returns true.
   Reads whole cache sectors and marks the table loaded without checking either read result. */
bool __fastcall string_table_load(s_string_table *table);

#endif
