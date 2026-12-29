// @flags /O2 /arch:SSE /Gr
/* At the end of a campaign map, the game records the players' progress and advances the campaign.
   Without a map ID it skips the profile updates and save. A multiplayer game starts its finish countdown instead. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "main_requests.h"
#include "campaign_level_completion.h"

/* Raises the furthest map reached on this difficulty if the map ID is higher than the
   stored one. Requires a map ID and a profile with a file index. */
void player_slot_raise_level_reached(long player_slot, long difficulty, long map_id);

/* Returns true if the running game has this mode, an e_game_mode. */
static __forceinline bool game_mode_is(long game_mode)
{
	return g_current_game->game_mode == game_mode;
}

/* Returns the next player slot in the range 0 to 3, or NONE after the last. */
static __forceinline long game_finish_next_player_slot(long player_slot)
{
	long next = NONE;
	if (player_slot >= 0 && player_slot < (long)k_maximum_gamepads - 1)
		next = player_slot + 1;
	return next;
}

/* Advances the campaign or starts the multiplayer finish countdown. With a campaign map ID,
   raises the furthest map reached on this difficulty for each profile with a file index and
   requests one save for all slots. The campaign requests the next map or waits for the session leader
   to select it. If no next map is available, it requests the main menu. */
// @retail 0x1388e0
void game_finish(void)
{
	s_current_game *current_game = g_current_game;
	if (current_game && current_game->is_running)
	{
		if (current_game->game_mode == _game_mode_campaign_level)
		{
			/* The campaign test repeats to match the original's code. The map ID gates only the profile work. */
			if (game_mode_is(_game_mode_campaign_level) && current_game->map_id != NONE)
			{
				long player_slot = 0;
				do
				{
					player_slot_raise_level_reached(player_slot, current_game->difficulty, current_game->map_id);
					player_slot = game_finish_next_player_slot(player_slot);
				}
				while (player_slot != NONE);
				main_request_profile_save();
			}
			campaign_advance_to_next_map();
		}
		else if (current_game->game_mode == _game_mode_multiplayer)
		{
			game_finish_countdown_start();
		}
	}
}

