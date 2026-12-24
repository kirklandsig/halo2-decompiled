#include "base_definitions.h"
#include "globals.h"
#include "level_catalog.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

// @flags /O2 /Gr

struct s_entry_b
{
	byte unknown00[4];
	long key;
	byte unknown08[0xb50 - 8];
};

struct s_entry_c
{
	long key;
	byte unknown04[0xc50 - 4];
	byte flags;
	byte unknownc51[0xc64 - 0xc51];
};

struct s_table_b
{
	long unknown00;
	long unknown04;
	long count;
	s_entry_b *data;
};

struct s_table_a
{
	long count;
	s_entry_a *data;
};

struct s_table_c
{
	long unknown00[4];
	long count;
	s_entry_c *data;
};

static s_table_b *get_table_b()
{
	s_tag_header_globals *globals = g_globals_tag;
	s_table_b *table;
	if (globals->b_valid)
		table = globals->b;
	else
		table = 0;
	return table;
}

static s_entry_b *get_entry_b(s_table_b *table, long index)
{
	s_entry_b *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_table_a *get_table_a()
{
	s_table_a *table = 0;
	if (g_scenario && g_globals_tag)
	{
		s_tag_header_globals *globals = g_globals_tag;
		if (globals->a_valid)
			table = globals->a;
		else
			table = 0;
	}
	return table;
}

static s_entry_a *get_entry_a(s_table_a *table, long index)
{
	s_entry_a *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_table_c *get_table_c()
{
	s_tag_header_globals *globals = g_globals_tag;
	s_table_c *table;
	if (globals->b_valid)
		table = (s_table_c *)globals->b;
	else
		table = 0;
	return table;
}

static s_entry_c *get_entry_c(s_table_c *table, long index)
{
	s_entry_c *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

// Marks both campaign and multiplayer level tables as invalid.
// @retail 0x19c1d0
void level_lists_invalidate()
{
	g_level_campaign_handles->valid = 0;
	g_level_multiplayer_handles->valid = 0;
}

// Finds the campaign entry with the names, descriptions and picture for a map identifier.
// @retail 0x19c1f0
s_entry_b *level_find_campaign_definition(long key)
{
	s_table_b *table = get_table_b();
	s_entry_b *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_b *entry = get_entry_b(get_table_b(), i);
			if (entry->key == key)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Looks up a scenario entry by both campaign and map identifier, returning null if absent.
// @retail 0x19c270
s_entry_a *level_find_campaign_scenario(long key0, long key1)
{
	s_table_a *table = get_table_a();
	s_entry_a *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key1 == key1 && entry->key0 == key0)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Finds a campaign scenario by comparing the last part of each path without its directories.
// @retail 0x19c320
s_entry_a *level_find_campaign_by_filename(const char *name)
{
	s_table_a *table = get_table_a();
	s_entry_a *result = 0;
	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			const char *a = strrchr(name, 0x5c);
			a = a ? a + 1 : name;
			const char *b = strrchr(entry->name, 0x5c);
			b = b ? b + 1 : entry->name;
			if (!strcmp(b, a))
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Returns the smallest map identifier after the given one in the same campaign, or -1.
// @retail 0x19c440
long level_next_campaign_map(long key0, long key1)
{
	s_table_a *table = get_table_a();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key0 == key0 && entry->key1 > key1)
			{
				if (result == NONE || entry->key1 < result)
					result = entry->key1;
			}
		}
	}
	return result;
}

// Returns the highest map identifier in a campaign, or -1 if it has no levels.
// @retail 0x19c4e0
long level_last_campaign_map(long key0)
{
	s_table_a *table = get_table_a();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key0 == key0 && entry->key1 != NONE && result <= entry->key1)
				result = entry->key1;
		}
	}
	return result;
}

// Returns the lowest multiplayer map identifier other than -1, or -1 if there are no maps.
// @retail 0x19c580
long level_first_multiplayer_map()
{
	long result = NONE;
	s_table_c *table = get_table_c();
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);
			long key = entry->key;
			if (key != NONE && (result == NONE || key < result))
				result = key;
		}
	}
	return result;
}

// Finds the multiplayer map entry for the requested identifier, with -1 selecting a free entry.
// @retail 0x19c5f0
s_entry_c *level_find_multiplayer_map(long key)
{
	s_table_c *table = get_table_c();
	s_entry_c *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);
			if (entry->key == key)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Returns the campaign level list when the menu level definitions are available, otherwise null.
// @retail 0x19c670
s_record_pool *level_get_campaign_list()
{
	s_table_b *table = get_table_b();
	s_record_pool *result = 0;
	if (table)
		result = g_level_campaign_handles;
	return result;
}

// Returns the multiplayer map list when the menu level definitions are available, otherwise null.
// @retail 0x19c6a0
s_record_pool *level_get_multiplayer_list()
{
	s_table_b *table = get_table_b();
	s_record_pool *result = 0;
	if (table)
		result = g_level_multiplayer_handles;
	return result;
}

// Tells the level sorter whether the first map identifier is greater than the second.
// @retail 0x19c7c0
bool __stdcall level_id_is_greater(long a, long b, const void *context)
{
	bool result = a > b;
	return result;
}

// Subtracts the second map identifier from the first for a binary search of flagged maps.
// @retail 0x19c7d0
long __stdcall level_compare_map_ids(long a, long b, const void *context)
{
	return a - b;
}

// Returns the scenario path for a campaign or multiplayer map, or null if it is missing.
// @retail 0x19c970
const char *level_get_scenario_path(long campaign_id, long map_id)
{
	const char *path = 0;
	if (campaign_id == NONE)
	{
		s_entry_c *level = level_find_multiplayer_map(map_id);
		if (level)
			path = (const char *)level + 0xb4c;
	}
	else
	{
		s_entry_a *level = level_find_campaign_scenario(campaign_id, map_id);
		if (level)
			path = level->name;
	}
	return path;
}

// Compares two multiplayer map identifiers by the sort values in their definitions.
// @retail 0x19c9a0
int __cdecl level_compare_multiplayer_order(const void *a, const void *b)
{
	s_entry_c *x = level_find_multiplayer_map(*(const long *)a);
	s_entry_c *y = level_find_multiplayer_map(*(const long *)b);
	if (*(long *)((byte *)x + 0xc4c) > *(long *)((byte *)y + 0xc4c))
		return 1;
	return *(long *)((byte *)x + 0xc4c) < *(long *)((byte *)y + 0xc4c) ? -1 : 0;
}

/* the sort routines (src/array_sort.cpp) */
#include "array_sort.h"
typedef long (__stdcall *t_search_4byte_compare_function)(long, long, const void *);
long binary_search_4byte(long key, const long *base, long count, t_search_4byte_compare_function compare, const long *context);

/* the elements of the data arrays these functions fill (8 bytes) */
struct s_level_datum
{
	short identifier;
	bool flag;
	byte unknown03;
	long value;
};

static inline s_level_datum *level_datum_get(s_record_pool *data, long index)
{
	return (s_level_datum *)(data->data + index * sizeof(s_level_datum));
}

// Replaces the list with the valid map identifiers of one campaign in ascending order.
// @retail 0x19c6d0
void level_build_campaign_list(s_record_pool *data, long key0)
{
	long values[20];
	s_table_a *table = get_table_a();
	long count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);

			if (entry->key0 == key0 && entry->key1 != NONE)
				values[count++] = entry->key1;
		}
	}

	c_array_sorter sorter;
	sorter.sort_4byte(values, count, level_id_is_greater, 0);
	record_pool_release_all(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
			level_datum_get(data, datum_index & 0xffff)->value = values[i];
	}
}

struct s_flagged_keys
{
	long count;
	long elements[50];
};

// The walk reads the high water index again at every step (data_slot_walk.h), and the key is read before the count is
// stored, as in retail.
// @retail 0x19c7e0
void level_build_multiplayer_list(s_record_pool *data)
{
	long keys[50];
	s_flagged_keys flagged;
	s_table_c *table = get_table_c();
	long count = 0;
	flagged.count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);

			if (entry->key != NONE)
			{
				keys[count++] = entry->key;
				if (entry->flags & 1)
				{
					long index = flagged.count;
					long key = entry->key;

					flagged.count = index + 1;
					flagged.elements[index] = key;
				}
			}
		}
	}

	qsort(keys, count, sizeof(long), level_compare_multiplayer_order);
	record_pool_release_all(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
			level_datum_get(data, datum_index & 0xffff)->value = keys[i];
	}

	{
		c_array_sorter sorter;
		sorter.sort_4byte(flagged.elements, flagged.count, level_id_is_greater, 0);
	}
	s_record_pool_iterator iterator;
	s_level_datum *datum;

	iterator.data = data;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((datum = (s_level_datum *)slot_walk_advance(&iterator)) != NULL)
	{
		if (binary_search_4byte(datum->value, flagged.elements, flagged.count, level_compare_map_ids, 0) != NONE)
			datum->flag = true;
	}
}

/* a path of up to 259 characters */
struct s_level_path
{
	char string[0x104];
};

// @retail 0x19c9e0
char *level_path_print(s_level_path *path, char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(path->string, sizeof(path->string) - 1, format, arguments);
	path->string[sizeof(path->string) - 1] = 0;

	return path->string;
}

/* retail inlines record_pool_activate here (record_pool.cpp is /Ob1) */
static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = 1;
	record_pool_release_all(data);
}

/* the scenario's type at +0x10 */
struct s_level_scenario_view
{
	byte unknown00[0x10];
	short type;
};

/* a found content package: its directory and display name (online_feedback.cpp) */
struct s_content_item
{
	char directory[0x104];
	word display_name[0x80];
};

bool content_find_first(s_content_item *item, void **find_handle);
bool content_find_next(void *find_handle, s_content_item *item);
bool __stdcall level_load_map_patch(s_content_item *item);

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern bool g_main_menu_content_error_pending;
#endif

/* reads the map files the disc holds; remembers whether one failed */
// @retail 0x19c120
void level_load_content_maps(void)
{
	g_main_menu_content_error_pending = false;
	if (((s_level_scenario_view *)g_scenario)->type == 2)
	{
		void *handle;
		s_content_item item;

		item.directory[0] = 0;
		item.display_name[0] = 0;
		if (content_find_first(&item, &handle) != 0)
		{
			do
			{
				if (!level_load_map_patch(&item))
					*(volatile bool *)&g_main_menu_content_error_pending = true;
			}
			while (content_find_next((void *)handle, &item));
		}
	}
}

/* rebuilds both level lists */
// @retail 0x19c190
void level_lists_rebuild(void)
{
	data_make_valid_inlined(g_level_campaign_handles);
	data_make_valid_inlined(g_level_multiplayer_handles);
	level_load_content_maps();
	level_build_campaign_list(g_level_campaign_handles, 1);
	level_build_multiplayer_list(g_level_multiplayer_handles);
}
