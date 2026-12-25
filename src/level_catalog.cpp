// @flags /O2 /Gr
/* The level catalog connects map IDs to scenario paths and builds the lists shown in the menus.
   Campaign levels follow map ID order. Multiplayer maps have their own display order, which
   installed content can change. */

#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "level_catalog.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "record_pool.h"
#include "multiplayer_map_packages.h"

/* Campaign and multiplayer definitions occupy different offsets in the same block. */
struct s_campaign_level_entry
{
	byte unknown00[4];
	long map_id;
	byte unknown08[0xb50 - 8];
};

struct s_multiplayer_level_entry
{
	long map_id;
	byte unknown04[0xc50 - 4];
	byte flags;
	byte unknownc51[0xc64 - 0xc51];
};

struct s_campaign_level_table
{
	long unknown00;
	long unknown04;
	long count;
	s_campaign_level_entry *data;
};

struct s_campaign_path_table
{
	long count;
	s_campaign_path_entry *data;
};

struct s_multiplayer_level_table
{
	long unknown00[4];
	long count;
	s_multiplayer_level_entry *data;
};

static s_campaign_level_table *level_get_campaign_level_table()
{
	s_tag_header_globals *globals = g_globals_tag;
	s_campaign_level_table *table;
	if (globals->has_level_definitions)
		table = globals->level_definitions;
	else
		table = 0;
	return table;
}

static s_campaign_level_entry *level_get_campaign_level_entry(s_campaign_level_table *table, long index)
{
	s_campaign_level_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_campaign_path_table *level_get_campaign_path_table()
{
	s_campaign_path_table *table = 0;
	if (g_scenario && g_globals_tag)
	{
		s_tag_header_globals *globals = g_globals_tag;
		if (globals->has_campaign_paths)
			table = globals->campaign_paths;
		else
			table = 0;
	}
	return table;
}

static s_campaign_path_entry *level_get_campaign_path_entry(s_campaign_path_table *table, long index)
{
	s_campaign_path_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_multiplayer_level_table *level_get_multiplayer_level_table()
{
	s_tag_header_globals *globals = g_globals_tag;
	s_multiplayer_level_table *table;
	if (globals->has_level_definitions)
		table = (s_multiplayer_level_table *)globals->level_definitions;
	else
		table = 0;
	return table;
}

static s_multiplayer_level_entry *level_get_multiplayer_level_entry(s_multiplayer_level_table *table, long index)
{
	s_multiplayer_level_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

// @retail 0x19c1d0
void level_lists_invalidate()
{
	g_level_campaign_handles->valid = 0;
	g_level_multiplayer_handles->valid = 0;
}

// The menu looks up a level's localized names, descriptions and picture by map ID alone.
// @retail 0x19c1f0
s_campaign_level_entry *level_find_campaign_definition(long map_id)
{
	s_campaign_level_table *table = level_get_campaign_level_table();
	s_campaign_level_entry *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_campaign_level_entry *entry = level_get_campaign_level_entry(level_get_campaign_level_table(), i);
			if (entry->map_id == map_id)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// The lookup returns null unless both the campaign ID and map ID match the same entry.
// @retail 0x19c270
s_campaign_path_entry *level_find_campaign_scenario(long campaign_id, long map_id)
{
	s_campaign_path_table *table = level_get_campaign_path_table();
	s_campaign_path_entry *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);
			if (entry->map_id == map_id && entry->campaign_id == campaign_id)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// The first case-sensitive filename match wins. Only a backslash separates directories from the filename.
// @retail 0x19c320
s_campaign_path_entry *level_find_campaign_by_filename(const char *name)
{
	s_campaign_path_table *table = level_get_campaign_path_table();
	s_campaign_path_entry *result = 0;
	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);
			const char *a = strrchr(name, 0x5c);
			a = a ? a + 1 : name;
			const char *b = strrchr(entry->map_path, 0x5c);
			b = b ? b + 1 : entry->map_path;
			if (!strcmp(b, a))
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// The next level has the smallest map ID above map_id in this campaign. NONE marks the end.
// @retail 0x19c440
long level_next_campaign_map(long campaign_id, long map_id)
{
	s_campaign_path_table *table = level_get_campaign_path_table();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);
			if (entry->campaign_id == campaign_id && entry->map_id > map_id)
			{
				if (result == NONE || entry->map_id < result)
					result = entry->map_id;
			}
		}
	}
	return result;
}

// The last level has the highest map ID in the campaign. An empty campaign gives NONE.
// @retail 0x19c4e0
long level_last_campaign_map(long campaign_id)
{
	s_campaign_path_table *table = level_get_campaign_path_table();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);
			if (entry->campaign_id == campaign_id && entry->map_id != NONE && result <= entry->map_id)
				result = entry->map_id;
		}
	}
	return result;
}

// The first map has the lowest multiplayer map ID. Free slots are skipped and an empty list gives NONE.
// @retail 0x19c580
long level_first_multiplayer_map()
{
	long result = NONE;
	s_multiplayer_level_table *table = level_get_multiplayer_level_table();
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_multiplayer_level_entry *entry = level_get_multiplayer_level_entry(level_get_multiplayer_level_table(), i);
			long map_id = entry->map_id;
			if (map_id != NONE && (result == NONE || map_id < result))
				result = map_id;
		}
	}
	return result;
}

// A map package can request the first free slot by passing NONE as the map ID.
// @retail 0x19c5f0
s_multiplayer_level_entry *level_find_multiplayer_map(long map_id)
{
	s_multiplayer_level_table *table = level_get_multiplayer_level_table();
	s_multiplayer_level_entry *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_multiplayer_level_entry *entry = level_get_multiplayer_level_entry(level_get_multiplayer_level_table(), i);
			if (entry->map_id == map_id)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Both list lookups return null when the map lacks the menu definitions.
// @retail 0x19c670
s_record_pool *level_get_campaign_list()
{
	s_campaign_level_table *table = level_get_campaign_level_table();
	s_record_pool *result = 0;
	if (table)
		result = g_level_campaign_handles;
	return result;
}

// @retail 0x19c6a0
s_record_pool *level_get_multiplayer_list()
{
	s_campaign_level_table *table = level_get_campaign_level_table();
	s_record_pool *result = 0;
	if (table)
		result = g_level_multiplayer_handles;
	return result;
}

// @retail 0x19c7c0
bool __stdcall level_id_is_greater(long a, long b, const void *context)
{
	bool result = a > b;
	return result;
}

// The binary search for downloaded maps needs a signed comparison of map IDs.
// @retail 0x19c7d0
long __stdcall level_compare_map_ids(long a, long b, const void *context)
{
	return a - b;
}

// A campaign ID of NONE selects multiplayer. Either lookup returns null if the map is missing.
// @retail 0x19c970
const char *level_get_scenario_path(long campaign_id, long map_id)
{
	const char *path = 0;
	if (campaign_id == NONE)
	{
		s_multiplayer_level_entry *level = level_find_multiplayer_map(map_id);
		if (level)
			path = (const char *)level + 0xb4c;
	}
	else
	{
		s_campaign_path_entry *level = level_find_campaign_scenario(campaign_id, map_id);
		if (level)
			path = level->map_path;
	}
	return path;
}

// The multiplayer menu sorts by the display order stored in each map definition.
// @retail 0x19c9a0
int __cdecl level_compare_multiplayer_order(const void *a, const void *b)
{
	s_multiplayer_level_entry *x = level_find_multiplayer_map(*(const long *)a);
	s_multiplayer_level_entry *y = level_find_multiplayer_map(*(const long *)b);
	if (*(long *)((byte *)x + 0xc4c) > *(long *)((byte *)y + 0xc4c))
		return 1;
	return *(long *)((byte *)x + 0xc4c) < *(long *)((byte *)y + 0xc4c) ? -1 : 0;
}

#include "array_sort.h"
typedef long (__stdcall *t_search_4byte_compare_function)(long, long, const void *);
long binary_search_4byte(long key, const long *base, long count, t_search_4byte_compare_function compare, const long *context);

/* Each eight-byte list entry holds the map ID in value. The custom game menu uses flag
   to hide downloaded maps until a player reaches the last level of campaign 1.
   If that campaign has no levels, the menu shows all maps. */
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

// The campaign pool holds up to 20 levels in ascending map ID order.
// @retail 0x19c6d0
void level_build_campaign_list(s_record_pool *data, long campaign_id)
{
	long values[20];
	s_campaign_path_table *table = level_get_campaign_path_table();
	long count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);

			if (entry->campaign_id == campaign_id && entry->map_id != NONE)
				values[count++] = entry->map_id;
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

// The multiplayer pool holds up to 50 maps in display order. A separate list of IDs with
// flag bit 0 set lets the second pass mark downloaded maps without changing that order.
// @retail 0x19c7e0
void level_build_multiplayer_list(s_record_pool *data)
{
	long keys[50];
	s_flagged_keys flagged;
	s_multiplayer_level_table *table = level_get_multiplayer_level_table();
	long count = 0;
	flagged.count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_multiplayer_level_entry *entry = level_get_multiplayer_level_entry(level_get_multiplayer_level_table(), i);

			if (entry->map_id != NONE)
			{
				keys[count++] = entry->map_id;
				if (entry->flags & 1)
				{
					long index = flagged.count;
					// This read precedes the count change to match the original's code.
					long map_id = entry->map_id;

					flagged.count = index + 1;
					flagged.elements[index] = map_id;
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
	// Each step checks the pool's high water index again to match the original's code.
	while ((datum = (s_level_datum *)slot_walk_advance(&iterator)) != NULL)
	{
		if (binary_search_4byte(datum->value, flagged.elements, flagged.count, level_compare_map_ids, 0) != NONE)
			datum->flag = true;
	}
}

struct s_level_path
{
	char string[0x104];
};

// The path holds up to 259 characters and always ends with a null byte, even after truncation.
// @retail 0x19c9e0
char *level_path_print(s_level_path *path, char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(path->string, sizeof(path->string) - 1, format, arguments);
	path->string[sizeof(path->string) - 1] = 0;

	return path->string;
}

/* This inline form of record_pool_activate matches the original's code. */
static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = 1;
	record_pool_release_all(data);
}

struct s_level_scenario_view
{
	byte unknown00[0x10];
	short type;
};

struct s_content_item
{
	char directory[0x104];
	word display_name[0x80];
};

bool content_find_first(s_content_item *item, void **find_handle);
bool content_find_next(void *find_handle, s_content_item *item);



// Only the main menu scenario (type 2) loads patch.lvl from each content directory.
// A failed patch sets the menu error flag and the search continues with the next package.
// @retail 0x19c120
void level_load_content_maps(void)
{
	g_window_manager.music_and_content_status[4] = false;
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
					*(volatile bool *)&g_window_manager.music_and_content_status[4] = true;
			}
			while (content_find_next((void *)handle, &item));
		}
	}
}

// Map packages take effect before the lists for campaign 1 and multiplayer are built.
// @retail 0x19c190
void level_lists_rebuild(void)
{
	data_make_valid_inlined(g_level_campaign_handles);
	data_make_valid_inlined(g_level_multiplayer_handles);
	level_load_content_maps();
	level_build_campaign_list(g_level_campaign_handles, 1);
	level_build_multiplayer_list(g_level_multiplayer_handles);
}
