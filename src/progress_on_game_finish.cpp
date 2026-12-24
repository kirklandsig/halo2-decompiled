// @flags /O2 /arch:SSE /Gr
/* At the end of a campaign map, the game requests a profile save and advances the campaign.
   A multiplayer game starts its finish countdown instead. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"

void game_finish_countdown_start();

/* The arguments are the player slot, the difficulty and the map: the slot's profile keeps the furthest map
   reached on each difficulty. */
void player_slot_raise_level_reached(long kind, long difficulty, long position);
void main_request_profile_save(void);
void campaign_advance_to_next_map(void);

static __forceinline bool game_loop_state_is(long state)
{
	return g_current_game_options->state == state;
}

/* Returns the next player slot in the range 0 to 3, or NONE after the last. */
static __forceinline long game_finish_progress_kind_next(long kind)
{
	long next = NONE;
	if (kind >= 0 && kind < 3)
		next = kind + 1;
	return next;
}

/* For a running campaign with a map ID (position_b), checks all four slots (kind) and updates each
   profile only if the map advances its record for this difficulty. Requests the next map or the main
   menu if no next map is available. */
// @retail 0x1388e0
void game_finish(void)
{
	s_game_options_view *options = g_current_game_options;
	if (options && options->is_running)
	{
		if (options->state == _game_state_campaign)
		{
			/* The campaign test repeats to match the original's code. */
			if (game_loop_state_is(_game_state_campaign) && options->position_b != NONE)
			{
				long kind = 0;
				do
				{
					player_slot_raise_level_reached(kind, options->difficulty, options->position_b);
					kind = game_finish_progress_kind_next(kind);
				}
				while (kind != NONE);
				main_request_profile_save();
			}
			campaign_advance_to_next_map();
		}
		else if (options->state == _game_state_multiplayer)
		{
			game_finish_countdown_start();
		}
	}
}

