// @flags /O2 /arch:SSE /Gr
/* PROGRESS_ON_GAME_FINISH.CPP: finishing the game. game_finish belongs with the rest
   of the game code in game_loop.cpp, but it has to link after
   network_session_client.cpp (sources link in name order): in game_loop.cpp, 15
   network session functions (0x59360 to 0x942d0) take other register
   conventions under LTCG and stop matching. So it keeps this file name. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"

/* game_loop.cpp */
void game_finish_countdown_start();

/* player_slot_raise_level_reached (player_slot_state.cpp): raises the profile's key of the kind to
   the value */
void player_slot_raise_level_reached(long kind, long difficulty, long position);
void main_request_profile_save(void);
void campaign_advance_to_next_map(void);

static __forceinline bool game_loop_state_is(long state)
{
	return g_current_game_options->state == state;
}

/* the profile key kind after this one, or NONE after the last (2) */
static __forceinline long game_finish_progress_kind_next(long kind)
{
	long next = NONE;
	if (kind >= 0 && kind < 3)
		next = kind + 1;
	return next;
}

/* finishes the game: a campaign raises the profile's progress keys to the
   difficulty and position reached; a multiplayer game starts the finish
   countdown */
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

