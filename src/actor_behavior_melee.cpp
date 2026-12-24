// @flags /O2 /arch:SSE /Gr
/* Melee attacks of actors: the melee behavior (type 0x10), which runs up to the target and strikes it, the
   leap melee (0x11), which jumps at it, and three triggers that make an actor pursue its target aggressively
   (0x42, 0x18 and 0x19). */

#include <string.h>
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "vector_products.h"
#include "vector2f_products.h"

/* The character's melee settings (actor_get_character_melee_settings); s_character_melee_reach and
   s_character_leap_melee_settings are other views of them. Times are in seconds, probabilities per second.
   Bit 0 of flags allows melee while the unit's attacks are restricted, bit 1 brings aggressive pursuit. */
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

/* The state of the melee and leap melee behaviors with its slot header. s_actor_melee_slot is another view of
   it, and s_actor_melee_state is the same state without the header. */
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
bool __stdcall actor_behavior_melee_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_leap_melee_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot);

static inline bool actor_function_50c(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	return actor->has_valid_path && actor->route_status == 1;
}

/* ---- type 0x42, aggression ---- */

// Enables aggressive pursuit, which favors melee attacks and keeps the actor from evading threats.
// @retail 0x1a9b50
short __stdcall actor_behavior_aggression_trigger(long actor_index, s_slot *slot)
{
	actor_set_aggressive_pursuit(actor_index, true);
	return g_actor_behavior_result_none;
}

/* ---- type 0x18, lone aggression ---- */

// Enables aggressive pursuit when no other actor of the same behavior class remains in the clump.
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

/* ---- type 0x19, threat aggression ---- */

// Enables aggressive pursuit when a hazard is attached to the actor. Half of the time it also sets
// has_handled_pursuit_action.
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

/* ---- types 0x10 and 0x11, melee and leap melee ---- */

// Switches to the behavior next_type names if that is enabled. Otherwise the attack ends once the strike has
// started or its behavior is barred for this decision.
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
				goto done;
		}
	}
	if (g_actor_behavior_handler_table[state->header.type]->disabled_decision_stamp == g_actor_behavior_decision_stamp || state->has_started_strike)
		result = g_actor_behavior_result_none;
done:
	return result;
}

void actor_reset_movement_goal(long index);
byte actor_has_valid_route(long index);
bool __stdcall actor_hold_position(long actor_index);
void prop_mark_unreachable(long prop_index, long actor_index, bool unknown);

// Renews the approach to the target, to the given distance, when the path may be updated. If no such goal can
// be set, the approach ends, stopped is set and the actor holds its position.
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

// For an actor that can fire and update its path, rescores targets of threat level 6 or higher.
// Marks an out-of-range target unreachable if forced or if no valid route gets close enough.
// Otherwise clears the mark. Swarms skip this check.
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

// Faces the target and cancels the crouch timer; while moving along a path, the actor faces precisely.
// The repeated assignments are written this way to match the original's code.
// @retail 0x1aa6e0
void __stdcall actor_behavior_melee_face_target(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	s_actor_view *current_actor = actor_get(actor_index);
	if (current_actor->has_valid_path)
	{
		if (current_actor->route_status == 1)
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

// Rates a leap at a target in range once the cooldown since the last leap has passed: 4 for a flying target
// if the actor cannot fire, else 3 by chance. The minimum distance does not apply to a flying target.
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

// Faces the target and passes the direction and speeds of a pending leap to the actor, which then jumps.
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

// Initializes the attack with the timing of the leap animation.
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

// The mask stays zero until g_actor_behavior_aggression_mask is copied in at start-up.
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

// The mask stays zero until g_actor_behavior_melee_mask is copied in at start-up.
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

// The mask stays zero until g_actor_behavior_leap_melee_mask is copied in at start-up.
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

bool unit_animation_has_action(long unit_index, long mode, long set);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long game_time_seconds_to_ticks(real seconds);
real vector3f_normalize_get_length(vector3f *v);
real normalize2d(point2f *v);
extern vector2f *g_real_math_unit_i2d;

/* strike_type is 0 for a normal strike, 1 for one at a target behind the actor, 2 for one while attacks are
   restricted and 3 for the extended strike. Strike delays are in ticks. */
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

// Pursues the target and starts a strike when the target's predicted position is in reach and in front of the
// actor, or when the target is close behind it. Returns false once the strike is over or the attack given up.
// @retail 0x1aa0d0
bool __stdcall actor_behavior_melee_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_melee_reach *settings = (s_character_melee_reach *)actor_get_character_melee_settings(actor_index);
	if (settings && !((s_actor_melee_slot *)slot)->has_recovered && !((s_actor_melee_slot *)slot)->should_abort && !((s_actor_melee_slot *)slot)->approach_failed)
	{
		s_actor_melee_state *state = (s_actor_melee_state *)slot->local_variables;
		s_prop_node_view *target_prop = NULL;
		if (actor->prop_index != NONE)
		{
			real current_time = (real)g_game_time_globals->game_time;
			real maximum_distance = 3.402823466e+38f;
			target_prop = prop_node_get(actor->prop_index);
			if (!state->has_started_strike)
			{
				/* The pursuit distance is set only for an actor that cannot fire but tested only for one that
				   can fire, so here it never ends the pursuit. */
				if (!actor->is_pursuing_aggressively && !actor_can_fire(actor_index))
					maximum_distance = settings->maximum_pursuit_distance;
				if (!actor->is_pursuing_aggressively && actor_can_fire(actor_index))
				{
					if (target_prop->distance > maximum_distance && actor_can_fire(actor_index))
						state->should_abort = true;
					else if (current_time >= (real)(state->start_time + game_time_seconds_to_ticks(settings->maximum_pursuit_time)))
						state->should_abort = true;
					else
						state->is_approaching = true;
				}
				else
				{
					state->should_abort = false;
					state->is_approaching = true;
				}
			}
		}
		else
		{
			state->is_approaching = false;
			state->should_abort = true;
		}
		if (state->has_started_strike)
		{
			long unit_index = actor->unit_index;
			state->has_recovered = !unit_animation_blocks_new_action(unit_index);
		}
		else if (target_prop)
		{
			s_melee_target_motion *target_motion = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)target_prop);
			s_prop_view_fields *target_view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)target_prop);
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				vector3f const *direction_to_target = &target_view->direction_to_prop;
				vector3f strike_direction;
				if (-0.4f > dot3f(&target_view->direction_to_prop, &actor->forward) &&
					settings->strike_distance > target_prop->distance && !actor->is_airborne &&
					unit_animation_has_action(actor->unit_index, 0x7000101, 0xa0005b9) && !state->is_attack_restricted)
				{
					state->strike_type = 1;
					strike_direction.i = -1.0f * direction_to_target->i;
					strike_direction.j = -1.0f * direction_to_target->j;
				}
				else if (0.8f > target_prop->distance)
				{
					strike_direction = *direction_to_target;
					state->strike_type = state->is_attack_restricted ? 2 : 0;
				}
				else
				{
					real target_distance;
					/* Lead is 1 for motion directly away and 0 for motion directly toward the actor. */
					real lead_fraction = 0.0f;
					real target_speed = magnitude3d(&target_motion->velocity);
					if (target_speed > 0.0f)
						lead_fraction = (1.0f + dot3f(&target_view->direction_to_prop, &target_motion->velocity) / target_speed) * 0.5f;
					point3f predicted;
					real lead_time = (real)state->strike_delay_ticks * g_game_time_globals->rate * lead_fraction;
					point_offset_along_vector(&target_motion->position, &target_motion->velocity, lead_time, &predicted);
					vector3d_from_points3d(&actor->position, &predicted, &strike_direction);
					if (0.0f > dot3f(direction_to_target, &strike_direction))
					{
						strike_direction = *direction_to_target;
						target_distance = 0.0f;
					}
					else
					{
						target_distance = vector3f_normalize_get_length(&strike_direction);
						if (target_distance == 0.0f)
							strike_direction = *direction_to_target;
					}
					if (state->strike_reach > target_distance)
						state->strike_type = state->is_attack_restricted ? 2 : 0;
					else if (state->extended_strike_reach > 0.0f && !state->is_attack_restricted)
					{
						vector3f extended_direction;
						point3f predicted2;
						lead_time = (real)state->extended_strike_delay_ticks * g_game_time_globals->rate * lead_fraction;
						point_offset_along_vector(&target_motion->position, &target_motion->velocity, lead_time, &predicted2);
						vector3d_from_points3d(&actor->position, &predicted2, &extended_direction);
						if (!(state->extended_strike_reach > vector3f_normalize_get_length(&extended_direction)))
							goto update_movement;
						state->strike_type = 3;
						strike_direction = extended_direction;
					}
					else
						goto update_movement;
				}
				/* The facing check allows a horizontal strike direction within 30 degrees of forward. */
				if (!state->can_ignore_facing && (state->strike_type == 0 || state->strike_type == 2 || state->strike_type == 3))
				{
					vector2f horizontal_direction = *(vector2f *)&strike_direction;
					if (normalize2d((point2f *)&horizontal_direction) > 0.0f && 0.866025388f > dot_product2d((vector2f const *)&actor->forward, &horizontal_direction))
						goto update_movement;
				}
				s_unit_request request;
				memset(&request, 0, sizeof(request));
				request.melee_animation.animation_variant = state->strike_type;
				request.type = 0x1a;
				*(point2f *)(request.arguments + 4) = *(point2f *)&strike_direction;
				request.melee_animation.has_melee_facing = true;
				point2f *request_facing = (point2f *)(request.arguments + 4);
				if (normalize2d(request_facing) == 0.0f)
				{
					*request_facing = *(point2f *)&actor->forward;
					if (normalize2d(request_facing) == 0.0f)
						*request_facing = *(point2f const *)g_real_math_unit_i2d;
				}
				if (unit_request_dispatch(actor->unit_index, &request))
				{
					unit_submit_entry_request(0x12, NONE, actor->unit_index, 0xd, NULL);
					state->has_started_strike = true;
				}
			}
		}
	update_movement:
		if (state->has_started_strike)
		{
			state->approach_failed = false;
			actor_hold_position(actor_index);
		}
		else
			actor_melee_update_approach(actor_index, settings->strike_distance, &state->is_approaching, &state->approach_failed);
		if (!state->has_started_strike)
			actor_melee_update_target_score(actor_index, settings->strike_distance, state->approach_failed);
		if (!state->should_abort && !state->has_recovered && !state->approach_failed)
		{
			return true;
		}
	}
	return false;
}

bool prop_is_marked_unreachable(long prop_index);
bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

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

// Closes on the target and uses its predicted distance to decide whether to leap at its current position.
// Before takeoff, a nonflying target below the minimum distance prompts a switch to ordinary melee.
// Returns false if a previous call ended the attack or the approach failed.
// @retail 0x1aab50
bool __stdcall actor_behavior_leap_melee_move(long actor_index, s_slot *slot)
{
	bool result;
	if (((s_actor_melee_slot *)slot)->has_recovered)
		result = false;
	else
	{
		result = !((s_actor_melee_slot *)slot)->should_abort && !((s_actor_melee_slot *)slot)->approach_failed;
		if (result)
		{
			s_actor_melee_state *data = (s_actor_melee_state *)slot->local_variables;
			s_actor_view *actor = actor_get(actor_index);
			s_character_leap_melee_settings *settings = (s_character_leap_melee_settings *)actor_get_character_melee_settings(actor_index);
			s_prop_node_view *target_prop = NULL;
			if (settings)
			{
				if (actor->prop_index != NONE)
				{
					target_prop = prop_node_get(actor->prop_index);
					real maximum_distance = 3.402823466e+38f;
					bool is_before_leap = true;
					if (!data->has_started_strike && !data->has_leaped && !data->is_leap_pending)
					{
						if (actor->is_pursuing_aggressively || !actor_can_fire(actor_index))
							maximum_distance = settings->maximum_pursuit_distance;
						if (target_prop->distance > maximum_distance && actor_can_fire(actor_index))
						{
							data->should_abort = true;
							goto update_attack;
						}
					}
					else
						is_before_leap = false;
					data->is_approaching = true;
					if (is_before_leap && !((s_prop_state_64 *)prop_state_get_from_ref((s_prop_datum *)target_prop))->is_flying && settings->minimum_leap_distance > target_prop->distance)
					{
						data->next_type = 0x10;
						data->should_abort = true;
					}
				}
				else
					data->is_approaching = false;
			}
		update_attack:
			if (data->has_started_strike)
				data->has_recovered = actor->unit_index == NONE || !unit_animation_blocks_new_action(actor->unit_index);
			else if (!data->is_leap_pending)
			{
				s_melee_target_motion *target_motion = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)target_prop);
				s_prop_view_fields *target_view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)target_prop);
				bool should_strike = false;
				vector3f strike_direction;
				if (0.8f > target_prop->distance)
				{
					strike_direction = target_view->direction_to_prop;
					should_strike = true;
				}
				else
				{
					real target_speed = (real)sqrt(length_sq3f(&target_motion->velocity));
					s_ai_object *object = ai_object_get(actor->unit_index);
					real lead_fraction = 0.0f;
					if (target_speed > 0.0f)
						lead_fraction = (1.0f + dot3f(&target_motion->velocity, &target_view->direction_to_prop) / target_speed) * 0.5f;
					long delay_ticks = data->strike_delay_ticks;
					point3f predicted;
					point_offset_along_vector(&target_motion->position, &target_motion->velocity, (real)delay_ticks * g_game_time_globals->rate * lead_fraction, &predicted);
					vector3d_from_points3d(&actor->position, &predicted, &strike_direction);
					real target_distance;
					if (0.0f > dot3f(&target_view->direction_to_prop, &strike_direction))
					{
						target_distance = 0.0f;
						strike_direction = target_view->direction_to_prop;
					}
					else
					{
						target_distance = vector3f_normalize_get_length(&strike_direction);
						if (target_distance == 0.0f)
							strike_direction = target_view->direction_to_prop;
					}
					if (!data->has_leaped)
					{
						if (settings->minimum_leap_distance > target_distance && !prop_is_marked_unreachable(actor->prop_index) && !((s_prop_state_64 *)target_motion)->is_flying)
						{
							data->should_abort = true;
						}
						else if (settings->maximum_leap_distance > target_distance)
						{
							/* If the minimum speed is below the limit, retry at 0.03 above that minimum. */
							real speed = settings->launch_speed;
							real arc_vertical_speed;
							real arc_horizontal_speed;
							real minimum_speed;
							vector3f arc_direction;
							if (projectile_solve_ballistic_arc(speed, 1.0f, &actor->position, &target_motion->position, &minimum_speed, NULL, NULL, false, &arc_direction, NULL, NULL, NULL, &arc_vertical_speed, &arc_horizontal_speed) ||
								(settings->maximum_launch_speed > minimum_speed && projectile_solve_ballistic_arc(minimum_speed + 0.03f, 1.0f, &actor->position, &target_motion->position, NULL, NULL, NULL, false, &arc_direction, NULL, NULL, NULL, &arc_vertical_speed, &arc_horizontal_speed)))
							{
								if (normalize2d((point2f *)&arc_direction) == 0.0f)
								{
									arc_direction = actor->forward;
									if (normalize2d((point2f *)&arc_direction) == 0.0f)
										arc_direction = *g_real_math_forward3d;
								}
								data->horizontal_speed = arc_horizontal_speed;
								data->is_leap_pending = true;
								data->launch_direction = *(point2f *)&arc_direction;
								data->vertical_speed = arc_vertical_speed;
							}
						}
					}
					/* can_ignore_facing is cleared when the attack starts and never set in this file. */
					else if (data->can_ignore_facing)
					{
						if (data->strike_reach > target_distance)
							should_strike = true;
						else if (0.0f > target_distance)
						{
							vector3f rel_vel;
							vector3d_from_points3d((point3f const *)&object->velocity, (point3f const *)&target_motion->velocity, &rel_vel);
							if (dot3f(&rel_vel, &strike_direction) > 0.7f)
								should_strike = true;
						}
					}
					else
					{
						if (0.5f > target_distance - dot3f(&strike_direction, &object->velocity) * (real)delay_ticks * g_game_time_globals->rate)
							should_strike = true;
					}
				}
				if (data->is_leap_pending || (should_strike && !data->can_ignore_facing))
				{
					point2f horizontal_direction = *(point2f const *)&strike_direction;
					if (normalize2d(&horizontal_direction) > 0.0f)
					{
						/* The facing limit is about 18 degrees before the leap and 90 degrees after. */
						real minimum_alignment = data->has_leaped ? 0.0f : 0.95f;
						if (minimum_alignment > actor->forward.i * horizontal_direction.x + actor->forward.j * horizontal_direction.y)
						{
							data->is_leap_pending = false;
							goto update_movement;
						}
					}
				}
				if (should_strike)
				{
					s_unit_request request;
					memset(&request, 0, sizeof(request));
					request.melee_animation.animation_variant = 0;
					request.type = 0x1a;
					point2f *request_facing = (point2f *)(request.arguments + 4);
					*request_facing = *(point2f *)&strike_direction;
					request.melee_animation.has_melee_facing = true;
					if (normalize2d(request_facing) == 0.0f)
					{
						*request_facing = *(point2f *)&actor->forward;
						if (normalize2d(request_facing) == 0.0f)
							*request_facing = *(point2f const *)g_real_math_unit_i2d;
					}
					if (unit_request_dispatch(actor->unit_index, &request))
					{
						unit_submit_entry_request(0x13, NONE, actor->unit_index, 0xd, NULL);
						data->has_started_strike = true;
					}
				}
			}
		update_movement:
			long current_time = g_game_time_globals->game_time;
			if (!data->has_started_strike && !data->is_leap_pending)
			{
				if (data->has_leaped)
				{
					/* More than half a second grounded after the leap without a strike ends the attack. */
					if ((real)data->grounded_ticks * g_game_time_globals->rate > 0.5f)
						data->should_abort = true;
				}
				else
				{
					long pursuit_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * settings->maximum_pursuit_time);
					if (current_time >= data->start_time + pursuit_ticks)
						data->should_abort = true;
				}
			}
			if (!data->has_started_strike && !data->has_leaped && !data->is_leap_pending)
				actor_melee_update_approach(actor_index, settings->minimum_leap_distance, &data->is_approaching, &data->approach_failed);
			else
				actor_hold_position(actor_index);
			if (!data->has_leaped && !data->is_leap_pending && !data->has_started_strike)
				actor_melee_update_target_score(actor_index, data->strike_reach, data->approach_failed);
		}
	}
	return result;
}

// For an eligible target, aggressive pursuit takes precedence and gives priority 3. Otherwise an actor
// that cannot fire or has a rear strike available against a close target gets priority 4. After cooldown,
// a target in range outside a vehicle can also earn priority 3 by chance.
// @retail 0x1a9ec0
short __stdcall actor_behavior_melee_priority(long actor_index)
{
	extern long game_time_clock_tick_count(void);
	s_actor_view *actor = actor_get(actor_index);
	s_actor_tag_entry *settings = (s_actor_tag_entry *)actor_get_character_melee_settings(actor_index);
	long result = 0;
	if (settings && actor->prop_index != NONE && !prop_is_marked_unreachable(actor->prop_index))
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_ai_object *unit = ai_object_get(actor->unit_index);
			if (!(unit->attack_restrictions & 1) || (!(unit->attack_restrictions & 2) && (settings->flags & 1)))
			{
				s_prop_node_view *target_prop = prop_node_get(actor->prop_index);
				s_prop_state_view *target_state = (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)target_prop);
				s_prop_view_fields *target_view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)target_prop);
				vector3f const *facing = &actor->forward;
				if ((actor->is_flying || !((s_prop_state_64 *)target_state)->is_flying) && target_prop->visibility >= 1)
				{
					if (actor->is_pursuing_aggressively)
						result = 3;
					else
					{
						bool choose_four = !actor_can_fire(actor_index) || (target_view && settings->strike_distance > target_prop->distance &&
							-0.4f > target_view->direction_to_prop.k * facing->k + target_view->direction_to_prop.j * facing->j + target_view->direction_to_prop.i * facing->i &&
							!actor->is_airborne && unit_animation_has_action(actor->unit_index, 0x7000101, 0xa0005b9));
						if (choose_four)
						{
							result = 4;
						}
						else if (target_state->vehicle_index == NONE && settings->attack_start_distance >= target_prop->distance &&
							(actor->times[3] == NONE || (real)(game_time_clock_tick_count() - actor->times[3]) * g_game_time_globals->rate > game_get_campaign_modifier(0x15) * settings->attack_cooldown_time))
						{
							real attack_chance = ai_probability_per_tick(settings->attack_probability);
							if (attack_chance > random_draw_fraction(&g_random_seeds->deterministic_seed))
								result = 3;
						}
					}
				}
			}
		}
	}
	return (short)result;
}

bool unit_animation_get_timing(long unit_index, long mode, long set, short *event_ticks, real *event_distance, short *duration_ticks, real *distance);
long character_movement_settings_get(long index);

struct s_melee_character_radius
{
	byte field_0[4];
	real radius;
};

// Resets the attack, reads strike timing and requests a callout if there is a target. With flag set,
// the leap uses the configured strike distance. Ordinary melee can extend that reach using animation
// travel. The attack needs melee settings and must pass the unit's attack restrictions.
// @retail 0x1aa750
bool __stdcall actor_melee_initialize_attack(long actor_index, s_slot *slot, bool flag)
{
	bool result;
	s_actor_view *actor = actor_get(actor_index);
	s_character_melee_reach *settings = (s_character_melee_reach *)actor_get_character_melee_settings(actor_index);
	s_actor_melee_state *state = (s_actor_melee_state *)((byte *)slot + 0xc);
	s_ai_object *unit = ai_object_get(actor->unit_index);
	result = false;
	if (!((unit->attack_restrictions & 1) && ((unit->attack_restrictions & 2) || !(*(byte *)settings & 1))))
	{
		short event_ticks = 0;
		short duration_ticks = 0;
		real event_travel = 0.0f;
		real total_travel = 0.0f;
		memset(state, 0, 0x30);
		state->start_time = g_game_time_globals->game_time;
		state->next_type = NONE;
		state->is_attack_restricted = (unit->attack_restrictions & 1) != 0;
		state->extended_strike_delay_ticks = 0;
		state->extended_strike_reach = 0.0f;
		if (settings)
		{
			state->strike_reach = settings->strike_distance;
			long unit_index = actor->unit_index;
			long animation_set = flag ? 0xa000040 : state->is_attack_restricted ? 0xe00067d : 0x500000a;
			if (unit_animation_get_timing(unit_index, 0x7000101, animation_set, &event_ticks, &event_travel, &duration_ticks, &total_travel))
			{
				short delay_ticks = event_ticks;
				/* An animation without an event strikes halfway through, a leap at once. */
				if (delay_ticks == NONE)
				{
					if (flag)
					{
						event_travel = 0.0f;
						delay_ticks = 0;
					}
					else
					{
						delay_ticks = duration_ticks / 2;
						event_travel = total_travel * 0.5f;
					}
				}
				state->strike_delay_ticks = delay_ticks;
			}
			else
				state->strike_delay_ticks = 0;
			state->strike_type = 0;
			if (actor->prop_index != NONE)
				ai_dialogue_request_actor_line(0x1f, actor_index, NULL, prop_node_get(actor->prop_index)->object_index, NONE);
			if (!flag)
			{
				s_melee_character_radius *movement_settings = (s_melee_character_radius *)character_movement_settings_get(actor->character_index);
				real animation_reach = 0.0f;
				if (movement_settings)
					animation_reach = movement_settings->radius + 0.2f;
				animation_reach += event_travel;
				state->strike_reach = state->strike_reach > animation_reach ? state->strike_reach : animation_reach;
				animation_set = state->is_attack_restricted ? 0xe00067d : 0xc0006cd;
				real extended_total_travel = 0.0f;
				short extended_duration_ticks;
				real extended_event_travel;
				short extended_event_ticks = 0;
				unit_index = actor->unit_index;
				if (unit_animation_get_timing(unit_index, 0x7000101, animation_set, &extended_event_ticks, &extended_event_travel, &extended_duration_ticks, &extended_total_travel))
				{
					state->extended_strike_delay_ticks = extended_event_ticks;
					state->extended_strike_reach = extended_total_travel;
				}
			}
			result = true;
		}
	}
	return result;
}
