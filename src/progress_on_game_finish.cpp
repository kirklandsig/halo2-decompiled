// @flags /O2 /arch:SSE /Gr
/* At the end of a campaign map, the game requests a profile save and advances the campaign.
   A multiplayer game starts its finish countdown instead. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "main_requests.h"
#include "campaign_level_completion.h"

/* Matches k_player_slot_count in player_slots.h: one local slot per controller. */
#define k_player_slot_count 4

/* The slot's profile keeps the furthest map reached on each difficulty. */
void player_slot_raise_level_reached(long player_slot, long difficulty, long map_id);

static __forceinline bool game_loop_state_is(long state)
{
	return g_current_game->game_type == state;
}

/* Returns the next player slot in the range 0 to 3, or NONE after the last. */
static __forceinline long game_finish_progress_kind_next(long player_slot)
{
	long next = NONE;
	if (player_slot >= 0 && player_slot < k_player_slot_count - 1)
		next = player_slot + 1;
	return next;
}

/* For a running campaign with a map ID, checks all four player slots and updates each
   profile only if the map advances its record for this difficulty. Requests the next map or the main
   menu if no next map is available. */
// @retail 0x1388e0
void game_finish(void)
{
	s_current_game *options = g_current_game;
	if (options && options->is_running)
	{
		if (options->game_type == _game_state_campaign)
		{
			/* The campaign test repeats to match the original's code. */
			if (game_loop_state_is(_game_state_campaign) && options->map_id != NONE)
			{
				long player_slot = 0;
				do
				{
					player_slot_raise_level_reached(player_slot, options->difficulty, options->map_id);
					player_slot = game_finish_progress_kind_next(player_slot);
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

