// @flags /O2 /arch:SSE /Gr
/* At the end of a campaign map, the game records the players' progress and advances the campaign.
   Without a map ID it skips the profile updates and save. A multiplayer game starts its finish countdown instead. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "main_requests.h"
#include "campaign_level_completion.h"

/* Matches k_player_slot_count in player_slots.h: one local slot per controller. */
#define k_player_slot_count 4

/* Raises the furthest map reached on this difficulty if the map ID is higher than the
   stored one. Requires a map ID and a profile with a file index. */
void player_slot_raise_level_reached(long player_slot, long difficulty, long map_id);

static __forceinline bool game_loop_state_is(long state)
{
	return g_current_game->game_type == state;
}

/* Returns the next player slot in the range 0 to 3, or NONE after the last. */
static __forceinline long game_finish_next_player_slot(long player_slot)
{
	long next = NONE;
	if (player_slot >= 0 && player_slot < k_player_slot_count - 1)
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
	s_current_game *options = g_current_game;
	if (options && options->is_running)
	{
		if (options->game_type == _game_state_campaign)
		{
			/* The campaign test repeats to match the original's code. The map ID gates only the profile work. */
			if (game_loop_state_is(_game_state_campaign) && options->map_id != NONE)
			{
				long player_slot = 0;
				do
				{
					player_slot_raise_level_reached(player_slot, options->difficulty, options->map_id);
					player_slot = game_finish_next_player_slot(player_slot);
				}
				while (player_slot != NONE);
				main_request_profile_save();
			}
			campaign_advance_to_next_map();
		}
		else if (options->game_type == _game_state_multiplayer)
		{
			game_finish_countdown_start();
		}
	}
}

