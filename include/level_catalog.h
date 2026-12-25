/* The campaign catalog pairs a campaign ID (key0) and map ID (key1) with a scenario path (name).
   The game uses these entries to find the current level and advance through the campaign by map ID. */

#ifndef LEVEL_CATALOG_H
#define LEVEL_CATALOG_H

struct s_entry_a
{
	long key0;
	long key1;
	char name[0x100];
};

s_entry_a *level_find_campaign_scenario(long key0, long key1);
s_entry_a *level_find_campaign_by_filename(const char *name);
long level_next_campaign_map(long key0, long key1);

struct s_entry_b;
struct s_entry_c;
struct s_record_pool;
struct s_level_path;

void level_lists_invalidate();

/* The menu looks up a level's localized names, descriptions and picture by map ID alone. */
s_entry_b *__fastcall level_find_campaign_definition(long key);

/* The last level has the highest map ID in the campaign. An empty campaign gives NONE. */
long __fastcall level_last_campaign_map(long key0);

/* The first map has the lowest multiplayer map ID. Free slots are skipped and an empty list gives NONE. */
long __fastcall level_first_multiplayer_map();

/* A map package can request the first free slot by passing NONE as the map ID. */
s_entry_c *__fastcall level_find_multiplayer_map(long key);

/* Both list lookups return null when the map lacks the menu definitions. */
s_record_pool *__fastcall level_get_campaign_list();

s_record_pool *__fastcall level_get_multiplayer_list();

/* A campaign ID of NONE selects multiplayer. Either lookup returns null if the map is missing. */
const char *__fastcall level_get_scenario_path(long campaign_id, long map_id);

/* The path holds up to 259 characters and always ends with a null byte, even after truncation. */
char *__cdecl level_path_print(s_level_path *path, char const *format, ...);

/* Map packages take effect before the lists for campaign 1 and multiplayer are built. */
void level_lists_rebuild(void);

#endif
