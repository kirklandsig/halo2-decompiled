// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "globals.h"
#include "level_catalog.h"
#include "campaign_map_path.h"

// The options start at game_type, inside the current game. Keep this interior
// pointer for the null test and for both lookups by filename.
struct s_loading_map_view
{
	long game_type;
	byte unknown04[0x14 - 4];
	s_campaign_path_entry level;
};
CHECK_OFFSET(s_loading_map_view, level, 0x14);
CHECK_OFFSET(s_loading_map_view, level.map_path, 0x1c);

// Returns the path of the map that follows the current one in the campaign, or NULL. If the options do not
// give the campaign, both IDs come from the map filename. The repeated lookup matches the original's code.
// @retail 0x163610
char *campaign_get_next_map_path()
{
	char *result = NULL;
	s_loading_map_view *map = (s_loading_map_view *)&g_current_game->game_type;
	if (map && map->game_type == _game_state_campaign)
	{
		long campaign_id = map->level.campaign_id;
		long map_id = map->level.map_id;
		if (campaign_id == NONE)
		{
			s_campaign_path_entry *entry = level_find_campaign_by_filename(map->level.map_path);
			campaign_id = NONE;
			if (entry)
				campaign_id = entry->campaign_id;
			entry = level_find_campaign_by_filename(map->level.map_path);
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
