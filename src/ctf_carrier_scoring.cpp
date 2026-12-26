// @flags /O2 /arch:SSE /Gr
/* What happens in each tick to a player who has a flag or bomb in hand: arming the bomb in the arming zone,
   and scoring with the flag or planting the bomb at a goal. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "marker_search.h"
#include "game_engine_markers.h"
#include "bit_vector.h"
#include "game_engine_events.h"
#include "game_engine_state_queries.h"
#include "unit_weapon_queries.h"
#include "weapon_objective_type.h"
#include "simulation_entity_create.h"
#include "game_loop.h"
#include "game_engine_shared_rules.h"
#include "ctf_assault.h"
#include "simulation_event_senders.h"
#include "game_engine_team_lookup.h"
#include "game_results_recording.h"
#include "game_engine_event_responses.h"
#include "weapons.h"

#define k_ctf_home_flag_to_score_flag 8
#define k_bomb_charge_decay_per_tick 3

enum
{
	_weapon_special_kind_flag_or_bomb = 1,
	_player_bonus_camouflage = 1,
	_event_type_assault = 10,
	_assault_event_arming_started = 14,
	_assault_event_bomb_armed = 15,
	k_ctf_bomb_charge_changed = 0x100,
	k_ctf_slot_flags_changed = 0x200,
	_variant_one_team_objective = 1,
	_variant_neutral_objective = 2,
	_objective_slot_neutral = 8,
	_result_objective_flag = 1
};

struct s_ctf_goal_query
{
	point3f const *field_0;
};

#define MIN(a, b) (((a) > (b)) ? (b) : (a))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))

static inline bool ctf_flag_is_home(s_slot_table *table, long team)
{
	return !(table->flags[team] & k_ctf_slot_away_from_home_flag);
}

/* Outside the arming zone, an unarmed bomb loses three ticks of charge per tick. Even when it
   finishes charging, the carrier must wait until the next tick to plant it. In multi-flag games,
   the home-flag rule blocks scoring and warns the carrier if the team's own flag is missing or away. */
// @retail 0x2403b0
void c_game_engine_markers::update_player(long player_index)
{
	s_event event;
	point3f position;
	/* The saved pool pointer and the single allowed flag match the original's code. */
	s_record_pool *objects = g_object_headers;
	if (g_current_game->simulation_mode == _simulation_distributed_client || !game_engine_is_round_active())
		return;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index == NONE)
		return;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long weapon_index = unit_inventory_weapon_index(unit_index, unit->weapon_slots[0]);
	if (unit->parent_seat_index != NONE || weapon_index == NONE || (short)weapon_index == NONE ||
		weapon_get_special_kind(weapon_index) != _weapon_special_kind_flag_or_bomb || g_current_game->finish_countdown_started)
		return;
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)((s_object_header_datum *)objects->data)[weapon_index & 0xffff].object;
	long slot = weapon->objective_index;
	if (slot == NONE)
		return;

	/* Without the carrier bonus, active camouflage strength is capped at 0.5. */
	if (!g_game_engine_table[g_multiplayer_match_state->engine_index]->player_has_bonus(
			player_index, _player_bonus_camouflage) && !game_is_distributed_client())
		player_weaken_camouflage(player_index);

	// charge_ticks[slot] holds charge in ticks. NONE starts the next arming attempt at zero on its first tick.
	if (g_current_game->engine_index == _match_engine_assault &&
		!(g_ctf_objective_table->flags[slot] & k_ctf_slot_fully_charged_flag))
	{
		signed char team = player->signed_team;
		if (team == NONE)
			return;
		if (assault_is_in_arming_zone(team, player->unit_index))
		{
			if (g_ctf_objective_table->charge_ticks[slot] == NONE)
			{
				game_engine_event_initialize_inline(&event, _event_type_assault, _assault_event_arming_started);
				game_engine_event_set_cause_player(player_index, &event);
				game_engine_event_send(&event);
			}
			long arming_ticks_required = (short)g_current_game->bomb_arming_time * g_game_time_globals->ticks_per_second;
			long ticks = MIN(g_ctf_objective_table->charge_ticks[slot] + 1, arming_ticks_required);
			g_ctf_objective_table->charge_ticks[slot] = (short)ticks;
			if ((short)ticks == arming_ticks_required)
			{
				byte_flags_set(&g_ctf_objective_table->flags[slot], k_ctf_slot_fully_charged_bit, true);
				byte_flags_set(&g_ctf_objective_table->flags[slot], k_ctf_slot_away_from_home_bit, true);
				game_engine_event_initialize_inline(&event, _event_type_assault, _assault_event_bomb_armed);
				game_engine_event_set_cause_player(player_index, &event);
				game_engine_event_send(&event);
				game_engine_globals_mark_changed(k_ctf_slot_flags_changed);
			}
		}
		else
			g_ctf_objective_table->charge_ticks[slot] = (short)MAX(
				g_ctf_objective_table->charge_ticks[slot] - k_bomb_charge_decay_per_tick, NONE);
		game_engine_globals_mark_changed(k_ctf_bomb_charge_changed);
		return;
	}

	// Scoring or planting requires the carrier to be within one unit of a goal marker.
	// The arming zone above uses the larger bounds computed for each goal.
	object_get_world_position(player->unit_index, &position);
	s_ctf_goal_query point = { &position };
	long goal_marker_index = ctf_find_nearby_goal(point, player->signed_team);
	if (goal_marker_index == NONE)
		return;
	bool allowed = true;
	if ((g_current_game->engine_flags & k_ctf_home_flag_to_score_flag) &&
		g_current_game->team_mode != _variant_one_team_objective &&
		g_current_game->team_mode != _variant_neutral_objective &&
		g_current_game->engine_index != _match_engine_assault)
	{
		signed char team = player->signed_team;
		allowed = game_engine_find_objective_entry(team) ? ctf_flag_is_home(g_ctf_objective_table, team) : false;
	}
	if (allowed)
	{
		if (game_decides_own_outcomes())
		{
			if (g_current_game->engine_index == _match_engine_assault)
				assault_plant_bomb(goal_marker_index, weapon_index, player_index);
			else
			{
				long team = (short)slot == _objective_slot_neutral ? NONE : (short)slot;
				game_results_record_flag_score(player_index, _result_objective_flag, slot);
				ctf_award_objective_point(player_index, (short)team);
				ctf_return_objective_home(weapon_index, false);
			}
		}
	}
	else
		ctf_warn_action_blocked(player_index, true);
}
