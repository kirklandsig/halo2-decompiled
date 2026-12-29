// @flags /O2 /arch:SSE /Gr
/* Capture the Flag and Assault share rules for carrying, dropping and returning flags and bombs.
   One engine class, c_ctf_assault_engine (ctf_assault_engine.h), holds the rules of both modes.
   It checks spawn zones, awards bonuses and medals, tracks scores and decides overtime.
   A team designator identifies a base on the map. Each team has an objective slot, with one extra for a neutral item.
   Start at c_ctf_assault_engine::update, which runs the rules each tick. ctf_objective_update handles one item.
   ctf_carrier_scoring.cpp updates each carrier: it arms a bomb, captures a flag or plants a bomb at a goal.
   ctf_touch_return.cpp handles touches away from home,
   including returns that detonate planted bombs.
   In distributed games the host decides outcomes and sends updates to clients, which display markers and warnings.
   draw_player_hud chooses icons for the heads-up display (HUD). draw_objective_markers queues rings
   around bomb sites in the world. */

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
#include "physlib_object_base.h"
#include "ctf_assault_engine.h"
#include "hud_marker.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

#include "view_context_storage.h"

#include "ctf_assault.h"
#include "simulation_entity_create.h"
#include "game_time.h"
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
#include "item_abandonment_tests.h"
#include "player_spawn_influences.h"
#include "player_lifecycle.h"
#include "new_hud_warning_pulses.h"
#include "multiplayer_starting_weapons.h"
#include "hill_ring_drawing.h"
#include "material_surface_passes.h"
#include "render_queue_sources.h"
#include "player_hud_markers.h"
#include "local_player_lookup.h"
#include "player_datum.h"
#include "player_queries.h"
#include "game_loop.h"
#include "hud_status.h"
#include "game_variant_validation.h"
#include "effects.h"
#include "weapon_definition.h"

enum
{
	k_marker_search_capacity = 8,
	k_ctf_spawn_or_goal_marker_number = 0,
	k_ctf_first_goal_bounds_marker_number = 1,
	k_bomb_effect_marker_count = 5,
	k_objective_first_tint = 0,
	k_objective_warning_flashes = 1,
	k_site_ring_vertex_count = 32,
	k_marker_default_fuse_seconds = 5,
	k_default_bomb_fuse_seconds = 10,
	k_first_alternate_style_model = 1,
	k_second_alternate_style_model = 3,
	_bomb_effect_detonation = 0,
	_bomb_effect_return = 1,
	_marker_icon_goal = 0,
	_scenario_marker_ctf_spawn = 0,
	_scenario_marker_assault_spawn = 2
};

/* The results recorder ignores statistics and medals while disabled or locked. */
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

#define k_ctf_initial_most_kills 0x80000000 /* Minimum signed 32-bit value, below every recorded kill count. */
#define k_status_message_flag_carrier 0xb
#define k_status_message_assault_offset 8
#define k_marker_icon_flag 1 /* the icon of a flag. The next one is the icon of a bomb. */
#define k_scenario_marker_ctf_goal 1
#define k_scenario_marker_assault_stride 2
#define k_site_ring_quadrant_steps 8
#define k_site_ring_half_steps 16
#define k_site_ring_three_quarter_steps 24

#define k_drop_event_suppressed_flag 1

/* _variant_objective_overtime_bit and _variant_retained_charge_bit in s_ctf_options::engine_flags */
#define k_ctf_option_overtime_flag 2
#define k_assault_option_retain_charge_flag 0x20
#define k_scenario_override_first_team_flag 8

/* s_marker_entry::flags, the team modes in which a marker of the map is used */
#define k_scenario_marker_multi_team_flag 1
#define k_scenario_marker_one_defender_flag 2
#define k_scenario_marker_neutral_flag 4

/* Spawn zones test whether the team's item is home or away. A missing item passes. */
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
#define k_site_ring_angle_step 0.19634955f
#define k_site_ring_vertex_count_real 32.f
#define k_site_ring_height 0.4f
#define k_site_ring_screen_size 640.f

/* The state of each flag or bomb in the match and the map markers of each base. set_up_for_map sets it.
   game_engine_find_team_designator maps teams to bases. Each base has room for a spawn marker
   and two goals. The item timers and bomb planters are indexed by team or neutral slot. */
s_ctf_assault_state *g_ctf_objective_table;

/* Each goal marker color stores alpha, red, green and blue in that order.
   The HUD copies the three RGB components together as s_color_bits, leaving alpha separate. */
color4f g_hud_marker_style_colors[k_hud_marker_style_limit] =
{
	{ 1.0f, 0.45882353f, 0.7294118f, 1.0f },
	{ 1.0f, 0.80784315f, 0.56078434f, 0.87058824f },
};

/* Units and weapons share the fields through owner_object_index. Only weapons use slot here.
   player_index, parent_seat_index and equipped_slot_index belong to units. */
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
	short parent_seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char equipped_slot_index;
};

struct s_slot_object_header
{
	byte unknown00[8];
	s_slot_object *object;
};

/* The settings of the flag and bomb rules, as a second view of s_current_game (globals.h).
   ctf_options() and g_current_game give the same record, and the functions below use both.
   This view reads ball_carrier_speed and ball_marker_mode in s_current_game as one carrier_speed.
   engine_flags has the bits of e_variant_engine_bit. reset_time gives the return time of a dropped item
   in seconds. The drop uses its low 16 bits. The countdown uses the full unsigned value.
   team_mode is 0 when each team has an item, 1 when only one team defends and 2 for one neutral item.
   Bomb arming and fuse times are in seconds. */
struct s_ctf_options
{
	byte unknown00[0xc];
	char simulation_mode;
	byte unknown0d[0x180 - 0xd];
	long engine_index; /* e_match_engine */
	byte unknown184[0x22c - 0x184];
	union
	{
		dword flags;
		struct
		{
			dword other_rules : 6;
			dword carrier_resists_damage : 1;
			dword carrier_has_camouflage : 1;
			dword unknown : 24;
		} bits;
	} engine_flags;
	union
	{
		dword reset_time; /* The countdown compares the full setting as unsigned. */
		short reset_time_low; /* On drop only the low half goes into seconds_left. */
	};
	long carrier_speed;
	long carrier_damage_mode;
	long objective_marker_mode; /* e_objective_marker_mode */
	long team_mode;
	short bomb_arming_time;
	short bomb_fuse_time;
	byte unknown248[0x1128 - 0x248];
	bool finish_countdown_started;
};
CHECK_OFFSET(s_ctf_options, reset_time, 0x230);
CHECK_OFFSET(s_ctf_options, objective_marker_mode, 0x23c);

/* Returns the flag and bomb settings in the current game. */
static inline s_ctf_options *ctf_options()
{
	return (s_ctf_options *)g_current_game;
}

/* Returns the object at a live index. The lookup uses only the low 16 bits, so a stale index
   can select a different object. The object's type determines which s_slot_object fields apply. */
static inline s_slot_object *slot_object_get(long object_index)
{
	return ((s_slot_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
}

/* Returns the player at the slot in the low half of the index, without checking which player occupies it. */
static inline s_player_datum *ctf_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & k_record_pool_index_mask) * sizeof(s_player_datum));
}

/* Marks the fields in mask, so that the distributed host compares them and sends those that changed.
   Does nothing without a game engine or without a simulation entity for the match state.
   game_engine_globals_mark_changed does the same, and functions below use both. */
static inline void ctf_globals_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
}

bool object_change_color_store(long object_index, long tint_index, point3f const *color);

/* The one engine object of both modes. Its objective events use e_ctf_assault_event_subtype. */
c_ctf_assault_engine g_ctf_assault_engine;
/* Startup copies this pointer into g_game_engine_table. */
c_game_engine *g_game_engine_ctf_assault = &g_ctf_assault_engine;

// Tells whether a base can be used on this map: it needs a place for an item or a goal.
// @retail 0x2420a0
bool c_ctf_assault_engine::can_use_base(long base_index)
{
	long none = NONE;

	if (g_ctf_objective_table->spawn_markers[base_index] == none && g_ctf_objective_table->first_goal_markers[base_index] == none)
		return false;
	return true;
}

// Returns the carrier message if the player has a team and carries a flag or bomb, or NONE otherwise.
// Always sets the output byte so the shared rules can replace the message.
// @retail 0x2420d0
long c_ctf_assault_engine::get_player_status_message(long player_index, byte *allow_shared_message)
{
	s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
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
// A bomb without a slot gives 0. A zero arming time counts as one second in this calculation.
// @retail 0x242140
real assault_bomb_charge_fraction(long object_index)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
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

// Copies the requested fields into the update and leaves their changed bits in *flags.
// The flag swap timer is a field of the update that no rule uses. It stays unchanged here
// and its request bit (k_ctf_update_swap_timer_mask) drops out of *flags.
// update_address points to a full s_ctf_globals_update regardless of state_size.
// @retail 0x243400
void c_ctf_assault_engine::build_mode_update(dword *flags, long state_size, long update_address)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)update_address;
	dword changed = 0;
	dword mask = *flags & (int)k_match_update_mask;
	s_ctf_assault_state *table;
	long i;

	/* The engine interface treats the start of each mode's update as s_match_state_update. */
	if (mask)
		((c_game_engine_interface *)this)->build_shared_update(mask, &changed, (s_match_state_update *)update_address);

	/* Defending team. */
	table = g_ctf_objective_table;
	if (*flags & k_ctf_update_defending_team_mask)
	{
		long defending_team = table->defending_team;

		if (update->defending_team != defending_team)
		{
			update->defending_team = defending_team;
			changed |= k_ctf_update_defending_team_mask;
		}
	}

	/* Return and fuse timers for each slot. */
	if ((*flags >> _ctf_reset_timers_bit) & 1)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			short timer_seconds = table->seconds_left[i];

			if (update->seconds_left[i] != timer_seconds)
			{
				update->seconds_left[i] = timer_seconds;
				changed |= k_ctf_update_reset_timers_mask;
			}
		}
	}

	/* Bomb charge ticks for each slot. */
	if (*flags & k_ctf_update_arming_timers_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			short charge_ticks = table->charge_ticks[i];

			if (update->charge_ticks[i] != charge_ticks)
			{
				update->charge_ticks[i] = charge_ticks;
				changed |= k_ctf_update_arming_timers_mask;
			}
		}
	}

	/* Objective state flags for each slot. */
	if (*flags & k_ctf_update_weapon_flags_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
		{
			byte slot_flags = table->flags[i];

			if (update->slot_flags[i] != slot_flags)
			{
				update->slot_flags[i] = slot_flags;
				changed |= k_ctf_update_weapon_flags_mask;
			}
		}
	}

	/* Bomb planter player slots, packed three per triple. */
	if (*flags & k_ctf_update_bomb_planters_mask)
	{
		i = 0;
		do
		{
			long first_planter = table->triples[i].first == NONE ? NONE : table->triples[i].first & k_record_pool_index_mask;

			if (update->triples[i].first != first_planter)
			{
				update->triples[i].first = first_planter;
				changed |= k_ctf_update_bomb_planters_mask;
			}
			long second_planter = table->triples[i].second == NONE ? NONE : table->triples[i].second & k_record_pool_index_mask;
			if (update->triples[i].second != second_planter)
			{
				update->triples[i].second = second_planter;
				changed |= k_ctf_update_bomb_planters_mask;
			}
			long third_planter = table->triples[i].third == NONE ? NONE : table->triples[i].third & k_record_pool_index_mask;
			if (update->triples[i].third != third_planter)
			{
				update->triples[i].third = third_planter;
				changed |= k_ctf_update_bomb_planters_mask;
			}
			i++;
		}
		while (i < k_planter_triple_count);
	}

	*flags = changed;
}

/* True when a marker with these flags is used in the current team mode: an item for each team, a single
   defending team or a neutral item. */
#define MARKER_APPLIES(flags, options) \
	(((flags) & k_scenario_marker_multi_team_flag) && (options)->team_mode != _variant_one_team_objective && (options)->team_mode != _variant_neutral_objective || \
	 ((flags) & k_scenario_marker_one_defender_flag) && (options)->team_mode == _variant_one_team_objective || \
	 ((flags) & k_scenario_marker_neutral_flag) && (options)->team_mode == _variant_neutral_objective)

// Returns the first spawn or goal marker that applies to the current team mode, or NONE.
// The search takes up to eight markers numbered 0 at the requested base before filtering by team mode.
// A team designator of NONE accepts any base.
// Optionally stores a second match. Without one, the output stays unchanged.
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

	long count = marker_find_matching(0, 0.0f, (short)marker_type, (short)team_designator,
		k_ctf_spawn_or_goal_marker_number, k_marker_search_capacity, marker_indices, 0.0f);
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

// Copies a marker's position into result. The forward declaration lets the compiler inline the lookup here.
PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result);

// Computes the arming cylinder for each goal present at this base from the map's markers around the goal.
// Those numbered 1 belong to the first goal, those numbered 2 to the second. The radius reaches
// the farthest marker and is at least 0.5 units. The cylinder reaches the lowest and the highest marker
// and extends an extra 0.1 units down and 0.9 units up.
// Captures and plants use a separate distance test of less than one unit from the goal.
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
				(short)(goal_index + (long)k_ctf_first_goal_bounds_marker_number), k_marker_search_capacity,
				marker_indices, 0.0f);
			point3f goal_position;
			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
			long j;

			// A lone marker still gives the goal a minimum radius.
			if (goal_index == 0)
			{
				g_ctf_objective_table->bounds[0][base_index].radius = k_goal_minimum_radius;
				g_ctf_objective_table->bounds[0][base_index].below = 0.0f;
				g_ctf_objective_table->bounds[0][base_index].above = 0.0f;
			}
			else
			{
				g_ctf_objective_table->bounds[1][base_index].radius = k_goal_minimum_radius;
				g_ctf_objective_table->bounds[1][base_index].below = 0.0f;
				g_ctf_objective_table->bounds[1][base_index].above = 0.0f;
			}

			// Only matching markers among the first eight set the bounds. The farthest can lie
			// on the cylinder wall, which assault_is_in_arming_zone excludes.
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
						g_ctf_objective_table->bounds[0][base_index].radius =
							distance > g_ctf_objective_table->bounds[0][base_index].radius ?
							distance : g_ctf_objective_table->bounds[0][base_index].radius;
						g_ctf_objective_table->bounds[0][base_index].below =
							g_ctf_objective_table->bounds[0][base_index].below > goal_position.z - other_point.z ?
							g_ctf_objective_table->bounds[0][base_index].below : goal_position.z - other_point.z;
						g_ctf_objective_table->bounds[0][base_index].above =
							g_ctf_objective_table->bounds[0][base_index].above > other_point.z - goal_position.z ?
							g_ctf_objective_table->bounds[0][base_index].above : other_point.z - goal_position.z;
					}
					else
					{
						g_ctf_objective_table->bounds[1][base_index].radius =
							distance > g_ctf_objective_table->bounds[1][base_index].radius ?
							distance : g_ctf_objective_table->bounds[1][base_index].radius;
						g_ctf_objective_table->bounds[1][base_index].below =
							g_ctf_objective_table->bounds[1][base_index].below > goal_position.z - other_point.z ?
							g_ctf_objective_table->bounds[1][base_index].below : goal_position.z - other_point.z;
						g_ctf_objective_table->bounds[1][base_index].above =
							g_ctf_objective_table->bounds[1][base_index].above > other_point.z - goal_position.z ?
							g_ctf_objective_table->bounds[1][base_index].above : other_point.z - goal_position.z;
					}
				}
			}

			// Leave more room above the markers than below.
			if (goal_index == 0)
			{
				g_ctf_objective_table->bounds[0][base_index].below += k_goal_lower_margin;
				g_ctf_objective_table->bounds[0][base_index].above += k_goal_upper_margin;
			}
			else
			{
				g_ctf_objective_table->bounds[1][base_index].below += k_goal_lower_margin;
				g_ctf_objective_table->bounds[1][base_index].above += k_goal_upper_margin;
			}
		}
	}
}

/* Returns a pointer to the goal marker's RGB color for this view. Player models 1 and 3 use
   the alternate color. Nothing calls it. ctf_get_marker_color below makes the same choice. */
PRIVATE color3f *marker_color()
{
	color4f *color = &g_hud_marker_style_colors[_hud_marker_style_default];

	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];

		if (player_index != NONE)
		{
			s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));

			if (player->settings.representation_byte == k_first_alternate_style_model ||
				player->settings.representation_byte == k_second_alternate_style_model)
				color = &g_hud_marker_style_colors[_hud_marker_style_alternate];
		}
	}

	return &color->rgb;
}

/* Returns a pointer to the same RGB color as marker_color. Written out here and forced inline
   to match the original's code. */
PRIVATE __forceinline color3f *ctf_get_marker_color()
{
	color3f *color = &g_hud_marker_style_colors[_hud_marker_style_default].rgb;
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
			if (player->settings.representation_byte == k_first_alternate_style_model ||
				player->settings.representation_byte == k_second_alternate_style_model)
				color = &g_hud_marker_style_colors[_hud_marker_style_alternate].rgb;
		}
	}
	return color;
}

// Builds the HUD marker over a goal and always returns true.
// The marker has one fully filled icon in the viewing player's marker color.
// @retail 0x243ed0
bool ctf_build_goal_marker(s_hud_marker *hud_marker, point3f const *position)
{
	hud_marker->never_fades = 1;
	hud_marker->has_border = 0;
	hud_marker->label_index = (int)k_hud_marker_label_index;
	hud_marker->position = *position;
	hud_marker->base_height = 0.0f;
	hud_marker->maximum_lift = k_marker_default_maximum_lift;
	hud_marker->screen_height_offset = 0.0f;
	hud_marker->ignored_object_index = NONE;
	hud_marker->primary_color.rgb = *ctf_get_marker_color();
	hud_marker->secondary_color.rgb = *ctf_get_marker_color();
	hud_marker->alpha = 1.0f;
	hud_marker->fill_fraction = 1.0f;
	hud_marker->icon_count = 1;
	hud_marker->icons[0].primary_color.rgb = *ctf_get_marker_color();
	hud_marker->icons[0].secondary_color.rgb = *ctf_get_marker_color();
	hud_marker->icons[0].kind = _marker_icon_goal;
	hud_marker->icons[0].timer_fraction = 1.0f;
	hud_marker->icons[0].player_index = NONE;
	return true;
}

// Tries to add a flag or bomb icon in the given color and always returns true.
// The marker stays unchanged if it already has two icons or if the item has no slot.
// The icon timer is zero when idle. Otherwise it divides seconds left by the return time
// (one second for a zero setting) or, for a planted Assault bomb, by the fuse time.
// A zero fuse gives the bomb 10 seconds but the icon 5, so the timer starts at 2.
// The marker's fill_fraction stays unchanged.
// @retail 0x2440a0
bool ctf_marker_add_item_icon(s_hud_marker *hud_marker, long object_index, s_color_bits const *color)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;

	if (hud_marker->icon_count < k_hud_marker_icon_capacity && object->slot != NONE)
	{
		s_current_game *options = g_current_game;
		long return_seconds = options->reset_time == 0 ? 1 : options->reset_time;
		long fuse_seconds = options->bomb_fuse_time == 0 ? k_marker_default_fuse_seconds : options->bomb_fuse_time;
		long remaining_seconds = NONE;

		hud_marker->icons[hud_marker->icon_count].primary_color = *color;
		hud_marker->icons[hud_marker->icon_count].secondary_color = *color;
		hud_marker->icons[hud_marker->icon_count].kind = (options->engine_index == _match_engine_assault) + k_marker_icon_flag;
		hud_marker->icons[hud_marker->icon_count].player_index = NONE;

		short slot = object->slot;
		if (slot >= 0 && slot < k_objective_slot_count)
			remaining_seconds = g_ctf_objective_table->seconds_left[slot];

		if (options->engine_index == _match_engine_assault && (g_ctf_objective_table->flags[slot] & k_ctf_slot_planted_flag))
			hud_marker->icons[hud_marker->icon_count].timer_fraction =
				remaining_seconds == NONE ? 0.0f : (real)remaining_seconds / (real)fuse_seconds;
		else
			hud_marker->icons[hud_marker->icon_count].timer_fraction =
				remaining_seconds == NONE ? 0.0f : (real)remaining_seconds / (real)return_seconds;

		hud_marker->never_fades = 1;
		hud_marker->icon_count++;
	}

	return true;
}

/* Returns the squared distance to a goal for a carrier or a planted bomb. */
static inline real distance_sq3f(point3f const *a, point3f const *b)
{
	vector3f v;

	vector3d_from_points3d(a, b, &v);
	return length_sq3f(&v);
}

/* Returns true if a game engine is registered for the match and teams are enabled.
   These copies of game_engine_is_team_game and game_engine_team_has_players match the original's code. */
static inline bool ctf_game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->variant_flags.teams_enabled;

	return result;
}

// Returns true for a team with players still in the match when the engine has teams enabled.
static inline bool ctf_team_is_active(long team)
{
	bool result = false;

	if (ctf_game_has_teams() && team >= 0 && team < k_variant_team_limit)
		result = (g_multiplayer_match_state->playing_teams & (1 << team)) != 0;

	return result;
}

/* Returns the address of the marker position in the loaded scenario. */
static inline point3f *marker_position(long marker_index)
{
	s_marker_entry *entry = &g_scenario->marker_entries[marker_index];
	return &entry->position;
}

long ctf_get_spawn_marker(long slot);
long ctf_create_objective(point3f const *spawn_position);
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

// Returns the game type of the engine, Capture the Flag or Assault.
// @retail 0x240140
long c_ctf_assault_engine::get_type()
{
	return ctf_options()->engine_index == _match_engine_assault ? _match_engine_assault : _match_engine_capture_the_flag;
}

// Initializes the map's objective table and always returns true.
// Finds each base's spawn and goals. The neutral slot takes the first eligible spawn at any base.
// Clears the timers, top scorers and bomb planters.
// @retail 0x240160
bool c_ctf_assault_engine::set_up_for_map()
{
	// Both game types use the start of the mode-specific storage for the objective table.
	s_ctf_assault_state *table = (s_ctf_assault_state *)&g_multiplayer_match_state->game_type_state;
	long i;

	memset(table, 0, sizeof(s_ctf_assault_state));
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

// Tries to create the starting items except on a distributed client.
// For a sole defender, first picks the first team with players among teams 0 through 6, or NONE.
// @retail 0x240290
void c_ctf_assault_engine::on_game_started()
{
	if (ctf_options()->simulation_mode != _simulation_distributed_client)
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

// Welcomes a player who has a team. In single-defender games it names the defender, even if NONE.
// Distributed clients do nothing.
// @retail 0x240300
void c_ctf_assault_engine::on_player_ready(long player_index)
{
	s_player_datum *player = ctf_player_get(player_index);

	// The volatile read keeps the original load of the team byte.
	if (ctf_options()->simulation_mode != _simulation_distributed_client && *(volatile char const *)&player->team != NONE)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, _objective_event_player_ready);
		event.recipient_player_index = player_index;
		game_engine_event_send_inline(&event);

		if (ctf_options()->team_mode == _variant_one_team_objective)
			ctf_announce_defending_team(player_index);
	}
}

// Returns the speed factor of a player. The options give a carrier 0.75, 1 or 1.25.
// @retail 0x240e30
real c_ctf_assault_engine::get_player_speed_multiplier(long player_index)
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

// Returns the last top scorer chosen for the weapon's slot, or NONE if unavailable.
// A replacement item inherits the selection until the next update.
// @retail 0x240e80
long c_ctf_assault_engine::get_objective_top_scorer(long object_index)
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

// Requests a carrier kill statistic for the credited killer and the killer's team, if any, and a medal for the killer.
// @retail 0x240ee0
void c_ctf_assault_engine::on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award)
{
	if (killer != NONE && victim != NONE && !kill_uncredited &&
		player_find_unit_item_of_type(victim, _weapon_objective_flag_or_bomb) != NONE)
	{
		long absolute_index = killer & k_record_pool_index_mask;
		s_player_datum const *killer_player = ctf_player_get(killer);

		if (ctf_options()->engine_index == _match_engine_assault)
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
long c_ctf_assault_engine::get_kill_event(long killer, long victim, bool kill_uncredited)
{
	long result = NONE;

	if (killer != result && victim != result && !kill_uncredited &&
		player_find_unit_item_of_type(victim, _weapon_objective_flag_or_bomb) != result)
		result = ctf_options()->engine_index == _match_engine_assault ? _match_event_bomb_carrier_killed : _match_event_flag_carrier_killed;

	return result;
}

// Tries to give a newly registered flag or bomb its slot's color.
// @retail 0x240fe0
void c_ctf_assault_engine::on_objective_registered(long object_index)
{
	ctf_apply_team_color(object_index);
}

// Marks a flag or bomb with a slot as away from home, clears its planted flag and stops its timer.
// Announces the pickup if the unit has a player. Only a pickup at home requests grab credit
// and, for a flag, a medal. Distributed clients do nothing.
// @retail 0x240ff0
void c_ctf_assault_engine::on_objective_picked_up(long object_index, long unit_index)
{
	if (ctf_options()->simulation_mode != _simulation_distributed_client)
	{
		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb)
		{
			s_record_pool *objects = g_object_headers;
			s_slot_object *unit = ((s_slot_object_header *)objects->data)[unit_index & k_object_pool_index_mask].object;
			long slot = ((s_slot_object_header *)objects->data)[object_index & k_object_pool_index_mask].object->slot;

			if (slot != NONE)
			{
				long player_index = unit->player_index;

				if (player_index != NONE)
				{
					long absolute_index = player_index & k_record_pool_index_mask;
					s_player_datum *player = ctf_player_get(player_index);

					// Taking a dropped item earns no grab credit.
					if (!g_ctf_objective_table->flag_bits[slot].is_away_from_home)
					{
						if (ctf_options()->engine_index != _match_engine_assault)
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
				game_engine_globals_mark_changed(k_ctf_update_weapon_flags_mask);

				if (slot >= 0 && slot < k_objective_slot_count)
				{
					g_ctf_objective_table->seconds_left[slot] = NONE;
					g_ctf_objective_table->ticks_left_in_second[slot] = 0;
					game_engine_globals_mark_changed(k_ctf_update_reset_timers_mask);
				}

				// A neutral pickup names the carrier's team and gives NONE for the item's team.
				player_index = unit->player_index;
				if (player_index != NONE && slot >= 0 && slot < k_objective_slot_count)
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, _objective_event_picked_up, &event));
					event.effect_team = (short)((short)slot == _objective_slot_neutral ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

/* Returns the team of an item's slot, or NONE for the neutral slot. Nothing calls it.
   on_objective_dropped makes the same choice in place for its event. */
PRIVATE __forceinline short ctf_drop_event_team(short slot)
{
	short team = NONE;
	if (slot != _objective_slot_neutral)
		team = slot;
	return team;
}

// Starts the return timer for a dropped flag or bomb away from home and clears it at home.
// Only items with a valid objective slot qualify.
// Announces player drops except during returns and planting. An armed bomb stays armed until it returns home.
// A bomb keeps charge ticks only away from home if allowed. Distributed clients do nothing.
// @retail 0x2411b0
void c_ctf_assault_engine::on_objective_dropped(long object_index, long unit_index)
{
	if (ctf_options()->simulation_mode != _simulation_distributed_client)
	{
		s_slot_object *object = slot_object_get(object_index);

		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb)
		{
			long slot = object->slot;

			if (slot >= 0 && slot < k_objective_slot_count)
			{
				s_slot_object *unit = slot_object_get(unit_index);
				s_ctf_assault_state *table = g_ctf_objective_table;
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
				game_engine_globals_mark_changed(k_ctf_update_reset_timers_mask);

				// Only bombs away from home can retain charge ticks.
				// Clearing the charge leaves the armed flag intact.
				if (ctf_options()->engine_index == _match_engine_assault)
				{
					if (!(table->flags[slot] & k_ctf_slot_away_from_home_flag))
						table->charge_ticks[slot] = NONE;
					else if (!(ctf_options()->engine_flags.flags & k_assault_option_retain_charge_flag))
						table->charge_ticks[slot] = NONE;
					game_engine_globals_mark_changed(k_ctf_update_arming_timers_mask);
				}

				// Planting and returning items suppress the drop announcement.
				player_index = unit->player_index;
				if (player_index != NONE && !(table->is_drop_event_suppressed & k_drop_event_suppressed_flag))
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, _objective_event_dropped, &event));
					event.effect_team = (short)((short)slot == _objective_slot_neutral ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

// Returns the round clock in ticks or, in the last five seconds, the larger of the clock and overtime.
// Only calls with updates_overtime set in that window change the saved timer.
// A read in that window still compares it with the clock.
// An update clears overtime unless both the caller and the variant allow it. Otherwise it resets
// overtime to five seconds while eligible or subtracts one tick.
// @retail 0x241320
long c_ctf_assault_engine::get_round_ticks_remaining(long ticks, bool updates_overtime, bool allows_overtime)
{
	if ((real)ticks * g_game_time_globals->seconds_per_tick <= k_overtime_window_seconds)
	{
		s_ctf_assault_state *table;

		// Only the false case, a call that updates overtime, changes the saved timer.
		switch (!updates_overtime)
		{
		case false:
		{
			table = g_ctf_objective_table;
			if (allows_overtime && (ctf_options()->engine_flags.flags & k_ctf_option_overtime_flag))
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

// Returns the first team for base assignment, normally the defender.
// The map override picks the first of teams 0 through 6 with players, or NONE to start at 0.
// @retail 0x2413c0
long c_ctf_assault_engine::get_first_team()
{
	if (g_scenario->flags & k_scenario_override_first_team_flag)
		return game_engine_next_playing_team(NONE);

	return g_ctf_objective_table->defending_team;
}

// Returns true if the zone may affect the player's spawn weights. Checks the player's team slot
// or the sole defender's slot. Missing items pass, including the defender's absent bomb in Assault.
// Away conditions apply in either game. Home conditions alone apply only in their own game.
// An applicable flag test takes precedence over a bomb test. Requiring both home and away
// rejects any existing item.
// @retail 0x2413f0
bool c_ctf_assault_engine::meets_objective_conditions(long player_index, long spawn_zone_address)
{
	s_spawn_zone const *query = (s_spawn_zone const *)spawn_zone_address;
	bool result = true;
	dword flags = query->objective_conditions;

	if ((flags & k_spawn_condition_flag_away) || (flags & k_spawn_condition_flag_home) && ctf_options()->engine_index != _match_engine_assault)
	{
		long team = ctf_options()->team_mode == _variant_one_team_objective ? g_ctf_objective_table->defending_team : ctf_player_get(player_index)->team;

		if (game_engine_find_objective_entry((short)team))
		{
			bool is_at_home = !g_ctf_objective_table->flag_bits[team].is_away_from_home;

			if ((flags & k_spawn_condition_flag_away) && is_at_home || (flags & k_spawn_condition_flag_home) && !is_at_home)
				result = false;
		}
	}
	else if ((flags & k_spawn_condition_bomb_away) || (flags & k_spawn_condition_bomb_home) && ctf_options()->engine_index == _match_engine_assault)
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

/* Tells whether a round is being played, like game_engine_is_round_active. It is written out here to match the
   original's code. A distributed client uses the current round state even when a change has been requested. */
static inline bool ctf_engine_running()
{
	s_multiplayer_match_state *state = g_multiplayer_match_state;
	bool result = false;

	if (g_game_engine_table[state->engine_index] && state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			state->requested_round_state == _match_round_active))
		result = true;

	return result;
}

// Returns true if the mode allows pickup. An active round is required.
// Only flags and bombs with objective slots face further restrictions. The player cannot
// take a friendly flag, an enemy bomb or a planted bomb.
// NONE for either index skips these restrictions. The caller checks other pickup rules.
// @retail 0x241520
bool c_ctf_assault_engine::can_pick_up_objective(long player_index, long object_index)
{
	bool result = true;

	if (!ctf_engine_running())
		result = false;
	else if (player_index != NONE && object_index != NONE)
	{
		s_player_datum *player = ctf_player_get(player_index);
		long slot = slot_object_get(object_index)->slot;

		if (weapon_get_special_kind(object_index) == _weapon_objective_flag_or_bomb && slot != NONE)
		{
			if (ctf_options()->engine_index == _match_engine_assault && (g_ctf_objective_table->flags[slot] & k_ctf_slot_planted_flag))
				result = false;
			else if (slot != _objective_slot_neutral && (ctf_options()->engine_index != _match_engine_assault && slot == player->team ||
					ctf_options()->engine_index == _match_engine_assault && slot != player->team))
				result = false;
		}
	}

	return result;
}

// Advances the defender if possible and clears overtime at round start.
// Except on a distributed client, also reassigns bases and tries to replace the objectives.
// @retail 0x241fc0
void c_ctf_assault_engine::on_round_state_changed(long round_state)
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

// Returns true only for selector 0. Slayer and Juggernaut accept 1.
// What the selector represents is unknown.
// @retail 0x242000
bool c_ctf_assault_engine::accepts_selector(long selector)
{
	bool result = false;

	if (!selector)
		result = true;

	return result;
}

// Returns true if the player has the requested bonus. The carrier settings govern camouflage,
// extra damage and damage resistance for carriers. The general rules decide for other players.
// @retail 0x242010
bool c_ctf_assault_engine::player_has_bonus(long player_index, long bonus_type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_flag_or_bomb) != NONE)
	{
		if (bonus_type == _player_bonus_extra_damage)
			result = ctf_options()->carrier_damage_mode == _variant_carrier_extra_damage;
		else if (bonus_type == _player_bonus_damage_resistance)
			result = ctf_options()->engine_flags.bits.carrier_resists_damage;
		else if (bonus_type == _player_bonus_camouflage)
			result = ctf_options()->engine_flags.bits.carrier_has_camouflage;
	}
	else
	{
		result = ((c_game_engine *)this)->c_game_engine::player_has_bonus(player_index, bonus_type);
	}

	return result;
}

// Returns the marker where the item of a team, or the neutral one, starts, or NONE.
// @retail 0x2421d0
long ctf_get_spawn_marker(long slot)
{
	long result = NONE;

	if (slot == _objective_slot_neutral)
	{
		result = g_ctf_objective_table->neutral_spawn_marker_index;
	}
	else if (slot >= 0 && slot < k_variant_team_limit)
	{
		long base_index = game_engine_find_team_designator(slot);

		if (base_index != NONE)
			result = g_ctf_objective_table->spawn_markers[base_index];
	}

	return result;
}

// Creates a flag or bomb at the given point and returns its object index, or NONE on failure.
// @retail 0x242210
long ctf_create_objective(point3f const *spawn_position)
{
	s_object_placement_data placement;
	long object_index;
	long definition_index;

	if (ctf_options()->engine_index == _match_engine_assault)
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

// Tries to create the slot's flag or bomb at its spawn marker, if it has one, and to register it.
// Clears the slot's charge, timer and flags first, in any case. Registration needs room in the objective list.
// @retail 0x2422d0
void ctf_slot_spawn_objective(long slot)
{
	s_ctf_assault_state *table = g_ctf_objective_table;
	long marker_index;

	table->charge_ticks[slot] = NONE;
	ctf_globals_changed(k_ctf_update_arming_timers_mask);
	table->seconds_left[slot] = NONE;
	table->ticks_left_in_second[slot] = 0;
	ctf_globals_changed(k_ctf_update_reset_timers_mask);
	table->flags[slot] = 0;
	ctf_globals_changed(k_ctf_update_weapon_flags_mask);

	marker_index = ctf_get_spawn_marker(slot);
	if (marker_index != NONE)
	{
		point3f spawn_position;
		point3f const *marker_point = marker_position(marker_index);
		// Copying x, y and z as 32-bit longs and reading y first matches the original's code.
		long y_bits = ((long const *)marker_point)[1];
		((long *)&spawn_position)[0] = ((long const *)marker_point)[0];
		((long *)&spawn_position)[1] = y_bits;
		((long *)&spawn_position)[2] = ((long const *)marker_point)[2];
		long object_index = ctf_create_objective(&spawn_position);

		if (object_index != NONE)
			game_engine_register_objective(object_index, slot);
	}
}

// Checks the objective slots and returns true if none needs repair.
// Keeps one item per active slot, unregisters extras and requests their deletion.
// A missing item gives false whether or not its replacement succeeds.
// @retail 0x2423f0
bool ctf_reconcile_objective_slots()
{
	long invalid_objects[k_objective_item_limit];
	long slot_objects[k_objective_slot_count];
	bool result = true;
	long invalid_count = 0;
	long i;

	memset(slot_objects, NONE, sizeof(slot_objects));

	// The rules view names the count and entries in the network view's objective_items bytes.
	for (i = 0; i < ((s_game_engine_globals *)g_multiplayer_match_state)->objective_count; i++)
	{
		long object_index = ((s_game_engine_globals *)g_multiplayer_match_state)->objectives[i].object_index;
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

// Returns the highest-numbered team with players and a goal less than 0.3 units
// from the bomb, or NONE if no team qualifies or the bomb is unplanted.
// @retail 0x242510
long assault_get_bomb_target_team(long object_index)
{
	long result = NONE;
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		s_ctf_assault_state *table = g_ctf_objective_table;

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

// This view of s_damage_event in damage_event.h has a plain material index and the damage kind as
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
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	byte damage_kind;
	byte unused_after_damage_kind[3];
};
#undef s_bomb_damage_event_view
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

s_location *object_get_root_location(long object_index, s_location *location);

// Returns a flag or bomb to its spawn marker. Only then are its away, planted and armed flags cleared.
// The timer and bomb charge of an item with a slot are reset even if the map has no spawn marker for it.
// A planted bomb detonates first unless skips_detonation is set or the finish countdown has begun.
// Detonating at a target goal can earn the planter a point if the planter's player record still exists.
// The finish countdown suppresses effects, damage and scoring.
// Otherwise a bomb that returns without detonating plays the return effect if one is defined.
// @retail 0x242660
void ctf_return_objective_home(long object_index, bool skips_detonation)
{
	s_slot_object *object = slot_object_get(object_index);

	if (ctf_options()->engine_index == _match_engine_assault && !ctf_options()->finish_countdown_started)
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
					game_engine_globals_mark_changed(k_ctf_update_bomb_planters_mask);
				}
				// The detonation effect and damage are selected even without a valid target or planter.
				effect_index = constants->detonation_effect_index;
				damage_index = constants->detonation_damage_index;
				effect_kind = _bomb_effect_detonation;
			}
			else
			{
				effect_index = constants->return_effect_index;
				effect_kind = _bomb_effect_return;
			}

			// Either effect can be absent. All five effect markers share the bomb's position.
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
				markers[0].name = _marker_effect_direction;
				markers[1].name = _marker_effect_down;
				markers[2].name = _marker_effect_up;
				markers[3].name = _marker_effect_reverse;
				markers[4].name = _marker_effect_node_zero_fallback;
				// Damage and effects store the same player, object and team in that order.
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
				damage_event.damage_kind = _damage_bomb_blast;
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
		ctf_globals_changed(k_ctf_update_reset_timers_mask);
		if (ctf_options()->engine_index == _match_engine_assault)
		{
			g_ctf_objective_table->charge_ticks[object->slot] = NONE;
			ctf_globals_changed(k_ctf_update_arming_timers_mask);
		}
		// Mark the item home before its carrier drops it.
		if (marker_index != NONE)
		{
			point3f spawn_position;

			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_away_from_home_flag;
			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_planted_flag;
			g_ctf_objective_table->flags[object->slot] &= ~k_ctf_slot_fully_charged_flag;
			ctf_globals_changed(k_ctf_update_weapon_flags_mask);
			g_ctf_objective_table->is_drop_event_suppressed |= k_drop_event_suppressed_flag;
			spawn_position = *marker_position(marker_index);
			game_engine_return_objective(&spawn_position, object_index);
			g_ctf_objective_table->is_drop_event_suppressed &= ~k_drop_event_suppressed_flag;
		}
	}
}

/* Returns a qualifying goal less than one unit from the carrier, or NONE.
   Takes the first match per active team and keeps the last matching team's goal.
   Flags need a friendly goal, bombs another team's goal. In single-defender Assault only
   the defending team's goals qualify, so no team can plant if the defender is NONE.
   The point copy reads the bits of x, y and z as three 32-bit longs.
   The separate function and the volatile read match the original's code. */
PRIVATE __forceinline long ctf_search_team_goals(s_ctf_assault_state *table, s_ctf_goal_query const &query, long team)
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

					if (ctf_options()->team_mode == _variant_one_team_objective && ctf_options()->engine_index == _match_engine_assault)
						valid = candidate_team != team && candidate_team == table->defending_team;
					else
						valid = ctf_options()->engine_index == _match_engine_assault ? candidate_team != team : candidate_team == team;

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

// Returns a nearby goal marker for the team's flag capture or bomb plant, or NONE.
// update_player checks the home-flag rule after this search.
// @retail 0x242ef0
long ctf_find_nearby_goal(s_ctf_goal_query query, long team)
{
	return ctf_search_team_goals(g_ctf_objective_table, query, team);
}

// Broadcasts a refused score or return, naming the player.
// Warnings for the same player must be more than four seconds apart.
// Does nothing on a distributed client.
// @retail 0x2430a0
void ctf_warn_action_blocked(long player_index, bool is_score_refused)
{
	long absolute_index = player_index & k_record_pool_index_mask;

	if (ctf_options()->simulation_mode != _simulation_distributed_client && absolute_index >= 0 && absolute_index < k_variant_player_limit)
	{
		if (game_time_clock_tick_count() > g_ctf_objective_table->warning_ticks[absolute_index])
		{
			s_event event;
			long subtype = is_score_refused ? _ctf_event_score_refused : _objective_event_return_refused;

			__assume(ctf_options() != NULL);
			game_engine_event_initialize_inline(&event, ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, subtype);
			event.cause_player_index = player_index;
			event.cause_team = event_player_get(player_index)->team;
			game_engine_event_send(&event);
			g_ctf_objective_table->warning_ticks[absolute_index] = game_time_clock_tick_count() +
				real_to_long((real)g_game_time_globals->ticks_per_second * k_action_blocked_warning_seconds);
		}
	}
}

// Records whether the round qualifies for overtime. The options must allow it.
// A player carrying the item, a planted bomb or a stored nearby-player flag suffices.
// Only an item at home gets a fresh test for a player within pickup range whose team can carry it.
// @retail 0x2431a0
void ctf_update_overtime_eligibility()
{
	s_ctf_options *options = ctf_options();

	g_ctf_objective_table->can_extend_round = false;
	if (options->engine_flags.flags & k_ctf_option_overtime_flag)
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
				bool bomb_is_planted = options->engine_index == _match_engine_assault && flags.is_planted;

				if (carried || has_nearby_player || bomb_is_planted || is_at_home && ctf_has_eligible_player_nearby(entry->object_index, NULL))
				{
					g_ctf_objective_table->can_extend_round = true;
					return;
				}
			}
		}
	}
}

// Announces the defender in single-defender games, even if no team was chosen.
// The announcement goes to one player or, for player_index NONE, to everyone.
// Does nothing on a distributed client.
// @retail 0x243250
void ctf_announce_defending_team(long player_index)
{
	if (ctf_options()->simulation_mode != _simulation_distributed_client && ctf_options()->team_mode == _variant_one_team_objective)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, _objective_event_defending_team);
		event.cause_team = g_ctf_objective_table->defending_team;
		event.recipient_player_index = player_index;
		game_engine_event_send_inline(&event);
	}
}

// Changes the defender and clears overtime on every machine. Except on a distributed client,
// also assigns bases, announces a sole defender and tries to replace the objectives.
// @retail 0x2432e0
void ctf_set_defending_team(long team)
{
	if (ctf_options()->simulation_mode != _simulation_distributed_client)
		game_engine_delete_all_objectives();

	g_ctf_objective_table->defending_team = team;
	ctf_globals_changed(k_ctf_update_defending_team_mask);

	if (ctf_options()->simulation_mode != _simulation_distributed_client)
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

// Checks the flags and bombs when this machine takes over as host or resumes a saved distributed client game locally.
// Removes duplicate and inactive entries, tries to replace missing items and marks
// carried or displaced items as away from home.
// @retail 0x243380
void c_ctf_assault_engine::on_authority_transfer()
{
	ctf_validate_objective_state();
}

// Initializes a client's update with the starting match state and no active timers or bomb planters.
// The caller must supply a full s_ctf_globals_update through the pointer to its shared state.
// This function ignores state_size.
// @retail 0x243390
void c_ctf_assault_engine::initialize_mode_state(long state_size, s_match_state_update *shared_state)
{
	// The shared state is the prefix of the full flag or bomb update.
	s_ctf_globals_update *update = (s_ctf_globals_update *)shared_state;

	memset(update, 0, sizeof(s_ctf_globals_update));
	((c_game_engine_interface *)this)->initialize_shared_state(shared_state);
	update->defending_team = game_engine_next_playing_team(NONE);
	update->flag_swap_timer = 0;
	// Bytes of 0xff make the return and fuse timers and planters NONE. Charge ticks start at zero.
	memset(update->seconds_left, 0xff, sizeof(update->seconds_left));
	memset(update->triples, 0xff, sizeof(update->triples));
	update->unused_byte_80 = 0;
}

// Colors a flag or bomb after its team. Tries to set the first tint to the slot's color, even for the neutral slot.
// An item without a slot or without a tint keeps its color.
// @retail 0x243a20
void ctf_apply_team_color(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);

	if (object->slot != NONE)
	{
		long slot = object->slot;
		color3f color = team_get_color((short)slot);

		// The color setter takes red, green and blue as the three coordinates of a point.
		object_change_color_store(object_index, k_objective_first_tint, (point3f const *)&color);
	}
}

// Returns true if the rules call for an item in this slot, even if the item is missing.
// Only teams with players count. With one defending team, that team's flag or the other teams'
// bombs are in play. With a neutral item only the neutral slot is in play.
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
				if (ctf_options()->engine_index == _match_engine_assault)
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

/* Returns the team that owns the item, or NONE for the neutral slot.
   The two forms of this calculation match the original's code. The other form,
   ctf_drop_event_team, has no callers. */
PRIVATE __forceinline short ctf_get_objective_team(short slot)
{
	return slot == _objective_slot_neutral ? NONE : slot;
}

// Returns true if a unit inside the pickup radius belongs to a player whose team can carry the item.
// Optionally stores the first such player's index. Departed players with units still count.
// The test includes planted bombs even though nobody can pick them up.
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
		// Both player iterators take the address of the entire s_player_iterator as a long pointer.
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			s_player_datum *player = iterator.player;
			long player_team = player->team;
			long unit_index = player->unit_index;

			if ((ctf_options()->engine_index != _match_engine_assault && player_team != team) ||
				(ctf_options()->engine_index == _match_engine_assault && player_team == team) ||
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
   The volatile reads copy the bits of x, y and z as three 32-bit longs.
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

// Returns true if the unit is in a bomb arming zone at another base whose team has players.
// The wall, top and bottom of the cylinder from ctf_compute_goal_bounds are excluded.
// @retail 0x244680
bool assault_is_in_arming_zone(long team, long unit_index)
{
	short own_base_index = game_engine_find_team_designator(team);
	bool result = false;
	point3f position;
	s_ctf_assault_state *table;

	object_get_world_position(unit_index, &position);
	table = g_ctf_objective_table;
	for (long base_index = 0; base_index < s_game_engine_globals::k_team_designator_count; base_index++)
	{
		// An unassigned base stores NONE in an unsigned word.
		short slot_team = (short)g_multiplayer_match_state->base_teams.team_indices[base_index];

		if (base_index != own_base_index && slot_team != NONE && game_engine_team_has_players(slot_team))
		{
			for (long goal_index = 0; goal_index < k_base_goal_count; goal_index++)
			{
				long marker_index = goal_index == 0 ? table->first_goal_markers[base_index] : table->second_goal_markers[base_index];

				if (marker_index != NONE)
				{
					s_goal_bounds const *bounds = goal_index == 0 ? &table->bounds[0][base_index] : &table->bounds[1][base_index];
					point3f marker;
					real dx = assault_get_site_x_offset(marker_index, g_scenario, &marker, position.x);
					real dy = position.y - marker.y;

					if (dx * dx + dy * dy < bounds->radius * bounds->radius &&
						bounds->above > position.z - marker.z &&
						bounds->below > marker.z - position.z)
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

/* Copies the position of a marker, in this order to match the original's code.
   Three 32-bit longs hold the bits of x, y and z. */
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

// Checks the objective state and returns true if nothing needs fixing.
// Unregisters duplicate and inactive items and requests deletion. A missing item gives false
// whether or not its replacement succeeds. Marks an item as away from home if a unit carries it
// or it lies more than 0.2 units from its spawn marker.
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
			ctf_globals_changed(k_ctf_update_weapon_flags_mask);
			result = false;
		}
	}

	return result;
}

long object_get_root(long object_index);

/* Returns the player's kills from the full score table (statborg), or zero without a game engine.
   The network view exposes only part of the table. */
PRIVATE __forceinline long ctf_engine_player_kills(long player_index, s_multiplayer_match_state const *globals)
{
	long kills = 0;
	if (g_game_engine_table[globals->engine_index])
	{
		s_statborg const *statborg = &((s_game_engine_globals const *)globals)->statborg;
		if (statborg)
			kills = statborg->players[player_index & k_record_pool_index_mask].kills;
	}
	return kills;
}

// Stores the player with the most kills on the item's team, or NONE if nobody qualifies.
// Neutral items count even players without a team. Skips departed players and takes the first player in a tie.
// @retail 0x240740
void ctf_slot_select_top_scorer(long object_index)
{
	long slot = slot_object_get(object_index)->slot;
	long best_player_index = NONE;
	long most_kills = k_ctf_initial_most_kills;
	s_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator) != 0)
	{
		if (slot == _objective_slot_neutral || iterator.player->team == slot)
		{
			long kills = ctf_engine_player_kills(iterator.datum_index, g_multiplayer_match_state);
			if (kills > most_kills)
			{
				best_player_index = iterator.datum_index;
				most_kills = kills;
			}
		}
	}

	if (slot >= 0 && slot < k_objective_slot_count)
		g_ctf_objective_table->top_scorers[slot] = best_player_index;
}

/* Finds the next occupied slot among four local users, or NONE. Pass NONE to start at slot zero. */
PRIVATE __forceinline long players_next_occupied_local_slot(long start_slot)
{
	long result = NONE;
	if (start_slot == NONE)
		start_slot = 0;
	else
		start_slot++;
	for (long user_index = start_slot; user_index < k_hud_user_count; user_index++)
	{
		if (g_local_player_assignments->players_by_user[user_index] != NONE)
		{
			result = user_index;
			break;
		}
	}
	return result;
}

// Updates a flag or bomb each tick, tracking its carrier, nearby players, return timer or fuse and HUD warnings.
// Nearby eligible players pause the timer except on armed bombs. A planted bomb can detonate on return.
// Falling below the level's cutoff height (the kill plane) triggers a return. For a carried item this
// test uses the position of the carrier's head or first node. A zero cutoff height or item index
// disables the test. A return moves the item home only if it has a spawn marker.
// Distributed clients update only HUD warnings.
// @retail 0x240820
void __stdcall ctf_objective_update(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);
	dword countdown_ceiling_seconds = ctf_options()->reset_time;
	long slot_index = object->slot;
	s_event event;

	if (slot_index == NONE)
		return;
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot_index);

	// The ceiling on each countdown step is the variant's return time or five seconds, whichever is longer.
	// The same ceiling applies to a planted bomb's fuse.
	if (countdown_ceiling_seconds <= k_ctf_minimum_countdown_ceiling_seconds)
		countdown_ceiling_seconds = k_ctf_minimum_countdown_ceiling_seconds;

	if (ctf_options()->simulation_mode != _simulation_distributed_client && slot_index >= 0 &&
		slot_index < k_objective_slot_count && entry)
	{
		bool is_carried = entry->carrier_player_index != NONE;
		bool is_at_home = !(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag);
		bool has_player_nearby = false;
		long game_type = ctf_options()->engine_index;
		bool is_armed = game_type == _match_engine_assault &&
			(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_fully_charged_flag) != 0;
		long nearby_player_index = NONE;

		if (is_carried)
		{
			// The type of a bomb follows that of a flag.
			game_results_record_objective_holder(entry->carrier_player_index,
				(game_type == _match_engine_assault) + (long)_result_objective_flag, entry->objective_slot);
		}
		if ((is_carried || is_at_home) && g_ctf_objective_table->seconds_left[slot_index] != NONE)
		{
			g_ctf_objective_table->seconds_left[slot_index] = NONE;
			game_engine_globals_mark_changed(k_ctf_update_reset_timers_mask);
		}

		// A bomb at home skips this test and clears the proximity bit even if a player is nearby.
		// Elsewhere the bit records the last test so only a new arrival can trigger the announcement.
		if (!(ctf_options()->engine_index == _match_engine_assault && is_at_home) &&
			ctf_has_eligible_player_nearby(object_index, &nearby_player_index))
		{
			if (!(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_has_eligible_player_nearby_flag) &&
				g_ctf_objective_table->unattended_ticks[slot_index] > k_ctf_unattended_seconds * g_game_time_globals->ticks_per_second)
			{
				game_engine_event_initialize(
					ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf,
					ctf_options()->engine_index == _match_engine_assault ? _assault_event_player_near_unattended :
						_ctf_event_player_near_unattended, &event);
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
		game_engine_globals_mark_changed(k_ctf_update_weapon_flags_mask);

		// A pause leaves the remaining ticks of the current second intact.
		short seconds_left = g_ctf_objective_table->seconds_left[slot_index];
		if (seconds_left != NONE && ((ctf_options()->engine_index == _match_engine_assault && is_armed) || !has_player_nearby))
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
					((dword)(seconds_left - 1) > countdown_ceiling_seconds ? countdown_ceiling_seconds : seconds_left - 1));
				game_engine_globals_mark_changed(k_ctf_update_reset_timers_mask);

				if (g_ctf_objective_table->seconds_left[slot_index] == 0)
				{
					// The location flag tells whether the item is still in the level's spatial divisions (clusters).
					if (!is_carried && TEST_FIELD_BIT(((s_object_location_view const *)object)->is_in_clusters))
					{
						// Fuse expiry skips the return announcement. Falling below the kill plane does not.
						if (!(ctf_options()->engine_index == _match_engine_assault &&
							(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_planted_flag)) &&
							(g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag))
						{
							game_engine_event_initialize(
								ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf,
								_objective_event_returned_automatically, &event);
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
			game_engine_event_initialize(
				ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf,
				_objective_event_returned_automatically, &event);
			event.effect_team = ctf_get_objective_team((short)slot_index);
			game_engine_event_send(&event);
			ctf_return_objective_home(object_index, false);
		}
		ctf_slot_select_top_scorer(object_index);
	}

	// Local players see a warning when their flag is carried or dropped or a bomb is planted near their goal.
	// The last argument names the warning to stop. NONE leaves other warnings alone.
	if (slot_index != NONE)
	{
		if (ctf_options()->engine_index != _match_engine_assault)
		{
			bool is_held = entry->carrier_player_index != NONE;
			bool lies_loose = !is_held && (g_ctf_objective_table->flags[slot_index] & k_ctf_slot_away_from_home_flag);
			for (long user_index = first_user_with_a_player(); user_index != NONE;
				user_index = players_next_occupied_local_slot(user_index))
			{
				long player_index = user_index == NONE ? NONE : g_local_player_assignments->players_by_user[user_index];
				if (player_index != NONE && ctf_player_get(player_index)->team == slot_index)
				{
					if (is_held)
						new_hud_flash_warning_icon(user_index, (int)_hud_warning_flag_carried,
							k_objective_warning_flashes, (int)_hud_warning_flag_dropped);
					if (lies_loose)
						new_hud_flash_warning_icon(user_index, (int)_hud_warning_flag_dropped,
							k_objective_warning_flashes, (int)_hud_warning_flag_carried);
				}
			}
		}
		else if (g_ctf_objective_table->flags[slot_index] & k_ctf_slot_planted_flag)
		{
			// The bomb's current position decides who gets the warning. The target needs
			// players and a goal less than 0.3 units away.
			long target_team = assault_get_bomb_target_team(object_index);
			if (target_team != NONE)
			{
				for (long target_user_index = first_user_with_a_player(); target_user_index != NONE;
					target_user_index = next_user_with_a_player(target_user_index))
				{
					long target_player_index = target_user_index == NONE ? NONE : g_local_player_assignments->players_by_user[target_user_index];
					if (target_player_index != NONE && ctf_player_get(target_player_index)->team == target_team)
						new_hud_flash_warning_icon(target_user_index, (int)_hud_warning_bomb_planted,
							k_objective_warning_flashes, NONE);
				}
			}
		}
	}
}

// Repairs and updates objectives and checks overtime during an active round.
// The engine must be registered and the current and requested round states active.
// A distributed client checks only the current state and updates only the HUD warnings.
// The check marks carried items and those more than 0.2 units from their spawn marker as away from home.
// If the sole defender loses all players, the engine requests an end to the round without a winner.
// @retail 0x240d70
void c_ctf_assault_engine::update()
{
	s_multiplayer_match_state *state = g_multiplayer_match_state;
	if (g_game_engine_table[state->engine_index] && state->round_state == _match_round_active)
	{
		/* The references to the mode match the original's code. */
		long const &first_mode = (long)ctf_options()->simulation_mode;
		if (first_mode == _simulation_distributed_client || state->requested_round_state == _match_round_active)
		{
			long const &mode = (long)ctf_options()->simulation_mode;
			if (mode != _simulation_distributed_client)
				ctf_validate_objective_state();
			for (long slot = 0; slot < k_objective_slot_count; slot++)
			{
				s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)slot);

				if (entry)
					ctf_objective_update(entry->object_index);
			}
			if (ctf_options()->simulation_mode != _simulation_distributed_client)
			{
				ctf_update_overtime_eligibility();
				/* The repeated client check matches the original's code. */
				if (ctf_options()->simulation_mode != _simulation_distributed_client && ctf_options()->team_mode == _variant_one_team_objective)
				{
					long team = g_ctf_objective_table->defending_team;

					if (team >= 0 && team < k_variant_team_limit && !game_engine_team_has_players(team))
						game_engine_win_round(NONE, false);
				}
			}
		}
	}
}

// Returns true if the player's unit has a parent and shares a root with a teammate
// carrying a flag or bomb. The root is the topmost parent and need not be a vehicle.
// A teammate who has left still counts while their unit remains.
// @retail 0x241900
bool ctf_is_riding_with_carrier(long player_index)
{
	s_player_datum *player = ctf_player_get(player_index);
	long unit_index = player->unit_index;
	bool result = false;

	if (unit_index != NONE)
	{
		long root_object_index = object_get_root(unit_index);

		if (root_object_index != unit_index)
		{
			s_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next_with_unit((long *)&iterator))
			{
				if (iterator.datum_index != player_index &&
					iterator.player->team == player->team &&
					player_find_unit_item_of_type(iterator.datum_index, _weapon_objective_flag_or_bomb) != NONE &&
					iterator.player->unit_index != NONE &&
					object_get_root(iterator.player->unit_index) == root_object_index)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

#pragma inline_depth(1)

// Tries to award a point for a flag capture or bomb detonation. Only an accepted point counts toward the statistic.
// Except on a distributed client, announces the score even if refused and names the flag's team
// (NONE for a neutral flag) or the bomb's target team.
// @retail 0x242e00
void ctf_award_objective_point(long player_index, long team)
{
	if (game_engine_add_player_score(1, player_index))
	{
		long statistic = ctf_options()->engine_index == _match_engine_assault ? _statistic_assault_bomb_scores : _statistic_ctf_flag_scores;
		long absolute_index = player_index & k_record_pool_index_mask;
		long player_team = ctf_player_get(player_index)->team;
		game_results_add_statistic(absolute_index, player_team, statistic, 1);
	}

	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_index == _match_engine_assault ? _game_event_group_assault : _game_event_group_ctf, _objective_event_scored);
		event.cause_player_index = player_index;
		event.cause_team = event_player_get(player_index)->team;
		event.effect_team = team;
		game_engine_event_send_inline(&event);
	}
}
#pragma inline_depth(255)

// Builds a HUD marker over the item or its carrier's head and always returns true.
// A missing head marker falls back to the carrier's first node.
// Adds the item icon if the item has an objective slot.
// @retail 0x244240
bool ctf_build_objective_marker(s_hud_marker *hud_marker, long object_index, s_color_bits const *color)
{
	hud_marker->never_fades = 1;
	hud_marker->has_border = 0;
	hud_marker->label_index = (int)k_hud_marker_label_index;
	item_get_position_or_carrier_head(object_index, &hud_marker->position);
	if (ctf_options()->engine_index == _match_engine_assault)
	{
		hud_marker->base_height = k_bomb_marker_base_height;
		hud_marker->maximum_lift = k_marker_default_maximum_lift;
	}
	else
	{
		hud_marker->base_height = k_flag_marker_base_height;
		hud_marker->maximum_lift = k_marker_default_maximum_lift;
	}
	hud_marker->screen_height_offset = 0.0f;
	hud_marker->ignored_object_index = object_index;
	hud_marker->primary_color = *color;
	hud_marker->secondary_color = *color;
	hud_marker->alpha = 1.0f;
	hud_marker->fill_fraction = 1.0f;
	hud_marker->icon_count = 0;
	ctf_marker_add_item_icon(hud_marker, object_index, color);
	return true;
}

/* Returns the slot's record, or null for a free slot or an index outside the used range.
   The first short is a salt that distinguishes successive occupants. Zero marks a free slot.
   This and the next function are datum_get_absolute and index_to_datum_index,
   written out here to match the original's code. */
static inline byte *ctf_datum_get_absolute(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;

		if (((s_record_pool_slot *)datum)->salt != 0)
			result = datum;
	}

	return result;
}

/* Returns the slot index with its salt in the high word. The salt distinguishes successive occupants.
   A free slot has zero salt. Pass a slot within the pool or NONE, which returns NONE. */
static inline long ctf_index_to_datum_index(s_record_pool *data, long index)
{
	long result = NONE;

	if (index != NONE)
		result = (((s_record_pool_slot *)(data->data + data->size * index))->salt << k_record_pool_salt_shift) | index;

	return result;
}

/* Returns the current player's full index, or NONE for a free or out-of-range slot. */
static inline long ctf_player_index_from_absolute(long absolute_index)
{
	s_record_pool *players = g_player_records;
	byte *datum = ctf_datum_get_absolute(players, absolute_index);
	long result = NONE;

	if (datum)
		result = ctf_index_to_datum_index(players, absolute_index);

	return result;
}

// Applies the selected fields on the client and returns true. The shared update always succeeds here.
// The full update starts with the shared state, regardless of state_size. The client ignores
// the flag swap timer and converts planter slots to player indices, using NONE for empty slots.
// @retail 0x2437a0
bool c_ctf_assault_engine::apply_mode_update(dword flags, long state_size, long update_address)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)update_address;
	bool result = true;
	dword mask = flags & (int)k_match_update_mask;
	s_ctf_assault_state *table;
	long i;

	if (mask)
		result = ((c_game_engine_interface *)this)->apply_shared_update(mask, (s_match_state_update *)update_address) != 0;

	table = g_ctf_objective_table;
	if ((flags & k_ctf_update_defending_team_mask) && table->defending_team != update->defending_team)
	{
		ctf_set_defending_team(update->defending_team);
		table = g_ctf_objective_table;
	}

	if (flags & k_ctf_update_reset_timers_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->seconds_left[i] = update->seconds_left[i];
	}

	if (flags & k_ctf_update_arming_timers_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->charge_ticks[i] = update->charge_ticks[i];
	}

	if (flags & k_ctf_update_weapon_flags_mask)
	{
		for (i = 0; i < k_objective_slot_count; i++)
			table->flags[i] = update->slot_flags[i];
	}

	if (flags & k_ctf_update_bomb_planters_mask)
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

// Plants a bomb with a slot at the goal, records the planter, starts the fuse (default 10 seconds),
// announces the plant and clears ownership. Without a slot nothing happens. Without a marker
// the bomb stays put and the fuse does not start.
// @retail 0x242ba0
void assault_plant_bomb(long marker_index, long object_index, long player_index)
{
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		long marker_team = ctf_goal_get_team(marker_index);

		if (ctf_options()->engine_index == _match_engine_assault)
		{
			// Assault requests the statistic and medal even if there is no goal marker.
			long absolute_index = player_index & k_record_pool_index_mask;

			game_results_add_statistic(absolute_index, ctf_player_get(player_index)->team, _statistic_assault_bomb_plants, 1);
			game_results_add_medal(absolute_index, _medal_assault_bomb_planted, 1);
		}

		if (marker_index != NONE)
		{
			point3f goal_position;
			s_ctf_assault_state *table;
			s_slot_object *object;

			// A carried bomb gets a silent drop request. The move proceeds even if the drop fails.
			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
			g_ctf_objective_table->is_drop_event_suppressed |= k_drop_event_suppressed_flag;
			game_engine_return_objective(&goal_position, object_index);
			table = g_ctf_objective_table;
			table->is_drop_event_suppressed &= ~k_drop_event_suppressed_flag;

			// Even an early return can detonate the bomb. A valid planter and target
			// let the game try to award a point.
			table->bomb_planters[slot] = player_index;
			ctf_globals_changed(k_ctf_update_bomb_planters_mask);
			table->seconds_left[slot] = ctf_options()->bomb_fuse_time;
			if (!table->seconds_left[slot])
				table->seconds_left[slot] = k_default_bomb_fuse_seconds;
			table->ticks_left_in_second[slot] = g_game_time_globals->ticks_per_second;
			ctf_globals_changed(k_ctf_update_reset_timers_mask);
			table->flags[slot] |= k_ctf_slot_planted_flag;
			ctf_globals_changed(k_ctf_update_weapon_flags_mask);

			{
				s_event event;

				game_engine_event_initialize_inline(&event, _game_event_group_assault, _assault_event_bomb_planted);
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

struct s_sort_record;
typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_surface(short group, long tag, long unused_part_type, real screen_size, t_record_fill fill,
	dword draw, void (__stdcall *callback)(void *), void *geometry_handle, point3f const *position);

/* Draws the ring around a goal for one pass of its material: 32 points, eight in each quadrant, at the radius
   of the goal. A base below 0 means the second goal of the base -1 - base_index. */
// @retail 0x244470
void __stdcall assault_draw_site_ring(long tag_index, long unused_render_context, long group, long stage,
	long pass, long base_index, void *sort_record)
{
	s_marker_entry *entry;
	point3f center;
	real radius;
	if (base_index >= 0)
	{
		entry = &g_scenario->marker_entries[g_ctf_objective_table->first_goal_markers[base_index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[0][base_index].radius;
	}
	else
	{
		long index = -1 - base_index;

		entry = &g_scenario->marker_entries[g_ctf_objective_table->second_goal_markers[index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[1][index].radius;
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
	// The ring's perimeter is the length of one of its 32 sides times 32.
	real side_x = vertices[1].x - vertices[0].x;
	real side_y = vertices[1].y - vertices[0].y;
	hill_ring_draw(tag_index, group, stage, pass, sort_record, vertices, k_site_ring_vertex_count, &center,
		radius, (real)sqrt(side_x * side_x + side_y * side_y) * k_site_ring_vertex_count_real, g_color_rgb_white, k_site_ring_height);
}

// Draws the transparent layers of a bomb site ring when its turn in the render queue comes.
// @retail 0x244610
void __stdcall assault_on_site_ring_draw(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, assault_draw_site_ring);
}

// Queues a bomb site ring. The regular queue takes the draw function as a dword.
// The transparent queue sorts by type first. Within a type it uses a sort plane if either item has one,
// otherwise depth at position. It calls assault_on_site_ring_draw,
// which draws each usable layer with assault_draw_site_ring. Both queues carry base_index
// as a pointer. A negative index selects the second goal of base -1 - base_index.
// @retail 0x244630
void assault_queue_site_ring(long base_index, point3f const *position)
{
	// The multiplayer globals tag supplies the ring material through its constants block.
	s_multiplayer_globals *multiplayer_globals = (s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
	s_multiplayer_globals_data *globals_block = multiplayer_globals->data;
	s_map_item_constants *constants = globals_block->constants;
	// The regular queue passes the fill function its context and geometry handle as pointers.
	render_queue_add_surface(_render_queue_view, constants->ring_material_index, NONE, k_site_ring_screen_size,
		(t_record_fill)render_queue_fill_surface_record, (dword)assault_draw_site_ring, assault_on_site_ring_draw, (void *)base_index, position);
}

/* Copies the position of a marker, in this order to match the original's code.
   Three 32-bit longs hold the bits of x, y and z. */
PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result)
{
	point3f const *marker_point = &entries[marker_index].position;
	long y_bits = ((long const *)marker_point)[1];
	((long *)result)[0] = ((long const *)marker_point)[0];
	((long *)result)[1] = y_bits;
	((long *)result)[2] = ((long const *)marker_point)[2];
}

// Queues rings around the goals of other teams with players in Assault.
// Outside neutral mode the viewer's team needs a registered bomb, whoever carries it.
// @retail 0x2417a0
void c_ctf_assault_engine::draw_objective_markers(long player_index)
{
	point3f position;
	if (ctf_options()->engine_index == _match_engine_assault)
	{
		s_player_datum *player = ctf_player_get(player_index);
		if (ctf_options()->team_mode != _variant_neutral_objective)
		{
			if (player->team_byte == k_no_team_byte)
				return;
			s_game_engine_object_entry *entry = game_engine_find_objective_entry(player->team);
			if (!entry || entry->object_index == NONE)
				return;
		}
		for (long base_index = 0; base_index < s_game_engine_globals::k_team_designator_count; ++base_index)
		{
			short base_team = (short)g_multiplayer_match_state->base_teams.team_indices[base_index];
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

/* Returns true if the active game engine treats the teams as enemies. */
PRIVATE inline bool ctf_team_is_enemy(short team, short other_team)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	return engine && engine->teams_are_hostile(team, other_team);
}

// Draws the local player's HUD markers for goals, flags or bombs and other nonhostile players.
// Carriers and teammates riding with them see scoring goals. Unless carried by the viewer's
// team, enemy flags and the team's bomb get markers regardless of the objective marker mode.
// An item counts as dropped when away from home with no player carrying it, even if planted.
// @retail 0x2419c0
void c_ctf_assault_engine::draw_player_hud(long local_user_index)
{
	s_hud_marker hud_marker;
	s_hud_marker item_hud_marker;
	long player_index = player_get_index(local_user_index);
	s_player_datum *own_player = ctf_player_get(player_index);
	bool shows_own_goals = false;
	bool shows_enemy_goals = false;
	bool shows_defending_goal = false;
	// Flag carriers head home and bomb carriers seek enemy goals.
	if (ctf_options()->engine_index == _match_engine_assault)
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
			bool neutral_is_uncarried_away = !neutral_is_at_home && !neutral_is_carried;
			bool neutral_carrier_is_friend = false;
			bool neutral_is_armed = false;
			s_color_bits neutral_color;
			neutral_color.rgb = *g_color_rgb_gray;
			if (neutral_is_carried && ctf_player_get(neutral_entry->carrier_player_index)->team == own_player->team)
				neutral_carrier_is_friend = true;
			if (ctf_options()->engine_index == _match_engine_assault && g_ctf_objective_table->flag_bits[_objective_slot_neutral].is_fully_charged)
				neutral_is_armed = true;
			bool shows_neutral = false;
			if (!neutral_is_carried || !neutral_carrier_is_friend)
			{
				if (ctf_options()->engine_index == _match_engine_assault)
				{
					if (neutral_is_at_home || neutral_is_uncarried_away)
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
				else if (neutral_is_at_home || neutral_is_uncarried_away)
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
					if (ctf_build_objective_marker(&hud_marker, neutral_entry->object_index, &neutral_color))
						hud_marker_draw(&hud_marker);
				}
			}
		}
	}

	/* Each active team can have scoring goals and an objective marker. */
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
							if (ctf_build_goal_marker(&hud_marker, &goal_position))
								hud_marker_draw(&hud_marker);
						}
					}
				}
			}
			// A friendly carrier hides the item marker even without a player marker.
			if (entry)
			{
				bool is_at_home = !(bool)g_ctf_objective_table->flag_bits[team_index].is_away_from_home;
				bool is_carried = entry->carrier_player_index != NONE;
				bool is_uncarried_away = !is_at_home && !is_carried;
				bool carrier_is_friend = false;
				bool is_armed = false;
				color3f team_color = team_get_color((short)team_index);
				s_color_bits team_color_bits;
				team_color_bits.rgb = team_color;
				if (is_carried && ctf_player_get(entry->carrier_player_index)->team == own_player->team)
					carrier_is_friend = true;
				if (ctf_options()->engine_index == _match_engine_assault && g_ctf_objective_table->flag_bits[team_index].is_fully_charged)
					is_armed = true;
				bool shows_item = false;
				if (!is_carried || !carrier_is_friend)
				{
					// Friendly bombs and enemy flags ignore the marker setting.
					if (ctf_options()->engine_index == _match_engine_assault)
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
								shows_item = is_uncarried_away;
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
							if (is_uncarried_away)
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
					if (ctf_build_objective_marker(&item_hud_marker, entry->object_index, &team_color_bits))
						hud_marker_draw(&item_hud_marker);
				}
			}
		}
	}

	// A viewer with a unit sees markers for other nonhostile players when available.
	// Only the first carried flag or bomb can add an icon, and it needs an objective slot.
	if (player_index != NONE)
	{
		s_player_datum *player = ctf_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_player_iterator iterator;
			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.datum_index != player_index)
				{
					if (!ctf_team_is_enemy(iterator.player->team, player->team))
					{
						if (player_marker_build(iterator.datum_index, &hud_marker))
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
										item_color_bits.rgb = *g_color_rgb_gray;
									else
									{
										color3f item_color = team_get_color((short)item_slot);
										item_color_bits.rgb = item_color;
									}
									ctf_marker_add_item_icon(&hud_marker, carried_item_index, &item_color_bits);
								}
							}
							hud_marker_draw(&hud_marker);
						}
					}
				}
			}
		}
	}
}

// Returns true for a flag or bomb weapon in Assault. NONE gives false.
// The caller supplies a weapon. The lookup uses its weapon definition without checking the object type.
// @retail 0x162b10
bool game_engine_is_assault_bomb(long object_index)
{
	bool result = false;

	if (g_current_game->engine_index == _match_engine_assault && object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;

		if (definition->objective_type == _weapon_objective_flag_or_bomb)
		{
			result = true;
		}
	}
	return result;
}

// Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault.
// @retail 0x162b70
real assault_bomb_get_arming_progress(long object_index)
{
	if (g_current_game->engine_index == _match_engine_assault)
	{
		return assault_bomb_charge_fraction(object_index);
	}
	return 0.0f;
}
