// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "globals.h"
#include "level_catalog.h"
#include "campaign_map_path.h"
#include "game_option_records.h"

// Returns the path of the map that follows the current one in the campaign, or NULL. If the options do not
// give the campaign, both IDs come from the map filename. The repeated lookup matches the original's code.
// @retail 0x163610
char *campaign_get_next_map_path()
{
	char *result = NULL;
	// Keep the pointer into the current game for the test and for both lookups by filename.
	s_game_options *map = (s_game_options *)&g_current_game->game_type;
	if (map && map->game_type == _game_state_campaign)
	{
		long campaign_id = map->campaign_id;
		long map_id = map->map_id;
		if (campaign_id == NONE)
		{
			s_campaign_path_entry *entry = level_find_campaign_by_filename(map->map_path);
			campaign_id = NONE;
			if (entry)
				campaign_id = entry->campaign_id;
			entry = level_find_campaign_by_filename(map->map_path);
			map_id = NONE;
			if (entry)
				map_id = entry->map_id;
		}
		if (campaign_id != NONE)
		{
			long next_map_id = level_next_campaign_map(campaign_id, map_id);
			if (next_map_id != NONE)
			{
				s_campaign_path_entry *entry = level_find_campaign_scenario(campaign_id, next_map_id);
				if (entry)
					result = entry->map_path;
			}
		}
	}
	return result;
}
