// @flags /O2 /Ob1 /arch:SSE /Gr
/* The combat behavior group (type 0xe), which picks among the ways to fight, and the ranged attack behavior
   (type 0xf), which takes up firing positions and shoots at a visible target. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "structure_cluster_visibility.h"
#include "props.h"

/* what the combat group keeps in its slot */
struct s_slot_0e
{
	s_slot_header header;
	bool should_crouch;
	byte unknown0d[0x40 - 0xd];
};

/* In ranged attack, ticks counts down to a dialogue attempt and timer to the end of the movement delay.
   In s_actor_firing_position_state, is_shot_obstructed here is called needs_new_position, and
   suppresses_crouch shares its byte with is_fire_line_blocked. */
struct s_slot_0f
{
	s_slot_header header;
	bool needs_position_search;
	bool has_position_filter;
	short ticks;
	short timer;
	bool position_search_failed;
	bool is_shot_obstructed;
	bool is_inside_minimum_range;
	bool suppresses_crouch;
	bool has_cover_goal;
	bool was_pose_requested;
	s_path_node_position point;
	vector3f facing;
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

bool actor_is_following_path(long index);
void actor_reset_movement_goal(long index);
bool actor_request_cover_pose(long actor_index, short unknown, s_path_node_position const *point, bool face_prop, vector3f const *facing);
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument active);
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot);

/* ---- the combat group, type 0xe ---- */

// Gives combat priority three when the current target is an enemy (a prop of type 1).
// @retail 0x1aeb60
short __stdcall actor_behavior_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE && prop_node_get(actor->prop_index)->type == 1)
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

short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument active);
short actor_behavior_find_level(long owner_index, short type);
real vector3f_normalize_get_length(vector3f *vector);
struct s_clump_object_view;
s_clump_object_view *clump_advance_member_walk(s_iterator *iterator);

// Picks a combat action by priority. A resting actor on foot can start crouching for its clump when
// the target is over 2.5 units away. It needs another fighter outside a vehicle within 3 units, and
// all such clump members must be at least 0.25 units behind it along the target direction.
// @retail 0x1aec30
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, active);
	long prop_index = actor->prop_index;
	if (prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_index);
		if (result != g_actor_behavior_result_none && node->state >= 1 && node->state <= 2)
			*(short *)((byte *)actor + 0x306) = 0;
	}
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		byte *entry = (byte *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
		if (entry && (*entry & 2))
			actor->should_crouch_at_rest = true;
	}
	bool *state = &((s_slot_0e *)((byte *)actor + 0x90 + level * sizeof(s_slot)))->should_crouch;
	if (!actor->is_moving && actor->clump_object_index != NONE && !actor->is_flying && actor->vehicle_index == NONE && prop_index != NONE)
	{
		if (actor->can_update_path)
		{
			s_prop_state_view *prop = prop_node_state(prop_node_get(prop_index));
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
				clump_actor_iterator_begin(actor->clump_object_index, &iterator);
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

	if (actor_can_fire(actor_index) && actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);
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
	s_slot_0f *state = (s_slot_0f *)slot;
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = 1664525 * *seed + 1013904223;
	real random_fraction = (real)(*seed >> 16) * (1.f / 65535.f);
	real seconds = 3.0f + 7.0f * random_fraction;
	real timer = (real)g_game_time_globals->ticks_per_second * 0.2f;
	actor_round_timer_ticks(timer, &state->timer);
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	actor_round_timer_ticks(ticks, &state->ticks);
	state->position_search_failed = false;
	state->is_shot_obstructed = false;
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
	s_slot_0f *state = (s_slot_0f *)slot;
	s_slot_0f *next_state = (s_slot_0f *)next_slot;
	short finished = g_actor_behavior_result_none;
	short result;

	if (actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);
		result = g_actor_behavior_result_continue;
		if (state->position_search_failed)
		{
			/* the next behavior reads these as its own: position mode 3, and it ends when the actor
			   arrives */
			next_state->timer = 3;
			next_state->ticks = 2;
			next_state->has_position_filter = true;
			next_state->position_search_failed = true;
			next_state->needs_position_search = true;
			result = 5;
		}
		else if (prop->visibility_level < 2 &&
			(REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) || !actor_is_following_path(actor_index) || state->is_shot_obstructed))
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
	long minimum_range;
	long maximum_range;
	byte unknown1c[0x24 - 0x1c];
	long first_variant_minimum_range;
	long first_variant_maximum_range;
	long second_variant_minimum_range;
	long second_variant_maximum_range;
};

/* the actor's character variant (actor_get_character_variant) */
struct s_squad_variant_0f
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x31 - 0x26];
	char weapon_range_override;
};

real actor_get_remaining_path_length(long actor_index);
void *actor_get_character_variant(long actor_index);

// Gives the near range (b) and the far range (a) for the current weapon, reals passed as longs. A character
// variant may pick another pair: its weapon_range_override counts the three pairs from 1.
// Nonpositive values use default_index. Returns false if the weapon has no settings.
// @retail 0x1af530
bool actor_lookup_engagement_limits(long actor_index, long *b, long *a)
{
	s_weapon_entry_0f *entry = (s_weapon_entry_0f *)actor_get_current_weapon_settings(actor_index);
	bool result = false;

	if (entry)
	{
		s_squad_variant_0f *variant = (s_squad_variant_0f *)actor_get_character_variant(actor_index);

		*a = entry->maximum_range;
		*b = entry->minimum_range;
		if (variant)
		{
			short index = variant->weapon_range_override <= 0 ? variant->default_index : variant->weapon_range_override - 1;

			switch (index)
			{
			case 1:
				*a = entry->first_variant_maximum_range;
				*b = entry->first_variant_minimum_range;
				break;
			case 2:
				*a = entry->second_variant_maximum_range;
				*b = entry->second_variant_minimum_range;
				break;
			}
		}
		result = true;
	}
	return result;
}

static __forceinline long real_to_long(real value);
/* the pose mode of a unit's actions, 7 while it peeks from cover; it is a struct to match the original's
   code */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);

// Runs the movement delay and the time to the next spoken line (0x96), which is asked for at most once in ten
// seconds for the same target. Requests the chosen cover pose once the actor has arrived.
// @retail 0x1afb30
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0f *state = (s_slot_0f *)slot;

	if (state->timer > 0)
	{
		state->timer--;
		if (!state->timer && actor->has_reached_firing_position && !actor->is_flying)
			actor_reset_movement_goal(actor_index);
	}
	state->ticks--;
	if (state->ticks <= 0)
	{
		if (actor->prop_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);
			s_ai_prop *prop = prop_get(node->prop_index);
			long now = g_game_time_globals->game_time;
			if ((real)(now - prop->last_attack_callout_time) * g_game_time_globals->rate > 10.0f)
			{
				ai_dialogue_request_actor_line(0x96, actor_index, NULL, node->object_index, NONE);
				prop->last_attack_callout_time = now;
			}
		}
		state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 3.0f, 10.0f));
	}
	if (state->has_cover_goal && !state->was_pose_requested && state->cover_pose_type && actor_get(actor_index)->route_status == 2)
	{
		if (unit_action_get_pose_mode(actor->unit_index).value != 7)
		{
			actor_request_cover_pose(actor_index, state->cover_pose_type, &state->point, true, &state->facing);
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
	s_slot_0f *state = (s_slot_0f *)slot;

	if (actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);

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

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
long object_get_controlling_parent(long object_index);
struct s_object_motion_view;
void prop_sample_object_motion(long object_index, s_object_motion_view *result);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference, void const *facing, void const *offsets, point3f *position);
struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector, long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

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

short __stdcall ai_rate_line_of_sight(short origin_cluster_index, point3f const *origin, point3f const *target, short target_cluster_index,
 long ignore_object_index, long extra_trace_mode, bool ignores_breakable_surfaces, bool is_in_vehicle, bool accepts_any_hit, long *blocking_object_index);

// Returns 0 for a clear line and 4 for a blocked one, except that a hit in the first unit of a line
// at least one unit long scores 2. Mode 0 starts 0.05 units above the firing position. Other modes use
// the predicted aim origin. The original samples the target's motion but does not use the result.
// @retail 0x1af5c0
short actor_rate_line_of_fire(long actor_index, long prop_index, point3f const *firing_position, long aim_mode)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop = prop_node_get(prop_index);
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
	if (target_header->object_kind == 0 && ((s_firing_target_parent *)target_object)->parent_index != NONE)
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
