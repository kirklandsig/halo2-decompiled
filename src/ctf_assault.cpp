// @flags /O2 /arch:SSE /Gr
/* Capture the Flag and Assault share rules for carrying, dropping and returning flags and bombs.
   The engine tracks scores, sends objective updates to clients and draws HUD markers and bomb site rings.
   Start at c_game_engine_markers::update for the rules that run each tick.
   This file also builds collision markers and upright capsules. */

#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "object_placement_data.h"
#include <math.h>
#include <new.h>
#include <string.h>
#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include "bit_vector.h"
#include "marker_search.h"
#include "havok_object_base.h"
#include "game_engine_markers.h"
#include "map_marker_lists.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

#include "view_context_storage.h"

#include "ctf_assault.h"
#include "collision_shape_tests.h"
#include "simulation_entity_create.h"
#include "game_time_and_random.h"
#include "game_results_record_and_updates.h"
#include "game_results_recording.h"
#include "game_engine_event_responses.h"
#include "game_engine_team_lookup.h"
#include "game_engine_state_queries.h"
#include "weapon_objective_type.h"
#include "unit_weapon_queries.h"
#include "game_engine_shared_rules.h"
#include "simulation_event_senders.h"
#include "simulation_objects.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_deletion.h"
#include "player_team_colors.h"
#include "ctf_goal_lookup.h"
#include "vector_basis_and_quaternion.h"
#include "effect_instances.h"
#include "damage.h"
#include "damage_report.h"
#include "object_memory_and_update.h"
#include "record_pool.h"
#include "items.h"
#include "game_engine_scoreboard.h"
#include "player_spawn_influences.h"
#include "player_lifecycle.h"
#include "new_hud_warning_pulses.h"
#include "multiplayer_starting_weapons.h"
#include "player_hud_markers.h"
#include "local_player_lookup.h"
#include "player_datum.h"
#include "game_loop.h"
#include "hud_status.h"
#include "game_variant_validation.h"
#include "effects.h"

enum
{
	_objective_slot_neutral = 8,
	k_marker_search_capacity = 8,
	k_bomb_effect_marker_count = 5,
	k_site_ring_vertex_count = 32,
	k_marker_default_fuse_seconds = 5,
	k_default_bomb_fuse_seconds = 10,
	k_first_alternate_style_model = 1,
	k_second_alternate_style_model = 3,
	k_no_team_byte = 0xff,
	_weapon_objective_flag_or_bomb = 1,
	_bomb_effect_detonation = 0,
	_bomb_effect_return = 1,
	_damage_unannounced_without_attacker = 0x19,
	_marker_icon_goal = 0,
	_scenario_marker_ctf_spawn = 0,
	_scenario_marker_assault_spawn = 2
};

enum e_ctf_assault_event_type
{
	_event_type_ctf = 3,
	_event_type_assault = 10
};

enum e_ctf_assault_event_subtype
{
	_objective_event_player_ready = 0,
	_objective_event_picked_up = 1,
	_objective_event_dropped = 2,
	_objective_event_scored = 5,
	_objective_event_defending_team = 6,
	_objective_event_return_refused = 7,
	_ctf_event_score_refused = 13,
	_assault_event_bomb_planted = 13
};

enum e_ctf_assault_kill_event
{
	_kill_event_flag_carrier = 0x27,
	_kill_event_bomb_carrier = 0x28
};

enum e_ctf_assault_statistic
{
	_statistic_ctf_flag_scores = 0xe,
	_statistic_ctf_flag_grabs = 0xf,
	_statistic_ctf_flag_carrier_kills = 0x10,
	_statistic_assault_bomb_scores = 0x12,
	_statistic_assault_bomb_plants = 0x13,
	_statistic_assault_bomb_carrier_kills = 0x14,
	_statistic_assault_bomb_grabs = 0x15
};

enum e_carrier_speed_setting
{
	_carrier_speed_normal = 1,
	_carrier_speed_fast = 2
};

enum e_objective_marker_mode
{
	_ctf_marker_dropped_only = 0,
	_ctf_marker_always = 1,
	_ctf_marker_away_from_home = 2,
	_assault_marker_always = 0,
	_assault_marker_dropped = 1,
	_assault_marker_armed = 2,
	_objective_marker_none = 3
};

#define k_status_message_flag_carrier 0xb
#define k_status_message_assault_offset 8
#define k_marker_icon_flag 1
#define k_scenario_marker_ctf_goal 1
#define k_scenario_marker_assault_stride 2
#define k_site_ring_quadrant_steps 8
#define k_site_ring_half_steps 16
#define k_site_ring_three_quarter_steps 24

#define k_ctf_update_shared_settings_mask 0x1f
#define k_ctf_update_defending_team_mask 0x20
#define k_ctf_update_timers_bit 7
#define k_ctf_update_timers_mask 0x80
#define k_ctf_update_charge_mask 0x100
#define k_ctf_update_slot_flags_mask 0x200
#define k_ctf_update_planters_mask 0x400

#define k_drop_event_suppressed_flag 1

#define k_ctf_option_overtime_flag 2
#define k_assault_option_retain_charge_flag 0x20
#define k_scenario_override_first_team_flag 8

#define k_scenario_marker_multi_team_flag 1
#define k_scenario_marker_one_defender_flag 2
#define k_scenario_marker_neutral_flag 4

#define k_spawn_condition_flag_away 1
#define k_spawn_condition_flag_home 2
#define k_spawn_condition_bomb_away 4
#define k_spawn_condition_bomb_home 8

#define k_carrier_speed_slow_multiplier 0.75f
#define k_carrier_speed_fast_multiplier 1.25f
#define k_overtime_window_seconds 5.0f
#define k_action_blocked_warning_seconds 4.0f
#define k_ctf_unattended_seconds 4
#define k_ctf_minimum_countdown_ceiling_seconds 5
#define k_goal_minimum_radius 0.5f
#define k_goal_lower_margin 0.1f
#define k_goal_upper_margin 0.9f
#define k_bomb_marker_base_height 0.1f
#define k_flag_marker_base_height 0.8f
#define k_bomb_target_distance_squared 0.09f
#define k_goal_trigger_distance_squared 1.0f
#define k_objective_home_distance 0.2f
#define k_site_ring_angle_step 0.19634954631328583f
#define k_site_ring_vertex_count_real 32.f
#define k_site_ring_height 0.4f
#define k_site_ring_screen_size 640.f

/* game_engine_find_team_designator maps teams to bases. Each base has room for a spawn marker
   and two goals. The item timers and bomb planters are indexed by team or neutral slot. */
s_slot_table *g_ctf_objective_table;

/* Each goal marker color stores alpha, red, green and blue in that order. */
color4f g_hud_marker_style_colors[k_hud_marker_style_limit] =
{
	{ 1.0f, 0.4588235318660736f, 0.729411780834198f, 1.0f },
	{ 1.0f, 0.8078431487083435f, 0.5607843399047852f, 0.8705882430076599f },
};

/* Items and units share this view of object data. */
struct s_slot_object
{
	long definition_index;
	byte unknown04[0xaa - 0x04];
	byte object_type;
	byte unknownab[0xc2 - 0xab];
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	byte unknowncc[0x13c - 0xcc];
	long player_index;
	byte unknown140[0x17e - 0x140];
	short slot;
	byte unknown180[0x1fc - 0x180];
	short s1fc;
	byte unknown1fe[0x212 - 0x1fe];
	char equipped_slot_index;
};

struct s_slot_object_header
{
	byte unknown00[8];
	s_slot_object *object;
};

struct s_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x88 - 0x30];
	byte type;
	byte unknown89[0xc0 - 0x89];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

/* The options of the engine in g_current_game. mode is 4 on a distributed client. engine_type is 9 in Assault. In
   the objective flags bit 1 allows extra time, and bit 5 lets a dropped bomb keep its charge. reset_time is
   the time of a dropped item in seconds. team_mode is 0 when each team has an item, 1 when only one team
   defends, 2 for one neutral item. Bomb arming and fuse times are in seconds. */
struct s_ctf_options
{
	byte unknown00[0xc];
	char mode;
	byte unknown0d[0x180 - 0xd];
	long engine_type;
	byte unknown184[0x22c - 0x184];
	union
	{
		dword flags;
		struct
		{
			dword bit0 : 1;
			dword bit1 : 1;
			dword bit2 : 1;
			dword bit3 : 1;
			dword bit4 : 1;
			dword bit5 : 1;
			dword carrier_resists_damage : 1;
			dword carrier_has_camouflage : 1;
			dword unknown : 24;
		} bits;
	} objective_flags;
	union
	{
		dword reset_time; /* The countdown compares the full setting as unsigned. */
		short reset_time_low; /* On drop only the low half goes into seconds_left. */
	};
	long carrier_speed;
	long carrier_damage_mode;
	byte unknown23c[4];
	long team_mode;
	short bomb_arming_time;
	short bomb_fuse_time;
	byte unknown248[0x1128 - 0x248];
	bool is_game_ending;
};
CHECK_OFFSET(s_ctf_options, reset_time, 0x230);

static inline s_ctf_options *ctf_options()
{
	return (s_ctf_options *)g_current_game;
}

static inline s_slot_object *slot_object_get(long object_index)
{
	return ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

static inline s_player_view *ctf_player_get(long player_index)
{
	return (s_player_view *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_view));
}

/* Marks parts of the game's state as changed, so that the clients get them: 0x20 the defending team, 0x80 the
   timers, 0x100 the charge of the bombs, 0x200 the flags of the slots, 0x400 the players who planted the
   bombs. */
static inline void ctf_globals_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
}


long player_find_unit_item_of_type(long, long);
bool player_iterator_next(long *iterator);

bool object_change_color_store(long object_index, long index, point3f const *point);
bool game_decides_own_outcomes();
bool game_is_distributed_client();

/* The engine. Its messages are events of type 3 in Capture the Flag and 10 in Assault, with the subtypes 0 a
   player joined, 1 item taken, 2 dropped, 3 returned by a player, 4 returned by itself, 5 score, 6 the
   defending team, 7 return refused, 13 score refused, and 12 (in Assault 16) someone near an item that lay
   alone for a while. In Assault 13 is a planted bomb, 14 the start of the arming and 15 an armed bomb. */
c_game_engine_markers g_ctf_assault_engine;
/* Startup copies this pointer into g_game_engine_table. */
c_game_engine *g_game_engine_ctf_assault = &g_ctf_assault_engine;

// Tells whether a base can be used on this map: it needs a place for an item or a goal.
// @retail 0x2420a0
bool c_game_engine_markers::can_use_team(long base_index)
{
	long none = NONE;

	if (g_ctf_objective_table->spawn_markers[base_index] == none && g_ctf_objective_table->first_goal_markers[base_index] == none)
		return false;
	return true;
}

// Gives the status message for a player who carries the flag or bomb, or NONE. Setting the output
// byte lets a message of the general rules take its place.
// @retail 0x2420d0
long c_game_engine_markers::get_player_status_message(long player_index, byte *allow_shared_message)
{
	s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & 0xffff) * (long)sizeof(s_player_datum));
	long result = NONE;

	*allow_shared_message = 1;
	if (player->team_byte != k_no_team_byte)
	{
		if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE)
			result = (g_current_game->engine_index == _match_engine_assault) * k_status_message_assault_offset + k_status_message_flag_carrier;
	}

	return result;
}

// Returns the part of the arming time that a bomb was charged, from 0 to 1. An armed bomb gives 1.
// @retail 0x242140
real assault_bomb_charge_fraction(long object_index)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	real result = 0.0f;
	long slot = object->slot;
	short arming_seconds = g_current_game->bomb_arming_time;
	real arming_duration = (real)(arming_seconds == 0 ? 1 : arming_seconds);

	if (slot != NONE)
	{
		if (g_ctf_objective_table->flags[slot] & k_ctf_slot_fully_charged_flag)
		{
			result = 1.0f;
		}
		else
		{
			short charge_ticks = g_ctf_objective_table->charge_ticks[slot];
			long clamped_ticks = charge_ticks > 0 ? charge_ticks : 0;

			result = g_game_time_globals->seconds_per_tick / arming_duration * (real)clamped_ticks;
		}
	}

	return result;
}

// Copies the parts of the state that flags asks for into a client's update, and leaves in flags the parts
// that were different. Bits 0 to 4 cover general rules. See ctf_globals_changed for the other bits.
// @retail 0x243400
void c_game_engine_markers::build_mode_update(dword *flags, long state_size, long update_address)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)update_address;
	dword changed = 0;
	dword mask = *flags & k_ctf_update_shared_settings_mask;
	s_slot_table *table;
	long i;

	/* Copy shared match settings first. */
	if (mask)
		((c_game_engine_interface *)this)->build_shared_settings(mask, &changed, (s_engine_settings *)update_address);

	/* Defending team. */
	table = g_ctf_objective_table;
	if (*flags & k_ctf_update_defending_team_mask)
	{
		long defending_team = table->defending_team;

		if (update->defensive_team != defending_team)
		{
			update->defensive_team = defending_team;
			changed |= k_ctf_update_defending_team_mask;
		}
	}

	/* Return and fuse timers for each slot. */
	if ((*flags >> k_ctf_update_timers_bit) & 1)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			short timer_seconds = table->seconds_left[i];

			if (update->seconds_left[i] != timer_seconds)
			{
				update->seconds_left[i] = timer_seconds;
				changed |= k_ctf_update_timers_mask;
			}
		}
	}

	/* Bomb charge ticks for each slot. */
	if (*flags & k_ctf_update_charge_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			short charge_ticks = table->charge_ticks[i];

			if (update->charge_ticks[i] != charge_ticks)
			{
				update->charge_ticks[i] = charge_ticks;
				changed |= k_ctf_update_charge_mask;
			}
		}
	}

	/* Objective state flags for each slot. */
	if (*flags & k_ctf_update_slot_flags_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			byte slot_flags = table->flags[i];

			if (update->slot_flags[i] != slot_flags)
			{
				update->slot_flags[i] = slot_flags;
				changed |= k_ctf_update_slot_flags_mask;
			}
		}
	}

	/* Bomb planter player slots, packed three per triple. */
	if (*flags & k_ctf_update_planters_mask)
	{
		i = 0;
		do
		{
			long first_planter = table->triples[i].first == NONE ? NONE : table->triples[i].first & 0xffff;

			if (update->triples[i].first != first_planter)
			{
				update->triples[i].first = first_planter;
				changed |= k_ctf_update_planters_mask;
			}
			long second_planter = table->triples[i].second == NONE ? NONE : table->triples[i].second & 0xffff;
			if (update->triples[i].second != second_planter)
			{
				update->triples[i].second = second_planter;
				changed |= k_ctf_update_planters_mask;
			}
			long third_planter = table->triples[i].third == NONE ? NONE : table->triples[i].third & 0xffff;
			if (update->triples[i].third != third_planter)
			{
				update->triples[i].third = third_planter;
				changed |= k_ctf_update_planters_mask;
			}
			i++;
		}
		while (i < k_planter_triple_count);
	}

	*flags = changed;
}

/* true when a marker with these flags is used in the current team mode: bit 0 is for an item for each team, 1
   for a single defending team, 2 for a neutral item */
#define MARKER_APPLIES(flags, options) \
	(((flags) & k_scenario_marker_multi_team_flag) && (options)->team_mode != _variant_one_team_objective && (options)->team_mode != _variant_neutral_objective || \
	 ((flags) & k_scenario_marker_one_defender_flag) && (options)->team_mode == _variant_one_team_objective || \
	 ((flags) & k_scenario_marker_neutral_flag) && (options)->team_mode == _variant_neutral_objective)

// Finds the scenario markers of a team designator used by the rules: spawn markers or goal markers.
// Returns the first match and optionally stores a second. Without a second, the output stays unchanged.
// @retail 0x243b10
long ctf_find_scenario_markers(long team_designator, bool for_spawn, long *second_marker_index)
{
	s_current_game *options = g_current_game;
	long marker_indices[k_marker_search_capacity];
	long marker_type;

	if (for_spawn)
		marker_type = options->engine_index != _match_engine_assault ? _scenario_marker_ctf_spawn : _scenario_marker_assault_spawn;
	else
		marker_type = (options->engine_index == _match_engine_assault) * k_scenario_marker_assault_stride + k_scenario_marker_ctf_goal;

	long count = marker_find_matching(0, 0.0f, (short)marker_type, (short)team_designator, 0, k_marker_search_capacity, marker_indices, 0.0f);
	long result = NONE;
	long i = 0;

	if (count > 0)
	{
		do
		{
			long marker_index = marker_indices[i];
			s_marker_entry *entry = g_scenario->marker_entries + marker_index;

			if (MARKER_APPLIES(entry->flags, options))
			{
				if (result == NONE)
				{
					result = marker_index;
				}
				else
				{
					if (second_marker_index)
						*second_marker_index = marker_indices[i];
					break;
				}
			}
			i++;
		}
		while (i < count);
	}

	return result;
}

// The forward declaration lets the compiler inline the marker lookup here.
PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result);

// Computes the size of the two goals of a base from the markers around them: the radius (x, at least 0.5) and
// how far they reach down (y) and up (z), with 0.1 and 0.9 units added.
// @retail 0x243c00
void ctf_compute_goal_bounds(long base_index)
{
	long goal_index;

	for (goal_index = 0; goal_index < k_base_goal_count; goal_index++)
	{
		long marker_index = goal_index == 0 ?
			g_ctf_objective_table->first_goal_markers[base_index] : g_ctf_objective_table->second_goal_markers[base_index];

		if (marker_index != NONE)
		{
			// Each goal has its own set of markers at this base.
			long marker_indices[k_marker_search_capacity];
			long marker_type = (g_current_game->engine_index == _match_engine_assault) *
				k_scenario_marker_assault_stride + k_scenario_marker_ctf_goal;
			long count = marker_find_matching(0, 0.0f, (short)marker_type, (short)base_index,
				(short)(goal_index + 1), k_marker_search_capacity, marker_indices, 0.0f);
			point3f goal_position;
			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
			long j;

			// A lone marker still gives the goal a minimum radius.
			if (goal_index == 0)
			{
				g_ctf_objective_table->bounds[0][base_index].x = k_goal_minimum_radius;
				g_ctf_objective_table->bounds[0][base_index].y = 0.0f;
				g_ctf_objective_table->bounds[0][base_index].z = 0.0f;
			}
			else
			{
				g_ctf_objective_table->bounds[1][base_index].x = k_goal_minimum_radius;
				g_ctf_objective_table->bounds[1][base_index].y = 0.0f;
				g_ctf_objective_table->bounds[1][base_index].z = 0.0f;
			}

			// Stretch the goal to include every marker this variant uses.
			for (j = 0; j < count; j++)
			{
				if (MARKER_APPLIES(g_scenario->marker_entries[marker_indices[j]].flags, g_current_game))
				{
					point3f other_point;
					ctf_marker_get_position(g_scenario->marker_entries, marker_indices[j], &other_point);
					vector2f delta;
					delta.i = goal_position.x - other_point.x;
					delta.j = goal_position.y - other_point.y;
					real distance_squared = delta.i * delta.i;
					distance_squared += delta.j * delta.j;
					real distance = (real)sqrt(distance_squared);

					if (goal_index == 0)
					{
						g_ctf_objective_table->bounds[0][base_index].x =
							distance > g_ctf_objective_table->bounds[0][base_index].x ?
							distance : g_ctf_objective_table->bounds[0][base_index].x;
						g_ctf_objective_table->bounds[0][base_index].y =
							g_ctf_objective_table->bounds[0][base_index].y > goal_position.z - other_point.z ?
							g_ctf_objective_table->bounds[0][base_index].y : goal_position.z - other_point.z;
						g_ctf_objective_table->bounds[0][base_index].z =
							g_ctf_objective_table->bounds[0][base_index].z > other_point.z - goal_position.z ?
							g_ctf_objective_table->bounds[0][base_index].z : other_point.z - goal_position.z;
					}
					else
					{
						g_ctf_objective_table->bounds[1][base_index].x =
							distance > g_ctf_objective_table->bounds[1][base_index].x ?
							distance : g_ctf_objective_table->bounds[1][base_index].x;
						g_ctf_objective_table->bounds[1][base_index].y =
							g_ctf_objective_table->bounds[1][base_index].y > goal_position.z - other_point.z ?
							g_ctf_objective_table->bounds[1][base_index].y : goal_position.z - other_point.z;
						g_ctf_objective_table->bounds[1][base_index].z =
							g_ctf_objective_table->bounds[1][base_index].z > other_point.z - goal_position.z ?
							g_ctf_objective_table->bounds[1][base_index].z : other_point.z - goal_position.z;
					}
				}
			}

			// Leave more room above the markers than below.
			if (goal_index == 0)
			{
				g_ctf_objective_table->bounds[0][base_index].y += k_goal_lower_margin;
				g_ctf_objective_table->bounds[0][base_index].z += k_goal_upper_margin;
			}
			else
			{
				g_ctf_objective_table->bounds[1][base_index].y += k_goal_lower_margin;
				g_ctf_objective_table->bounds[1][base_index].z += k_goal_upper_margin;
			}
		}
	}
}

/* The color of a goal marker for the player of the view: the second one for the player types 1 and 3. */
PRIVATE s_color_bits *marker_color()
{
	color4f *color = &g_hud_marker_style_colors[0];

	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

		if (player_index != NONE)
		{
			s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * (long)sizeof(s_player_view));

			if (player->type == k_first_alternate_style_model || player->type == k_second_alternate_style_model)
				color = &g_hud_marker_style_colors[1];
		}
	}

	return (s_color_bits *)&color->red;
}

/* This inlines the color choice from marker_color. */
PRIVATE __forceinline s_color_bits *ctf_get_marker_color()
{
	s_color_bits *color = (s_color_bits *)&g_hud_marker_style_colors[0].red;
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * (long)sizeof(s_player_view));
			if (player->type == k_first_alternate_style_model || player->type == k_second_alternate_style_model)
				color = (s_color_bits *)&g_hud_marker_style_colors[1].red;
		}
	}
	return color;
}

// The goal has one fully filled icon in the viewing player's marker color.
// @retail 0x243ed0
bool ctf_build_goal_marker(s_marker_list *list, point3f const *position)
{
	list->never_fades = 1;
	list->has_border = 0;
	list->label_index = (int)k_hud_marker_label_index;
	list->position = *position;
	list->base_height = 0.0f;
	list->maximum_lift = k_marker_default_maximum_lift;
	list->screen_height_offset = 0.0f;
	list->ignored_object_index = NONE;
	list->primary_color = *ctf_get_marker_color();
	list->secondary_color = *ctf_get_marker_color();
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 1;
	list->items[0].primary_color = *ctf_get_marker_color();
	list->items[0].secondary_color = *ctf_get_marker_color();
	list->items[0].kind = _marker_icon_goal;
	list->items[0].timer_fraction = 1.0f;
	list->items[0].player_index = NONE;
	return true;
}

// Adds a flag or bomb icon in the given color. Returns true even if nothing is added.
// Its fill shows the remaining return time
// or bomb fuse as a fraction. A zero fuse setting uses 5 seconds here but 10 in assault_plant_bomb.
// @retail 0x2440a0
bool ctf_marker_add_item_icon(s_marker_list *list, long object_index, point3f const *color)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	if (list->count < k_hud_marker_icon_capacity && object->slot != NONE)
	{
		s_current_game *options = g_current_game;
		long return_seconds = options->divisor == 0 ? 1 : options->divisor;
		long fuse_seconds = options->bomb_fuse_time == 0 ? k_marker_default_fuse_seconds : options->bomb_fuse_time;
		long remaining_seconds = NONE;

		list->items[list->count].primary_color = *(s_color_bits *)color;
		list->items[list->count].secondary_color = *(s_color_bits *)color;
		list->items[list->count].kind = (options->engine_index == _match_engine_assault) + k_marker_icon_flag;
		list->items[list->count].player_index = NONE;

		short slot = object->slot;
		if (slot >= 0 && slot < k_objective_slot_count)
			remaining_seconds = g_ctf_objective_table->seconds_left[slot];

		if (options->engine_index == _match_engine_assault && (g_ctf_objective_table->flags[slot] & k_ctf_slot_planted_flag))
			list->items[list->count].timer_fraction = remaining_seconds == NONE ? 0.0f : (real)remaining_seconds / (real)fuse_seconds;
		else
			list->items[list->count].timer_fraction = remaining_seconds == NONE ? 0.0f : (real)remaining_seconds / (real)return_seconds;

		list->never_fades = 1;
		list->count++;
	}

	return true;
}

#include "collision_instance_markers.h"

// @retail 0x244930 deleting c_marker_collection

// Builds the marker of an instance of geometry in the caller's memory.
// @retail 0x244bb0
c_marker_collection::c_marker_object *c_marker_collection::create(dword instance_index, void *memory)
{
	return new (memory) c_marker_object(instance_index, level_section);
}

PRIVATE inline void collision_set_capsule_point(point3f *point, real position_x, real position_y, real position_z)
{
	point->x = position_x;
	point->y = position_y;
	point->z = position_z;
}

// Adds an upright capsule to the list. position is the center of its upper sphere, and the lower one is
// height below it. Without a height the capsule is a single sphere. What does not fit in the list is left
// out.
// @retail 0x244ca0
void collision_add_vertical_capsule(real height, real radius, s_collision_shape_collection *list, long object_index, long bsp_key, long surface_index, byte surface_flags, byte breakable_index, point3f const *position, short material_index)
{
	if (list->sphere_count < k_maximum_collision_shapes)
	{
		s_sphere_shape *upper_sphere = &list->spheres[list->sphere_count++];

		upper_sphere->header.object_index = object_index;
		upper_sphere->header.bsp_key = bsp_key;
		upper_sphere->header.surface_flags = surface_flags;
		upper_sphere->header.breakable_index = breakable_index;
		upper_sphere->header.surface_index = surface_index;
		upper_sphere->header.material_index = material_index;
		upper_sphere->center = *position;
		upper_sphere->radius = radius;
	}

	// At zero height the upper sphere covers the whole capsule.
	if (height > 0.0f)
	{
		real lower_z = position->z - height;

		if (list->sphere_count < k_maximum_collision_shapes)
		{
			s_sphere_shape *lower_sphere = &list->spheres[list->sphere_count++];

			lower_sphere->header.object_index = object_index;
			lower_sphere->header.bsp_key = bsp_key;
			lower_sphere->header.surface_index = surface_index;
			lower_sphere->header.surface_flags = surface_flags;
			lower_sphere->header.breakable_index = breakable_index;
			lower_sphere->header.material_index = material_index;
			collision_set_capsule_point(&lower_sphere->center, position->x, position->y, lower_z);
			lower_sphere->radius = radius;
		}

		// The cylinder can fit even when both caps were omitted.
		if (list->cylinder_count < k_maximum_collision_shapes)
		{
			s_cylinder_shape *cylinder = &list->cylinders[list->cylinder_count++];

			cylinder->header.object_index = object_index;
			cylinder->header.bsp_key = bsp_key;
			cylinder->header.surface_index = surface_index;
			cylinder->header.surface_flags = surface_flags;
			cylinder->header.breakable_index = breakable_index;
			cylinder->header.material_index = material_index;
			collision_set_capsule_point(&cylinder->origin, position->x, position->y, lower_z);
			cylinder->vector.i = 0.0f;
			cylinder->vector.j = 0.0f;
			cylinder->vector.k = height;
			cylinder->radius = radius;
		}
	}
}

/* Like s_player_iterator in player_queries.h, but the flag and bomb rules use s_player_view.
   Matches the layout expected by player_iterator_next and player_iterator_next_with_unit. */
struct s_ctf_player_iterator
{
	s_player_view *player;
	s_record_pool *data;
	long datum_index;
	long index;
};

bool player_iterator_next_with_unit(long *iterator);

static inline real distance_sq3f(point3f const *a, point3f const *b)
{
	vector3f v;

	vector3d_from_points3d(a, b, &v);
	return length_sq3f(&v);
}

/* These copies of game_engine_is_team_game and game_engine_team_has_players match the original's code. */
static inline bool ctf_game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->variant_flags.bit0;

	return result;
}

static inline bool ctf_team_is_active(long team)
{
	bool result = false;

	if (ctf_game_has_teams() && team >= 0 && team < k_variant_team_limit)
		result = (g_multiplayer_match_state->playing_teams & (1 << team)) != 0;

	return result;
}

static inline point3f *marker_position(long marker_index)
{
	s_marker_entry *entry = &g_scenario->marker_entries[marker_index];
	return &entry->position;
}

long ctf_get_spawn_marker(long team);
long ctf_create_objective(point3f const *point);
void ctf_slot_spawn_objective(long slot);
bool ctf_reconcile_objective_slots();
long assault_get_bomb_target_team(long object_index);
void ctf_update_overtime_eligibility();
void ctf_announce_defending_team(long player_index);
void ctf_set_defending_team(long team);
void ctf_apply_team_color(long object_index);
bool ctf_slot_is_active(long slot);
bool ctf_has_eligible_player_nearby(long object_index, long *player_index);
bool ctf_validate_objective_state();

// Returns the number of the game type: 1 for Capture the Flag, 9 for Assault.
// @retail 0x240140
long c_game_engine_markers::get_type()
{
	return ctf_options()->engine_type == _match_engine_assault ? _match_engine_assault : _match_engine_capture_the_flag;
}

// Sets up the state for a map: finds the places and goals of all bases, and clears the rest.
// @retail 0x240160
bool c_game_engine_markers::initialize_for_map()
{
	s_slot_table *table = (s_slot_table *)&g_multiplayer_match_state->stats;
	long i;

	memset(table, 0, sizeof(s_slot_table));
	g_ctf_objective_table = table;

	for (i = 0; i < s_game_engine_globals::k_team_designator_count; i++)
		table->second_goal_markers[i] = NONE;

	for (i = 0; i < s_game_engine_globals::k_team_designator_count; i++)
	{
		long second_goal_index = NONE;

		table->spawn_markers[i] = (short)ctf_find_scenario_markers(i, true, NULL);
		table->first_goal_markers[i] = (short)ctf_find_scenario_markers(i, false, &second_goal_index);
		table->second_goal_markers[i] = (short)second_goal_index;
		ctf_compute_goal_bounds(i);
	}

	table->neutral_spawn_marker_index = ctf_find_scenario_markers(NONE, true, NULL);
	table->initialized = true;

	for (i = 0; i < k_objective_slot_count; i++)
		table->seconds_left[i] = NONE;

	for (i = 0; i < k_objective_slot_count; i++)
		table->top_scorers[i] = NONE;

	for (i = 0; i < k_planter_triple_count; i++)
	{
		table->triples[i].first = NONE;
		table->triples[i].second = NONE;
		table->triples[i].third = NONE;
	}

	return true;
}

// Creates the items of a new game, except on a distributed client. With a single defending team it chooses that team
// first.
// @retail 0x240290
void c_game_engine_markers::on_game_started()
{
	if (ctf_options()->mode != _simulation_distributed_client)
	{
		if (ctf_options()->team_mode == _variant_one_team_objective)
		{
			g_ctf_objective_table->defending_team = game_engine_next_playing_team(NONE);
			ctf_globals_changed(k_ctf_update_defending_team_mask);
		}

		for (long slot = 0; slot < k_objective_slot_count; slot++)
		{
			if (ctf_slot_is_active(slot))
				ctf_slot_spawn_objective(slot);
		}
	}
}

// Welcomes a player who joined, and names the sole defending team if any. Distributed clients do nothing.
// @retail 0x240300
void c_game_engine_markers::on_player_ready(long player_index)
{
	s_player_view *player = ctf_player_get(player_index);

	if (ctf_options()->mode != _simulation_distributed_client && *(volatile char const *)&player->team != NONE)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, _objective_event_player_ready);
		event.recipient_player_index = player_index;
		game_engine_event_send_inline(&event);

		if (ctf_options()->team_mode == _variant_one_team_objective)
			ctf_announce_defending_team(player_index);
	}
}

// Returns the speed factor of a player. The options give a carrier 0.75, 1 or 1.25.
// @retail 0x240e30
real c_game_engine_markers::get_player_speed_multiplier(long player_index)
{
	real result = 1.0f;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE)
	{
		switch (ctf_options()->carrier_speed)
		{
		case _carrier_speed_normal:
			result = 1.0f;
			break;
		case _carrier_speed_fast:
			result = k_carrier_speed_fast_multiplier;
			break;
		default:
			result = k_carrier_speed_slow_multiplier;
			break;
		}
	}

	return result;
}

// Returns the player that ctf_slot_select_top_scorer chose for an item, or NONE.
// @retail 0x240e80
long c_game_engine_markers::get_objective_top_scorer(long object_index)
{
	long result = NONE;
	s_slot_object *object = slot_object_get(object_index);

	if ((1 << object->object_type) & k_object_weapon_flag)
	{
		short slot = object->slot;

		if (slot >= 0 && slot < k_objective_slot_count)
			result = g_ctf_objective_table->top_scorers[slot];
	}

	return result;
}

// Gives a player credited with killing a carrier the statistic and the medal for it.
// @retail 0x240ee0
void c_game_engine_markers::on_player_kill(long killer, long victim, bool kill_uncredited, long award)
{
	if (killer != NONE && victim != NONE && !kill_uncredited &&
		player_find_unit_item_of_type(victim, _weapon_objective_flag_or_bomb) != NONE)
	{
		long absolute_index = killer & 0xffff;
		s_player_view const *killer_player = ctf_player_get(killer);

		if (ctf_options()->engine_type == _match_engine_assault)
		{
			long team = killer_player->team;
			game_results_add_statistic(absolute_index, team, _statistic_assault_bomb_carrier_kills, 1);
			game_results_add_medal(absolute_index, _medal_assault_bomb_carrier_kill, 1);
		}
		else
		{
			long team = killer_player->team;
			game_results_add_statistic(absolute_index, team, _statistic_ctf_flag_carrier_kills, 1);
			game_results_add_medal(absolute_index, _medal_ctf_flag_carrier_kill, 1);
		}
	}
}

// Chooses the message for a credited kill of a carrier, or NONE for any other death.
// @retail 0x240f90
long c_game_engine_markers::get_kill_event(long killer, long victim, bool kill_uncredited)
{
	long result = NONE;

	if (killer != result && victim != result && !kill_uncredited &&
		player_find_unit_item_of_type(victim, _weapon_objective_flag_or_bomb) != result)
		result = ctf_options()->engine_type == _match_engine_assault ? _kill_event_bomb_carrier : _kill_event_flag_carrier;

	return result;
}

// Colors an item that was added to the list of flags and bombs.
// @retail 0x240fe0
void c_game_engine_markers::on_objective_registered(long object_index)
{
	ctf_apply_team_color(object_index);
}

// When a unit takes a flag or bomb, marks it as away from home, stops its timer and sends the message.
// The player gets the statistic, and for a flag the medal, only if the item was at home.
// Does nothing on a distributed client.
// @retail 0x240ff0
void c_game_engine_markers::on_objective_picked_up(long object_index, long unit_index)
{
	if (ctf_options()->mode != _simulation_distributed_client)
	{
		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb)
		{
			s_record_pool *objects = g_object_headers;
			s_slot_object *unit = ((s_slot_object_header *)objects->data)[unit_index & 0xffff].object;
			long slot = ((s_slot_object_header *)objects->data)[object_index & 0xffff].object->slot;

			if (slot != NONE)
			{
				long player_index = unit->player_index;

				if (player_index != NONE)
				{
					long absolute_index = player_index & 0xffff;
					s_player_view *player = ctf_player_get(player_index);

					// Taking a dropped item earns no grab credit.
					if (!g_ctf_objective_table->flag_bits[slot].is_away_from_home)
					{
						if (ctf_options()->engine_type != _match_engine_assault)
						{
							game_results_add_statistic(absolute_index, player->team, _statistic_ctf_flag_grabs, 1);
							game_results_add_medal(absolute_index, _medal_ctf_flag_grab, 1);
						}
						else
						{
							game_results_add_statistic(absolute_index, player->team, _statistic_assault_bomb_grabs, 1);
						}
					}
				}

				// A carried item has no return timer or fuse.
				byte_flags_set(&g_ctf_objective_table->flags[slot], k_ctf_slot_away_from_home_bit, true);
				byte_flags_set(&g_ctf_objective_table->flags[slot], k_ctf_slot_planted_bit, false);
				game_engine_globals_mark_changed(k_ctf_update_slot_flags_mask);

				if (slot >= 0 && slot < k_objective_slot_count)
				{
					g_ctf_objective_table->seconds_left[slot] = NONE;
					g_ctf_objective_table->ticks_left_in_second[slot] = 0;
					game_engine_globals_mark_changed(k_ctf_update_timers_mask);
				}

				// Neutral pickups name the carrier without an owning team.
				player_index = unit->player_index;
				if (player_index != NONE && slot >= 0 && slot < k_objective_slot_count)
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, _objective_event_picked_up, &event));
					event.effect_team = (short)((short)slot == _objective_slot_neutral ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

/* Events name no team for neutral slot 8. */
PRIVATE __forceinline short ctf_drop_event_team(short slot)
{
	short team = NONE;
	if (slot != _objective_slot_neutral)
		team = slot;
	return team;
}

// Dropping an item away from home starts its return timer. The drop message is suppressed during
// returns and planting. Unless bit 5 is set, a dropped bomb loses its charge ticks. The armed bit
// is separate and stays set until the bomb returns home. Does nothing on a distributed client.
// @retail 0x2411b0
void c_game_engine_markers::on_objective_dropped(long object_index, long unit_index)
{
	if (ctf_options()->mode != _simulation_distributed_client)
	{
		s_slot_object *object = slot_object_get(object_index);

		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb)
		{
			long slot = object->slot;

			if (slot >= 0 && slot < k_objective_slot_count)
			{
				s_slot_object *unit = slot_object_get(unit_index);
				s_slot_table *table = g_ctf_objective_table;
				long player_index;

				// Only drops away from home start a return countdown.
				if (table->flags[slot] & k_ctf_slot_away_from_home_flag)
				{
					table->seconds_left[slot] = ctf_options()->reset_time_low;
					table->ticks_left_in_second[slot] = g_game_time_globals->ticks_per_second;
				}
				else
				{
					table->seconds_left[slot] = NONE;
					table->ticks_left_in_second[slot] = 0;
				}
				game_engine_globals_mark_changed(k_ctf_update_timers_mask);

				// Only bombs away from home can retain charge ticks.
				// Clearing the charge leaves the armed flag intact.
				if (ctf_options()->engine_type == _match_engine_assault)
				{
					if (!(table->flags[slot] & k_ctf_slot_away_from_home_flag))
						table->charge_ticks[slot] = NONE;
					else if (!(ctf_options()->objective_flags.flags & k_assault_option_retain_charge_flag))
						table->charge_ticks[slot] = NONE;
					game_engine_globals_mark_changed(k_ctf_update_charge_mask);
				}

				// Planting and returning items suppress the drop announcement.
				player_index = unit->player_index;
				if (player_index != NONE && !(table->is_drop_event_suppressed & k_drop_event_suppressed_flag))
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, _objective_event_dropped, &event));
					event.effect_team = (short)((short)slot == _objective_slot_neutral ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

// In the last five seconds, the larger of the round and overtime timers determines the time left.
// When updating overtime, both the caller and the variant must allow overtime. It resets to five
// seconds while the round qualifies, counts down otherwise and clears when disabled.
// @retail 0x241320
long c_game_engine_markers::get_round_ticks_remaining(long ticks, bool updates_overtime, bool allows_overtime)
{
	if ((real)ticks * g_game_time_globals->seconds_per_tick <= k_overtime_window_seconds)
	{
		s_slot_table *table;

		switch (!updates_overtime)
		{
		case false:
		{
			table = g_ctf_objective_table;
			if (allows_overtime && (ctf_options()->objective_flags.flags & k_ctf_option_overtime_flag))
			{
				if (table->can_extend_round)
					table->overtime_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_overtime_window_seconds);
				else
					table->overtime_ticks--;
			}
			else
			{
				table->overtime_ticks = 0;
			}
			break;
		}
		default:
			table = g_ctf_objective_table;
			break;
		}
		if (ticks <= table->overtime_ticks)
			ticks = table->overtime_ticks;
	}

	return ticks;
}

// Returns the team to consider first when assigning bases, normally the defender. If bit 3 of the
// scenario's flags is set, searches teams 0 through 6 for the first with players.
// @retail 0x2413c0
long c_game_engine_markers::get_first_team()
{
	if (g_scenario->flags & k_scenario_override_first_team_flag)
		return game_engine_next_playing_team(NONE);

	return g_ctf_objective_table->defending_team;
}

// Tests whether the flag or bomb is home or away as a spawn zone requires.
// Checks the player's team item or the sole defender's item. A missing item passes the test.
// An away condition selects its test in either game. Flag conditions take precedence.
// @retail 0x2413f0
bool c_game_engine_markers::meets_objective_conditions(long player_index, long query_address)
{
	s_spawn_zone const *query = (s_spawn_zone const *)query_address;
	bool result = true;
	dword flags = query->objective_conditions;

	if ((flags & k_spawn_condition_flag_away) || (flags & k_spawn_condition_flag_home) && ctf_options()->engine_type != _match_engine_assault)
	{
		long team = ctf_options()->team_mode == _variant_one_team_objective ? g_ctf_objective_table->defending_team : ctf_player_get(player_index)->team;

		if (game_engine_find_objective_entry((short)team))
		{
			bool is_at_home = !g_ctf_objective_table->flag_bits[team].is_away_from_home;

			if ((flags & k_spawn_condition_flag_away) && is_at_home || (flags & k_spawn_condition_flag_home) && !is_at_home)
				result = false;
		}
	}
	else if ((flags & k_spawn_condition_bomb_away) || (flags & k_spawn_condition_bomb_home) && ctf_options()->engine_type == _match_engine_assault)
	{
		long team = ctf_options()->team_mode == _variant_one_team_objective ? g_ctf_objective_table->defending_team : ctf_player_get(player_index)->team;

		if (game_engine_find_objective_entry((short)team))
		{
			bool is_at_home = !g_ctf_objective_table->flag_bits[team].is_away_from_home;

			if ((flags & k_spawn_condition_bomb_away) && is_at_home || (flags & k_spawn_condition_bomb_home) && !is_at_home)
				result = false;
		}
	}

	return result;
}

struct s_ctf_engine_state
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

/* This inlines game_engine_is_round_active to match the original's code. A distributed client uses
   the current round state even when a change has been requested. */
static inline bool ctf_engine_running()
{
	s_ctf_engine_state *state = (s_ctf_engine_state *)g_multiplayer_match_state;
	bool result = false;

	if (g_game_engine_table[state->engine_index] && state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			state->requested_round_state == _match_round_active))
		result = true;

	return result;
}

// Tells whether a player may pick up an item: not the flag of the player's own team, not the bomb of another
// team, and not a planted bomb. During play, NONE for either index skips these restrictions.
// Nothing may be picked up while no round runs.
// @retail 0x241520
bool c_game_engine_markers::can_pick_up_objective(long player_index, long object_index)
{
	bool result = true;

	if (!ctf_engine_running())
		result = false;
	else if (player_index != NONE && object_index != NONE)
	{
		s_player_view *player = ctf_player_get(player_index);
		long slot = slot_object_get(object_index)->slot;

		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb && slot != NONE)
		{
			if (ctf_options()->engine_type == _match_engine_assault && (g_ctf_objective_table->flags[slot] & k_ctf_slot_planted_flag))
				result = false;
			else if (slot != _objective_slot_neutral && (ctf_options()->engine_type != _match_engine_assault && slot == player->team ||
					ctf_options()->engine_type == _match_engine_assault && slot != player->team))
				result = false;
		}
	}

	return result;
}

// Advances the defending team when a round begins. Outside client mode it also recreates the objectives.
// @retail 0x241fc0
void c_game_engine_markers::on_round_state_changed(long round_state)
{
	if (round_state == _match_round_active)
	{
		long team = g_ctf_objective_table->defending_team;
		long next_team = game_engine_next_playing_team(team);

		if (team != NONE && next_team == NONE)
			next_team = team;
		ctf_set_defending_team(next_team);
	}
}

// @retail 0x242000
bool c_game_engine_markers::accepts_selector(long selector)
{
	bool result = false;

	if (!selector)
		result = true;

	return result;
}

// Tells whether the rules give a carrier a bonus: camouflage, extra damage or damage resistance.
// The general rules decide for other players.
// @retail 0x242010
bool c_game_engine_markers::player_has_bonus(long player_index, long bonus_type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE)
	{
		if (bonus_type == _player_bonus_extra_damage)
			result = ctf_options()->carrier_damage_mode == _variant_carrier_extra_damage;
		else if (bonus_type == _player_bonus_damage_resistance)
			result = ctf_options()->objective_flags.bits.carrier_resists_damage;
		else if (bonus_type == _player_bonus_camouflage)
			result = ctf_options()->objective_flags.bits.carrier_has_camouflage;
	}
	else
	{
		result = ((c_game_engine *)this)->c_game_engine::player_has_bonus(player_index, bonus_type);
	}

	return result;
}

// Returns the marker where the item of a team, or the neutral one, starts, or NONE.
// @retail 0x2421d0
long ctf_get_spawn_marker(long team)
{
	long result = NONE;

	if (team == _objective_slot_neutral)
	{
		result = g_ctf_objective_table->neutral_spawn_marker_index;
	}
	else if (team >= 0 && team < k_variant_team_limit)
	{
		long base_index = game_engine_find_team_designator(team);

		if (base_index != NONE)
			result = g_ctf_objective_table->spawn_markers[base_index];
	}

	return result;
}

// Creates a flag or bomb, by the game type, at a point and returns its object index.
// @retail 0x242210
long ctf_create_objective(point3f const *spawn_position)
{
	s_object_placement_data placement;
	long object_index;
	long definition_index;

	if (ctf_options()->engine_type == _match_engine_assault)
		definition_index = engine_object_definition(_engine_object_bomb);
	else
		definition_index = engine_object_definition(_engine_object_flag);

	object_placement_set_defaults(&placement, definition_index, NONE, 0);
	placement.position = *spawn_position;
	object_index = object_new_from_placement(&placement);
	if (object_index != NONE)
		simulation_object_create_entities(object_index);

	return object_index;
}

// Clears the slot's charge, timer and flags, creates its item at home and adds it to the list of flags and bombs.
// The point is copied by
// parts to match the original's code.
// @retail 0x2422d0
void ctf_slot_spawn_objective(long slot)
{
	s_slot_table *table = g_ctf_objective_table;
	long marker_index;

	table->charge_ticks[slot] = NONE;
	ctf_globals_changed(k_ctf_update_charge_mask);
	table->seconds_left[slot] = NONE;
	table->ticks_left_in_second[slot] = 0;
	ctf_globals_changed(k_ctf_update_timers_mask);
	table->flags[slot] = 0;
	ctf_globals_changed(k_ctf_update_slot_flags_mask);

	marker_index = ctf_get_spawn_marker(slot);
	if (marker_index != NONE)
	{
		point3f spawn_position;
		point3f const *marker_point = marker_position(marker_index);
		long y_bits = ((long const *)marker_point)[1];
		((long *)&spawn_position)[0] = ((long const *)marker_point)[0];
		((long *)&spawn_position)[1] = y_bits;
		((long *)&spawn_position)[2] = ((long const *)marker_point)[2];
		long object_index = ctf_create_objective(&spawn_position);

		if (object_index != NONE)
			game_engine_register_objective(object_index, slot);
	}
}

// Deletes items whose slot is not in play or taken already, and creates missing ones. True if all was in
// order.
// @retail 0x2423f0
bool ctf_reconcile_objective_slots()
{
	long invalid_objects[k_objective_item_limit];
	long slot_objects[k_objective_slot_count];
	bool result = true;
	long invalid_count = 0;
	long i;

	memset(slot_objects, NONE, sizeof(slot_objects));

	for (i = 0; i < ((s_game_engine_globals *)g_multiplayer_match_state)->object_count; i++)
	{
		long object_index = ((s_game_engine_globals *)g_multiplayer_match_state)->objects[i].object_index;
		s_slot_object *object = slot_object_get(object_index);
		long slot = object->slot;

		/* The slot is read again after the call to match the original's code. */
		if (!ctf_slot_is_active(slot))
			result = false;
		else if (slot_objects[object->slot] == NONE)
		{
			slot_objects[object->slot] = object_index;
			continue;
		}
		else
			result = false;
		invalid_objects[invalid_count++] = object_index;
	}

	for (i = 0; i < invalid_count; i++)
	{
		game_engine_unregister_objective(invalid_objects[i]);
		object_request_deletion(invalid_objects[i]);
	}

	for (i = 0; i < k_objective_slot_count; i++)
	{
		if (ctf_slot_is_active(i) && slot_objects[i] == NONE)
		{
			ctf_slot_spawn_objective(i);
			result = false;
		}
	}

	return result;
}

// Finds the team whose goal a planted bomb lies at, within 0.3 units, or returns -1.
// @retail 0x242510
long assault_get_bomb_target_team(long object_index)
{
	long result = NONE;
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		s_slot_table *table = g_ctf_objective_table;

		if (table->flags[slot] & k_ctf_slot_planted_flag)
		{
			point3f position;

			object_get_world_position(object_index, &position);
			for (long team = 0; team < k_variant_team_limit; team++)
			{
				if (game_engine_team_has_players(team))
				{
					long base_index = game_engine_find_team_designator(team);

					for (long goal_index = 0; goal_index < k_base_goal_count; goal_index++)
					{
						if (base_index != NONE)
						{
							long marker_index = goal_index ?
								table->second_goal_markers[base_index] : table->first_goal_markers[base_index];

							if (marker_index != NONE)
							{
								point3f goal_position = *marker_position(marker_index);

								if (distance_sq3f(&position, &goal_position) < k_bomb_target_distance_squared)
								{
									result = team;
									break;
								}
							}
						}
					}
				}
			}
		}
	}

	return result;
}


struct s_effect_owner;

// This view of s_damage_event in damage_event.h has a plain material index and the category as
// a byte to match the original's code.
#define s_bomb_damage_event_view s_damage_event
struct s_bomb_damage_event_view
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	byte attack_category;
	byte unknown85[3];
};
#undef s_bomb_damage_event_view
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, attack_category, 0x84);

s_location *object_get_root_location(long object_index, s_location *location);

// Resets the timer and charge and returns the item if it has a spawn marker. Before the game ends,
// a planted bomb detonates unless skips_detonation is set. A valid planter scores at a target goal.
// Other bomb returns use the return effect. The finish countdown suppresses both effects and scoring.
// @retail 0x242660
void ctf_return_objective_home(long object_index, bool skips_detonation)
{
	s_slot_object *object = slot_object_get(object_index);

	if (ctf_options()->engine_type == _match_engine_assault && !ctf_options()->is_game_ending)
	{
		long slot = object->slot;
		s_map_item_constants const *constants = mp_globals_block()->constants;
		long damage_index = NONE;

		if (slot != NONE)
		{
			long effect_index;
			long effect_kind;

			// Only a detonation can earn the planter a point.
			if (!skips_detonation && (g_ctf_objective_table->flags[slot] & k_ctf_slot_planted_flag))
			{
				long target_team = assault_get_bomb_target_team(object_index);
				long planter_index = g_ctf_objective_table->bomb_planters[slot];

				if (target_team != NONE && planter_index != NONE && record_pool_lookup(g_player_records, planter_index))
				{
					ctf_award_objective_point(planter_index, target_team);
					g_ctf_objective_table->bomb_planters[object->slot] = NONE;
					game_engine_globals_mark_changed(k_ctf_update_planters_mask);
				}
				effect_index = constants->detonation_effect_index;
				damage_index = constants->detonation_damage_index;
				effect_kind = _bomb_effect_detonation;
			}
			else
			{
				effect_index = constants->return_effect_index;
				effect_kind = _bomb_effect_return;
			}

			// All five effect markers share the bomb's position.
			if (effect_index != NONE)
			{
				vector3f up = *g_real_math_up3d;
				point3f position;
				s_effect_marker markers[k_bomb_effect_marker_count];
				s_damage_owner owner;

				object_get_world_position(object_index, &position);
				object_get_owner(object_index, &owner);
				markers[4].position = position;
				markers[3].position = position;
				markers[2].position = position;
				markers[1].position = position;
				markers[0].position = position;
				markers[0].forward = *g_real_math_up3d;
				markers[1].forward = *g_real_math_down3d;
				markers[2].forward = *g_real_math_up3d;
				markers[3].forward.i = 0.0f - up.i;
				markers[3].forward.j = 0.0f - up.j;
				markers[3].forward.k = 0.0f - up.k;
				markers[4].forward = up;
				markers[0].name = 0x700054c;
				markers[1].name = 0x70000c0;
				markers[2].name = 0x20000ca;
				markers[3].name = 0x8000550;
				markers[4].name = 0x400054f;
				effect_new_at_markers((s_effect_owner const *)&owner, k_bomb_effect_marker_count, markers, _effect_mode_force_creation, effect_index);
				simulation_event_send_weapon_effect(object_index, effect_kind, &position);
			}

			// The blast can hurt nearby players even without a visible effect.
			if (damage_index != NONE)
			{
				s_damage_event damage_event;
				point3f position;

				damage_event.material_index = NONE;
				object_get_world_position(object_index, &position);
				damage_event_initialize(&damage_event, damage_index);
				object_get_owner(object_index, &damage_event.owner);
				damage_event.scale = 1.0f;
				object_get_root_location(object_index, &damage_event.location);
				damage_event.origin = position;
				damage_event.position = position;
				damage_event.direction = *g_real_math_up3d;
				damage_event.attack_category = _damage_unannounced_without_attacker;
				damage_apply_in_radius(&damage_event, NONE);
			}
		}
	}

	if (object->slot != NONE)
	{
		/* This call is not inlined, to match the original's code. */
#pragma inline_depth(0)
		long marker_index = ctf_get_spawn_marker(object->slot);
#pragma inline_depth()

		// Clear the timers even if the map lacks a spawn.
		g_ctf_objective_table->seconds_left[object->slot] = NONE;
		g_ctf_objective_table->ticks_left_in_second[object->slot] = g_game_time_globals->ticks_per_second;
		ctf_globals_changed(k_ctf_update_timers_mask);
		if (ctf_options()->engine_type == _match_engine_assault)
		{
			g_ctf_objective_table->charge_ticks[object->slot] = NONE;
			ctf_globals_changed(k_ctf_update_charge_mask);
		}
		// Mark the item home before its carrier drops it.
		if (marker_index != NONE)
		{
			point3f spawn_position;

			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_away_from_home_flag;
			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_planted_flag;
			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_fully_charged_flag;
			ctf_globals_changed(k_ctf_update_slot_flags_mask);
			g_ctf_objective_table->is_drop_event_suppressed |= k_drop_event_suppressed_flag;
			spawn_position = *marker_position(marker_index);
			game_engine_return_objective(&spawn_position, object_index);
			g_ctf_objective_table->is_drop_event_suppressed &= ~k_drop_event_suppressed_flag;
		}
	}
}

/* Capturing a flag or planting an armed bomb requires the carrier to be within one unit of the goal.
   Flags go to a friendly goal and bombs to an enemy goal, restricted to the defender's goals in
   single-defender mode. Keep the separate copy and volatile read, to match the original's code. */
PRIVATE __forceinline long ctf_search_team_goals(s_slot_table *table, s_ctf_goal_query const &query, long team)
{
	long result = NONE;

	for (long candidate_team = 0; candidate_team < k_variant_team_limit; candidate_team++)
	{
		if (ctf_team_is_active(candidate_team))
		{
			long base_index = game_engine_find_team_designator(candidate_team);

			if (base_index != NONE)
			{
				for (long goal_index = 0; goal_index < k_base_goal_count; goal_index++)
				{
					long marker_index = goal_index == 0 ? table->first_goal_markers[base_index] : table->second_goal_markers[base_index];
					bool valid;

					if (ctf_options()->team_mode == _variant_one_team_objective && ctf_options()->engine_type == _match_engine_assault)
						valid = candidate_team != team && candidate_team == table->defending_team;
					else
						valid = ctf_options()->engine_type == _match_engine_assault ? candidate_team != team : candidate_team == team;

					if (valid && marker_index != NONE)
					{
						point3f marker;
						point3f const *marker_point = marker_position(marker_index);
						((long *)&marker)[0] = ((long const *)marker_point)[0];
						long z_bits = ((long const *)marker_point)[2];
						((long *)&marker)[1] = ((long const *)marker_point)[1];
						((long *)&marker)[2] = z_bits;

						table = g_ctf_objective_table;
						point3f const *position = *(point3f const *const volatile *)&query.carrier_position;
						if (distance_sq3f(position, &marker) < k_goal_trigger_distance_squared)
						{
							result = marker_index;
							break;
						}
					}
				}
			}
		}
	}

	return result;
}

// Returns a nearby marker where the team can capture a flag or plant a bomb, or -1.
// @retail 0x242ef0
long ctf_find_nearby_goal(s_ctf_goal_query query, long team)
{
	return ctf_search_team_goals(g_ctf_objective_table, query, team);
}

// Tells a player that a score or a return was refused, at most once in four seconds.
// Does nothing on a distributed client.
// @retail 0x2430a0
void ctf_warn_action_blocked(long player_index, bool is_score_refused)
{
	long absolute_index = player_index & 0xffff;

	if (ctf_options()->mode != _simulation_distributed_client && absolute_index >= 0 && absolute_index < k_variant_player_limit)
	{
		if (game_time_clock_tick_count() > g_ctf_objective_table->warning_ticks[absolute_index])
		{
			s_event event;
			long subtype = is_score_refused ? _ctf_event_score_refused : _objective_event_return_refused;

			__assume(ctf_options() != NULL);
			game_engine_event_initialize_inline(&event, ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, subtype);
			event.cause_player_index = player_index;
			event.cause_team = event_player_get(player_index)->team;
			game_engine_event_send(&event);
			g_ctf_objective_table->warning_ticks[absolute_index] = game_time_clock_tick_count() +
				real_to_long((real)g_game_time_globals->ticks_per_second * k_action_blocked_warning_seconds);
		}
	}
}

// Notes whether the round may get extra time: the options allow it, and an item is carried, has a player who
// can take it nearby, or is a planted bomb.
// @retail 0x2431a0
void ctf_update_overtime_eligibility()
{
	s_ctf_options *options = ctf_options();

	g_ctf_objective_table->can_extend_round = false;
	if (options->objective_flags.flags & k_ctf_option_overtime_flag)
	{
		for (long slot = 0; slot < k_objective_slot_count; slot++)
		{
			s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot);

			if (entry)
			{
				bool carried = entry->carrier_player_index != NONE;
				s_slot_flags flags = g_ctf_objective_table->flag_bits[slot];
				bool has_nearby_player = flags.has_eligible_player_nearby;
				bool is_at_home = !flags.is_away_from_home;
				bool bomb_is_planted = options->engine_type == _match_engine_assault && flags.is_planted;

				if (carried || has_nearby_player || bomb_is_planted || is_at_home && ctf_has_eligible_player_nearby(entry->object_index, NULL))
				{
					g_ctf_objective_table->can_extend_round = true;
					return;
				}
			}
		}
	}
}

// Tells one player, or everyone for -1, which team defends, if only one does.
// Does nothing on a distributed client.
// @retail 0x243250
void ctf_announce_defending_team(long player_index)
{
	if (ctf_options()->mode != _simulation_distributed_client && ctf_options()->team_mode == _variant_one_team_objective)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, _objective_event_defending_team);
		event.cause_team = g_ctf_objective_table->defending_team;
		event.recipient_player_index = player_index;
		game_engine_event_send_inline(&event);
	}
}

// Changes the defender and clears overtime on all machines. Outside client mode it also assigns
// bases, announces the defender in single-defender games and recreates the objectives.
// @retail 0x2432e0
void ctf_set_defending_team(long team)
{
	if (ctf_options()->mode != _simulation_distributed_client)
		game_engine_delete_all_objectives();

	g_ctf_objective_table->defending_team = team;
	ctf_globals_changed(k_ctf_update_defending_team_mask);

	if (ctf_options()->mode != _simulation_distributed_client)
	{
		game_engine_assign_team_designators();
		ctf_announce_defending_team(NONE);
		for (long slot = 0; slot < k_objective_slot_count; slot++)
		{
			if (ctf_slot_is_active(slot))
				ctf_slot_spawn_objective(slot);
		}
	}

	g_ctf_objective_table->overtime_ticks = 0;
}

// Puts the items in order when this machine takes over the game from another.
// @retail 0x243380
void c_game_engine_markers::on_authority_transfer()
{
	ctf_validate_objective_state();
}

// Fills a client's update with the state at the start of a game.
// @retail 0x243390
void c_game_engine_markers::initialize_mode_state(long state_size, s_engine_settings *update_address)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)update_address;

	memset(update, 0, sizeof(s_ctf_globals_update));
	((c_game_engine_interface *)this)->initialize_shared_settings((s_engine_settings *)update_address);
	update->defensive_team = game_engine_next_playing_team(NONE);
	*(long *)&update->flag_swap_timer = 0;
	memset(update->seconds_left, 0xff, sizeof(update->seconds_left));
	memset(update->triples, 0xff, sizeof(update->triples));
	update->unknown80 = 0;
}

// Gives a flag or bomb the color of its team.
// @retail 0x243a20
void ctf_apply_team_color(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);

	if (object->slot != NONE)
	{
		long team = object->slot;
		color3f color = team_get_color((short)team);

		object_change_color_store(object_index, 0, (point3f const *)&color);
	}
}

// Tells whether a slot has an item under the rules. Only teams with players count. With one defending
// team, that team's flag or the other teams' bombs are in play. With a neutral item only slot 8 is in play.
// Otherwise each team has an item.
// @retail 0x243a80
bool ctf_slot_is_active(long slot)
{
	bool result = false;

	if (slot >= 0 && slot < k_variant_team_limit)
	{
		long team_mode = ctf_options()->team_mode;

		if (team_mode != _variant_neutral_objective && game_engine_team_has_players(slot))
		{
			if (team_mode == _variant_one_team_objective)
			{
				if (ctf_options()->engine_type == _match_engine_assault)
					result = slot != g_ctf_objective_table->defending_team;
				else
					result = slot == g_ctf_objective_table->defending_team;
			}
			else
			{
				result = true;
			}
		}
	}
	else if (slot == _objective_slot_neutral)
	{
		result = ctf_options()->team_mode == _variant_neutral_objective;
	}

	return result;
}

/* Like ctf_drop_event_team, this maps neutral slot 8 to NONE. */
PRIVATE __forceinline short ctf_get_objective_team(short slot)
{
	return slot == _objective_slot_neutral ? NONE : slot;
}

// Finds the first player inside the pickup radius whose team qualifies to carry the item.
// This proximity test also runs for planted bombs, which cannot be picked up.
// @retail 0x244300
bool ctf_has_eligible_player_nearby(long object_index, long *player_index)
{
	bool result = false;
	s_map_item_constants *constants = mp_globals_block()->constants;
	real radius_squared = constants->pickup_radius * constants->pickup_radius;
	long slot = slot_object_get(object_index)->slot;
	long team = ctf_get_objective_team((short)slot);
	point3f position;

	object_get_world_position(object_index, &position);
	if (slot != NONE)
	{
		s_ctf_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			s_player_view *player = iterator.player;
			long player_team = player->team;
			long unit_index = player->unit_index;

			if ((ctf_options()->engine_type != _match_engine_assault && player_team != team) ||
				(ctf_options()->engine_type == _match_engine_assault && player_team == team) ||
				ctf_options()->team_mode == _variant_neutral_objective)
			{
				point3f unit_position;
				vector3f delta;

				object_get_world_position(unit_index, &unit_position);
				vector3d_from_points3d(&unit_position, &position, &delta);
				if (length_sq3f(&delta) < radius_squared)
				{
					result = true;
					if (player_index)
						*player_index = iterator.datum_index;
					break;
				}
			}
		}
	}

	return result;
}

/* Copies the marker position and returns origin_x minus the marker's x coordinate.
   Written this way to match the original's code. */
PRIVATE __forceinline real assault_get_site_x_offset(long marker_index, s_loaded_scenario const *scenario, point3f *result, real origin_x)
{
	point3f const *marker_point = &scenario->marker_entries[marker_index].position;
	long x_bits = ((long const volatile *)marker_point)[0];
	((long *)result)[0] = x_bits;
	real x_offset = origin_x - result->x;
	((long *)result)[1] = ((long const volatile *)marker_point)[1];
	((long *)result)[2] = ((long const volatile *)marker_point)[2];
	return x_offset;
}

// Tells whether a unit is inside a goal of another team that has players, by the sizes that
// ctf_compute_goal_bounds found. There the unit's bomb can be armed.
// @retail 0x244680
bool assault_is_in_arming_zone(long team, long unit_index)
{
	short own_base_index = game_engine_find_team_designator(team);
	bool result = false;
	point3f position;
	s_slot_table *table;

	object_get_world_position(unit_index, &position);
	table = g_ctf_objective_table;
	for (long base_index = 0; base_index < s_game_engine_globals::k_team_designator_count; base_index++)
	{
		short slot_team = ((s_game_engine_globals *)g_multiplayer_match_state)->team_designators[base_index];

		if (base_index != own_base_index && slot_team != NONE && game_engine_team_has_players(slot_team))
		{
			for (long goal_index = 0; goal_index < k_base_goal_count; goal_index++)
			{
				long marker_index = goal_index == 0 ? table->first_goal_markers[base_index] : table->second_goal_markers[base_index];

				if (marker_index != NONE)
				{
					point3f const *bounds = goal_index == 0 ? &table->bounds[0][base_index] : &table->bounds[1][base_index];
					point3f marker;
					real dx = assault_get_site_x_offset(marker_index, g_scenario, &marker, position.x);
					real dy = position.y - marker.y;

					if (dx * dx + dy * dy < bounds->x * bounds->x &&
						bounds->z > position.z - marker.z &&
						bounds->y > marker.z - position.z)
					{
						result = true;
						break;
					}
				}
			}
		}
	}

	return result;
}

/* Copies the position of a marker, in this order to match the original's code. */
PRIVATE __forceinline void ctf_get_home_position(long marker_index, s_loaded_scenario const *scenario, point3f *result)
{
	point3f const *marker_point = &scenario->marker_entries[marker_index].position;
	long const *point_bits = (long const *)marker_point;
	long z_bits = point_bits[2];
	long y_bits = point_bits[1];
	long x_bits = point_bits[0];
	((long *)result)[0] = x_bits;
	((long *)result)[1] = y_bits;
	((long *)result)[2] = z_bits;
}

// Deletes duplicate and inactive items, creates missing ones and marks an item as away from home if it is
// carried or lies more than 0.2 units from its place. True if nothing needed fixing.
// @retail 0x2447f0
bool ctf_validate_objective_state()
{
	bool result = ctf_reconcile_objective_slots();

	for (long slot = 0; slot < k_objective_slot_count; slot++)
	{
		s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot);

		if (entry && entry->object_index != NONE && !(g_ctf_objective_table->flags[slot] & k_ctf_slot_away_from_home_flag))
		{
			if (entry->carrier_unit_index == NONE)
			{
				long marker_index = ctf_get_spawn_marker(slot);
				point3f position;
				point3f marker;

				if (marker_index == NONE)
					continue;
				object_get_world_position(entry->object_index, &position);
				ctf_get_home_position(marker_index, g_scenario, &marker);
				real delta_x = marker.x - position.x;
				real delta_y = marker.y - position.y;
				real delta_z = marker.z - position.z;
				real distance_squared = delta_z * delta_z + delta_y * delta_y + delta_x * delta_x;
				if (!(distance_squared > k_objective_home_distance * k_objective_home_distance))
					continue;
			}

			g_ctf_objective_table->flags[slot] |= k_ctf_slot_away_from_home_flag;
			ctf_globals_changed(k_ctf_update_slot_flags_mask);
			result = false;
		}
	}

	return result;
}

static inline s_statborg *ctf_player_scores()
{
	s_statborg *result = NULL;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = &((s_game_engine_globals *)g_multiplayer_match_state)->statborg;

	return result;
}

long object_get_root(long object_index);

PRIVATE __forceinline long ctf_engine_player_kills(long player_index, s_multiplayer_match_state const *globals)
{
	long kills = 0;
	if (g_game_engine_table[globals->engine_index])
	{
		s_statborg const *statborg = &((s_game_engine_globals const *)globals)->statborg;
		if (statborg)
			kills = statborg->players[player_index & 0xffff].kills;
	}
	return kills;
}

// Stores for an item the player on its team with the most kills, or of all players for a neutral item.
// @retail 0x240740
void ctf_slot_select_top_scorer(long object_index)
{
	long slot = slot_object_get(object_index)->slot;
	long best_player_index = NONE;
	long most_kills = 0x80000000;
	s_ctf_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator) != 0)
	{
		if (slot == 8 || iterator.player->team == slot)
		{
			long kills = ctf_engine_player_kills(iterator.datum_index, g_multiplayer_match_state);
			if (kills > most_kills)
			{
				best_player_index = iterator.datum_index;
				most_kills = kills;
			}
		}
	}

	if (slot >= 0 && slot < 9)
		g_ctf_objective_table->top_scorers[slot] = best_player_index;
}

/* A timed return requires the object to be registered in the clusters. */
struct s_ctf_object_placement_view
{
	dword field_0;
	dword field_4 : 8;
	dword is_in_clusters : 1;
	dword field_d : 23;
};

/* Finds the next occupied slot among four local users, or -1. Pass -1 to start at slot zero. */
PRIVATE __forceinline long players_next_occupied_local_slot(long start_slot)
{
	long result = NONE;
	if (start_slot == NONE)
		start_slot = 0;
	else
		start_slot++;
	for (long user_index = start_slot; user_index < k_hud_user_count; user_index++)
	{
		if (g_local_player_assignments->entries[user_index] != NONE)
		{
			result = user_index;
			break;
		}
	}
	return result;
}

// Updates a flag or bomb each tick, tracking its carrier, nearby players, return timer or fuse and HUD warnings.
// Nearby eligible players pause the timer except on armed bombs. A planted bomb can detonate on return.
// Falling below the kill plane also triggers a return. On a distributed client only the HUD warnings are updated.
// @retail 0x240820
void __stdcall ctf_objective_update(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);
	dword return_seconds = ctf_options()->reset_time;
	long slot_index = object->slot;
	s_event event;

	if (slot_index == NONE)
		return;
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot_index);

	// The ceiling on each countdown step is the variant's return time or five seconds, whichever is longer.
	// The same ceiling applies to a planted bomb's fuse.
	if (return_seconds <= k_ctf_minimum_countdown_ceiling_seconds)
		return_seconds = k_ctf_minimum_countdown_ceiling_seconds;

	if (ctf_options()->mode != 4 && slot_index >= 0 && slot_index < 9 && entry)
	{
		bool is_carried = entry->carrier_player_index != NONE;
		bool is_at_home = !(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag);
		bool has_player_nearby = false;
		long game_type = ctf_options()->engine_type;
		bool is_armed = game_type == _match_engine_assault &&
			(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_fully_charged_flag) != 0;
		long nearby_player_index = NONE;

		if (is_carried)
		{
			game_results_record_objective_holder(entry->carrier_player_index,
				(game_type == _match_engine_assault) + 1, entry->objective_slot);
		}
		if ((is_carried || is_at_home) && g_ctf_objective_table->seconds_left[slot_index] != NONE)
		{
			g_ctf_objective_table->seconds_left[slot_index] = NONE;
			game_engine_globals_mark_changed(k_ctf_update_timers_mask);
		}

		// Slot bit 2 remembers whether a qualifying player was nearby on the previous tick.
		if (!(ctf_options()->engine_type == _match_engine_assault && is_at_home) &&
			ctf_has_eligible_player_nearby(object_index, &nearby_player_index))
		{
			if (!(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_has_eligible_player_nearby_flag) &&
				g_ctf_objective_table->unattended_ticks[slot_index] > k_ctf_unattended_seconds * g_game_time_globals->ticks_per_second)
			{
				game_engine_event_initialize(ctf_options()->engine_type == _match_engine_assault ? 10 : 3,
					ctf_options()->engine_type == _match_engine_assault ? 0x10 : 0xc, &event);
				event.effect_team = ctf_get_objective_team((short)slot_index);
				game_engine_event_set_cause_player(nearby_player_index, &event);
				game_engine_event_send(&event);
			}
			g_ctf_objective_table->flags[slot_index] |= k_ctf_slot_has_eligible_player_nearby_flag;
			has_player_nearby = true;
			g_ctf_objective_table->unattended_ticks[slot_index] = 0;
		}
		else
		{
			if (!is_at_home && !is_carried)
				g_ctf_objective_table->unattended_ticks[slot_index]++;
			else
				g_ctf_objective_table->unattended_ticks[slot_index] = 0;
			g_ctf_objective_table->flags[slot_index] &= ~k_ctf_slot_has_eligible_player_nearby_flag;
		}
		game_engine_globals_mark_changed(k_ctf_update_slot_flags_mask);

		short seconds_left = g_ctf_objective_table->seconds_left[slot_index];
		if (seconds_left != NONE && ((ctf_options()->engine_type == _match_engine_assault && is_armed) || !has_player_nearby))
		{
			long ticks_left = g_ctf_objective_table->ticks_left_in_second[slot_index] - 1;
			s_game_time_globals *time_globals = g_game_time_globals;
			if (ticks_left < 0)
				ticks_left = 0;
			else if (ticks_left > time_globals->ticks_per_second)
				ticks_left = time_globals->ticks_per_second;
			g_ctf_objective_table->ticks_left_in_second[slot_index] = (short)ticks_left;
			if ((short)ticks_left == 0)
			{
				g_ctf_objective_table->seconds_left[slot_index] = (short)(seconds_left - 1 < 0 ? 0 :
					((dword)(seconds_left - 1) > return_seconds ? return_seconds : seconds_left - 1));
				game_engine_globals_mark_changed(k_ctf_update_timers_mask);

				if (g_ctf_objective_table->seconds_left[slot_index] == 0)
				{
					if (!is_carried && TEST_FIELD_BIT(((s_ctf_object_placement_view const *)object)->is_in_clusters))
					{
						// A planted bomb skips the automatic return announcement.
						if (!(ctf_options()->engine_type == _match_engine_assault &&
							(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_planted_flag)) &&
							(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag))
						{
							game_engine_event_initialize(ctf_options()->engine_type == _match_engine_assault ? 10 : 3, 4, &event);
							event.effect_team = ctf_get_objective_team((short)slot_index);
							game_engine_event_send(&event);
						}
						ctf_return_objective_home(object_index, false);
					}
					else
					{
						g_ctf_objective_table->ticks_left_in_second[slot_index] = time_globals->ticks_per_second;
					}
				}
				else
				{
					g_ctf_objective_table->ticks_left_in_second[slot_index] = time_globals->ticks_per_second;
				}
			}
		}

		if (item_is_below_kill_plane(object_index))
		{
			game_engine_event_initialize(ctf_options()->engine_type == _match_engine_assault ? 10 : 3, 4, &event);
			event.effect_team = ctf_get_objective_team((short)slot_index);
			game_engine_event_send(&event);
			ctf_return_objective_home(object_index, false);
		}
		ctf_slot_select_top_scorer(object_index);
	}

	/* Warn local players when their flag is carried or dropped, or a bomb is planted at their goal. */
	if (slot_index != NONE)
	{
		if (ctf_options()->engine_type != _match_engine_assault)
		{
			bool is_held = entry->carrier_player_index != NONE;
			bool is_dropped = !is_held && (g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag);
			for (long user_index = players_first_active_local_player(); user_index != NONE;
				user_index = players_next_occupied_local_slot(user_index))
			{
				long player_index = user_index == NONE ? NONE : g_local_player_assignments->entries[user_index];
				if (player_index != NONE && ctf_player_get(player_index)->team == slot_index)
				{
					if (is_held)
						new_hud_flash_warning_icon(user_index, (int)_hud_warning_flag_carried, 1, (int)_hud_warning_flag_dropped);
					if (is_dropped)
						new_hud_flash_warning_icon(user_index, (int)_hud_warning_flag_dropped, 1, (int)_hud_warning_flag_carried);
				}
			}
		}
		else if (g_ctf_objective_table->flags[slot_index] & k_ctf_slot_planted_flag)
		{
			long target_team = assault_get_bomb_target_team(object_index);
			if (target_team != NONE)
			{
				for (long target_user_index = players_first_active_local_player(); target_user_index != NONE;
					target_user_index = players_next_active_local_player(target_user_index))
				{
					long target_player_index = target_user_index == NONE ? NONE : g_local_player_assignments->entries[target_user_index];
					if (target_player_index != NONE && ctf_player_get(target_player_index)->team == target_team)
						new_hud_flash_warning_icon(target_user_index, (int)_hud_warning_bomb_planted, 1, NONE);
				}
			}
		}
	}
}

// Updates the game each tick. Puts the items in order, updates them and notes whether extra time is due. The
// round ends without a winner if the only defending team has no players left. On a client only the warnings
// on the HUD are updated.
// @retail 0x240d70
void c_game_engine_markers::update()
{
	s_ctf_engine_state *state = (s_ctf_engine_state *)g_multiplayer_match_state;
	if (g_game_engine_table[state->engine_index] && state->round_state == _match_round_active)
	{
		long const &first_mode = (long)ctf_options()->mode;
		if (first_mode == _simulation_distributed_client || state->requested_round_state == _match_round_active)
		{
			long const &mode = (long)ctf_options()->mode;
			if (mode != _simulation_distributed_client)
				ctf_validate_objective_state();
			for (long slot = 0; slot < k_objective_slot_count; slot++)
			{
				s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot);

				if (entry)
					ctf_objective_update(entry->object_index);
			}
			if (ctf_options()->mode != _simulation_distributed_client)
			{
				ctf_update_overtime_eligibility();
				/* The repeated client check matches the original's code. */
				if (ctf_options()->mode != _simulation_distributed_client && ctf_options()->team_mode == _variant_one_team_objective)
				{
					long team = g_ctf_objective_table->defending_team;

					if (team >= 0 && team < k_variant_team_limit && !game_engine_team_has_players(team))
						game_engine_win_round(NONE, false);
				}
			}
		}
	}
}

// Tells whether a player rides in the same vehicle as a teammate who carries the flag or bomb.
// @retail 0x241900
bool ctf_is_riding_with_carrier(long player_index)
{
	s_player_view *player = ctf_player_get(player_index);
	long unit_index = player->unit_index;
	bool result = false;

	if (unit_index != NONE)
	{
		long vehicle_index = object_get_root(unit_index);

		if (vehicle_index != unit_index)
		{
			s_ctf_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next_with_unit((long *)&iterator))
			{
				if (iterator.datum_index != player_index &&
					iterator.player->team == player->team &&
					player_find_unit_item_of_type(iterator.datum_index, _weapon_objective_flag_or_bomb) != NONE &&
					iterator.player->unit_index != NONE &&
					object_get_root(iterator.player->unit_index) == vehicle_index)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

#pragma inline_depth(1)

// Tries to give a player a point for capturing a flag or detonating a bomb at a goal and announces the score.
// The announcement names the flag's team (NONE for a neutral flag) or the bomb's target team even if the point
// was refused. Only an accepted point counts toward the statistic.
// @retail 0x242e00
void ctf_award_objective_point(long player_index, long team)
{
	if (game_engine_add_player_score(1, player_index))
	{
		long statistic = ctf_options()->engine_type == _match_engine_assault ? _statistic_assault_bomb_scores : _statistic_ctf_flag_scores;
		long absolute_index = player_index & 0xffff;
		long player_team = ctf_player_get(player_index)->team;
		game_results_add_statistic(absolute_index, player_team, statistic, 1);
	}

	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == _match_engine_assault ? _event_type_assault : _event_type_ctf, _objective_event_scored);
		event.cause_player_index = player_index;
		event.cause_team = event_player_get(player_index)->team;
		event.effect_team = team;
		game_engine_event_send_inline(&event);
	}
}
#pragma inline_depth(255)

// Builds the HUD marker over a flag or bomb, with its icon, in the given color.
// @retail 0x244240
bool ctf_build_objective_marker(s_marker_list *list, long object_index, point3f const *color)
{
	list->never_fades = 1;
	list->has_border = 0;
	list->label_index = (int)k_hud_marker_label_index;
	item_get_carried_position(object_index, &list->position);
	if (ctf_options()->engine_type == _match_engine_assault)
	{
		list->base_height = k_bomb_marker_base_height;
		list->maximum_lift = k_marker_default_maximum_lift;
	}
	else
	{
		list->base_height = k_flag_marker_base_height;
		list->maximum_lift = k_marker_default_maximum_lift;
	}
	list->screen_height_offset = 0.0f;
	list->ignored_object_index = object_index;
	list->primary_color = *(s_color_bits const *)color;
	list->secondary_color = *(s_color_bits const *)color;
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 0;
	ctf_marker_add_item_icon(list, object_index, color);
	return true;
}

/* These helpers inline datum_get_absolute and index_to_datum_index to match the original's code. */
static inline byte *ctf_datum_get_absolute(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;

		if (*(short *)datum != 0)
			result = datum;
	}

	return result;
}

static inline long ctf_index_to_datum_index(s_record_pool *data, long index)
{
	long result = NONE;

	if (index != NONE)
		result = (*(short *)(data->data + data->size * index) << 16) | index;

	return result;
}

/* Restores the full player index from a table slot, or returns -1 for an empty slot. */
static inline long ctf_player_index_from_absolute(long absolute_index)
{
	s_record_pool *players = g_player_records;
	byte *datum = ctf_datum_get_absolute(players, absolute_index);
	long result = NONE;

	if (datum)
		result = ctf_index_to_datum_index(players, absolute_index);

	return result;
}

// Applies the fields selected by flags on the client except the flag swap timer and converts planter slots
// to player indices. The general rules always return true.
// @retail 0x2437a0
bool c_game_engine_markers::apply_mode_update(dword flags, long state_size, long update_address)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)update_address;
	bool result = true;
	dword mask = flags & k_ctf_update_shared_settings_mask;
	s_slot_table *table;
	long i;

	if (mask)
		result = ((c_game_engine_interface *)this)->apply_shared_settings(mask, (s_engine_settings *)update_address) != 0;

	table = g_ctf_objective_table;
	if ((flags & k_ctf_update_defending_team_mask) && table->defending_team != update->defensive_team)
	{
		ctf_set_defending_team(update->defensive_team);
		table = g_ctf_objective_table;
	}

	if (flags & k_ctf_update_timers_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->seconds_left[i] = update->seconds_left[i];
	}

	if (flags & k_ctf_update_charge_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->charge_ticks[i] = update->charge_ticks[i];
	}

	if (flags & k_ctf_update_slot_flags_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->flags[i] = update->slot_flags[i];
	}

	if (flags & k_ctf_update_planters_mask)
	{
		for (i = 0; i < k_planter_triple_count; i++)
		{
			table->triples[i].first = ctf_player_index_from_absolute(update->triples[i].first);
			table->triples[i].second = ctf_player_index_from_absolute(update->triples[i].second);
			table->triples[i].third = ctf_player_index_from_absolute(update->triples[i].third);
		}
	}

	return result;
}

// Puts a bomb on a goal marker, notes the player who planted it, starts the fuse (10 seconds if the options
// have none) and announces it. The bomb then belongs to nobody.
// @retail 0x242ba0
void assault_plant_bomb(long marker_index, long object_index, long player_index)
{
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		long marker_team = ctf_goal_get_team(marker_index);

		if (ctf_options()->engine_type == _match_engine_assault)
		{
			long absolute_index = player_index & 0xffff;

			game_results_add_statistic(absolute_index, ctf_player_get(player_index)->team, _statistic_assault_bomb_plants, 1);
			game_results_add_medal(absolute_index, _medal_assault_bomb_planted, 1);
		}

		if (marker_index != NONE)
		{
			point3f goal_position;
			s_slot_table *table;
			s_slot_object *object;

			// Planting forces a drop without announcing it.
			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
			g_ctf_objective_table->is_drop_event_suppressed |= k_drop_event_suppressed_flag;
			game_engine_return_objective(&goal_position, object_index);
			table = g_ctf_objective_table;
			table->is_drop_event_suppressed &= ~k_drop_event_suppressed_flag;
			// Remember who earns the point when the fuse expires.
			table->bomb_planters[slot] = player_index;
			ctf_globals_changed(k_ctf_update_planters_mask);
			table->seconds_left[slot] = ctf_options()->bomb_fuse_time;
			if (!table->seconds_left[slot])
				table->seconds_left[slot] = k_default_bomb_fuse_seconds;
			table->ticks_left_in_second[slot] = g_game_time_globals->ticks_per_second;
			ctf_globals_changed(k_ctf_update_timers_mask);
			table->flags[slot] |= k_ctf_slot_planted_flag;
			ctf_globals_changed(k_ctf_update_slot_flags_mask);

			{
				s_event event;

				game_engine_event_initialize_inline(&event, _event_type_assault, _assault_event_bomb_planted);
				event.cause_player_index = player_index;
				event.cause_team = event_player_get(player_index)->team;
				event.effect_team = marker_team;
				game_engine_event_send_inline(&event);
			}

			// The planted bomb keeps its planter but loses its owner.
			object = slot_object_get(object_index);
			object->owner_object_index = NONE;
			object->credited_player_index = NONE;
			object->owner_team = NONE;
		}
	}
}

#include "flexible_surface_calls.h"

struct s_sort_record;
typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_surface(short group, long tag, long kind, real screen_size, t_record_fill fill,
	dword value, void (__stdcall *callback)(void *), void *context, point3f const *position);

/* Draws the ring around a goal for one pass of its material: 32 points, eight in each quadrant, at the radius
   of the goal. A base below 0 means the second goal of the base -1 - base_index. */
// @retail 0x244470
void __stdcall assault_draw_site_ring(long tag_index, long unused, long group, long stage,
	long pass, long base_index, void *context)
{
	s_marker_entry *entry;
	point3f center;
	real radius;
	if (base_index >= 0)
	{
		entry = &g_scenario->marker_entries[g_ctf_objective_table->first_goal_markers[base_index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[0][base_index].x;
	}
	else
	{
		long index = -1 - base_index;

		entry = &g_scenario->marker_entries[g_ctf_objective_table->second_goal_markers[index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[1][index].x;
	}
	point2f vertices[k_site_ring_vertex_count];
	for (long step = 0; step < k_site_ring_quadrant_steps; ++step)
	{
		real angle = (real)step * k_site_ring_angle_step;
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);
		point2f *first = &vertices[step];
		point2f *second = &vertices[step + k_site_ring_quadrant_steps];
		point2f *third = &vertices[step + k_site_ring_half_steps];
		point2f *fourth = &vertices[step + k_site_ring_three_quarter_steps];
		first->x = center.x + sine * radius;
		first->y = center.y + cosine * radius;
		second->x = center.x + cosine * radius;
		second->y = center.y - sine * radius;
		third->x = center.x - sine * radius;
		third->y = center.y - cosine * radius;
		fourth->x = center.x - cosine * radius;
		fourth->y = center.y + sine * radius;
	}
	real side_x = vertices[1].x - vertices[0].x;
	real side_y = vertices[1].y - vertices[0].y;
	hill_ring_draw(tag_index, group, stage, pass, context, vertices, k_site_ring_vertex_count, &center,
		radius, (real)sqrt(side_x * side_x + side_y * side_y) * k_site_ring_vertex_count_real, g_color_rgb_white, k_site_ring_height);
}

// Draws the transparent layers of a bomb site ring when its turn in the render queue comes.
// @retail 0x244610
void __stdcall assault_on_site_ring_draw(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, assault_draw_site_ring);
}

// Puts the ring of a bomb site at a position into the render queue. base_index is as in
// assault_draw_site_ring.
// @retail 0x244630
void assault_queue_site_ring(long base_index, point3f const *position)
{
	s_multiplayer_globals *multiplayer_globals = (s_multiplayer_globals *)g_tag_instances[g_globals_tag->index & 0xffff].data;
	s_multiplayer_globals_data *globals_block = multiplayer_globals->data;
	s_map_item_constants *constants = globals_block->constants;
	render_queue_add_surface(0, constants->ring_material_index, NONE, k_site_ring_screen_size,
		(t_record_fill)render_queue_fill_surface_record, (dword)assault_draw_site_ring, assault_on_site_ring_draw, (void *)base_index, position);
}

/* Copies the position of a marker, in this order to match the original's code. */
PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result)
{
	point3f const *marker_point = &entries[marker_index].position;
	long y_bits = ((long const *)marker_point)[1];
	((long *)result)[0] = ((long const *)marker_point)[0];
	((long *)result)[1] = y_bits;
	((long *)result)[2] = ((long const *)marker_point)[2];
}

// Draws the rings around the goals of the other teams in Assault, for a player whose team has a bomb or when
// the bomb is neutral.
// @retail 0x2417a0
void c_game_engine_markers::draw_objective_markers(long player_index)
{
	point3f position;
	if (ctf_options()->engine_type == _match_engine_assault)
	{
		s_player_view *player = ctf_player_get(player_index);
		if (ctf_options()->team_mode != _variant_neutral_objective)
		{
			if ((byte)player->team == k_no_team_byte)
				return;
			s_game_engine_object_entry *entry = game_engine_find_objective_entry(player->team);
			if (!entry || entry->object_index == NONE)
				return;
		}
		for (long base_index = 0; base_index < s_game_engine_globals::k_team_designator_count; ++base_index)
		{
			short base_team = ((s_game_engine_globals *)g_multiplayer_match_state)->team_designators[base_index];
			if (base_team != NONE && base_team != player->team && game_engine_team_has_players(base_team))
			{
				short marker_index = g_ctf_objective_table->first_goal_markers[base_index];
				if (marker_index != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, marker_index, &position);
					assault_queue_site_ring(base_index, &position);
				}
				marker_index = g_ctf_objective_table->second_goal_markers[base_index];
				if (marker_index != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, marker_index, &position);
					assault_queue_site_ring(-1 - base_index, &position);
				}
			}
		}
	}
}

PRIVATE inline bool ctf_team_is_enemy(short team, short other_team)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	return engine && engine->teams_are_hostile(team, other_team);
}

// Draws the local player's HUD markers for goals, flags or bombs and teammates.
// Carriers and teammates in their vehicle see scoring goals. Friendly carriers show the item on their marker.
// Other teams' flags and the local team's bomb otherwise get markers regardless of the objective marker mode.
// @retail 0x2419c0
void c_game_engine_markers::draw_player_hud(long local_player_index)
{
	s_marker_list marker_list;
	s_marker_list item_marker_list;
	long player_index = player_get_index(local_player_index);
	s_player_view *own_player = ctf_player_get(player_index);
	bool shows_own_goals = false;
	bool shows_enemy_goals = false;
	bool shows_defending_goal = false;
	// Flag carriers head home and bomb carriers seek enemy goals.
	if (ctf_options()->engine_type == _match_engine_assault)
	{
		if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE ||
			ctf_is_riding_with_carrier(player_index))
		{
			if (ctf_options()->team_mode == _variant_one_team_objective)
				shows_defending_goal = true;
			else
				shows_enemy_goals = true;
		}
	}
	else if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE ||
		ctf_is_riding_with_carrier(player_index))
		shows_own_goals = true;

	// An uncarried neutral item is visible even at home unless objective markers are disabled.
	if (ctf_options()->team_mode == _variant_neutral_objective)
	{
		s_game_engine_object_entry *neutral_entry = game_engine_find_objective_entry(_objective_slot_neutral);
		if (neutral_entry)
		{
			bool neutral_is_at_home = !(bool)g_ctf_objective_table->flag_bits[_objective_slot_neutral].is_away_from_home;
			bool neutral_is_carried = neutral_entry->carrier_player_index != NONE;
			bool neutral_is_dropped = !neutral_is_at_home && !neutral_is_carried;
			bool neutral_carrier_is_friend = false;
			bool neutral_is_armed = false;
			s_color_bits neutral_color = *(s_color_bits *)g_color_rgb_gray;
			if (neutral_is_carried && ctf_player_get(neutral_entry->carrier_player_index)->team == own_player->team)
				neutral_carrier_is_friend = true;
			if (ctf_options()->engine_type == _match_engine_assault && g_ctf_objective_table->flag_bits[_objective_slot_neutral].is_fully_charged)
				neutral_is_armed = true;
			bool shows_neutral = false;
			if (!neutral_is_carried || !neutral_carrier_is_friend)
			{
				if (ctf_options()->engine_type == _match_engine_assault)
				{
					if (neutral_is_at_home || neutral_is_dropped)
						shows_neutral = g_current_game->objective_marker_mode != _objective_marker_none;
					else if (neutral_is_carried && !neutral_carrier_is_friend)
					{
						switch (g_current_game->objective_marker_mode)
						{
						case _assault_marker_always:
							shows_neutral = true;
							break;
						case _assault_marker_armed:
							shows_neutral = neutral_is_armed;
							break;
						}
					}
				}
				else if (neutral_is_at_home || neutral_is_dropped)
					shows_neutral = g_current_game->objective_marker_mode != _objective_marker_none;
				else if (neutral_is_carried && !neutral_carrier_is_friend)
				{
					switch (g_current_game->objective_marker_mode)
					{
					case _ctf_marker_always:
						shows_neutral = true;
						break;
					case _ctf_marker_away_from_home:
						shows_neutral = true;
						break;
					}
				}
			}
			// The neutral marker stays gray even on an enemy carrier.
			if (shows_neutral)
			{
				neutral_entry = game_engine_find_objective_entry(_objective_slot_neutral);
				if (neutral_entry && (neutral_entry->carrier_player_index == NONE ||
					ctf_player_get(neutral_entry->carrier_player_index)->team != own_player->team))
				{
					if (ctf_build_objective_marker(&marker_list, neutral_entry->object_index, (point3f *)&neutral_color))
						hud_marker_draw_list(&marker_list);
				}
			}
		}
	}

	/* Draw scoring goals and team objective markers for each active team. */
	for (long team_index = 0; team_index < k_variant_team_limit; ++team_index)
	{
		if (ctf_team_is_active(team_index))
		{
			s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)team_index);
			if ((team_index == own_player->team && shows_own_goals) ||
				(team_index != own_player->team && shows_enemy_goals) ||
				(team_index == g_ctf_objective_table->defending_team && shows_defending_goal))
			{
				long base_index = game_engine_find_team_designator(team_index);
				if (base_index != NONE)
				{
					for (long goal_index = 0; goal_index < k_base_goal_count; ++goal_index)
					{
						long marker_index = goal_index == 0 ?
							g_ctf_objective_table->first_goal_markers[base_index] :
							g_ctf_objective_table->second_goal_markers[base_index];
						if (marker_index != NONE)
						{
							point3f goal_position;
							ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
							if (ctf_build_goal_marker(&marker_list, &goal_position))
								hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
			// Friendly carriers get an icon on their own marker instead.
			if (entry)
			{
				bool is_at_home = !(bool)g_ctf_objective_table->flag_bits[team_index].is_away_from_home;
				bool is_carried = entry->carrier_player_index != NONE;
				bool is_dropped = !is_at_home && !is_carried;
				bool carrier_is_friend = false;
				bool is_armed = false;
				color3f team_color = team_get_color((short)team_index);
				s_color_bits team_color_bits = *(s_color_bits *)&team_color;
				if (is_carried && ctf_player_get(entry->carrier_player_index)->team == own_player->team)
					carrier_is_friend = true;
				if (ctf_options()->engine_type == _match_engine_assault && g_ctf_objective_table->flag_bits[team_index].is_fully_charged)
					is_armed = true;
				bool shows_item = false;
				if (!is_carried || !carrier_is_friend)
				{
					// Friendly bombs and enemy flags ignore the marker setting.
					if (ctf_options()->engine_type == _match_engine_assault)
					{
						if (team_index == own_player->team)
							shows_item = true;
						else
						{
							switch (g_current_game->objective_marker_mode)
							{
							case _assault_marker_always:
								shows_item = true;
								break;
							case _assault_marker_dropped:
								shows_item = is_dropped;
								break;
							case _assault_marker_armed:
								shows_item = is_armed;
								break;
							}
						}
					}
					else if (team_index != own_player->team)
						shows_item = true;
					else
					{
						switch (g_current_game->objective_marker_mode)
						{
						case _ctf_marker_dropped_only:
							if (is_dropped)
								shows_item = true;
							break;
						case _ctf_marker_always:
							shows_item = true;
							break;
						case _ctf_marker_away_from_home:
							shows_item = !is_at_home;
							break;
						}
					}
				}
				if (shows_item)
				{
					if (ctf_build_objective_marker(&item_marker_list, entry->object_index, (point3f *)&team_color_bits))
						hud_marker_draw_list(&item_marker_list);
				}
			}
		}
	}

	/* Draw teammate markers and attach an icon for any flag or bomb they carry. */
	if (player_index != NONE)
	{
		s_player_view *player = ctf_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_ctf_player_iterator iterator;
			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.datum_index != player_index)
				{
					if (!ctf_team_is_enemy(iterator.player->team, player->team))
					{
						if (player_marker_build(iterator.datum_index, &marker_list))
						{
							long carried_item_index = player_find_unit_item_of_type(
								iterator.datum_index, _weapon_objective_flag_or_bomb);
							if (carried_item_index != NONE)
							{
								long item_slot = slot_object_get(carried_item_index)->slot;
								if (item_slot != NONE)
								{
									s_color_bits item_color_bits;
									if (item_slot == _objective_slot_neutral)
										item_color_bits = *(s_color_bits *)g_color_rgb_gray;
									else
									{
										color3f item_color = team_get_color((short)item_slot);
										item_color_bits = *(s_color_bits *)&item_color;
									}
									ctf_marker_add_item_icon(&marker_list, carried_item_index, (point3f *)&item_color_bits);
								}
							}
							hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
		}
	}
}
