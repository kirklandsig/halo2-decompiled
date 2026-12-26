// @flags /O2 /arch:SSE /Gr
/* The rules of the ball game (Oddball) for its balls: placing them at their home markers, bringing back those
   left lying too long, and the points for the player who holds one. game_engine_defaults.cpp has the other
   rules of this mode. The balls are kept in the list of objective items under objective slots 0 to 2. */

#include "object_placement_data.h"
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "data_array.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

#include "game_engine_defaults.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"
#include "game_engine_shared_rules.h"
#include "game_engine_event_responses.h"
#include "game_engine_team_lookup.h"
#include "player_spawn_influences.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "simulation_objects.h"
#include "game_engine_points.h"
#include "items.h"
#include "game_engine_scoreboard.h"
#include "game_results_recording.h"
#include "weapon_definition.h"
#include "game_loop.h"
#include "game_variant_validation.h"

enum
{
	k_maximum_balls = 3,
	_weapon_objective_ball = 2,
	_player_bonus_camouflage = 1,
	_player_bonus_extra_damage = 2,
	_player_bonus_damage_resistance = 3,
	_notice_ball_carrier = 0xe,
	_event_group_oddball = 4,
	_oddball_event_spawned = 1,
	_oddball_event_returned = 4,
	_oddball_event_five_points = 5,
	_result_objective_ball = 3,
	_statistic_ball_time = 0x17,
	_statistic_kills_as_ball_carrier = 0x19,
	_statistic_ball_carrier_kills = 0x1a
};

#define k_ball_return_seconds 40
#define k_item_carried_flag 1
#define k_object_in_clusters_bit 8
#define k_ball_tally_announce_interval 5

/* the state of the ball game, with the values of up to three balls */
struct s_oddball_state
{
	byte unknown00[0xc];
	long markers[k_maximum_balls]; /* the home markers, or NONE */
	/* the ticks until the player who holds the ball gets the next point, or NONE while nobody holds it, and
	   the points of this player since the ball was picked up */
	char point_timers[k_maximum_balls];
	char point_tallies[k_maximum_balls];
	/* how long the ball has been lying away from its home marker */
	short ticks_away[k_maximum_balls];
};

c_ball_possession_engine g_ball_possession_engine_object;
/* the pointer that is copied into g_game_engine_table when the game starts */
c_game_engine *g_ball_possession_mode_engine = &g_ball_possession_engine_object;

__declspec(noinline) bool oddball_get_home_position(point3f *position, long ball_index);

// Tells whether a ball has a home marker, and copies the marker's position if position is given.
// @retail 0x2bc1b0
bool oddball_get_home_position(point3f *position, long ball_index)
{
	bool marker_found_flag = false;
	long marker_index = ((s_oddball_state *)g_oddball_game_state)->markers[ball_index];

	if (marker_index != NONE)
	{
		s_marker_entry *marker = &g_scenario->marker_entries[marker_index];

		if (position)
		{
			*position = marker->position;
		}
		marker_found_flag = true;
	}
	return marker_found_flag;
}

// Counts kills of ball carriers and kills by ball carriers. The killer can earn both on one kill.
// Betrayals and suicides do not count.
// @retail 0x2bcc10
void c_ball_possession_engine::on_player_kill(long killer, long victim, bool suicide_or_betrayal, long)
{
	if (player_find_unit_item_of_type(victim, _weapon_objective_ball) != NONE && !suicide_or_betrayal && killer != NONE && killer != victim)
	{
		game_results_add_player_counter(killer, game_engine_is_team_game(), _statistic_ball_carrier_kills, 1);
	}
	if (killer != NONE && !suicide_or_betrayal && killer != victim && player_find_unit_item_of_type(killer, _weapon_objective_ball) != NONE)
	{
		game_results_add_player_counter(killer, game_engine_is_team_game(), _statistic_kills_as_ball_carrier, 1);
	}
}

// Checks whether a ball carrier gets the requested bonus from the game options.
// Other players use the general rules.
// @retail 0x2bcc90
bool c_ball_possession_engine::player_has_bonus(long player_index, long type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
	{
		if (type == _player_bonus_extra_damage)
			result = g_current_game->ball_carrier_damage == _variant_carrier_extra_damage;
		else if (type == _player_bonus_camouflage)
			result = g_current_game->flags22c_bits.bit1;
		else if (type == _player_bonus_damage_resistance)
			result = g_current_game->flags22c_bits.grants_combat_trait;
	}
	else
		result = c_game_engine::player_has_bonus(player_index, type);
	return result;
}

// Returns the ball carrier status message if the player holds a ball, or NONE.
// Sets allow_override so general status messages take precedence.
// @retail 0x2bcd20
long c_ball_possession_engine::get_player_status_message(long player_index, byte *allow_override)
{
	long result = NONE;

	*allow_override = 1;
	if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
		result = _notice_ball_carrier;
	return result;
}

// @retail 0x2bc340
void oddball_return_ball_home(long ball_index)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);
	if (entry)
	{
		point3f position;
		oddball_get_home_position(&position, ball_index);
		game_engine_return_objective(&position, entry->object_index);
	}
}

/* Creates a ball at its home marker, registers it as an objective item and announces the spawn. */
// @retail 0x2bc1f0
void oddball_spawn_ball(long ball_index)
{
	long tag_index = engine_object_definition(_engine_object_held_item);

	if (tag_index != NONE)
	{
		s_object_placement_data placement;
		object_placement_set_defaults(&placement, tag_index, NONE, 0);
		if (oddball_get_home_position(&placement.position, ball_index))
		{
			long object_index = object_new_from_placement(&placement);
			if (object_index != NONE)
			{
				game_engine_register_objective(object_index, (short)ball_index);
				{
					s_event event;

					game_engine_event_initialize_inline(&event, _event_group_oddball, _oddball_event_spawned);
					game_engine_event_send_inline(&event);
				}
				simulation_object_create_entities(object_index);
			}
		}
	}
}

struct s_oddball_object_header
{
	dword unknown00[2];
	byte *object;
};

struct s_oddball_position_view
{
	byte unknown00[0x30];
	point3f position;
};

// Adds two influences on the choice of spawn points, of types 6 and 5, around each ball of the game.
// @retail 0x2bcd50
void c_ball_possession_engine::add_spawn_influences(long unused, long list_pointer)
{
	for (long ball_index = 0; ball_index < g_current_game->mode_setting; ball_index++)
	{
		s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

		if (entry && entry->object_index != NONE)
		{
			long object_index = entry->object_index;
			s_oddball_position_view *object = (s_oddball_position_view *)((s_oddball_object_header *)g_object_headers->data)[object_index & 0xffff].object;

			spawn_influence_add_by_type(6, &object->position, (s_spawn_influence_list *)list_pointer);
			spawn_influence_add_by_type(5, &object->position, (s_spawn_influence_list *)list_pointer);
		}
	}
}

void oddball_award_carrier_point(long player_index);

/* the ball as an object, as oddball_update_ball reads it */
struct s_oddball_return_view
{
	long definition_index;
	dword flags;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x12c - 0x18];
	byte item_flags;
};

/* Returns a loose ball after 40 seconds away from home or a fall below the kill plane.
   A running carrier timer awards a point each second and announces every fifth point of the streak. */
// @retail 0x2bc990
void __stdcall oddball_update_ball(long ball_index)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

	if (entry && entry->object_index != NONE)
	{
		// Count how long a loose ball has been away from its home marker.
		s_oddball_return_view *object = (s_oddball_return_view *)((s_oddball_object_header *)g_object_headers->data)[entry->object_index & 0xffff].object;
		dword maximum_away_ticks = g_game_time_globals->ticks_per_second * k_ball_return_seconds;
		point3f position;

		item_get_carried_position(entry->object_index, &position);
		if (entry->carrier_player_index == NONE && ball_is_away_from_home(ball_index))
		{
			dword ticks = ((s_oddball_state *)g_oddball_game_state)->ticks_away[ball_index] + 1;

			if (ticks > maximum_away_ticks)
				ticks = maximum_away_ticks;
			((s_oddball_state *)g_oddball_game_state)->ticks_away[ball_index] = (short)ticks;
		}
		else
		{
			((s_oddball_state *)g_oddball_game_state)->ticks_away[ball_index] = 0;
		}

		// Return an uncarried ball in clusters once the timeout expires or it falls below the kill plane.
		/* The object is read a second time to match the original's code. */
		s_oddball_return_view *current = (s_oddball_return_view *)((s_oddball_object_header *)g_object_headers->data)[entry->object_index & 0xffff].object;
		s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[current->definition_index & 0xffff].bytes;

		if (definition->objective_type == _weapon_objective_ball && !(object->item_flags & k_item_carried_flag) &&
			((dword)((s_oddball_state *)g_oddball_game_state)->ticks_away[ball_index] >= maximum_away_ticks || item_is_below_kill_plane(entry->object_index)) &&
			object->parent_index == NONE && (bool)((object->flags >> k_object_in_clusters_bit) & 1))
		{
			s_event event;

			game_engine_event_initialize_inline(&event, _event_group_oddball, _oddball_event_returned);
			game_engine_event_send(&event);
			oddball_return_ball_home(ball_index);
		}
		// Tick down the carrier's scoring timer and award a point each second.
		/* The repeated state reads and timer pointers match the original's code. */
		if (entry->carrier_player_index != NONE)
		{
			if (((s_oddball_state *)g_oddball_game_state)->point_timers[ball_index] != NONE)
			{
				char *timer = &((s_oddball_state *)g_oddball_game_state)->point_timers[ball_index];

				(*timer)--;
				if (*timer <= 0)
				{
					game_results_record_objective_holder(entry->carrier_player_index, _result_objective_ball, entry->objective_slot);
					oddball_award_carrier_point(entry->carrier_player_index);
					char *timer_slot = &((s_oddball_state *)g_oddball_game_state)->point_timers[ball_index];
					*timer_slot = (char)g_game_time_globals->ticks_per_second;
					((s_oddball_state *)g_oddball_game_state)->point_tallies[ball_index]++;
					/* A successful award also increments _statistic_ball_time in oddball_award_carrier_point. */
					game_results_add_player_counter(entry->carrier_player_index, game_engine_is_team_game(), _statistic_ball_time, 1);
					if (((s_oddball_state *)g_oddball_game_state)->point_tallies[ball_index] % k_ball_tally_announce_interval == 0)
					{
						s_event event;

						game_engine_event_initialize_inline(&event, _event_group_oddball, _oddball_event_five_points);
						game_engine_event_set_cause_player(entry->carrier_player_index, &event);
						game_engine_event_send(&event);
					}
				}
			}
		}
		else
		{
			((s_oddball_state *)g_oddball_game_state)->point_tallies[ball_index] = 0;
		}
	}
}

// Gives one point to the player who holds a ball while a round is running. If the score changed, the players
// may hear how many points are left to win.
// @retail 0x2bce70
void oddball_award_carrier_point(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client || g_multiplayer_match_state->requested_round_state == _match_round_active))
	{
		long old_score = game_engine_get_player_score(player_index);

		if (game_engine_add_player_score(1, player_index))
		{
			bool by_team = false;

			if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			{
				by_team = TEST_FIELD_BIT(g_current_game->variant_flags.bit0);
			}
			game_results_add_player_counter(player_index, by_team, _statistic_ball_time, 1);
		}
		long score = game_engine_get_player_score(player_index);
		if (old_score != score)
		{
			player_announce_points_to_win(player_index, score);
		}
	}
}
