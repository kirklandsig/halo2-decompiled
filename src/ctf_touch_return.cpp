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
#include "weapons.h"
#include "game_engine_shared_rules.h"

#define k_ctf_touch_return_flag 4
#define k_ctf_slot_away_from_home_flag 1
#define k_engine_at_least_seven_players_bit 1

enum
{
	_objective_slot_neutral = 8,
	_simulation_distributed_client = 4,
	_statistic_ctf_flag_returns = 0x11,
	_statistic_ctf_bomb_returns = 0x16,
	_event_type_capture_the_flag = 3,
	_event_type_assault = 10,
	_objective_event_returned_by_player = 3
};

/* the team that an event names: none for the neutral slot 8 */
static __forceinline long event_team(short team)
{
	return team == _objective_slot_neutral ? NONE : team;
}

/* A player can return a friendly flag or an opposing bomb that is away from home. Neutral items
   are ignored. With touch return off, the game can warn the player instead. Distributed clients
   and games in the finish countdown skip the return. Both returns count toward statistics, and
   only flag returns earn a medal. */
// @retail 0x241620 standard
void c_game_engine_markers::on_player_at_objective(long player_index, long objective_object_index)
{
	s_event_player *player = event_player_get(player_index);
	long absolute_index = player_index & 0xffff;
	s_weapon_firing_view *objective_object = (s_weapon_firing_view *)OBJECT_DATUM_AT(objective_object_index);
	long team = objective_object->objective_index;
	if (team == NONE || team == _objective_slot_neutral)
		return;
	s_current_game *options = g_current_game;
	if ((options->engine_index != _match_engine_assault && team == player->team) ||
		(options->engine_index == _match_engine_assault && team != player->team))
	{
		if (options->engine_flags & k_ctf_touch_return_flag)
		{
			if (options->simulation_mode != _simulation_distributed_client &&
				!options->finish_countdown_started &&
				(g_ctf_objective_table->flags[team] & k_ctf_slot_away_from_home_flag))
			{
				if (options->engine_index == _match_engine_assault)
					game_results_add_statistic(absolute_index, player->team, _statistic_ctf_bomb_returns, 1);
				else
				{
					game_results_add_statistic(absolute_index, player->team, _statistic_ctf_flag_returns, 1);
					game_results_add_medal(absolute_index, _medal_ctf_flag_returned, 1);
				}
				s_event event;
				game_engine_event_set_cause_player(player_index,
					game_engine_event_initialize(
						options->engine_index == _match_engine_assault ? _event_type_assault : _event_type_capture_the_flag,
						_objective_event_returned_by_player, &event));
				event.effect_team = (short)event_team((short)team);
				game_engine_event_send(&event);
				ctf_return_objective_home(objective_object_index, false);
			}
		}
		else if (g_ctf_objective_table->flags[team] & k_ctf_slot_away_from_home_flag)
			ctf_warn_action_blocked(player_index, false);
	}
}

/* With respect_engine set, reject lights in multiplayer games that started with at least seven
   players. light_prepare_for_render skips this test for lights marked always enabled.
   This function stays here to match the original's code. */
bool lights_engine_enabled(bool respect_engine)
{
	bool enabled = true;
	if (respect_engine)
	{
		s_game_engine_globals *globals = (s_game_engine_globals *)g_multiplayer_match_state;
		if (g_game_engine_table[globals->engine_index])
			enabled = !(bool)((globals->flags >> k_engine_at_least_seven_players_bit) & 1);
	}
	return enabled;
}
