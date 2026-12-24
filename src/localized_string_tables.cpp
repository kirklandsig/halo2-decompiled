// @flags /O2 /Gr
/* The globals tag holds a UTF-8 string table for each language. Each Unicode string list
   selects a range in each table so the same handle can retrieve text in any language. */

#include "base_definitions.h"
#include <xtl.h>
#include <wchar.h>
#include "globals.h"
#include "physical_memory_stages.h"
#include "map_tags_and_load_progress.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

long language_from_console_setting(long value);
void utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);

/* The offset counts bytes from the start of the table's UTF-8 data. */
struct s_string_reference
{
	long string_handle;
	long offset;
};

/* Each language has a 0x1c-byte header with separate cache offsets for references and text. */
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

struct s_string_table_globals
{
	byte unknown000[0x188];
	s_string_table tables[1];
};

struct s_unicode_string_list
{
	byte unknown00[0x10];
	struct
	{
		short first;
		short count;
	} languages[1];
};

/* The first lookup replaces NONE in g_game_language with the language from the console settings. */
static inline long current_language()
{
	if (g_game_language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
	}
	return g_game_language;
}

__declspec(noinline) const char *string_table_find(s_string_table *table, long first, long count, long string_handle);

/* Search only the list's range in a loaded table. A missing handle yields an empty string. */
// @retail 0x1a02d0
const char *string_table_find(s_string_table *table, long first, long count, long string_handle)
{
	for (long i = first; i < first + count; i++)
	{
		if (PIN(i, 0, table->count - 1) == i && table->references[i].string_handle == string_handle)
		{
			return table->data + table->references[i].offset;
		}
	}
	return "";
}

/* An empty translation still counts as present if its handle is in the loaded table. */
// @retail 0x1a0310
bool string_table_has_string(s_string_table *table, long first, long count, long string_handle)
{
	bool result = false;

	if (table->loaded)
	{
		for (long i = first; i < first + count; i++)
		{
			if (PIN(i, 0, table->count - 1) == i && table->references[i].string_handle == string_handle)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

/* Convert to UTF-16 and reserve the last of the buffer's 256 code units for the terminator. */
// @retail 0x1a0350
void string_table_get_string(s_string_table *table, long first, long count, long string_handle, word *buffer)
{
	if (table->loaded)
	{
		word string[0x100];

		utf8_string_to_utf16_string(string_table_find(table, first, count, string_handle), string, 0x100);
		wcsncpy((wchar_t *)buffer, (wchar_t *)string, 0xff);
		buffer[0xff] = 0;
	}
}

/* Check the list in the current language only. */
// @retail 0x1a0120
bool unicode_string_list_has_string(long tag_index, long string_handle)
{
	bool result = false;

	if (tag_index != NONE)
	{
		long language = current_language();
		s_unicode_string_list *list = (s_unicode_string_list *)g_tag_instances[tag_index & 0xffff].bytes;
		s_string_table_globals *globals = (s_string_table_globals *)g_globals_tag;

		result = string_table_has_string(&globals->tables[language], list->languages[language].first,
			list->languages[language].count, string_handle);
	}
	return result;
}

/* Copy the current translation into a 256-unit UTF-16 buffer. A missing handle gives an empty
   string, but a tag index of NONE or an unloaded table leaves the buffer untouched. */
// @retail 0x1a0180
void localized_text_copy(long tag_index, long string_handle, word *buffer)
{
	if (tag_index != NONE)
	{
		long language = current_language();
		s_unicode_string_list *list = (s_unicode_string_list *)g_tag_instances[tag_index & 0xffff].bytes;
		s_string_table_globals *globals = (s_string_table_globals *)g_globals_tag;

		string_table_get_string(&globals->tables[language], list->languages[language].first,
			list->languages[language].count, string_handle, buffer);
	}
}

/* Read the references and text into fixed physical memory in whole 512-byte sectors.
   The game marks the table as loaded without checking either read result. */
// @retail 0x1a01e0
bool string_table_load(s_string_table *table)
{
	long size;

	table->references = (s_string_reference *)physical_memory_malloc_fixed(table->count * sizeof(s_string_reference), PAGE_READWRITE);
	size = table->count * sizeof(s_string_reference);
	if (size & 0x1ff)
		size = (size | 0x1ff) + 1;
	cache_file_read_and_wait(cache_file_location_make(NONE, table->references_offset), size, table->references);

	table->data = (char *)physical_memory_malloc_fixed(table->data_size, PAGE_READWRITE);
	size = table->data_size;
	if (size & 0x1ff)
		size = (size | 0x1ff) + 1;
	cache_file_read_and_wait(cache_file_location_make(NONE, table->data_offset), size, table->data);

	table->loaded = true;
	return true;
}
