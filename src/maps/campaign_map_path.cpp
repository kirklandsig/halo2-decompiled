// @flags /O2 /arch:SSE /Gr
/* Finds the map file of the next campaign level. During play, loading.cpp requests a copy if the map is missing. */

#include "base_definitions.h"
#include "globals.h"
#include "level_catalog.h"
#include "campaign_map_path.h"
#include "game_option_records.h"

// Returns the path with the next higher map ID in this campaign, or NULL.
// If the campaign ID is missing, look up both IDs by filename, once for each ID.
// @retail 0x163610
char *campaign_get_next_map_path()
{
	char *result = NULL;
	// The game options start at s_current_game::game_mode. The campaign ID, map ID and path
	// are the same fields in both records. The campaign test and both filename lookups
	// use the same game options pointer to match the original's code.
	s_game_options *options = (s_game_options *)&g_current_game->game_mode;
	if (options && options->game_mode == _game_mode_campaign_level)
	{
		long campaign_id = options->campaign_id;
		long map_id = options->map_id;
		if (campaign_id == NONE)
		{
			s_campaign_path_entry *entry = level_find_campaign_by_filename(options->map_path);
			campaign_id = NONE;
			if (entry)
				campaign_id = entry->campaign_id;
			entry = level_find_campaign_by_filename(options->map_path);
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
