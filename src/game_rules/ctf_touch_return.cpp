// @flags /O2 /arch:SSE /Gr
/* Handles touches of a friendly flag or an opposing bomb away from home.
   With touch return enabled, the item can return home. Otherwise the player can receive a warning.
   The search for items in reach, player_touch_nearby_items in player_interaction.cpp, also finds one attached
   to a crate or machine. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "game_engine_events.h"
#include "ctf_assault_engine.h"
#include "game_results_record_and_updates.h"
#include "game_results_recording.h"
#include "ctf_assault.h"
#include "game_engine_event_responses.h"
#include "weapons.h"

#define k_ctf_touch_return_flag 4

enum
{
	_statistic_ctf_flag_returns = 0x11,
	_statistic_ctf_bomb_returns = 0x16
};

/* Returns the team number for the event, or NONE for neutral slot 8. */
static __forceinline long event_team(short team)
{
	return team == _objective_slot_neutral ? NONE : team;
}

/* Sends a friendly flag or an opposing bomb home when a player touches it away from home.
   Ignores neutral items. With touch return off, the game can warn the player instead.
   Distributed clients leave returns to the host. The finish countdown disables returns.
   Both returns count toward statistics. Only flag returns earn a medal.
   Returning a planted bomb detonates it and can score for the planter. */
// @retail 0x241620 standard
void c_ctf_assault_engine::on_player_at_objective(long player_index, long object_index)
{
	s_player_datum *player = event_player_get(player_index);
	long absolute_index = player_index & k_record_pool_index_mask;
	s_weapon_firing_view *objective_object = (s_weapon_firing_view *)OBJECT_DATUM_AT(object_index);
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
						options->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf,
						_objective_event_returned_by_player, &event));
				event.effect_team = (short)event_team((short)team);
				game_engine_event_send(&event);
				ctf_return_objective_home(object_index, false);
			}
		}
		else if (g_ctf_objective_table->flags[team] & k_ctf_slot_away_from_home_flag)
			ctf_warn_action_blocked(player_index, false);
	}
}
