// @flags /O2 /arch:SSE /Gr
/* What happens when a game ends: a campaign saves the players' progress and goes on to the next map, a
   multiplayer game starts its finish countdown. game_finish stands apart from the rest of the game loop in
   game_loop.cpp to match the original's code. */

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

/* The player slot after this one (0 to 3), or NONE after the last. */
static __forceinline long game_finish_progress_kind_next(long kind)
{
	long next = NONE;
	if (kind >= 0 && kind < 3)
		next = kind + 1;
	return next;
}

/* Finishes the running game. In a campaign the profile in each of the four player slots (the local called
   kind) records the map just played (position_b) for the current difficulty, and the next map or, after the
   last, the main menu is requested. */
// @retail 0x1388e0
void game_finish(void)
{
	s_game_options_view *options = g_current_game_options;
	if (options && options->is_running)
	{
		if (options->state == _game_state_campaign)
		{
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

