// @flags /O2 /Ob1 /arch:SSE /Gr
/* The combat behavior group (type 0xe), which picks among the ways to fight, and the ranged attack behavior
   (type 0xf), which takes up firing positions and shoots at a visible target. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "structure_cluster_visibility.h"
#include "props.h"

#include "actor_behavior_combat.h"
#include "actor_path_movement.h"
#include "actor_path_maneuvers.h"
#include "actor_unit_management.h"
#include "actor_firing_position_update.h"
#include "character_tag_accessors.h"
#include "actor_behavior_command_script.h"
#include "render_light_setup.h"
#include "ai_clump_iterators.h"
#include "actor_props.h"
#include "actor_path_planning.h"
#include "actor_styles.h"
#include "x87_round.h"
#include "unit_actions.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "object_queries.h"
#include "actor_threat_assessment.h"
#include "collision_queries.h"
#include "ai_visibility_probes.h"

/* what the combat group keeps in its slot */
struct s_slot_0e
{
	s_slot_header header;
	bool should_crouch;
	byte unknown0d[0x40 - 0xd];
};

/* Ranged attack starts with crouching suppressed if standing. While stationary,
   a blocked line of fire suppresses crouching until the actor moves. */
struct s_ranged_attack_slot
{
	s_slot_header header;
	bool needs_new_hold_position;
	bool has_custom_settings;
	short dialogue_delay_ticks;
	short movement_delay_ticks;
	bool has_failed_search;
	bool needs_new_position;
	bool is_inside_minimum_range;
	bool suppresses_crouch;
	bool has_cover_goal;
	bool was_pose_requested;
	s_path_node_position point;
	vector3f cover_facing;
	char cover_pose_type;
	byte unknown35[0x40 - 0x35];
};

/* the part of a prop reference (s_prop_datum, props.h) that the ranged attack reads */
struct s_prop_datum_0f
{
	byte unknown00[0x24];
	short state;
	byte unknown26;
	char visibility_level;
	byte unknown28[0x3c - 0x28];
};

short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot);

/* ---- the combat group, type 0xe ---- */

// Gives combat priority three when the current target is an enemy (a prop of type 1).
// @retail 0x1aeb60
short __stdcall actor_behavior_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_ref_index != NONE && prop_node_get(actor->prop_ref_index)->type == 1)
		result = 3;
	return result;
}

// Keeps the combat group running while the current target still qualifies.
// @retail 0x1aebb0
short __stdcall actor_behavior_combat_evaluate(long actor_index, s_slot *slot, bool active)
{
	return actor_behavior_combat_priority(actor_index) > 0 ? g_actor_behavior_result_continue : g_actor_behavior_result_none;
}

// Puts the actor in activity mode 4 and clears its four remembered firing positions and the crouch flag.
// @retail 0x1aebd0
bool __stdcall actor_behavior_combat_start(long actor_index, s_slot *slot)
{
	s_slot_0e *state = (s_slot_0e *)slot;
	long i = 0;

	actor_get(actor_index)->activity_mode = 4;
	s_actor_view *actor = actor_get(actor_index);
	actor->position_history_index = 3;
	do
	{
		actor->firing_position_history[i].reference = g_firing_position_none;
		i++;
	}
	while (i < 4);
	state->should_crouch = false;
	return true;
}

short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument candidate_slot);

// Picks a combat action by priority. A resting actor on foot can start crouching for its clump when
// the target is over 2.5 units away. It needs another fighter outside a vehicle within 3 units, and
// all such clump members must be at least 0.25 units behind it along the target direction.
// @retail 0x1aec30
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);
	long prop_ref_index = actor->prop_ref_index;
	if (prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		if (result != g_actor_behavior_result_none && node->state >= 1 && node->state <= 2)
			actor->combat_inactivity_ticks = 0;
	}
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		byte *entry = (byte *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
		if (entry && (*entry & 2))
			actor->should_crouch_at_rest = true;
	}
	bool *state = &((s_slot_0e *)((byte *)actor + 0x90 + level * sizeof(s_slot)))->should_crouch;
	if (!actor->is_moving && actor->clump_index != NONE && !actor->is_flying && actor->vehicle_index == NONE && prop_ref_index != NONE)
	{
		if (actor->can_update_path)
		{
			s_prop_state_view *prop = prop_node_state(prop_node_get(prop_ref_index));
			/* Once crouched, the actor keeps the flag until the target is within 2 units
			   or the actor no longer meets the conditions above. */
			real minimum = *state ? 2.0f : 2.5f;
			vector3f direction;
			vector3d_from_points3d(&actor->position, &prop->position, &direction);
			if (vector3f_normalize_get_length(&direction) > minimum)
			{
				real furthest = -50.0f;
				bool found = false;
				s_iterator iterator;
				clump_actor_iterator_begin(actor->clump_index, &iterator);
				s_actor_view *other = (s_actor_view *)clump_advance_member_walk(&iterator);
				while (other)
				{
					if (other != actor && other->vehicle_index == NONE && actor_behavior_find_level(iterator.index, 0xe) != NONE)
					{
						vector3f offset;
						vector3d_from_points3d(&actor->position, &other->position, &offset);
						if (9.0f > length_sq3f(&offset))
						{
							vector3f facing;
							vector3d_from_points3d(&actor->position, &other->position, &facing);
							real distance = dot3f(&direction, &facing);
							found = true;
							if (distance > furthest)
								furthest = distance;
						}
					}
					other = (s_actor_view *)clump_advance_member_walk(&iterator);
				}
				if (found)
				{
					/* The redundant assignment keeps the flag set to match the original's code. */
					if (*state)
					{
						if (furthest >= 2.0f)
							*state = true;
					}
					else if (-0.25f >= furthest)
						*state = true;
				}
			}
			else
				*state = false;
		}
	}
	else
		*state = false;
	/* The weapon and firing line can also require a crouch independently of the clump. */
	actor->should_crouch_at_rest = actor->should_crouch_at_rest | (*(bool *)actor->firing_line_flags | *state);
	return result;
}

/* ---- the ranged attack, type 0xf ---- */

// Gives ranged attack priority three when the actor has a usable weapon and can see its target.
// @retail 0x1aef40
short __stdcall actor_behavior_ranged_attack_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor_can_fire(actor_index) && actor->prop_ref_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_ref_index);
		if (prop->state >= 1 && prop->state <= 2 && prop->visibility_level >= 1)
			result = 3;
	}
	return result;
}

// Rounds to a whole number of ticks in the current floating point rounding mode.
PRIVATE __forceinline void actor_round_timer_ticks(real tick_count, short *timer)
{
    long rounded_ticks;
    __asm
    {
        fld tick_count
        fistp rounded_ticks
    }
    *timer = (short)rounded_ticks;
}

// Sets a movement delay of 0.2 seconds and schedules a dialogue attempt in three to ten seconds.
// Starts with crouching at rest suppressed if the actor is standing.
// @retail 0x1aefc0
bool __stdcall actor_behavior_ranged_attack_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = 1664525 * *seed + 1013904223;
	real random_fraction = (real)(*seed >> 16) * (1.f / 65535.f);
	real seconds = 3.0f + 7.0f * random_fraction;
	real timer = (real)g_game_time_globals->ticks_per_second * 0.2f;
	actor_round_timer_ticks(timer, &state->movement_delay_ticks);
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	actor_round_timer_ticks(ticks, &state->dialogue_delay_ticks);
	state->has_failed_search = false;
	state->needs_new_position = false;
	state->cover_pose_type = false;
	state->has_cover_goal = false;
	state->was_pose_requested = false;
	state->is_inside_minimum_range = false;
	state->suppresses_crouch = !actor->is_crouching;
	return true;
}

// Ends if the actor loses its target. With a target, a failed position search selects hold position
// (type 5). Otherwise visibility below 2 ends the attack unless the actor has a claimed position,
// follows a path and has no request for a new position.
// @retail 0x1af0a0
short __stdcall actor_behavior_ranged_attack_evaluate(long actor_index, s_slot *slot, s_slot *next_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;
	s_ranged_attack_slot *next_state = (s_ranged_attack_slot *)next_slot;
	short finished = g_actor_behavior_result_none;
	short result;

	if (actor->prop_ref_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_ref_index);
		result = g_actor_behavior_result_continue;
		if (state->has_failed_search)
		{
			/* Hold position reads +0x0c through +0x12 as needs_new_position, has_custom_settings,
			   preferred_position_flags (2), position_mode (3) and ends_on_arrival. */
			next_state->movement_delay_ticks = 3;
			next_state->dialogue_delay_ticks = 2;
			next_state->has_custom_settings = true;
			next_state->has_failed_search = true;
			next_state->needs_new_hold_position = true;
			result = 5;
		}
		else if (prop->visibility_level < 2 &&
			(REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) || !actor_is_following_path(actor_index) || state->needs_new_position))
		{
			result = finished;
		}
	}
	else
		result = finished;
	return result;
}

/* the character's settings for the weapon it holds (actor_get_current_weapon_settings); the ranges are
   reals */
struct s_weapon_entry_0f
{
	byte unknown00[0x14];
	long default_minimum_range;
	long default_maximum_range;
	byte unknown1c[0x24 - 0x1c];
	long first_override_minimum_range;
	long first_override_maximum_range;
	long second_override_minimum_range;
	long second_override_maximum_range;
};

/* The style can choose a different pair of weapon ranges. */
struct s_engagement_style_view
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x31 - 0x26];
	char weapon_range_override;
};

// Returns the weapon's minimum and maximum ranges as real values passed in longs.
// The style selects a pair by its one-based override or its default index.
// @retail 0x1af530
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range)
{
	s_weapon_entry_0f *entry = (s_weapon_entry_0f *)actor_get_current_weapon_settings(actor_index);
	bool result = false;

	if (entry)
	{
		s_engagement_style_view *style = (s_engagement_style_view *)actor_get_style(actor_index);

		*maximum_range = entry->default_maximum_range;
		*minimum_range = entry->default_minimum_range;
		if (style)
		{
			short index = style->weapon_range_override <= 0 ? style->default_index : style->weapon_range_override - 1;

			switch (index)
			{
			case 1:
				*maximum_range = entry->first_override_maximum_range;
				*minimum_range = entry->first_override_minimum_range;
				break;
			case 2:
				*maximum_range = entry->second_override_maximum_range;
				*minimum_range = entry->second_override_minimum_range;
				break;
			}
		}
		result = true;
	}
	return result;
}

/* the pose mode of a unit's actions, 7 while it peeks from cover; it is a struct to match the original's
   code */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};

// Runs the movement delay and the time to the next spoken line (0x96), which is asked for at most once in ten
// seconds for the same target. Requests the chosen cover pose once the actor has arrived.
// @retail 0x1afb30
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;

	if (state->movement_delay_ticks > 0)
	{
		state->movement_delay_ticks--;
		if (!state->movement_delay_ticks && actor->has_reached_firing_position && !actor->is_flying)
			actor_reset_movement_goal(actor_index);
	}
	state->dialogue_delay_ticks--;
	if (state->dialogue_delay_ticks <= 0)
	{
		if (actor->prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
			s_ai_prop *prop = prop_get(node->prop_index);
			long now = g_game_time_globals->game_time;
			if ((real)(now - prop->last_attack_callout_time) * g_game_time_globals->seconds_per_tick > 10.0f)
			{
				ai_dialogue_request_actor_line(0x96, actor_index, NULL, node->object_index, NONE);
				prop->last_attack_callout_time = now;
			}
		}
		state->dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 3.0f, 10.0f));
	}
	if (state->has_cover_goal && !state->was_pose_requested && state->cover_pose_type && actor_get(actor_index)->route_status == 2)
	{
		if (unit_action_get_pose_mode(actor->unit_index).value != _unit_pose_peek)
		{
			actor_request_cover_pose(actor_index, state->cover_pose_type, &state->point, true, &state->cover_facing);
			state->was_pose_requested = true;
		}
	}
}

// Requests fire at visibility level 1 or higher. Below that, the actor still uses aim mode 4 if it
// has no active path or less than 2 units left on it. Moving clears the crouch restriction.
// @retail 0x1afcf0
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;

	if (actor->prop_ref_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_ref_index);

		actor->aiming_mode = 2;
		actor->aiming_direction_type = 2;
		actor->wants_weapon_raised = true;
		if (prop->visibility_level >= 1)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = 4;
			actor->aiming_direction_type = 2;
		}
		else
		{
			if (!actor_is_following_path(actor_index) || 2.0f > actor_get_remaining_path_length(actor_index))
			{
				actor->aiming_mode = 4;
				actor->aiming_direction_type = 2;
			}
			if (actor->is_flying)
				actor->can_flight_boost = true;
		}
		if (actor->is_moving)
			state->suppresses_crouch = false;
		if (state->suppresses_crouch)
			actor->should_crouch_at_rest = false;
	}
}

/* ---- the handlers ---- */

/* The children of the combat group, in the order they are tried: the type, whether it may interrupt a running
   child, and a timer. Only vehicle boarding (0x50) has a timer; it is tried at most once a second. */
s_slot_child g_actor_behavior_combat_child_table[27] =
{
	{0x2e, 1, NONE, {0}, 0.0f, 0, 0},
	{0x30, 1, NONE, {0}, 0.0f, 0, 0},
	{0x55, 1, NONE, {0}, 0.0f, 0, 0},
	{0x56, 1, NONE, {0}, 0.0f, 0, 0},
	{0x57, 1, NONE, {0}, 0.0f, 0, 0},
	{0x35, 1, NONE, {0}, 0.0f, 0, 0},
	{0x34, 1, NONE, {0}, 0.0f, 0, 0},
	{0x15, 1, NONE, {0}, 0.0f, 0, 0},
	{0x50, 1, 13, {0}, 1.0f, 0, 0},
	{0x33, 1, NONE, {0}, 0.0f, 0, 0},
	{0x13, 1, NONE, {0}, 0.0f, 0, 0},
	{0x14, 1, NONE, {0}, 0.0f, 0, 0},
	{0x12, 1, NONE, {0}, 0.0f, 0, 0},
	{0x4f, 1, NONE, {0}, 0.0f, 0, 0},
	{0x11, 1, NONE, {0}, 0.0f, 0, 0},
	{0x10, 1, NONE, {0}, 0.0f, 0, 0},
	{0x31, 1, NONE, {0}, 0.0f, 0, 0},
	{0xf, 1, NONE, {0}, 0.0f, 0, 0},
	{0x58, 1, NONE, {0}, 0.0f, 0, 0},
	{0x52, 1, NONE, {0}, 0.0f, 0, 0},
	{0x51, 1, NONE, {0}, 0.0f, 0, 0},
	{0x1b, 1, NONE, {0}, 0.0f, 0, 0},
	{0x22, 1, NONE, {0}, 0.0f, 0, 0},
	{0x16, 1, NONE, {0}, 0.0f, 0, 0},
	{0x5f, 0, NONE, {0}, 0.0f, 0, 0},
	{0x60, 1, NONE, {0}, 0.0f, 0, 0},
	{0x5, 1, NONE, {0}, 0.0f, 0, 0},
};

/* The actor states in which the group may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for an
   actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_combat_mask = 0x1ffc;

s_slot_handler_1 g_actor_behavior_combat =
{
	{
		0xe, 1, 0, -2, 0,
		actor_behavior_combat_priority, actor_behavior_combat_evaluate, actor_behavior_combat_start, 0, 1, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_combat_choose, 27, g_actor_behavior_combat_child_table
};
static c_slot_mask_initializer actor_combat_initialize_mask(g_actor_behavior_combat.head.mask, g_actor_behavior_combat_mask);

/* the same for the ranged attack, which a driver cannot use */
long g_actor_behavior_ranged_attack_mask = 0x17f8;

s_slot_handler_2 g_actor_behavior_ranged_attack =
{
	{
		0xf, 2, 0, -2, 0,
		actor_behavior_ranged_attack_priority, (t_slot_evaluate)actor_behavior_ranged_attack_evaluate, actor_behavior_ranged_attack_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_ranged_attack_move, actor_behavior_ranged_attack_tick, actor_behavior_ranged_attack_control
};
static c_slot_mask_initializer actor_ranged_attack_initialize_mask(g_actor_behavior_ranged_attack.head.mask, g_actor_behavior_ranged_attack_mask);

struct s_firing_target_motion
{
	byte field_0[4];
	real field_4;
	byte field_8[0x24 - 8];
	short field_24;
	byte field_26[0x5c - 0x26];
};

/* the part of a target's observed state that the line of fire needs */
struct s_firing_target_location
{
	byte field_0[0x2c];
	short cluster_index;
	byte field_2e[2];
	point3f sight_point;
};

struct s_firing_target_header
{
	byte field_0[3];
	byte object_kind;
	byte field_4[4];
	s_ai_object *target_datum;
};

struct s_firing_target_parent
{
	byte field_0[0x14];
	long parent_index;
};

struct s_firing_structure_leaves
{
	byte field_0[0x30];
	byte *bsp_leaf_table;
};

// Returns 0 for a clear line and 4 for a blocked one, except that a hit in the first unit of a line
// at least one unit long scores 2. Mode 0 starts 0.05 units above the firing position. Other modes use
// the predicted aim origin. The original samples the target's motion but does not use the result.
// @retail 0x1af5c0
short actor_rate_line_of_fire(long actor_index, long prop_ref_index, point3f const *firing_position, long aim_mode)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop = prop_node_get(prop_ref_index);
	s_firing_target_location *target_location = (s_firing_target_location *)prop_state_get_from_ref((s_prop_datum *)prop);
	long target_object_index = prop->object_index;
	s_firing_target_header *target_header = &((s_firing_target_header *)g_object_headers->data)[target_object_index & 0xffff];
	s_ai_object *target_object = target_header->target_datum;
	s_firing_target_motion target_motion;
	long ignored_object_index;
	point3f position;
	long cluster_index = NONE;
	{
	point3f base_position = *firing_position;

	prop_sample_object_motion(target_object_index, (s_object_motion_view *)&target_motion);
	target_object_index = prop->object_index;
	target_header = &((s_firing_target_header *)g_object_headers->data)[target_object_index & 0xffff];
	if (target_header->object_kind == _object_kind_biped && ((s_firing_target_parent *)target_object)->parent_index != NONE)
		ignored_object_index = object_get_controlling_parent(((s_firing_target_parent *)target_object)->parent_index);
	else
		ignored_object_index = object_get_controlling_parent(target_object_index);
	if ((short)aim_mode == 0)
	{
		position = base_position;
		position.z += 0.05f;
	}
	else
		actor_predict_aim_origin(actor->unit_index, aim_mode, &base_position, NULL, NULL, &position);
	}
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &position);
	if (leaf_index != NONE)
		cluster_index = *(short *)(((s_firing_structure_leaves *)g_loaded_level_section)->bsp_leaf_table + leaf_index * 8);
	return ai_rate_line_of_sight((short)cluster_index, &position, &target_location->sight_point, target_location->cluster_index, ignored_object_index, 0, false,
		actor->vehicle_index != NONE, true, NULL);
}
