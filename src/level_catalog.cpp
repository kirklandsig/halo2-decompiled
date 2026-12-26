// @flags /O2 /Gr
/* The level catalog connects map IDs to scenario paths and builds the lists shown in the menus.
   Campaign levels follow map ID order. Installed content can change the multiplayer display order.
   Start at level_lists_rebuild, at the end. */

#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "data_array.h"
#include "array_sort.h"
#include "data_slot_walk.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "record_pool.h"
#include "multiplayer_map_packages.h"
#include "map_types.h"

/* The campaign levels and the multiplayer maps are two lists in the same block of the globals tag. */
struct s_campaign_level_table
{
	byte unknown00[8];
	long count;
	s_campaign_level_entry *levels;
};

/* The scenario path of each campaign level, found by campaign ID and map ID. */
struct s_campaign_path_table
{
	long count;
	s_campaign_path_entry *paths;
};

/* The same block with its second list, the multiplayer maps. */
struct s_multiplayer_level_table
{
	s_campaign_level_table campaign;
	long count;
	s_multiplayer_level_entry *levels;
};
CHECK_OFFSET(s_campaign_level_table, levels, 0xc);
CHECK_OFFSET(s_multiplayer_level_table, count, 0x10);
CHECK_OFFSET(s_multiplayer_level_table, levels, 0x14);

// Returns the table of campaign menu entries, or null if the globals tag has no level definitions.
// The searches below fetch their table again for each entry to preserve the original loads.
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

// Returns the entry at index, or null if there is no table or it is empty. The index is not checked.
static s_campaign_level_entry *level_get_campaign_level_entry(s_campaign_level_table *table, long index)
{
	s_campaign_level_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->levels + index;
	return entry;
}

// Returns the table of campaign scenario paths, or null if no scenario is loaded or the globals tag has none.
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

// Returns the entry at index, or null if there is no table or it is empty. The index is not checked.
static s_campaign_path_entry *level_get_campaign_path_entry(s_campaign_path_table *table, long index)
{
	s_campaign_path_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->paths + index;
	return entry;
}

// Returns the table of multiplayer menu entries, or null if the globals tag has no level definitions.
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

// Returns the entry at index, or null if there is no table or it is empty. The index is not checked.
static s_multiplayer_level_entry *level_get_multiplayer_level_entry(s_multiplayer_level_table *table, long index)
{
	s_multiplayer_level_entry *entry = 0;
	if (table && table->count > 0)
		entry = table->levels + index;
	return entry;
}

// Marks both menu lists invalid without freeing their pools.
// @retail 0x19c1d0
void level_lists_invalidate()
{
	g_level_campaign_handles->valid = false;
	g_level_multiplayer_handles->valid = false;
}

// Returns the menu entry of a campaign level, or null. The map ID alone selects its localized names,
// descriptions and picture.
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

// Returns the entry with a level's scenario path, or null unless both the campaign ID and map ID match the same entry.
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

// Returns the first entry whose scenario path ends in the same filename as name, or null. The comparison is
// case-sensitive, and only a backslash separates directories from the filename.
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
			const char *wanted = strrchr(name, '\\');
			wanted = wanted ? wanted + 1 : name;
			const char *candidate = strrchr(entry->map_path, '\\');
			candidate = candidate ? candidate + 1 : entry->map_path;
			if (!strcmp(candidate, wanted))
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// Returns the map ID of the next level, the smallest above map_id in this campaign. NONE marks the end.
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

// Returns the map ID of the last level, the highest in the campaign. An empty campaign gives NONE.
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

// Returns the lowest multiplayer map ID. Free slots are skipped and an empty list gives NONE.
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

// Returns the menu entry of a multiplayer map, or null. A map package can request the first free slot
// by passing NONE as the map ID.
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

// Returns the campaign level list or null if the map lacks the menu definitions.
// Both lists depend on the same menu definitions block, so the campaign table lookup serves both.
// @retail 0x19c670
s_record_pool *level_get_campaign_list()
{
	s_campaign_level_table *table = level_get_campaign_level_table();
	s_record_pool *result = 0;
	if (table)
		result = g_level_campaign_handles;
	return result;
}

// Returns the multiplayer map list or null if the map lacks the menu definitions.
// @retail 0x19c6a0
s_record_pool *level_get_multiplayer_list()
{
	s_campaign_level_table *table = level_get_campaign_level_table();
	s_record_pool *result = 0;
	if (table)
		result = g_level_multiplayer_handles;
	return result;
}

// Returns whether the first map ID is greater, which tells the sort that the two stand in the wrong order.
// @retail 0x19c7c0
bool __stdcall level_id_is_greater(long first_id, long second_id, const void *context)
{
	bool result = first_id > second_id;
	return result;
}

// Compares two map IDs for the binary search among the downloaded maps. The sign of the result gives their order.
// @retail 0x19c7d0
long __stdcall level_compare_map_ids(long first_id, long second_id, const void *context)
{
	return first_id - second_id;
}

// Returns the scenario path for a map or null if the lookup fails.
// A campaign ID of NONE selects multiplayer. A multiplayer map ID of NONE can match a free slot.
// @retail 0x19c970
const char *level_get_scenario_path(long campaign_id, long map_id)
{
	const char *path = 0;
	if (campaign_id == NONE)
	{
		s_multiplayer_level_entry *level = level_find_multiplayer_map(map_id);
		if (level)
			path = level->map_path;
	}
	else
	{
		s_campaign_path_entry *level = level_find_campaign_scenario(campaign_id, map_id);
		if (level)
			path = level->map_path;
	}
	return path;
}

// Compares two multiplayer maps for qsort by the display order stored in each map definition.
// @retail 0x19c9a0
int __cdecl level_compare_multiplayer_order(const void *first_map_id, const void *second_map_id)
{
	s_multiplayer_level_entry *first = level_find_multiplayer_map(*(const long *)first_map_id);
	s_multiplayer_level_entry *second = level_find_multiplayer_map(*(const long *)second_map_id);
	if (first->display_order > second->display_order)
		return 1;
	return first->display_order < second->display_order ? -1 : 0;
}

typedef long (__stdcall *t_search_4byte_compare_function)(long, long, const void *);
long binary_search_4byte(long key, const long *base, long count, t_search_4byte_compare_function compare, const long *context);

// Returns the record in this slot of a menu list.
static inline s_level_datum *level_datum_get(s_record_pool *list, long index)
{
	return (s_level_datum *)(list->data + index * sizeof(s_level_datum));
}

// Lists the levels of a campaign in ascending map ID order.
// @retail 0x19c6d0
void level_build_campaign_list(s_record_pool *list, long campaign_id)
{
	long map_ids[k_campaign_level_limit];
	s_campaign_path_table *table = level_get_campaign_path_table();
	long count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_campaign_path_entry *entry = level_get_campaign_path_entry(level_get_campaign_path_table(), i);

#if GAME_BUILD /* The console's code writes a 21st level past the end of map_ids. */
			if (count >= k_campaign_level_limit)
				break;
#endif
			if (entry->campaign_id == campaign_id && entry->map_id != NONE)
				map_ids[count++] = entry->map_id;
		}
	}

	c_array_sorter sorter;
	sorter.sort_4byte(map_ids, count, level_id_is_greater, 0);
	record_pool_release_all(list);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(list);

		if (datum_index != NONE)
			level_datum_get(list, datum_index & k_record_pool_index_mask)->map_id = map_ids[i];
	}
}

/* The IDs of the downloaded maps, sorted for the binary search. */
struct s_downloaded_maps
{
	long count;
	long map_ids[k_multiplayer_level_limit];
};

// Lists the multiplayer maps in display order. A separate list of the downloaded ones lets the second pass mark
// them without changing that order.
// @retail 0x19c7e0
void level_build_multiplayer_list(s_record_pool *list)
{
	long map_ids[k_multiplayer_level_limit];
	s_downloaded_maps downloaded;
	s_multiplayer_level_table *table = level_get_multiplayer_level_table();
	long count = 0;
	downloaded.count = 0;

	// Skip empty slots and keep a separate copy of each downloaded ID.
	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_multiplayer_level_entry *entry = level_get_multiplayer_level_entry(level_get_multiplayer_level_table(), i);

#if GAME_BUILD /* The console's code writes a 51st map past the end of map_ids. */
			if (count >= k_multiplayer_level_limit)
				break;
#endif
			if (entry->map_id != NONE)
			{
				map_ids[count++] = entry->map_id;
				if (entry->flags & k_multiplayer_level_is_downloaded_flag)
				{
					long index = downloaded.count;
					// This read precedes the count change to match the original's code.
					long map_id = entry->map_id;

					downloaded.count = index + 1;
					downloaded.map_ids[index] = map_id;
				}
			}
		}
	}

	// Fill the menu slots in display order, including downloaded maps.
	qsort(map_ids, count, sizeof(long), level_compare_multiplayer_order);
	record_pool_release_all(list);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(list);

		if (datum_index != NONE)
			level_datum_get(list, datum_index & k_record_pool_index_mask)->map_id = map_ids[i];
	}

	// Sort just the downloaded IDs so each menu slot can be checked by binary search.
	{
		c_array_sorter sorter;
		sorter.sort_4byte(downloaded.map_ids, downloaded.count, level_id_is_greater, 0);
	}

	s_record_pool_iterator iterator;
	s_level_datum *datum;

	iterator.data = list;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	// Each step checks the pool's high water index again to match the original's code.
	// New records start cleared. Only matches need their download flag set.
	while ((datum = (s_level_datum *)slot_walk_advance(&iterator)) != NULL)
	{
		if (binary_search_4byte(datum->map_id, downloaded.map_ids, downloaded.count, level_compare_map_ids, 0) != NONE)
			datum->is_downloaded = true;
	}
}

// Formats a level path and returns its string. The path ends with a null byte even after truncation.
// @retail 0x19c9e0
char *level_path_print(s_level_path *path, char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(path->string, sizeof(path->string) - 1, format, arguments);
	path->string[sizeof(path->string) - 1] = 0;

	return path->string;
}

/* Marks a list valid and empties it. This inline form of record_pool_activate matches the original's code. */
static inline void data_make_valid_inlined(s_record_pool *list)
{
	list->valid = true;
	record_pool_release_all(list);
}

bool content_find_first(s_content_item *item, void **find_handle);
bool content_find_next(void *find_handle, s_content_item *item);

// Loads patch.lvl, the menu entries of a downloaded map package, from each content directory in the main menu.
// Every scenario clears the menu error flag first. A failed patch sets the flag and the search continues with
// the next package.
// @retail 0x19c120
void level_load_content_maps(void)
{
	g_window_manager.music_and_content_status[k_content_failed_status] = false;
	if (g_scenario->type == _map_type_main_menu)
	{
		void *handle;
		s_content_item item;

		item.directory[0] = 0;
		item.display_name[0] = 0;
		if (content_find_first(&item, &handle) != 0)
		{
			do
			{
				// Each failed package sets the menu error flag separately to match the original's code.
				if (!level_load_map_patch(&item))
					*(volatile bool *)&g_window_manager.music_and_content_status[k_content_failed_status] = true;
			}
			while (content_find_next((void *)handle, &item));
		}
	}
}

// Builds the campaign and multiplayer lists of the menus. Map packages take effect first, so that the lists
// include their maps.
// @retail 0x19c190
void level_lists_rebuild(void)
{
	data_make_valid_inlined(g_level_campaign_handles);
	data_make_valid_inlined(g_level_multiplayer_handles);
	level_load_content_maps();
	level_build_campaign_list(g_level_campaign_handles, k_main_campaign_id);
	level_build_multiplayer_list(g_level_multiplayer_handles);
}
