// @flags /O2 /arch:SSE /Gr
/* What happens when a player touches a flag or bomb that lies on the ground, and the test whether a
   multiplayer game turns the dynamic lights off. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_events.h"
#include "game_engine_markers.h"

extern s_slot_table *g_ctf_objective_table;

void game_results_add_statistic(long a, long c, long b, long delta);
void game_results_add_medal(long b, long a, long delta);
void ctf_return_objective_home(long object_index, bool skips_detonation);
void ctf_warn_action_blocked(long player_index, bool flag);

/* the team that an event names: none for the neutral slot 8 */
static __forceinline long event_team(short team)
{
	return team == 8 ? NONE : team;
}

/* A player touches the item unit_index. Only the player's own flag can be returned, and in Assault (engine 9)
   only the bomb of another team. If bit 2 of the engine flags allows returns by touch and the item is away
   from home, it goes home, and the player gets the statistic, the medal and the message; without that option
   there is only a warning. Neutral items (slot 8) stay where they are. */
// @retail 0x241620 standard
void c_game_engine_markers::v39(long player_index, long unit_index)
{
	s_event_player *player = event_player_get(player_index);
	long absolute_index = player_index & 0xffff;
	byte *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
	long team = *(short *)(unit + 0x17e);
	if (team == NONE || team == 8)
		return;
	s_game_options_view *options = g_current_game_options;
	if ((options->engine_index != 9 && team == player->team) || (options->engine_index == 9 && team != player->team))
	{
		if (options->engine_flags & 4)
		{
			if (options->mode != 4 && !options->finish_countdown_started && (g_ctf_objective_table->flags[team] & 1))
			{
				if (options->engine_index == 9)
					game_results_add_statistic(absolute_index, player->team, 0x16, 1);
				else
				{
					game_results_add_statistic(absolute_index, player->team, 0x11, 1);
					game_results_add_medal(absolute_index, 0x14, 1);
				}
				s_event event;
				game_engine_event_set_cause_player(player_index, game_engine_event_initialize(options->engine_index == 9 ? 10 : 3, 3, &event));
				event.effect_team = (short)event_team((short)team);
				game_engine_event_send(&event);
				ctf_return_objective_home(unit_index, false);
			}
		}
		else if (g_ctf_objective_table->flags[team] & 1)
			ctf_warn_action_blocked(player_index, false);
	}
}

/* Tells whether the dynamic lights may be drawn. With respect_engine, a multiplayer game turns them off while
   bit 1 of its state flags is set. This is not with the lights to match the original's code. */
bool lights_engine_enabled(bool respect_engine)
{
	bool enabled = true;
	if (respect_engine)
	{
		s_mp_globals *globals = g_multiplayer_match_state;
		if (g_game_engine_table[globals->engine_index])
			enabled = !(bool)((*(dword *)globals >> 1) & 1);
	}
	return enabled;
}
