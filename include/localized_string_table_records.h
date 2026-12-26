/* The loaded map's globals tag stores the references and UTF-8 text for each language separately. */

#ifndef LOCALIZED_STRING_TABLE_RECORDS_H
#define LOCALIZED_STRING_TABLE_RECORDS_H

#include "globals.h"
#include "layout_checks.h"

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
	s_tag_header_globals header;
	s_string_table tables[1];
};

CHECK_OFFSET(s_string_table_globals, tables, 0x188);

#endif
