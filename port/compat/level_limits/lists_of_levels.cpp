// Tests that the menus list at most 20 campaign levels and 50 multiplayer maps when the main menu's level supplies more.
// The test counts the campaign levels that the game sends to the sorter and the records that it requests for the maps.

#include "../../../src/maps/level_catalog.cpp"
#include "../network_limits/limits.h"

enum { ENTRIES = 60, CAMPAIGN = 1 };

s_tag_header_globals *g_globals_tag;
s_loaded_scenario *g_scenario;
s_record_pool *g_level_campaign_handles, *g_level_multiplayer_handles;

static long records_requested, sorted;
void __fastcall record_pool_release_all(s_record_pool *) { records_requested = 0; }
long __fastcall record_pool_allocate(s_record_pool *) { records_requested++; return NONE; }
void c_array_sorter::sort_4byte(long *, unsigned long count, t_sort_4byte_compare_function, const void *) { sorted = count; }
long __fastcall binary_search_4byte(long, const long *, long, t_search_4byte_compare_function, const long *) { return NONE; }

static s_campaign_path_table levels;
static s_multiplayer_level_table maps;

/* Returns how many campaign levels the game sends to the sorter when the menu supplies count entries. */
static long campaign_levels(long count)
{
	levels.count = count;
	level_build_campaign_list(NULL, CAMPAIGN);
	return sorted;
}

/* Returns how many map records the game asks for when the menu supplies count entries. */
static long multiplayer_maps(long count)
{
	maps.count = count;
	level_build_multiplayer_list(g_level_multiplayer_handles);
	return records_requested;
}

static void port_test(void)
{
	static s_tag_header_globals globals;
	static s_campaign_path_entry level_entries[ENTRIES];
	static s_multiplayer_level_entry map_entries[ENTRIES];
	static s_record_pool handles;
	static s_loaded_scenario scenario;

	for (long i = 0; i < ENTRIES; i++)
	{
		level_entries[i].campaign_id = CAMPAIGN;
		level_entries[i].map_id = i;
		map_entries[i].map_id = i;
	}
	levels.paths = level_entries;
	maps.levels = map_entries;
	globals.has_campaign_paths = globals.has_level_definitions = &globals;
	globals.campaign_paths = &levels;
	globals.level_definitions = &maps.campaign;
	g_globals_tag = &globals;
	g_scenario = &scenario;
	g_level_multiplayer_handles = &handles;

	limit_check(campaign_levels(20) == 20, "a campaign of 20 levels is listed whole");
	limit_check(multiplayer_maps(50) == 50, "50 maps are listed");
	limit_check(campaign_levels(22) == 20, "of 22 levels the first 20 are listed");
	limit_check(multiplayer_maps(ENTRIES) == 50, "of 60 maps 50 are listed");
}
