#include <string.h>
// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_MELEE.CPP: the slot handlers of types 0x42, 0x18, 0x19, 0x10 and
   0x11 (0x47f7f0, 0x47da7c..0x47db48) */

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
	real unknown04;
	real unknown08;
	real unknown0c;
	byte unknown10[0x18 - 0x10];
	real unknown18;
	real unknown1c;
	real unknown20;
	real unknown24;
	byte unknown28[0x34 - 0x28];
	real unknown34;
	byte unknown38[0x40 - 0x38];
};

/* the state of the slots of types 0x10 and 0x11 */
struct s_slot_10
{
	s_slot_header header;
	long time;
	short next_type;
	bool unknown12;
	byte unknown13[0x17 - 0x13];
	bool unknown17;
	bool unknown18;
	byte unknown19;
	short unknown1a;
	s_path_node_position unknown1c;
	byte unknown2c[0x40 - 0x2c];
};

struct s_prop_datum_view
{
	byte unknown00[0x27];
	char unknown27;
	real unknown28;
	byte unknown2c[0x3c - 0x2c];
};

struct s_prop_state_64
{
	byte unknown00[0x64];
	bool unknown64;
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
	return actor->unknown50c && actor->unknown504 == 1;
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

	if (actor->unknown07c != NONE)
	{
		long other_index = element_502420_get(actor->unknown07c)->first_actor_index;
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
		} while (other == actor || other->unknown004 != actor->unknown004);
	}
	return g_actor_behavior_result_none;
}

/* ---- slot type 0x19 ---- */

// Enables aggressive pursuit in response to a threat and sometimes skips the initial flinch.
// @retail 0x1a9c50
short __stdcall actor_behavior_threat_aggression_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown358 != 0 && actor->unknown35e)
	{
		actor_set_aggressive_pursuit(actor_index, true);
		if (!actor->unknown226)
		{
			dword *seed = &g_random_seeds->unknown0;
			*seed = 1664525 * *seed + 1013904223;
			if (0.5f > (real)(*seed >> 16) * (1.f / 65535.f))
				actor->unknown226 = true;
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
		if (handler->unknown8 != g_actor_behavior_decision_stamp &&
			(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			(g_actor_behavior_allowed_types[type >> 5] & (1 << (type & 31))) != 0)
		{
			result = state->next_type;
			if (result != g_actor_behavior_result_continue)
				goto local_0;
		}
	}
	if (g_actor_behavior_handler_table[state->header.type]->unknown8 == g_actor_behavior_decision_stamp || state->unknown12)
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

	if (!actor->unknown007 && actor->unknown040)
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
				actor_get(actor_index)->unknown040 = false;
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

		if (!actor->unknown007 && actor->unknown040)
		{
			long prop_index = actor->prop_index;

			if (prop_index != NONE)
			{
				short *view = (short *)prop_view_get_by_index(prop_index);

				if (view && *view >= 6)
				{
					bool close = false;

					if (prop_node_get(prop_index)->unknown28 > distance &&
						(force || !actor_has_valid_route(actor_index) || actor->unknown524 > distance))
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

	actor->unknown41c = 4;
	actor->unknown420 = 2;
	s_actor_view *local_0 = actor_get(actor_index);
	if (local_0->unknown50c)
	{
		if (local_0->unknown504 == 1)
		{
			actor->unknown3e0 = 0;
			actor->unknown44d = true;
		}
		else
			actor->unknown3e0 = 0;
	}
	else
		actor->unknown3e0 = 0;
}

// Starts a melee attack if the actor is grounded and enables aggressive pursuit when configured.
// @retail 0x1aa990
bool __stdcall actor_behavior_melee_start(long actor_index, s_slot *slot)
{
	bool result = false;

	if (!actor_get(actor_index)->unknown264)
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
	s_ai_object *unit = ai_object_get(actor->unknown018);
	s_actor_tag_entry *entry = (s_actor_tag_entry *)actor_get_character_melee_settings(actor_index);
	short result = 0;

	if (!(unit->flags19 & 1) && entry && actor->prop_index != NONE &&
		entry->unknown24 >= g_math_real_zero && !actor->unknown229 &&
		(actor->times[4] == NONE || (real)(g_game_time_globals->game_time - actor->times[4]) * g_game_time_globals->rate > entry->unknown34))
	{
		long unit_index = actor->unknown018;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_prop_datum_view *prop = (s_prop_datum_view *)prop_node_get(actor->prop_index);
			s_prop_state_64 *state = (s_prop_state_64 *)prop_state_get_from_ref((s_prop_datum *)prop);
			if (prop->unknown27 >= 1)
			{
				if ((state->unknown64 || prop->unknown28 > entry->unknown1c) && entry->unknown20 > prop->unknown28)
				{
					if (state->unknown64 && !actor_can_fire(actor_index))
						result = 4;
					else if (ai_probability_per_tick(entry->unknown24) > random_draw_fraction(&g_random_seeds->unknown0))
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

	if (state->unknown17 && !state->unknown12 && !actor_get(actor_index)->unknown264)
		state->unknown1a++;
}

// Faces the target and applies a pending leap direction and speed, resetting the strike timer.
// @retail 0x1ab300
void __stdcall actor_behavior_leap_melee_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_10 *state = (s_slot_10 *)slot;

	actor_behavior_melee_face_target(actor_index, slot);
	if (state->unknown18)
	{
		actor->unknown464 = true;
		actor->unknown465 = true;
		actor->unknown466 = true;
		((dword *)&actor->unknown468)[0] = ((dword *)&state->unknown1c)[0];
		((dword *)&actor->unknown468)[1] = ((dword *)&state->unknown1c)[1];
		((dword *)&actor->unknown468)[2] = ((dword *)&state->unknown1c)[2];
		((dword *)&actor->unknown468)[3] = ((dword *)&state->unknown1c)[3];
		state->unknown17 = true;
		state->unknown18 = false;
		state->unknown1a = 0;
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

// retail sets mask at start-up (0x378570) from the constant at 0x470b54
s_slot_handler_0 g_actor_behavior_aggression =
{
	0x42, 0, 0, -2, 0, actor_behavior_aggression_trigger
};
static c_slot_mask_initializer initialize_mask_47f7f0(g_actor_behavior_aggression.mask, g_actor_behavior_aggression_mask);

s_slot_handler_0 g_actor_behavior_lone_aggression =
{
	0x18, 0, 0x7ff, -2, 0, actor_behavior_lone_aggression_trigger
};

s_slot_handler_0 g_actor_behavior_threat_aggression =
{
	0x19, 0, 0x7ff, -2, 0, actor_behavior_threat_aggression_trigger
};

long g_actor_behavior_melee_mask = 0x7c0;

// retail sets mask at start-up (0x3779e0) from the constant at 0x46f3b4
s_slot_handler_2 g_actor_behavior_melee =
{
	{
		0x10, 2, 0, -2, 0,
		actor_behavior_melee_priority, actor_behavior_melee_evaluate, actor_behavior_melee_start, actor_behavior_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_melee_move, 0, actor_behavior_melee_face_target
};
static c_slot_mask_initializer initialize_mask_47daa8(g_actor_behavior_melee.head.mask, g_actor_behavior_melee_mask);

long g_actor_behavior_leap_melee_mask = 0x7c0;

// retail sets mask at start-up (0x3779f0) from the constant at 0x46f3b8
s_slot_handler_2 g_actor_behavior_leap_melee =
{
	{
		0x11, 2, 0, -2, 0,
		actor_behavior_leap_melee_priority, actor_behavior_melee_evaluate, actor_behavior_leap_melee_start, actor_behavior_leap_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_leap_melee_move, actor_behavior_leap_melee_tick, actor_behavior_leap_melee_control
};
static c_slot_mask_initializer initialize_mask_47daf8(g_actor_behavior_leap_melee.head.mask, g_actor_behavior_leap_melee_mask);

struct s_actor_melee_slot
{
	byte field_0[0xc];
	long field_c;
	short field_10;
	bool field_12;
	bool field_13;
	bool field_14;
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
	bool field_2d;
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
	real field_c;
	real field_10;
	real field_14;
};

struct s_melee_target_motion
{
	byte field_0[4];
	point3f field_4;
	byte field_10[0x1c - 0x10];
	vector3f field_1c;
};

bool unit_animation_has_action(long arg_0, long arg_1, long arg_2);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long game_time_seconds_to_ticks(real arg_0);
real vector3f_normalize_get_length(vector3f *arg_0);
real normalize2d(point2f *arg_0);
extern vector2f *g_real_math_unit_i2d;

struct s_actor_melee_state
{
	long field_0;
	short field_4;
	bool field_6;
	bool field_7;
	bool field_8;
	char field_9;
	bool field_a;
	bool field_b;
	bool field_c;
	byte field_d;
	short field_e;
	point2f field_10;
	real field_18;
	real field_1c;
	bool field_20;
	bool field_21;
	bool field_22;
	byte field_23;
	short field_24;
	short field_26;
	real field_28;
	real field_2c;
};

// Pursues the target and chooses a strike from its predicted position, range and direction.
// @retail 0x1aa0d0
bool __stdcall actor_behavior_melee_move(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_character_melee_reach *local_1 = (s_character_melee_reach *)actor_get_character_melee_settings(arg_0);
	if (local_1 && !((s_actor_melee_slot *)arg_1)->field_13 && !((s_actor_melee_slot *)arg_1)->field_14 && !((s_actor_melee_slot *)arg_1)->field_2d)
	{
		s_actor_melee_state *local_2 = (s_actor_melee_state *)arg_1->unknownc;
		s_prop_node_view *local_3 = NULL;
		if (local_0->prop_index != NONE)
		{
			real local_4 = (real)g_game_time_globals->game_time;
			real local_5 = 3.402823466e+38f;
			local_3 = prop_node_get(local_0->prop_index);
			if (!local_2->field_6)
			{
				if (!local_0->unknown225 && !actor_can_fire(arg_0))
					local_5 = local_1->field_10;
				if (!local_0->unknown225 && actor_can_fire(arg_0))
				{
					if (local_3->unknown28 > local_5 && actor_can_fire(arg_0))
						local_2->field_8 = true;
					else if (local_4 >= (real)(local_2->field_0 + game_time_seconds_to_ticks(local_1->field_14)))
						local_2->field_8 = true;
					else
						local_2->field_20 = true;
				}
				else
				{
					local_2->field_8 = false;
					local_2->field_20 = true;
				}
			}
		}
		else
		{
			local_2->field_20 = false;
			local_2->field_8 = true;
		}
		if (local_2->field_6)
		{
			long unit_index = local_0->unknown018;
			local_2->field_7 = !unit_animation_blocks_new_action(unit_index);
		}
		else if (local_3)
		{
			s_melee_target_motion *local_6 = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)local_3);
			s_prop_view_fields *local_7 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_3);
			long unit_index = local_0->unknown018;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				vector3f const *local_8 = &local_7->unknown2c;
				vector3f local_9;
				if (-0.4f > dot3f(&local_7->unknown2c, &local_0->unknown290) &&
					local_1->field_c > local_3->unknown28 && !local_0->unknown264 &&
					unit_animation_has_action(local_0->unknown018, 0x7000101, 0xa0005b9) && !local_2->field_a)
				{
					local_2->field_9 = 1;
					local_9.i = -1.0f * local_8->i;
					local_9.j = -1.0f * local_8->j;
				}
				else if (0.8f > local_3->unknown28)
				{
					local_9 = *local_8;
					local_2->field_9 = local_2->field_a ? 2 : 0;
				}
				else
				{
					real local_13;
					real local_10 = 0.0f;
					real local_11 = magnitude3d(&local_6->field_1c);
					if (local_11 > 0.0f)
						local_10 = (1.0f + dot3f(&local_7->unknown2c, &local_6->field_1c) / local_11) * 0.5f;
					point3f predicted;
					real local_12 = (real)local_2->field_24 * g_game_time_globals->rate * local_10;
					point_offset_along_vector(&local_6->field_4, &local_6->field_1c, local_12, &predicted);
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
					if (local_2->field_28 > local_13)
						local_2->field_9 = local_2->field_a ? 2 : 0;
					else if (local_2->field_2c > 0.0f && !local_2->field_a)
					{
						vector3f local_14;
						point3f predicted2;
						local_12 = (real)local_2->field_26 * g_game_time_globals->rate * local_10;
						point_offset_along_vector(&local_6->field_4, &local_6->field_1c, local_12, &predicted2);
						vector3d_from_points3d(&local_0->position, &predicted2, &local_14);
						if (!(local_2->field_2c > vector3f_normalize_get_length(&local_14)))
							goto local_15;
						local_2->field_9 = 3;
						local_9 = local_14;
					}
					else
						goto local_15;
				}
				if (!local_2->field_22 && (local_2->field_9 == 0 || local_2->field_9 == 2 || local_2->field_9 == 3))
				{
					vector2f local_16 = *(vector2f *)&local_9;
					if (normalize2d((point2f *)&local_16) > 0.0f && 0.866025388f > dot_product2d((vector2f const *)&local_0->unknown290, &local_16))
						goto local_15;
				}
				s_unit_request local_17;
				memset(&local_17, 0, sizeof(local_17));
				local_17.type1a.unknown4 = local_2->field_9;
				local_17.type = 0x1a;
				*(point2f *)(local_17.arguments + 4) = *(point2f *)&local_9;
				local_17.type1a.unknown6 = true;
				point2f *local_18 = (point2f *)(local_17.arguments + 4);
				if (normalize2d(local_18) == 0.0f)
				{
					*local_18 = *(point2f *)&local_0->unknown290;
					if (normalize2d(local_18) == 0.0f)
						*local_18 = *(point2f const *)g_real_math_unit_i2d;
				}
				if (unit_request_dispatch(local_0->unknown018, &local_17))
				{
					unit_submit_entry_request(0x12, NONE, local_0->unknown018, 0xd, NULL);
					local_2->field_6 = true;
				}
			}
		}
	local_15:
		if (local_2->field_6)
		{
			local_2->field_21 = false;
			actor_hold_position(arg_0);
		}
		else
			actor_melee_update_approach(arg_0, local_1->field_c, &local_2->field_20, &local_2->field_21);
		if (!local_2->field_6)
			actor_melee_update_target_score(arg_0, local_1->field_c, local_2->field_21);
		if (!local_2->field_8 && !local_2->field_7 && !local_2->field_21)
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
	real field_10;
	real field_14;
	real field_18;
	real field_1c;
	real field_20;
	real field_24;
	real field_28;
	real field_2c;
};

static __forceinline long real_to_long(real value);


// Closes on the target, computes a launch arc and requests a melee strike when in reach.
// @retail 0x1aab50
bool __stdcall actor_behavior_leap_melee_move(long arg_0, s_slot *arg_1)
{
	bool local_2;
	if (((s_actor_melee_slot *)arg_1)->field_13)
		local_2 = false;
	else
	{
		local_2 = !((s_actor_melee_slot *)arg_1)->field_14 && !((s_actor_melee_slot *)arg_1)->field_2d;
		if (local_2)
		{
			s_actor_melee_state *data = (s_actor_melee_state *)arg_1->unknownc;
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
					if (!data->field_6 && !data->field_b && !data->field_c)
					{
						if (local_1->unknown225 || !actor_can_fire(arg_0))
							local_5 = local_3->field_10;
						if (local_4->unknown28 > local_5 && actor_can_fire(arg_0))
						{
							data->field_8 = true;
							goto local_7;
						}
					}
					else
						local_6 = false;
					data->field_20 = true;
					if (local_6 && !((s_prop_state_64 *)prop_state_get_from_ref((s_prop_datum *)local_4))->unknown64 && local_3->field_1c > local_4->unknown28)
					{
						data->field_4 = 0x10;
						data->field_8 = true;
					}
				}
				else
					data->field_20 = false;
			}
		local_7:
			if (data->field_6)
				data->field_7 = local_1->unknown018 == NONE || !unit_animation_blocks_new_action(local_1->unknown018);
			else if (!data->field_c)
			{
				s_melee_target_motion *local_8 = (s_melee_target_motion *)prop_state_get_from_ref((s_prop_datum *)local_4);
				s_prop_view_fields *local_9 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_4);
				bool local_10 = false;
				vector3f local_11;
				if (0.8f > local_4->unknown28)
				{
					local_11 = local_9->unknown2c;
					local_10 = true;
				}
				else
				{
					real local_12 = (real)sqrt(length_sq3f(&local_8->field_1c));
					s_ai_object *object = ai_object_get(local_1->unknown018);
					real local_14 = 0.0f;
					if (local_12 > 0.0f)
						local_14 = (1.0f + dot3f(&local_8->field_1c, &local_9->unknown2c) / local_12) * 0.5f;
					long local_15 = data->field_24;
					point3f predicted;
					point_offset_along_vector(&local_8->field_4, &local_8->field_1c, (real)local_15 * g_game_time_globals->rate * local_14, &predicted);
					vector3d_from_points3d(&local_1->position, &predicted, &local_11);
					real local_17;
					if (0.0f > dot3f(&local_9->unknown2c, &local_11))
					{
						local_17 = 0.0f;
						local_11 = local_9->unknown2c;
					}
					else
					{
						local_17 = vector3f_normalize_get_length(&local_11);
						if (local_17 == 0.0f)
							local_11 = local_9->unknown2c;
					}
					if (!data->field_b)
					{
						if (local_3->field_1c > local_17 && !prop_is_marked_unreachable(local_1->prop_index) && !((s_prop_state_64 *)local_8)->unknown64)
						{
							data->field_8 = true;
						}
						else if (local_3->field_20 > local_17)
						{
							real speed = local_3->field_28;
							real local_19;
							real local_20;
							real minimum_speed;
							vector3f local_22;
							if (projectile_solve_ballistic_arc(speed, 1.0f, &local_1->position, &local_8->field_4, &minimum_speed, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20) ||
								(local_3->field_2c > minimum_speed && projectile_solve_ballistic_arc(minimum_speed + 0.03f, 1.0f, &local_1->position, &local_8->field_4, NULL, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20)))
							{
								if (normalize2d((point2f *)&local_22) == 0.0f)
								{
									local_22 = local_1->unknown290;
									if (normalize2d((point2f *)&local_22) == 0.0f)
										local_22 = *g_real_math_forward3d;
								}
								data->field_18 = local_20;
								data->field_c = true;
								data->field_10 = *(point2f *)&local_22;
								data->field_1c = local_19;
							}
						}
					}
					else if (data->field_22)
					{
						if (data->field_28 > local_17)
							local_10 = true;
						else if (0.0f > local_17)
						{
							vector3f rel_vel;
							vector3d_from_points3d((point3f const *)&object->velocity, (point3f const *)&local_8->field_1c, &rel_vel);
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
				if (data->field_c || (local_10 && !data->field_22))
				{
					point2f local_25 = *(point2f const *)&local_11;
					if (normalize2d(&local_25) > 0.0f)
					{
						real local_26 = data->field_b ? 0.0f : 0.95f;
						if (local_26 > local_1->unknown290.i * local_25.x + local_1->unknown290.j * local_25.y)
						{
							data->field_c = false;
							goto local_27;
						}
					}
				}
				if (local_10)
				{
					s_unit_request local_28;
					memset(&local_28, 0, sizeof(local_28));
					local_28.type1a.unknown4 = 0;
					local_28.type = 0x1a;
					point2f *local_29 = (point2f *)(local_28.arguments + 4);
					*local_29 = *(point2f *)&local_11;
					local_28.type1a.unknown6 = true;
					if (normalize2d(local_29) == 0.0f)
					{
						*local_29 = *(point2f *)&local_1->unknown290;
						if (normalize2d(local_29) == 0.0f)
							*local_29 = *(point2f const *)g_real_math_unit_i2d;
					}
					if (unit_request_dispatch(local_1->unknown018, &local_28))
					{
						unit_submit_entry_request(0x13, NONE, local_1->unknown018, 0xd, NULL);
						data->field_6 = true;
					}
				}
			}
		local_27:
			long local_30 = g_game_time_globals->game_time;
			if (!data->field_6 && !data->field_c)
			{
				if (data->field_b)
				{
					if ((real)data->field_e * g_game_time_globals->rate > 0.5f)
						data->field_8 = true;
				}
				else
				{
					long local_32 = real_to_long((real)g_game_time_globals->field_2_3 * local_3->field_14);
					if (local_30 >= data->field_0 + local_32)
						data->field_8 = true;
				}
			}
			if (!data->field_6 && !data->field_b && !data->field_c)
				actor_melee_update_approach(arg_0, local_3->field_1c, &data->field_20, &data->field_21);
			else
				actor_hold_position(arg_0);
			if (!data->field_b && !data->field_c && !data->field_6)
				actor_melee_update_target_score(arg_0, data->field_28, data->field_21);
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
		long unit_index = local_0->unknown018;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_ai_object *local_3 = ai_object_get(local_0->unknown018);
			if (!(local_3->flags19 & 1) || (!(local_3->flags19 & 2) && (local_1->flags & 1)))
			{
				s_prop_node_view *local_4 = prop_node_get(local_0->prop_index);
				s_prop_state_view *local_5 = (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)local_4);
				s_prop_view_fields *local_6 = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)local_4);
				vector3f const *facing = &local_0->unknown290;
				if ((local_0->unknown229 || !((s_prop_state_64 *)local_5)->unknown64) && local_4->unknown27 >= 1)
				{
					if (local_0->unknown225)
						local_2 = 3;
					else
					{
						bool choose_four = !actor_can_fire(arg_0) || (local_6 && local_1->unknown0c > local_4->unknown28 &&
							-0.4f > local_6->unknown2c.k * facing->k + local_6->unknown2c.j * facing->j + local_6->unknown2c.i * facing->i &&
							!local_0->unknown264 && unit_animation_has_action(local_0->unknown018, 0x7000101, 0xa0005b9));
						if (choose_four)
						{
							local_2 = 4;
						}
						else if (local_5->unknown3c == NONE && local_1->unknown04 >= local_4->unknown28 &&
							(local_0->times[3] == NONE || (real)(game_time_clock_tick_count() - local_0->times[3]) * g_game_time_globals->rate > game_get_campaign_modifier(0x15) * local_1->unknown18))
						{
							real local_8 = ai_probability_per_tick(local_1->unknown08);
							if (local_8 > random_draw_fraction(&g_random_seeds->unknown0))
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
	real field_4;
};

// Resets attack state, finds strike times and reach from animations and signals the attack.
// @retail 0x1aa750
bool __stdcall actor_melee_initialize_attack(long arg_0, s_slot *arg_1, bool arg_2)
{
	bool local_11;
	s_actor_view *local_0 = actor_get(arg_0);
	s_character_melee_reach *local_1 = (s_character_melee_reach *)actor_get_character_melee_settings(arg_0);
	s_actor_melee_state *local_3 = (s_actor_melee_state *)((byte *)arg_1 + 0xc);
	s_ai_object *local_2 = ai_object_get(local_0->unknown018);
	local_11 = false;
	if (!((local_2->flags19 & 1) && ((local_2->flags19 & 2) || !(*(byte *)local_1 & 1))))
	{
		short local_4 = 0;
		short local_5 = 0;
		real local_6 = 0.0f;
		real local_7 = 0.0f;
		memset(local_3, 0, 0x30);
		local_3->field_0 = g_game_time_globals->game_time;
		local_3->field_4 = NONE;
		local_3->field_a = (local_2->flags19 & 1) != 0;
		local_3->field_26 = 0;
		local_3->field_2c = 0.0f;
		if (local_1)
		{
			local_3->field_28 = local_1->field_c;
			long unit_index = local_0->unknown018;
			long local_8 = arg_2 ? 0xa000040 : local_3->field_a ? 0xe00067d : 0x500000a;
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
				local_3->field_24 = local_16;
			}
			else
				local_3->field_24 = 0;
			local_3->field_9 = 0;
			if (local_0->prop_index != NONE)
				ai_dialogue_request_actor_line(0x1f, arg_0, NULL, prop_node_get(local_0->prop_index)->object_index, NONE);
			if (!arg_2)
			{
				s_melee_character_radius *local_9 = (s_melee_character_radius *)character_movement_settings_get(local_0->unknown054);
				real local_10 = 0.0f;
				if (local_9)
					local_10 = local_9->field_4 + 0.2f;
				local_10 += local_6;
				local_3->field_28 = local_3->field_28 > local_10 ? local_3->field_28 : local_10;
				local_8 = local_3->field_a ? 0xe00067d : 0xc0006cd;
				real local_15 = 0.0f;
				short local_14;
				real local_13;
				short local_12 = 0;
				unit_index = local_0->unknown018;
				if (unit_animation_get_timing(unit_index, 0x7000101, local_8, &local_12, &local_13, &local_14, &local_15))
				{
					local_3->field_26 = local_12;
					local_3->field_2c = local_15;
				}
			}
			local_11 = true;
		}
	}
	return local_11;
}
