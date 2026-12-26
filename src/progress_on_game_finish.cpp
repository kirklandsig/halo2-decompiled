// @flags /O2 /arch:SSE /Gr
/* A finished campaign advances even without a map ID. Only a map with an ID requests a profile save.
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
static __forceinline long game_finish_next_player_slot(long player_slot)
{
	long next = NONE;
	if (player_slot >= 0 && player_slot < k_player_slot_count - 1)
		next = player_slot + 1;
	return next;
}

/* Check all four slots for profiles with a file index. Raise the furthest map reached
   on this difficulty and request one save for all slots. The campaign then requests
   the next map, or the main menu if there is none. Nonleaders wait for the session leader's choice. */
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

