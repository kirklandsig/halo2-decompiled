#include <string.h>
// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_MELEE.CPP: the slot handlers of types 0x42, 0x18, 0x19, 0x10 and
   0x11 (g_actor_behavior_aggression, 0x47da7c..0x47db48) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "vector_products.h"
#include "vector2f_products.h"

/* the actor's tag entry actor_get_character_melee_settings returns (0x40 bytes) */
struct s_actor_tag_entry
{
	byte flags;
	byte unknown01[3];
	real attack_start_distance;
	real attack_probability;
	real strike_distance;
	byte unknown10[0x18 - 0x10];
	real attack_cooldown_time;
	real minimum_leap_distance;
	real maximum_leap_distance;
	real leap_probability;
	byte unknown28[0x34 - 0x28];
	real leap_cooldown_time;
	byte unknown38[0x40 - 0x38];
};

/* the state of the slots of types 0x10 and 0x11 */
struct s_slot_10
{
	s_slot_header header;
	long time;
	short next_type;
	bool has_started_strike;
	byte unknown13[0x17 - 0x13];
	bool has_leaped;
	bool is_leap_pending;
	byte unknown19;
	short grounded_ticks;
	s_path_node_position launch_parameters;
	byte unknown2c[0x40 - 0x2c];
};

struct s_prop_datum_view
{
	byte unknown00[0x27];
	char visibility_level;
	real distance;
	byte unknown2c[0x3c - 0x2c];
};

struct s_prop_state_64
{
	byte unknown00[0x64];
	bool is_flying;
};

real random_draw_fraction(dword *seed);
void *actor_get_character_melee_settings(long actor_index);
real ai_probability_per_tick(real fraction);
bool __stdcall actor_melee_initialize_attack(long actor_index, s_slot *slot, bool flag);
short __stdcall actor_behavior_melee_priority(long actor_index);
bool __stdcall actor_behavior_melee_move(long arg_0, s_slot *arg_1);
bool __stdcall actor_behavior_leap_melee_move(long arg_0, s_slot *arg_1);
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot);

static inline bool actor_function_50c(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	return actor->has_valid_path && actor->route_status == 1;
}

/* ---- slot type 0x42 ---- */

// Enables a combat mode that favors melee attacks and prevents the actor from evading threats.
// @retail 0x1a9b50
short __stdcall actor_behavior_aggression_trigger(long actor_index, s_slot *slot)
{
	actor_set_aggressive_pursuit(actor_index, true);
	return g_actor_behavior_result_none;
}

/* ---- slot type 0x18 ---- */

// Enables aggressive pursuit when no other actor of the same kind remains in the clump.
// @retail 0x1a9bc0
short __stdcall actor_behavior_lone_aggression_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index != NONE)
	{
		long other_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		s_actor_view *other;
		do
		{
			if (other_index == NONE)
			{
				actor_set_aggressive_pursuit(actor_index, true);
				break;
			}
			other = actor_get(other_index);
			other_index = other->next_index;
		} while (other == actor || other->behavior_class != actor->behavior_class);
	}
	return g_actor_behavior_result_none;
}

/* ---- slot type 0x19 ---- */

// Enables aggressive pursuit in response to a threat and sometimes skips the initial flinch.
// @retail 0x1a9c50
short __stdcall actor_behavior_threat_aggression_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->hazard_type != 0 && actor->is_hazard_attached)
	{
		actor_set_aggressive_pursuit(actor_index, true);
		if (!actor->has_handled_pursuit_action)
		{
			dword *seed = &g_random_seeds->deterministic_seed;
			*seed = 1664525 * *seed + 1013904223;
			if (0.5f > (real)(*seed >> 16) * (1.f / 65535.f))
				actor->has_handled_pursuit_action = true;
		}
	}
	return g_actor_behavior_result_none;
}

/* ---- slot types 0x10 and 0x11 ---- */

// Switches to the requested behavior if enabled or ends the attack once the unit commits to a strike.
// @retail 0x1a9cf0
short __stdcall actor_behavior_melee_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_slot_10 *state = (s_slot_10 *)slot;
	short type = state->next_type;

	if (type >= 0 && type < k_slot_type_count)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			(g_actor_behavior_allowed_types[type >> 5] & (1 << (type & 31))) != 0)
		{
			result = state->next_type;
			if (result != g_actor_behavior_result_continue)
				goto local_0;
		}
	}
	if (g_actor_behavior_handler_table[state->header.type]->disabled_decision_stamp == g_actor_behavior_decision_stamp || state->has_started_strike)
		result = g_actor_behavior_result_none;
local_0:
	return result;
}

void actor_reset_movement_goal(long index);
byte actor_has_valid_route(long index);
bool __stdcall actor_hold_position(long actor_index);
void prop_mark_unreachable(long prop_index, long actor_index, bool unknown);

/* stops the actor's prop approach once the prop is out of reach */
// @retail 0x1a9d80
void actor_melee_update_approach(long actor_index, real distance, bool *approaching, bool *stopped)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_swarm && actor->can_update_path)
	{
		*stopped = false;
		if (*approaching)
		{
			actor_reset_movement_goal(actor_index);
			if (!actor_set_prop_goal(actor_index, actor->prop_index, distance, 1))
			{
				*stopped = true;
				*approaching = false;
				actor_hold_position(actor_index);
				actor_get(actor_index)->can_update_path = false;
			}
		}
	}
}

// Updates the target rating and marks whether the armed actor still has to close the distance.
// @retail 0x1a9e00
void actor_melee_update_target_score(long actor_index, real distance, bool force)
{
	if (actor_can_fire(actor_index))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (!actor->is_swarm && actor->can_update_path)
		{
			long prop_index = actor->prop_index;

			if (prop_index != NONE)
			{
				short *view = (short *)prop_view_get_by_index(prop_index);

				if (view && *view >= 6)
				{
					bool close = false;

					if (prop_node_get(prop_index)->distance > distance &&
						(force || !actor_has_valid_route(actor_index) || actor->path_destination_gap > distance))
					{
						close = true;
					}
					prop_mark_unreachable(prop_index, actor_index, close);
				}
			}
		}
	}
}
// Faces the target, cancels the crouch timer and sets the animation control while moving.
// @retail 0x1aa6e0
void __stdcall actor_behavior_melee_face_target(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	s_actor_view *local_0 = actor_get(actor_index);
	if (local_0->has_valid_path)
	{
		if (local_0->route_status == 1)
		{
			actor->firing_line_crouch_ticks = 0;
			actor->requests_precise_facing = true;
		}
		else
			actor->firing_line_crouch_ticks = 0;
	}
	else
		actor->firing_line_crouch_ticks = 0;
}

// Starts a melee attack if the actor is grounded and enables aggressive pursuit when configured.
// @retail 0x1aa990
bool __stdcall actor_behavior_melee_start(long actor_index, s_slot *slot)
{
	bool result = false;

	if (!actor_get(actor_index)->is_airborne)
	{
		result = actor_melee_initialize_attack(actor_index, slot, false);
		if (result)
		{
			s_actor_tag_entry *entry = (s_actor_tag_entry *)actor_get_character_melee_settings(actor_index);
			if (entry && (entry->flags & 2))
				actor_set_aggressive_pursuit(actor_index, true);
		}
	}
	return result;
}

// Rates a leap from the target range and state, time since the last leap and chance of attacking.
// @retail 0x1aa9f0
short __stdcall actor_behavior_leap_melee_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ai_object *unit = ai_object_get(actor->unit_index);
	s_actor_tag_entry *entry = (s_actor_tag_entry *)actor_get_character_melee_settings(actor_index);
	short result = 0;

	if (!(unit->attack_restrictions & 1) && entry && actor->prop_index != NONE &&
		entry->leap_probability >= g_math_real_zero && !actor->is_flying &&
		(actor->times[4] == NONE || (real)(g_game_time_globals->game_time - actor->times[4]) * g_game_time_globals->rate > entry->leap_cooldown_time))
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_prop_datum_view *prop = (s_prop_datum_view *)prop_node_get(actor->prop_index);
			s_prop_state_64 *state = (s_prop_state_64 *)prop_state_get_from_ref((s_prop_datum *)prop);
			if (prop->visibility_level >= 1)
			{
				if ((state->is_flying || prop->distance > entry->minimum_leap_distance) && entry->maximum_leap_distance > prop->distance)
				{
					if (state->is_flying && !actor_can_fire(actor_index))
						result = 4;
					else if (ai_probability_per_tick(entry->leap_probability) > random_draw_fraction(&g_random_seeds->deterministic_seed))
						result = 3;
				}
			}
		}
	}
	return result;
}

// Counts ticks after the leap while the actor is grounded and has yet to strike.
// @retail 0x1ab2c0
void __stdcall actor_behavior_leap_melee_tick(long actor_index, s_slot *slot)
{
	s_slot_10 *state = (s_slot_10 *)slot;

	if (state->has_leaped && !state->has_started_strike && !actor_get(actor_index)->is_airborne)
		state->grounded_ticks++;
}

// Faces the target and applies a pending leap direction and speed, resetting the strike timer.
// @retail 0x1ab300
void __stdcall actor_behavior_leap_melee_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_10 *state = (s_slot_10 *)slot;

	actor_behavior_melee_face_target(actor_index, slot);
	if (state->is_leap_pending)
	{
		actor->has_pending_jump = true;
		actor->uses_preparation_animation = true;
		actor->has_jump_direction = true;
		((dword *)&actor->jump_parameters)[0] = ((dword *)&state->launch_parameters)[0];
		((dword *)&actor->jump_parameters)[1] = ((dword *)&state->launch_parameters)[1];
		((dword *)&actor->jump_parameters)[2] = ((dword *)&state->launch_parameters)[2];
		((dword *)&actor->jump_parameters)[3] = ((dword *)&state->launch_parameters)[3];
		state->has_leaped = true;
		state->is_leap_pending = false;
		state->grounded_ticks = 0;
	}
}

// Initializes the melee state using the timing of the leap animation.
// @retail 0x1ab380
bool __stdcall actor_behavior_leap_melee_start(long actor_index, s_slot *slot)
{
	return actor_melee_initialize_attack(actor_index, slot, true);
}

// Records when the leap attack ends, so that another leap has to wait.
// @retail 0x1ab3a0
void __stdcall actor_behavior_leap_melee_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[4] = g_game_time_globals->game_time;
}

/* ---- the handlers ---- */

long g_actor_behavior_aggression_mask = 0x7e0;

// retail sets mask at start-up from the constant at g_actor_behavior_aggression_mask
s_slot_handler_0 g_actor_behavior_aggression =
{
	0x42, 0, 0, -2, 0, actor_behavior_aggression_trigger
};
static c_slot_mask_initializer actor_aggression_initialize_mask(g_actor_behavior_aggression.mask, g_actor_behavior_aggression_mask);

s_slot_handler_0 g_actor_behavior_lone_aggression =
{
	0x18, 0, 0x7ff, -2, 0, actor_behavior_lone_aggression_trigger
};

s_slot_handler_0 g_actor_behavior_threat_aggression =
{
	0x19, 0, 0x7ff, -2, 0, actor_behavior_threat_aggression_trigger
};

long g_actor_behavior_melee_mask = 0x7c0;

// retail sets mask at start-up from the constant at g_actor_behavior_melee_mask
s_slot_handler_2 g_actor_behavior_melee =
{
	{
		0x10, 2, 0, -2, 0,
		actor_behavior_melee_priority, actor_behavior_melee_evaluate, actor_behavior_melee_start, actor_behavior_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_melee_move, 0, actor_behavior_melee_face_target
};
static c_slot_mask_initializer actor_melee_initialize_mask(g_actor_behavior_melee.head.mask, g_actor_behavior_melee_mask);

long g_actor_behavior_leap_melee_mask = 0x7c0;

// retail sets mask at start-up from the constant at g_actor_behavior_leap_melee_mask
s_slot_handler_2 g_actor_behavior_leap_melee =
{
	{
		0x11, 2, 0, -2, 0,
		actor_behavior_leap_melee_priority, actor_behavior_melee_evaluate, actor_behavior_leap_melee_start, actor_behavior_leap_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_leap_melee_move, actor_behavior_leap_melee_tick, actor_behavior_leap_melee_control
};
static c_slot_mask_initializer actor_leap_melee_initialize_mask(g_actor_behavior_leap_melee.head.mask, g_actor_behavior_leap_melee_mask);

struct s_actor_melee_slot
{
	byte field_0[0xc];
	long field_c;
	short field_10;
	bool field_12;
	bool has_recovered;
	bool should_abort;
	char field_15;
	bool field_16;
	bool field_17;
	bool field_18;
	byte field_19;
	short field_1a;
	point2f field_1c;
	real field_24;
	real field_28;
	bool field_2c;
	bool approach_failed;
	bool field_2e;
	byte field_2f;
	short field_30;
	short field_32;
	real field_34;
	real field_38;
	byte field_3c[4];
};

struct s_character_melee_reach
{
	byte field_0[0xc];
	real strike_distance;
	real maximum_pursuit_distance;
	real maximum_pursuit_time;
};

struct s_melee_target_motion
{
	byte field_0[4];
	point3f position;
	byte field_10[0x1c - 0x10];
	vector3f velocity;
};

bool unit_animation_has_action(long arg_0, long arg_1, long arg_2);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long game_time_seconds_to_ticks(real arg_0);
real vector3f_normalize_get_length(vector3f *arg_0);
real normalize2d(point2f *arg_0);
extern vector2f *g_real_math_unit_i2d;

struct s_actor_melee_state
{
	long start_time;
	short next_type;
	bool has_started_strike;
	bool has_recovered;
	bool should_abort;
	char strike_type;
	bool is_attack_restricted;
	bool has_leaped;
	bool is_leap_pending;
	byte field_d;
	short grounded_ticks;
	point2f launch_direction;
	real horizontal_speed;
	real vertical_speed;
	bool is_approaching;
	bool approach_failed;
	bool can_ignore_facing;
	byte field_23;
	short strike_delay_ticks;
	short extended_strike_delay_ticks;
	real strike_reach;
	real extended_strike_reach;
};

// Pursues the target and chooses a strike from its predicted position, range and direction.
// @retail 0x1aa0d0
bool __stdcall actor_behavior_melee_move(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_character_melee_reach *local_1 = (s_character_melee_reach *)actor_get_character_melee_settings(arg_0);
	if (local_1 && !((s_actor_melee_slot *)arg_1)->has_recovered && !((s_actor_melee_slot *)arg_1)->should_abort && !((s_actor_melee_slot *)arg_1)->approach_failed)
	{
		s_actor_melee_state *local_2 = (s_actor_melee_state *)arg_1->local_variables;
		s_prop_node_view *local_3 = NULL;
		if (local_0->prop_index != NONE)
		{
			real local_4 = (real)g_game_time_globals->game_time;
			real local_5 = 3.402823466e+38f;
			local_3 = prop_node_get(local_0->prop_index);
			if (!local_2->has_started_strike)
			{
				if (!local_0->is_pursuing_aggressively && !actor_can_fire(arg_0))
					local_5 = local_1->maximum_pursuit_distance;
				if (!local_0->is_pursuing_aggressively && actor_can_fire(arg_0))
				{
					if (local_3->distance > local_5 && actor_can_fire(arg_0))
						local_2->should_abort = true;
					else if (local_4 >= (real)(local_2->start_time + game_time_seconds_to_ticks(local_1->maximum_pursuit_time)))
						local_2->should_abort = true;
					else
						local_2->is_approaching = true;
				}
				else
				{
					local_2->should_abort = false;
					local_2->is_approaching = true;
				}
			}
		}
		else
		{
			local_2->is_approaching = false;
			local_2->should_abort = true;
		}
		if (local_2->has_started_strike)
		{
			long unit_index = local_0->unit_index;
			local_2->has_recovered = !unit_animation_blocks_new_action(unit_index);
		}
		else if (local_3)
		{
			s_melee_target_motion *local_6 = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)local_3);
			s_prop_view_fields *local_7 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_3);
			long unit_index = local_0->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				vector3f const *local_8 = &local_7->direction_to_prop;
				vector3f local_9;
				if (-0.4f > dot3f(&local_7->direction_to_prop, &local_0->forward) &&
					local_1->strike_distance > local_3->distance && !local_0->is_airborne &&
					unit_animation_has_action(local_0->unit_index, 0x7000101, 0xa0005b9) && !local_2->is_attack_restricted)
				{
					local_2->strike_type = 1;
					local_9.i = -1.0f * local_8->i;
					local_9.j = -1.0f * local_8->j;
				}
				else if (0.8f > local_3->distance)
				{
					local_9 = *local_8;
					local_2->strike_type = local_2->is_attack_restricted ? 2 : 0;
				}
				else
				{
					real local_13;
					real local_10 = 0.0f;
					real local_11 = magnitude3d(&local_6->velocity);
					if (local_11 > 0.0f)
						local_10 = (1.0f + dot3f(&local_7->direction_to_prop, &local_6->velocity) / local_11) * 0.5f;
					point3f predicted;
					real local_12 = (real)local_2->strike_delay_ticks * g_game_time_globals->rate * local_10;
					point_offset_along_vector(&local_6->position, &local_6->velocity, local_12, &predicted);
					vector3d_from_points3d(&local_0->position, &predicted, &local_9);
					if (0.0f > dot3f(local_8, &local_9))
					{
						local_9 = *local_8;
						local_13 = 0.0f;
					}
					else
					{
						local_13 = vector3f_normalize_get_length(&local_9);
						if (local_13 == 0.0f)
							local_9 = *local_8;
					}
					if (local_2->strike_reach > local_13)
						local_2->strike_type = local_2->is_attack_restricted ? 2 : 0;
					else if (local_2->extended_strike_reach > 0.0f && !local_2->is_attack_restricted)
					{
						vector3f local_14;
						point3f predicted2;
						local_12 = (real)local_2->extended_strike_delay_ticks * g_game_time_globals->rate * local_10;
						point_offset_along_vector(&local_6->position, &local_6->velocity, local_12, &predicted2);
						vector3d_from_points3d(&local_0->position, &predicted2, &local_14);
						if (!(local_2->extended_strike_reach > vector3f_normalize_get_length(&local_14)))
							goto local_15;
						local_2->strike_type = 3;
						local_9 = local_14;
					}
					else
						goto local_15;
				}
				if (!local_2->can_ignore_facing && (local_2->strike_type == 0 || local_2->strike_type == 2 || local_2->strike_type == 3))
				{
					vector2f local_16 = *(vector2f *)&local_9;
					if (normalize2d((point2f *)&local_16) > 0.0f && 0.866025388f > dot_product2d((vector2f const *)&local_0->forward, &local_16))
						goto local_15;
				}
				s_unit_request local_17;
				memset(&local_17, 0, sizeof(local_17));
				local_17.melee_animation.animation_variant = local_2->strike_type;
				local_17.type = 0x1a;
				*(point2f *)(local_17.arguments + 4) = *(point2f *)&local_9;
				local_17.melee_animation.has_melee_facing = true;
				point2f *local_18 = (point2f *)(local_17.arguments + 4);
				if (normalize2d(local_18) == 0.0f)
				{
					*local_18 = *(point2f *)&local_0->forward;
					if (normalize2d(local_18) == 0.0f)
						*local_18 = *(point2f const *)g_real_math_unit_i2d;
				}
				if (unit_request_dispatch(local_0->unit_index, &local_17))
				{
					unit_submit_entry_request(0x12, NONE, local_0->unit_index, 0xd, NULL);
					local_2->has_started_strike = true;
				}
			}
		}
	local_15:
		if (local_2->has_started_strike)
		{
			local_2->approach_failed = false;
			actor_hold_position(arg_0);
		}
		else
			actor_melee_update_approach(arg_0, local_1->strike_distance, &local_2->is_approaching, &local_2->approach_failed);
		if (!local_2->has_started_strike)
			actor_melee_update_target_score(arg_0, local_1->strike_distance, local_2->approach_failed);
		if (!local_2->should_abort && !local_2->has_recovered && !local_2->approach_failed)
		{
			return true;
		}
	}
	return false;
}

bool prop_is_marked_unreachable(long arg_0);
bool projectile_solve_ballistic_arc(real arg_0, real arg_1, point3f const *arg_2, point3f const *arg_3,
	real *arg_4, real const *arg_5, real const *arg_6, bool arg_7, vector3f *arg_8,
	real *arg_9, real *arg_10, real *arg_11, real *arg_12, real *arg_13);

struct s_character_leap_melee_settings
{
	byte field_0[0x10];
	real maximum_pursuit_distance;
	real maximum_pursuit_time;
	real field_18;
	real minimum_leap_distance;
	real maximum_leap_distance;
	real field_24;
	real launch_speed;
	real maximum_launch_speed;
};

static __forceinline long real_to_long(real value);


// Closes on the target, computes a launch arc and requests a melee strike when in reach.
// @retail 0x1aab50
bool __stdcall actor_behavior_leap_melee_move(long arg_0, s_slot *arg_1)
{
	bool local_2;
	if (((s_actor_melee_slot *)arg_1)->has_recovered)
		local_2 = false;
	else
	{
		local_2 = !((s_actor_melee_slot *)arg_1)->should_abort && !((s_actor_melee_slot *)arg_1)->approach_failed;
		if (local_2)
		{
			s_actor_melee_state *data = (s_actor_melee_state *)arg_1->local_variables;
			s_actor_view *local_1 = actor_get(arg_0);
			s_character_leap_melee_settings *local_3 = (s_character_leap_melee_settings *)actor_get_character_melee_settings(arg_0);
			s_prop_node_view *local_4 = NULL;
			if (local_3)
			{
				if (local_1->prop_index != NONE)
				{
					local_4 = prop_node_get(local_1->prop_index);
					real local_5 = 3.402823466e+38f;
					bool local_6 = true;
					if (!data->has_started_strike && !data->has_leaped && !data->is_leap_pending)
					{
						if (local_1->is_pursuing_aggressively || !actor_can_fire(arg_0))
							local_5 = local_3->maximum_pursuit_distance;
						if (local_4->distance > local_5 && actor_can_fire(arg_0))
						{
							data->should_abort = true;
							goto local_7;
						}
					}
					else
						local_6 = false;
					data->is_approaching = true;
					if (local_6 && !((s_prop_state_64 *)prop_state_get_from_ref((s_prop_datum *)local_4))->is_flying && local_3->minimum_leap_distance > local_4->distance)
					{
						data->next_type = 0x10;
						data->should_abort = true;
					}
				}
				else
					data->is_approaching = false;
			}
		local_7:
			if (data->has_started_strike)
				data->has_recovered = local_1->unit_index == NONE || !unit_animation_blocks_new_action(local_1->unit_index);
			else if (!data->is_leap_pending)
			{
				s_melee_target_motion *local_8 = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)local_4);
				s_prop_view_fields *local_9 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_4);
				bool local_10 = false;
				vector3f local_11;
				if (0.8f > local_4->distance)
				{
					local_11 = local_9->direction_to_prop;
					local_10 = true;
				}
				else
				{
					real local_12 = (real)sqrt(length_sq3f(&local_8->velocity));
					s_ai_object *object = ai_object_get(local_1->unit_index);
					real local_14 = 0.0f;
					if (local_12 > 0.0f)
						local_14 = (1.0f + dot3f(&local_8->velocity, &local_9->direction_to_prop) / local_12) * 0.5f;
					long local_15 = data->strike_delay_ticks;
					point3f predicted;
					point_offset_along_vector(&local_8->position, &local_8->velocity, (real)local_15 * g_game_time_globals->rate * local_14, &predicted);
					vector3d_from_points3d(&local_1->position, &predicted, &local_11);
					real local_17;
					if (0.0f > dot3f(&local_9->direction_to_prop, &local_11))
					{
						local_17 = 0.0f;
						local_11 = local_9->direction_to_prop;
					}
					else
					{
						local_17 = vector3f_normalize_get_length(&local_11);
						if (local_17 == 0.0f)
							local_11 = local_9->direction_to_prop;
					}
					if (!data->has_leaped)
					{
						if (local_3->minimum_leap_distance > local_17 && !prop_is_marked_unreachable(local_1->prop_index) && !((s_prop_state_64 *)local_8)->is_flying)
						{
							data->should_abort = true;
						}
						else if (local_3->maximum_leap_distance > local_17)
						{
							real speed = local_3->launch_speed;
							real local_19;
							real local_20;
							real minimum_speed;
							vector3f local_22;
							if (projectile_solve_ballistic_arc(speed, 1.0f, &local_1->position, &local_8->position, &minimum_speed, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20) ||
								(local_3->maximum_launch_speed > minimum_speed && projectile_solve_ballistic_arc(minimum_speed + 0.03f, 1.0f, &local_1->position, &local_8->position, NULL, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20)))
							{
								if (normalize2d((point2f *)&local_22) == 0.0f)
								{
									local_22 = local_1->forward;
									if (normalize2d((point2f *)&local_22) == 0.0f)
										local_22 = *g_real_math_forward3d;
								}
								data->horizontal_speed = local_20;
								data->is_leap_pending = true;
								data->launch_direction = *(point2f *)&local_22;
								data->vertical_speed = local_19;
							}
						}
					}
					else if (data->can_ignore_facing)
					{
						if (data->strike_reach > local_17)
							local_10 = true;
						else if (0.0f > local_17)
						{
							vector3f rel_vel;
							vector3d_from_points3d((point3f const *)&object->velocity, (point3f const *)&local_8->velocity, &rel_vel);
							if (dot3f(&rel_vel, &local_11) > 0.7f)
								local_10 = true;
						}
					}
					else
					{
						if (0.5f > local_17 - dot3f(&local_11, &object->velocity) * (real)local_15 * g_game_time_globals->rate)
							local_10 = true;
					}
				}
				if (data->is_leap_pending || (local_10 && !data->can_ignore_facing))
				{
					point2f local_25 = *(point2f const *)&local_11;
					if (normalize2d(&local_25) > 0.0f)
					{
						real local_26 = data->has_leaped ? 0.0f : 0.95f;
						if (local_26 > local_1->forward.i * local_25.x + local_1->forward.j * local_25.y)
						{
							data->is_leap_pending = false;
							goto local_27;
						}
					}
				}
				if (local_10)
				{
					s_unit_request local_28;
					memset(&local_28, 0, sizeof(local_28));
					local_28.melee_animation.animation_variant = 0;
					local_28.type = 0x1a;
					point2f *local_29 = (point2f *)(local_28.arguments + 4);
					*local_29 = *(point2f *)&local_11;
					local_28.melee_animation.has_melee_facing = true;
					if (normalize2d(local_29) == 0.0f)
					{
						*local_29 = *(point2f *)&local_1->forward;
						if (normalize2d(local_29) == 0.0f)
							*local_29 = *(point2f const *)g_real_math_unit_i2d;
					}
					if (unit_request_dispatch(local_1->unit_index, &local_28))
					{
						unit_submit_entry_request(0x13, NONE, local_1->unit_index, 0xd, NULL);
						data->has_started_strike = true;
					}
				}
			}
		local_27:
			long local_30 = g_game_time_globals->game_time;
			if (!data->has_started_strike && !data->is_leap_pending)
			{
				if (data->has_leaped)
				{
					if ((real)data->grounded_ticks * g_game_time_globals->rate > 0.5f)
						data->should_abort = true;
				}
				else
				{
					long local_32 = real_to_long((real)g_game_time_globals->ticks_per_second * local_3->maximum_pursuit_time);
					if (local_30 >= data->start_time + local_32)
						data->should_abort = true;
				}
			}
			if (!data->has_started_strike && !data->has_leaped && !data->is_leap_pending)
				actor_melee_update_approach(arg_0, local_3->minimum_leap_distance, &data->is_approaching, &data->approach_failed);
			else
				actor_hold_position(arg_0);
			if (!data->has_leaped && !data->is_leap_pending && !data->has_started_strike)
				actor_melee_update_target_score(arg_0, data->strike_reach, data->approach_failed);
		}
	}
	return local_2;
}

// Rates a melee attack from weapon state, target direction, range, recovery time and chance.
// @retail 0x1a9ec0
short __stdcall actor_behavior_melee_priority(long arg_0)
{
	extern long game_time_clock_tick_count(void);
	s_actor_view *local_0 = actor_get(arg_0);
	s_actor_tag_entry *local_1 = (s_actor_tag_entry *)actor_get_character_melee_settings(arg_0);
	long local_2 = 0;
	if (local_1 && local_0->prop_index != NONE && !prop_is_marked_unreachable(local_0->prop_index))
	{
		long unit_index = local_0->unit_index;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_ai_object *local_3 = ai_object_get(local_0->unit_index);
			if (!(local_3->attack_restrictions & 1) || (!(local_3->attack_restrictions & 2) && (local_1->flags & 1)))
			{
				s_prop_node_view *local_4 = prop_node_get(local_0->prop_index);
				s_prop_state_view *local_5 = (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)local_4);
				s_prop_view_fields *local_6 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_4);
				vector3f const *facing = &local_0->forward;
				if ((local_0->is_flying || !((s_prop_state_64 *)local_5)->is_flying) && local_4->visibility >= 1)
				{
					if (local_0->is_pursuing_aggressively)
						local_2 = 3;
					else
					{
						bool choose_four = !actor_can_fire(arg_0) || (local_6 && local_1->strike_distance > local_4->distance &&
							-0.4f > local_6->direction_to_prop.k * facing->k + local_6->direction_to_prop.j * facing->j + local_6->direction_to_prop.i * facing->i &&
							!local_0->is_airborne && unit_animation_has_action(local_0->unit_index, 0x7000101, 0xa0005b9));
						if (choose_four)
						{
							local_2 = 4;
						}
						else if (local_5->vehicle_index == NONE && local_1->attack_start_distance >= local_4->distance &&
							(local_0->times[3] == NONE || (real)(game_time_clock_tick_count() - local_0->times[3]) * g_game_time_globals->rate > game_get_campaign_modifier(0x15) * local_1->attack_cooldown_time))
						{
							real local_8 = ai_probability_per_tick(local_1->attack_probability);
							if (local_8 > random_draw_fraction(&g_random_seeds->deterministic_seed))
								local_2 = 3;
						}
					}
				}
			}
		}
	}
	return (short)local_2;
}

bool unit_animation_get_timing(long arg_0, long arg_1, long arg_2, short *arg_3, real *arg_4, short *arg_5, real *arg_6);
long character_movement_settings_get(long arg_0);

struct s_melee_character_radius
{
	byte field_0[4];
	real radius;
};

// Resets attack state, finds strike times and reach from animations and signals the attack.
// @retail 0x1aa750
bool __stdcall actor_melee_initialize_attack(long arg_0, s_slot *arg_1, bool arg_2)
{
	bool local_11;
	s_actor_view *local_0 = actor_get(arg_0);
	s_character_melee_reach *local_1 = (s_character_melee_reach *)actor_get_character_melee_settings(arg_0);
	s_actor_melee_state *local_3 = (s_actor_melee_state *)((byte *)arg_1 + 0xc);
	s_ai_object *local_2 = ai_object_get(local_0->unit_index);
	local_11 = false;
	if (!((local_2->attack_restrictions & 1) && ((local_2->attack_restrictions & 2) || !(*(byte *)local_1 & 1))))
	{
		short local_4 = 0;
		short local_5 = 0;
		real local_6 = 0.0f;
		real local_7 = 0.0f;
		memset(local_3, 0, 0x30);
		local_3->start_time = g_game_time_globals->game_time;
		local_3->next_type = NONE;
		local_3->is_attack_restricted = (local_2->attack_restrictions & 1) != 0;
		local_3->extended_strike_delay_ticks = 0;
		local_3->extended_strike_reach = 0.0f;
		if (local_1)
		{
			local_3->strike_reach = local_1->strike_distance;
			long unit_index = local_0->unit_index;
			long local_8 = arg_2 ? 0xa000040 : local_3->is_attack_restricted ? 0xe00067d : 0x500000a;
			if (unit_animation_get_timing(unit_index, 0x7000101, local_8, &local_4, &local_6, &local_5, &local_7))
			{
				short local_16 = local_4;
				if (local_16 == NONE)
				{
					if (arg_2)
					{
						local_6 = 0.0f;
						local_16 = 0;
					}
					else
					{
						local_16 = local_5 / 2;
						local_6 = local_7 * 0.5f;
					}
				}
				local_3->strike_delay_ticks = local_16;
			}
			else
				local_3->strike_delay_ticks = 0;
			local_3->strike_type = 0;
			if (local_0->prop_index != NONE)
				ai_dialogue_request_actor_line(0x1f, arg_0, NULL, prop_node_get(local_0->prop_index)->object_index, NONE);
			if (!arg_2)
			{
				s_melee_character_radius *local_9 = (s_melee_character_radius *)character_movement_settings_get(local_0->character_index);
				real local_10 = 0.0f;
				if (local_9)
					local_10 = local_9->radius + 0.2f;
				local_10 += local_6;
				local_3->strike_reach = local_3->strike_reach > local_10 ? local_3->strike_reach : local_10;
				local_8 = local_3->is_attack_restricted ? 0xe00067d : 0xc0006cd;
				real local_15 = 0.0f;
				short local_14;
				real local_13;
				short local_12 = 0;
				unit_index = local_0->unit_index;
				if (unit_animation_get_timing(unit_index, 0x7000101, local_8, &local_12, &local_13, &local_14, &local_15))
				{
					local_3->extended_strike_delay_ticks = local_12;
					local_3->extended_strike_reach = local_15;
				}
			}
			local_11 = true;
		}
	}
	return local_11;
}
