/* The level catalog connects campaign and multiplayer maps to scenario paths and menu entries.
   Campaign progression follows map IDs. Multiplayer maps have a separate display order. */

#ifndef LEVEL_CATALOG_H
#define LEVEL_CATALOG_H

#include "level_definitions.h"

/* The game's own campaign, the only one that the menus ask for. */
enum { k_main_campaign_id = 1 };

/* A party can start with this campaign map even if nobody has reached it. The maps before it are for solo play only. */
enum { k_first_campaign_map_id_for_party = 0x69 };

/* Index in g_window_manager.music_and_content_status for a content search or map package failure. */
enum { k_content_failed_status = 4 };

/* One scenario in the campaign path table. A lookup by filename can recover both IDs. */
struct s_campaign_path_entry
{
	long campaign_id;
	long map_id;
	char map_path[k_level_path_length];
};

struct s_record_pool;
struct s_level_path;

/* Returns the first entry matching both IDs, or NULL. */
s_campaign_path_entry *level_find_campaign_scenario(long campaign_id, long map_id);

/* Returns the first case-sensitive filename match or NULL. Drops directories through the last
   backslash on both paths. */
s_campaign_path_entry *level_find_campaign_by_filename(const char *name);

/* Returns the least map ID above map_id in this campaign, or NONE at the end. */
long level_next_campaign_map(long campaign_id, long map_id);

/* Marks both menu lists invalid without freeing their pools. */
void level_lists_invalidate();

/* Returns the first menu definition matching map_id alone, or NULL. */
s_campaign_level_entry *__fastcall level_find_campaign_definition(long map_id);

/* Returns the highest map ID in the campaign, or NONE if the campaign is empty. */
long __fastcall level_last_campaign_map(long campaign_id);

/* Returns the lowest multiplayer map ID. Skips free slots and returns NONE for an empty list. */
long __fastcall level_first_multiplayer_map();

/* Returns the first matching entry, or NULL. A map ID of NONE requests the first free slot. */
s_multiplayer_level_entry *__fastcall level_find_multiplayer_map(long map_id);

/* Return the campaign or multiplayer menu list, a pool of s_level_datum records (level_definitions.h).
   Both lookups give NULL if the shared menu definitions are absent. */
s_record_pool *__fastcall level_get_campaign_list();

s_record_pool *__fastcall level_get_multiplayer_list();

/* Returns the scenario path for a map or NULL when no entry matches.
   A campaign ID of NONE selects multiplayer. If both IDs are NONE, a free multiplayer
   slot can supply the path. */
const char *__fastcall level_get_scenario_path(long campaign_id, long map_id);

/* Formats and returns path's string. It holds up to 259 characters plus the terminating zero. */
char *__cdecl level_path_print(s_level_path *path, char const *format, ...);

/* Rebuilds both lists. In the main menu, applies downloaded map packages first. */
void level_lists_rebuild(void);

#endif
