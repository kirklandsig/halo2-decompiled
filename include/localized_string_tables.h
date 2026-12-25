/* The globals tag holds a UTF-8 string table for each language. */

#ifndef LOCALIZED_STRING_TABLES_H
#define LOCALIZED_STRING_TABLES_H

#include "base_definitions.h"

struct s_string_table;

/* Search only the list's range in a loaded table. A missing handle yields an empty string. */
const char *__fastcall string_table_find(s_string_table *table, long first, long count, long string_handle);

/* Check the list in the current language only. */
bool __fastcall unicode_string_list_has_string(long tag_index, long string_handle);

/* Copy the current translation into a 256-unit UTF-16 buffer. A missing handle gives an empty string, but
   a tag index of NONE or an unloaded table leaves the buffer untouched. */
void __fastcall localized_text_copy(long tag_index, long string_handle, word *buffer);

/* Read the references and text into fixed physical memory in whole 512-byte sectors. The game marks the
   table as loaded without checking either read result. */
bool __fastcall string_table_load(s_string_table *table);

#endif
