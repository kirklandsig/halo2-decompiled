// @flags /O2 /arch:SSE /Gr
/* What happens when a player touches a flag or bomb that lies on the ground, and the test whether a
   multiplayer game turns the dynamic lights off. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "game_engine_events.h"
#include "game_engine_markers.h"
#include "game_results_record_and_updates.h"
#include "game_results_recording.h"
#include "ctf_assault.h"
#include "game_engine_event_responses.h"

/* the team that an event names: none for the neutral slot 8 */
static __forceinline long event_team(short team)
{
	return team == 8 ? NONE : team;
}

/* Touching an away flag of the player's team or an opposing bomb returns it if bit 2 allows it.
   Otherwise the player gets a warning. Neutral items are ignored. Only the host or local game returns
   items before the finish countdown. Both returns count toward statistics, but only flags earn a medal. */
// @retail 0x241620 standard
void c_game_engine_markers::on_player_at_objective(long player_index, long objective_object_index)
{
	s_event_player *player = event_player_get(player_index);
	long absolute_index = player_index & 0xffff;
	byte *objective_object = (byte *)OBJECT_DATUM_AT(objective_object_index);
	long team = *(short *)(objective_object + 0x17e);
	if (team == NONE || team == 8)
		return;
	s_current_game *options = g_current_game;
	if ((options->engine_index != _match_engine_assault && team == player->team) || (options->engine_index == _match_engine_assault && team != player->team))
	{
		if (options->engine_flags & 4)
		{
			if (options->simulation_mode != 4 && !options->finish_countdown_started && (g_ctf_objective_table->flags[team] & 1))
			{
				if (options->engine_index == _match_engine_assault)
					game_results_add_statistic(absolute_index, player->team, 0x16, 1);
				else
				{
					game_results_add_statistic(absolute_index, player->team, 0x11, 1);
					game_results_add_medal(absolute_index, 0x14, 1);
				}
				s_event event;
				game_engine_event_set_cause_player(player_index, game_engine_event_initialize(options->engine_index == _match_engine_assault ? 10 : 3, 3, &event));
				event.effect_team = (short)event_team((short)team);
				game_engine_event_send(&event);
				ctf_return_objective_home(objective_object_index, false);
			}
		}
		else if (g_ctf_objective_table->flags[team] & 1)
			ctf_warn_action_blocked(player_index, false);
	}
}

/* With respect_engine set, bit 1 of the active multiplayer engine's state disables dynamic lights.
   This function stays here to match the original's code. */
bool lights_engine_enabled(bool respect_engine)
{
	bool enabled = true;
	if (respect_engine)
	{
		s_multiplayer_match_state *globals = g_multiplayer_match_state;
		if (g_game_engine_table[globals->engine_index])
			enabled = !(bool)((*(dword *)globals >> 1) & 1);
	}
	return enabled;
}
