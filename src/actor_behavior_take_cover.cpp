// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_TAKE_COVER.CPP: the slot handlers of types 0x2c, 0x2b and 0x54
   (0x47dbe8..0x47dcd4) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "unit_requests.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "vector_products.h"

/* the state of the slots of types 0x2c and 0x2b */
struct s_slot_2c
{
	s_slot_header header;
	bool is_initialized;
	bool needs_position;
	short ticks;
	bool is_in_cover;
	byte unknown11;
	bool is_ready_to_leave;
	bool has_facing;
	vector3f facing;
	short dialogue_delay_ticks;
	short exposure_grace_ticks;
	bool waits_indefinitely;
	bool has_pose;
	byte unknown26[2];
	s_path_node_position point;
	char unknown38;
	bool should_keep_pose;
	bool was_pose_accepted;
	bool has_requested_reload;
	byte unknown3c[0x40 - 0x3c];
};

/* the state of a slot of type 0x54 */
struct s_slot_54
{
	s_slot_header header;
	bool has_destination;
	byte unknown0d;
	short ticks;
	byte unknown10[0x40 - 0x10];
};

/* the same state past the slot header (s_slot_54's layout from +0xc) */
struct s_slot_54_data
{
	bool has_destination;
	byte unknown01;
	short ticks;
	byte unknown04[0x34 - 4];
};

struct s_ai_actor_view_3c
{
	byte unknown000[0x3c];
	bool is_awaiting_squad;
	byte unknown03d[0x20c - 0x3d];
	long last_cover_time;
	byte unknown210[0x328 - 0x210];
	short highest_threat_level;
	byte unknown32a[0x3f4 - 0x32a];
	long record_index;
};

struct s_prop_datum_54
{
	byte unknown00[0x27];
	char visibility;
	real distance;
	byte unknown2c[0x3c - 0x2c];
};

struct s_tag_element_54
{
	byte unknown00[0x98];
	real preferred_range;
	real distance_grace_time;
	real minimum_boost_distance;
};

/* the unit's current mode: a short at +0x36 of its current state, whose
   offset is at +0x346 */
#define UNIT_MODE(unit_index) \
	(*(short *)((byte *)ai_object_get(unit_index) + 0x36 + *(short *)((byte *)ai_object_get(unit_index) + 0x346)))

#define ACTOR_VIEW_3C(actor) ((s_ai_actor_view_3c *)(actor))

/* the block of the actor's character tag (actor_get_character_cover_settings) as handler 0x2b
   reads it */
struct s_character_2b
{
	byte unknown00[4];
	real lower;
	real upper;
	byte unknown0c[0x18 - 0xc];
	real exit_shield_threshold;
};

void *actor_get_character_cover_settings(long actor_index);
void actor_reset_movement_goal(long index);
bool prop_is_marked_unreachable(long prop_index);
bool actor_has_joint_invitation(long actor_index, short type);

/* random_real_between (random_real_between), which retail inlines here: the random value
   is drawn into a local first */
static inline real random_range(real lower, real upper)
{
	real random = slot_random();

	return lower + (upper - lower) * random;
}

bool unit_request_by_type(long unit_index, long type);
void dynamic_firing_points_set_owner(long actor_index, long owner_index = NONE);
bool actor_has_arrived(long index);
short __stdcall actor_behavior_peek_evaluate(long actor_index, s_slot *slot, s_slot *next);
bool __stdcall actor_behavior_cover_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_cover_face_and_take(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_vehicle_reposition_move(long arg_0, s_slot *arg_1);
void __stdcall actor_behavior_vehicle_reposition_control(long actor_index, s_slot *slot);

/* the slot state of types 0x2c and 0x2b seen past its header (s_slot_2c's layout from +0xc),
   as actor_behavior_peek_start and actor_behavior_cover_move read it */
struct s_actor_cover_state
{
    bool unknown0c;
    bool needs_position;
    short ticks;
    bool is_in_cover;
    byte unknown11;
    bool is_ready_to_leave;
    bool has_facing;
    vector3f facing;
    short unknown20;
    short exposure_grace_ticks;
    bool unknown24;
    bool has_pose;
    byte unknown26[2];
    s_path_node_position point;
    char pose_type;
    bool should_keep_pose;
    bool was_pose_accepted;
    bool has_requested_reload;
    byte unknown3c[0x40 - 0x3c];
};

PRIVATE __forceinline void local_0(real seconds, short *timer)
{
	long ticks;
	__asm
	{
		fld seconds
		fistp ticks
	}
	*timer += (short)ticks;
}

PRIVATE __forceinline void local_1(real seconds, short *timer)
{
	long ticks;
	__asm
	{
		fld seconds
		fistp ticks
	}
	*timer = (short)ticks;
}

/* ---- slot type 0x2c ---- */

// Sets the peek timer to two to four seconds and clears the flag for returning directly to cover.
// @retail 0x1ac090
bool __stdcall actor_behavior_peek_start(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = (s_actor_cover_state *)slot->local_variables;

	local_1(g_game_time_globals->ticks_per_second * ((random_next_real(&g_random_seeds->deterministic_seed, 0, 0) + 1.0f) * 2.0f), &state->ticks);
	state->should_keep_pose = false;
	return true;
}

void actor_clear_recent_attacker_flags(long actor_index);

// Returns to cover on damage or loss of the pose and ends the peek when its timer expires.
// @retail 0x1ac100
short __stdcall actor_behavior_peek_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_cover_state *state = (s_actor_cover_state *)slot->local_variables;
	long unit_index = actor->unit_index;
	short mode = UNIT_MODE(unit_index);
	if (mode != 0 && ((real *)actor->vitality_losses)[1] + ((real *)actor->vitality_losses)[0] > g_math_real_zero)
	{
		short delay = 2 + random_index(&g_random_seeds->deterministic_seed, 3);
		local_0((real)delay * g_game_time_globals->ticks_per_second, &state->ticks);
		state->is_ready_to_leave = false;
		local_1(g_game_time_globals->ticks_per_second * 0.5f, &state->exposure_grace_ticks);
		if (actor->prop_index != NONE)
			actor_clear_recent_attacker_flags(actor_index);
		if (unit_request_by_type(actor->unit_index, 0x24))
		{
			g_actor_behavior_handler_table[0x2c]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			*next = *slot;
			state->should_keep_pose = true;
			result = 0x2b;
		}
		else
			result = g_actor_behavior_result_none;
	}
	else if (mode == 0)
		result = 0x2b;
	else if (state->ticks == 0)
	{
		unit_request_by_type(unit_index, 0x27);
		g_actor_behavior_handler_table[0x2b]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = g_actor_behavior_result_none;
	}
	return result;
}


// Ends the pose and releases the location record unless the actor is going straight back into cover.
// @retail 0x1ac270
void __stdcall actor_behavior_peek_stop(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (!state->should_keep_pose)
	{
		s_actor_view *actor = actor_get(actor_index);
		long local_0 = actor->unit_index;
		s_unit_request request;
		memset(&request, 0, sizeof(request));
		request.type = 0x27;
		unit_request_dispatch(local_0, &request);
		if (!ACTOR_VIEW_3C(actor)->is_awaiting_squad && ACTOR_VIEW_3C(actor)->record_index != NONE)
			dynamic_firing_points_set_owner(actor_index);
	}
}

// Requests a peek from the cover pose and succeeds immediately if the unit is already peeking.
// @retail 0x1ac300
bool __stdcall actor_behavior_peek_move(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	switch (UNIT_MODE(actor->unit_index))
	{
	case 6: result = unit_request_by_type(unit_index, 0x25); break;
	case 7: result = true; break;
	}
	return result;
}

// Decrements the remaining peek time while it is positive.
// @retail 0x1ac360
void __stdcall actor_behavior_peek_tick(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (state->ticks > 0)
		state->ticks--;
}

// Faces the target and allows fire while the unit is in its exposed pose.
// @retail 0x1ac380
void __stdcall actor_behavior_peek_aim_from_cover(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	if (UNIT_MODE(unit_index) == 7)
		actor->wants_to_fire = true;
}

/* ---- slot type 0x2b ---- */

// Gives cover priority three when the actor has a target and is not a swarm.
// @retail 0x1ac3f0
short __stdcall actor_behavior_cover_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && !actor->is_swarm)
		result = 3;
	return result;
}

/* starts the slot: draws the delay and the scale, resets the state and its two timers */
// @retail 0x1ac430
bool __stdcall actor_behavior_cover_start(long actor_index, s_slot *slot)
{
	s_character_2b *character = (s_character_2b *)actor_get_character_cover_settings(actor_index);
	s_slot_2c *state = (s_slot_2c *)slot;
	bool *flag = &state->should_keep_pose;

	if (!state->is_initialized)
	{
		real delay = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, character->lower, character->upper);
		real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real scale = 1.0f + 2.0f * random;

		state->needs_position = true;
		state->is_ready_to_leave = false;
		state->is_in_cover = false;
		state->has_pose = false;
		state->was_pose_accepted = false;
		state->is_initialized = true;
		state->exposure_grace_ticks = 0;
		state->has_requested_reload = false;
		state->dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * scale);
		state->has_facing = false;
		actor_reset_movement_goal(actor_index);
		if (g_math_real_zero > delay)
		{
			state->waits_indefinitely = true;
		}
		else
		{
			state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
			state->waits_indefinitely = false;
		}
	}
	*flag = false;
	return true;
}

// Passes the cover state to a peek when possible or ends the behavior when the wait is over.
// @retail 0x1ac570
short __stdcall actor_behavior_cover_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_slot_2c *state = (s_slot_2c *)slot;

	if (state->is_ready_to_leave)
	{
		g_actor_behavior_handler_table[0x2b]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		if (!actor_has_joint_invitation(actor_index, 0x36) && state->is_in_cover && state->has_pose &&
			g_actor_behavior_handler_table[0x2c]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(g_actor_behavior_handler_table[0x2c]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			TEST_FIELD_BIT(SLOT_TYPE_BITS->can_peek))
		{
			*(s_slot_2c *)next = *state;
			state->should_keep_pose = true;
			result = 0x2c;
		}
		else
		{
			state->should_keep_pose = false;
			result = g_actor_behavior_result_none;
		}
	}
	return result;
}

// Times a call on the way to cover and decides when the actor has waited long enough to leave.
// @retail 0x1acfd0
void __stdcall actor_behavior_cover_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_2b *character = (s_character_2b *)actor_get_character_cover_settings(actor_index);
	s_slot_2c *state = (s_slot_2c *)slot_state_get(slot);

	if (actor->prop_index == NONE)
	{
		state->is_ready_to_leave = true;
	}
	else
	{
		s_prop_node_view *prop = prop_node_get(actor->prop_index);

		if (state->exposure_grace_ticks > 0)
			state->exposure_grace_ticks--;
		if (state->is_in_cover)
		{
			real scale = random_range(1.0f, 3.0f);

			if (state->waits_indefinitely)
			{
				state->is_ready_to_leave = false;
			}
			else
			{
				short remaining = --state->ticks;

				if (prop_is_marked_unreachable(actor->prop_index))
					state->is_ready_to_leave = false;
				else
					state->is_ready_to_leave = actor->is_pursuing_aggressively || actor->shield_vitality >= character->exit_shield_threshold && remaining <= 0;
			}
			state->dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * scale);
		}
		else if (state->dialogue_delay_ticks > 0 && --state->dialogue_delay_ticks == 0)
		{
			ai_dialogue_request_actor_line(0x47, actor_index, NULL, prop->object_index, NONE);
		}
	}
}

// Faces the chosen direction, requests a cover pose once aligned and otherwise tracks the target.
// @retail 0x1ad130
void __stdcall actor_behavior_cover_face_and_take(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_cover_state *state = (s_actor_cover_state *)slot->local_variables;
	if (actor_get(actor_index)->route_status == 2)
	{
		if (state->has_pose)
		{
			if (state->has_facing && dot3f(&actor->forward, &state->facing) > 0.95f)
			{
				short mode = UNIT_MODE(actor->unit_index);
				if (mode == 0 || mode == 7)
				{
					s_unit_request request;
					request.type = 0x24;
					path_point_get_world_position(&state->point, &request.cover_pose.point);
					union s_cover_facing_components { dword components[3]; vector3f look_direction; };
					s_cover_facing_components local_4;
					local_4.look_direction = state->facing;
					dword local_1 = local_4.components[0];
					dword local_2 = local_4.components[1];
					dword local_3 = local_4.components[2];
					*(dword *)&request.cover_pose.facing.i = local_1;
					request.cover_pose.cover_mode = state->pose_type;
					*(dword *)&request.cover_pose.facing.j = local_2;
					*(dword *)&request.cover_pose.facing.k = local_3;
					if (unit_request_dispatch(actor->unit_index, &request))
					{
						state->exposure_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
						state->was_pose_accepted = true;
					}
					else
						state->has_pose = false;
				}
			}
		}
		else
			actor->should_crouch_at_rest = true;
	}
	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);
		actor->wants_weapon_raised = true;
		if (view)
		{
			if (actor_get(actor_index)->route_status == 2 && state->has_facing && state->has_pose)
			{
				actor->aiming_mode = 3;
				actor->aiming_direction_type = 4;
				actor->aiming_target.vector = state->facing;
				actor->requests_precise_facing = true;
			}
			else if (node->visibility >= 1 || 1.0f > (g_game_time_globals->game_time - view->last_seen_time) * g_game_time_globals->rate)
			{
				actor->wants_to_fire = true;
				actor->aiming_mode = 4;
				actor->aiming_direction_type = 2;
			}
			else if (!view->is_last_position_checked && view->last_position_sight <= 0)
			{
				actor->aiming_mode = 3;
				actor->aiming_direction_type = 2;
			}
			else if (actor_has_arrived(actor_index) && state->has_facing)
			{
				actor->aiming_mode = 3;
				actor->aiming_direction_type = 4;
				actor->aiming_target.vector = state->facing;
			}
			else
			{
				actor->aiming_mode = 2;
				actor->aiming_direction_type = 2;
			}
		}
		else
		{
			actor->aiming_mode = 2;
			actor->aiming_direction_type = 2;
		}
		if (actor->is_flying)
			actor->can_flight_boost = true;
	}
}

// Tests whether combat status, target range or visibility calls for a different cover position.
// @retail 0x1acd30
bool actor_cover_is_exposed(long actor_index, s_prop_datum_54 *prop)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (ACTOR_VIEW_3C(actor)->highest_threat_level >= 12)
	{
		result = true;
	}
	else if (UNIT_MODE(actor->unit_index) == 5)
	{
		if (2.0f > prop->distance)
			result = true;
	}
	else if (prop->visibility >= 1)
	{
		result = true;
	}
	return result;
}

// Records when cover ends and releases the pose and location unless the actor is about to peek.
// @retail 0x1ad400
void __stdcall actor_behavior_cover_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_2c *state = (s_slot_2c *)slot;

	ACTOR_VIEW_3C(actor)->last_cover_time = g_game_time_globals->game_time;
	long unit_index = actor->unit_index;
	short mode = UNIT_MODE(unit_index);
	if (!state->should_keep_pose)
	{
		if (mode == 6 || mode == 7)
			unit_request_by_type(unit_index, 0x27);
		if (!ACTOR_VIEW_3C(actor)->is_awaiting_squad && ACTOR_VIEW_3C(actor)->record_index != NONE)
			dynamic_firing_points_set_owner(actor_index);
	}
}

// Clears the request to use a specific cover pose when the position is reset.
// @retail 0x1ad4a0
void __stdcall actor_behavior_cover_forget_pose(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (state->has_pose)
		state->has_pose = false;
}

/* ---- slot type 0x54 ---- */

// Tests whether the target is farther than the vehicle setting or the default of twenty units.
// @retail 0x1ad4c0
bool actor_vehicle_target_is_distant(long actor_index, long prop_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	s_tag_element_54 *element = (s_tag_element_54 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);

	if (element)
	{
		s_prop_datum_54 *prop = (s_prop_datum_54 *)prop_node_get(prop_index);
		real range = element->preferred_range > g_math_real_zero ? element->preferred_range : 20.0f;
		result = prop->distance > range;
	}
	return result;
}

// Gives a behavior priority three if the actor has a target and zero otherwise.
// @retail 0x1ad550
short __stdcall actor_behavior_target_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->prop_index != NONE)
		result = 3;
	return result;
}

// Clears the destination flag and the time spent beyond target range.
// @retail 0x1ad590
bool __stdcall actor_behavior_vehicle_reposition_start(long actor_index, s_slot *slot)
{
	s_slot_54 *state = (s_slot_54 *)slot;

	state->has_destination = false;
	state->ticks = 0;
	return true;
}

// Returns to combat on arrival or after too long beyond range and stops if the vehicle or target is lost.
// @retail 0x1ad5b0
short __stdcall actor_behavior_vehicle_reposition_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->vehicle_index != NONE)
	{
		s_slot_54_data *state = (s_slot_54_data *)slot->local_variables;
		s_tag_element_54 *element = (s_tag_element_54 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);
		if (actor->prop_index != NONE && element)
		{
			result = g_actor_behavior_result_continue;
			if (actor_vehicle_target_is_distant(actor_index, actor->prop_index))
				state->ticks++;
			else
				state->ticks = 0;
			if (state->has_destination && actor_has_arrived(actor_index) ||
				(real)state->ticks * g_game_time_globals->rate > element->distance_grace_time)
			{
				result = 0xe;
			}
		}
	}
	return result;
}

void actor_update_path_location(long actor_index);
real vector3f_normalize_get_length(vector3f *v);
void path_point_vector_between(s_path_node_position const *a, s_path_node_position const *b, vector3f *out);

// Allows fire and requests boost when the next point on the route is far enough straight ahead.
// @retail 0x1ada70
void __stdcall actor_behavior_vehicle_reposition_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 2;
	actor->aiming_direction_type = 2;
	actor->wants_to_fire = true;
	if (((s_slot_54 *)slot)->has_destination)
	{
		char index = actor->path_index;

		if (index < actor->path_count)
		{
			s_tag_element_54 *element = (s_tag_element_54 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);
			real distance = 4.0f;
			s_actor_point_entry *entry = &actor->path_entries[index];
			vector3f direction;

			if (element->minimum_boost_distance > 0.0f)
				distance = element->minimum_boost_distance;
			actor_update_path_location(actor_index);
			path_point_vector_between(&actor->location.point, &entry->point, &direction);
			if (vector3f_normalize_get_length(&direction) > distance && dot3f(&actor->forward, &direction) > 0.9f)
				actor_set_boost(actor_index, true);
		}
	}
}
/* ---- the handlers ---- */

long g_actor_behavior_cover_mask = 0xffc;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_mask
s_slot_handler_2 g_actor_behavior_peek =
{
	{
		0x2c, 2, 0, -2, 0,
		0, (t_slot_evaluate)actor_behavior_peek_evaluate, actor_behavior_peek_start, actor_behavior_peek_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_peek_move, actor_behavior_peek_tick, actor_behavior_peek_aim_from_cover
};
static c_slot_mask_initializer actor_peek_initialize_mask(g_actor_behavior_peek.head.mask, g_actor_behavior_cover_mask);

// retail sets mask at start-up from the constant at g_actor_behavior_cover_mask
s_slot_handler_2 g_actor_behavior_cover =
{
	{
		0x2b, 2, 0, -2, 0,
		actor_behavior_cover_priority, (t_slot_evaluate)actor_behavior_cover_evaluate, actor_behavior_cover_start, actor_behavior_cover_stop, NONE, {0},
		0, 0, 0, actor_behavior_cover_forget_pose, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_cover_move, actor_behavior_cover_tick, actor_behavior_cover_face_and_take
};
static c_slot_mask_initializer actor_take_cover_initialize_mask(g_actor_behavior_cover.head.mask, g_actor_behavior_cover_mask);

long g_actor_behavior_vehicle_reposition_mask = 0xbfc;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_reposition_mask
s_slot_handler_2 g_actor_behavior_vehicle_reposition =
{
	{
		0x54, 2, 0, -2, 0,
		actor_behavior_target_priority, actor_behavior_vehicle_reposition_evaluate, actor_behavior_vehicle_reposition_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_reposition_move, 0, actor_behavior_vehicle_reposition_control
};
static c_slot_mask_initializer actor_vehicle_reposition_initialize_mask(g_actor_behavior_vehicle_reposition.head.mask, g_actor_behavior_vehicle_reposition_mask);


void object_get_facing_in_world(long arg_0, vector3f *arg_1, vector3f *arg_2);
bool vehicle_start_trick(long arg_0, long arg_1);
bool actor_is_following_path(long arg_0);
// Selects a position at the preferred range and may start a vehicle trick toward the chosen side.
// @retail 0x1ad6a0
bool __stdcall actor_behavior_vehicle_reposition_move(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	bool local_1 = true;
	s_slot_54 *local_2 = (s_slot_54 *)arg_1;
	if (local_0->can_update_path)
	{
		if (local_2->has_destination && actor_is_following_path(arg_0))
			goto done;
		s_tag_element_54 *local_3 = (s_tag_element_54 *)actor_get_character_vehicle_entry(arg_0,
			ai_object_get(local_0->vehicle_index)->definition_index);
		if (local_3)
		{
			byte *local_4 = ai_scratch_buffer_get();
			s_firing_position_candidate_view local_7;
			bool local_9;
			s_reference local_10;
			{
				long local_8;
				s_firing_position_request local_5;
				memset(&local_5, 0, sizeof(local_5));
				*(real *)((byte *)&local_5 + 0x60) = 15.0f;
				local_5.type = 7;
				local_5.allows_random_fallback = true;
				local_5.prefers_forward_positions = true;
				real local_6 = local_3->preferred_range > 0.0f ? local_3->preferred_range : 20.0f;
				local_5.minimum_travel_distance = local_6 * 0.5f;
				local_5.minimum_target_distance = local_6;
				local_5.preferred_target_distance = local_6 + 10.0f;
				local_10 = actor_find_firing_position(arg_0, &local_5, &local_7,
					&local_8, local_4, &local_9);
				local_10 = actor_adopt_firing_position(arg_0, local_10, local_8, local_4, local_9, true);
			}
			s_reference local_11 = g_firing_position_none;
			if (*(long *)&local_10 == *(long *)&local_11)
			{
				local_1 = false;
				actor_get(arg_0)->can_update_path = local_1;
			}
			else
			{
				if (!local_2->has_destination && local_0->steering_mode == 4 && local_0->prop_index != NONE)
				{
					s_prop_node_view *local_12 = prop_node_get(local_0->prop_index);
					s_prop_state_view *local_13 = prop_node_state(local_12);
					if (local_12->state >= 1 && local_12->state <= 2 && *(bool *)((byte *)local_13 + 0x64))
					{
						long local_14 = local_0->vehicle_index;
						vector3f local_15;
						vector3f local_16;
						object_get_facing_in_world(local_14, &local_15, &local_16);
						vector3f local_17;
						vector3d_from_points3d(&local_0->position, &local_13->position, &local_17);
						vector3f_normalize_get_length(&local_17);
						real local_18 = dot3f(&local_15, &local_17);
						if (local_18 > 0.9f)
						{
							vector3f local_21;
							vector3d_from_points3d(&local_0->position, &local_7.point, &local_21);
							real local_19 = vector3f_normalize_get_length(&local_21);
							local_18 = dot3f(&local_15, &local_21);
							if (local_18 > 0.707106769f)
							{
								vector3f side;
								cross3f(&local_16, &local_15, &side);
								real local_20 = dot3f(&side, &local_21);
								local_20 *= local_19;
								long trick = 0;
								if (local_20 > 1.0f)
									trick = 1;
								else if (-1.0f > local_20)
									trick = 2;
								if (trick)
									vehicle_start_trick(local_14, trick);
							}
						}
					}
				}
				local_2->has_destination = true;
			}
			ai_scratch_buffer_release(local_4);
		}
		else
			local_1 = false;
	}
done:
	return local_1;
}

#include "object_markers.h"
#include "object_dispatch.h"

struct s_record_motion_view;
point3f *object_get_world_position(long arg_0, point3f *arg_1);
short __stdcall objects_search_by_radius(long arg_0, dword arg_1, void const *arg_2,
	point3f const *arg_3, real arg_4, long *arg_5, short arg_6);
bool dynamic_firing_points_can_attach(long arg_0, long arg_1, bool arg_2);
short __stdcall dynamic_firing_points_collect_markers(long arg_0, s_object_marker *arg_1, short *arg_2, short arg_3);
long dynamic_firing_points_find(long arg_0, short arg_1);
long dynamic_firing_points_create_cover(long arg_0);
void dynamic_firing_points_attach_actor(long arg_0, long arg_1);
void dynamic_firing_points_detach_actor(long arg_0);
bool dynamic_firing_points_project_marker(long arg_0, s_record_motion_view const *arg_1, short arg_2,
	point3f *arg_3, s_path_node_position *arg_4, long *arg_5);
bool dynamic_firing_points_add_marker(long arg_0, s_path_node_position const *arg_1, short arg_2,
	short arg_3, long arg_4, vector3f const *arg_5);

struct s_cover_object_definition
{
	byte field_0[0x5c];
	long ai_property_count;
	dword *ai_properties;
};

struct s_cover_pathfinding_view
{
	byte field_0[0xc4];
	long pathfinding_count;
	void *pathfinding;
};

struct s_cover_location_record
{
	byte field_0[0x40];
	dword active[1];
	byte field_44[0x484 - 0x44];
};

// Adds usable markers on the nearest eligible cover object and releases stale locations on failure.
// @retail 0x1ac610
bool __stdcall actor_collect_object_cover_positions(long arg_0, point3f const *arg_1,
	s_object_marker *arg_2, short *arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	bool local_1 = false;
	if (local_0->unit_index != NONE)
	{
		s_ai_object *local_2 = (s_ai_object *)OBJECT_DATUM_GET(local_0->unit_index);
		dword local_3[2];
		local_3[0] = *(dword *)((byte *)local_2 + 0x28);
		local_3[1] = *(dword *)((byte *)local_2 + 0x2c);
		point3f local_4;
		object_get_world_position(local_0->unit_index, &local_4);
		long local_5[20];
		short local_6 = objects_search_by_radius(1, 0x8c3, local_3, &local_4, 4.0f, local_5, 20);
		if (local_6 > 0)
		{
			long local_7 = NONE;
			real local_8 = 3.402823466e38f;
			for (short local_9 = 0; local_9 < local_6; ++local_9)
			{
				long local_10 = local_5[local_9];
				if (local_10 != local_0->unit_index)
				{
					s_ai_object *local_11 = ai_object_get(local_10);
					s_cover_object_definition *local_12 = (s_cover_object_definition *)g_tag_instances[local_11->definition_index & 0xffff].bytes;
					if (local_12->ai_property_count > 0 && (*local_12->ai_properties & 4) && dynamic_firing_points_can_attach(arg_0, local_10, false))
					{
						vector3f local_13;
						local_13.i = local_11->position.x - local_2->position.x;
						local_13.j = local_11->position.y - local_2->position.y;
						local_13.k = local_11->position.z - local_2->position.z;
						real local_14 = local_13.k * local_13.k;
						local_14 += local_13.j * local_13.j;
						local_14 += local_13.i * local_13.i;
						if (local_8 > local_14)
						{
							local_8 = local_14;
							local_7 = local_10;
						}
					}
				}
			}
			if (local_7 != NONE)
			{
				short local_15 = dynamic_firing_points_collect_markers(local_7, arg_2, arg_3, 32);
				if (local_15 > 0 && ((s_cover_pathfinding_view *)g_loaded_level_section)->pathfinding_count > 0 && ((s_cover_pathfinding_view *)g_loaded_level_section)->pathfinding)
				{
					long local_16 = NONE;
					s_cover_location_record *local_17 = NULL;
					for (short local_18 = 0; local_18 < local_15; ++local_18)
					{
						s_object_marker *local_19 = &arg_2[local_18];
						vector3f local_20;
						local_20.i = arg_1->x - local_19->matrix.position.x;
						local_20.j = arg_1->y - local_19->matrix.position.y;
						local_20.k = arg_1->z - local_19->matrix.position.z;
						if (dot3f(g_real_math_up3d, &local_19->matrix.forward) > 0.95f)
						{
							vector3f const *local_21 = &local_19->matrix.up;
							real local_22 = local_21->k * local_20.k;
							local_22 += local_21->j * local_20.j;
							local_22 += local_21->i * local_20.i;
							if (0.0f > local_22)
							{
								if (local_16 == NONE)
								{
									local_16 = dynamic_firing_points_find(local_7, 1);
									if (local_16 == NONE)
										local_16 = dynamic_firing_points_create_cover(local_7);
									if (local_16 == NONE)
										break;
									dynamic_firing_points_set_owner(arg_0, local_7);
									dynamic_firing_points_attach_actor(local_16, arg_0);
									local_17 = (s_cover_location_record *)g_ai_dynamic_firing_points->data + (local_16 & 0xffff);
									local_1 = true;
								}
								if (local_16 != NONE && !(local_17->active[local_18 >> 5] & (1UL << (local_18 & 31))))
								{
									s_path_node_position local_23;
									long local_24;
									if (dynamic_firing_points_project_marker(local_16, (s_record_motion_view const *)local_19,
										arg_3[local_18], NULL, &local_23, &local_24) && local_24 != NONE && local_24 != 0xffff)
										dynamic_firing_points_add_marker(local_16, &local_23, local_18, arg_3[local_18], local_24, local_21);
								}
							}
						}
					}
				}
			}
		}
	}
	if (!local_1)
	{
		local_0 = actor_get(arg_0);
		if (*(long *)((byte *)local_0 + 0x3f8) != NONE)
		{
			if (*(long *)((byte *)local_0 + 0x3f4) != NONE)
				dynamic_firing_points_detach_actor(arg_0);
			*(long *)((byte *)local_0 + 0x3f8) = NONE;
			*(short *)((byte *)local_0 + 0x3fc) = 0;
		}
	}
	return local_1;
}


struct s_actor_cover_pose;
struct s_actor_cover_marker;
bool actor_set_cover_pose_goal(s_actor_cover_pose const *arg_2, long arg_0, s_reference arg_1, s_actor_cover_marker const *arg_8,
	bool arg_3, s_path_node_position *arg_4, vector3f *arg_5,
	signed char *arg_6, bool *arg_7);

struct s_actor_cover_destination
{
	byte field_0;
	bool needs_position;
	byte field_2[5];
	bool has_facing;
	vector3f facing;
	byte field_14[5];
	bool has_pose;
	byte field_1a[2];
	s_path_node_position point;
	signed char pose_type;
	byte field_2d;
	bool was_pose_accepted;
};

// Tries a pose at the selected position or moves there and derives the facing from the last path segment.
// @retail 0x1ac9e0
bool actor_move_to_cover_position(long arg_0, s_reference arg_1, s_actor_cover_pose const *arg_2,
	byte *arg_4, bool arg_5, long arg_3, s_actor_cover_marker const *arg_6, s_actor_cover_destination *arg_7)
{
	s_actor_view *local_1 = actor_get(arg_0);
	bool result = false;
	bool local_0 = false;
	arg_7->has_facing = false;
	s_firing_position_definition_view *local_2 = firing_position_resolve_reference(arg_1);
	if (*(short const *)((byte const *)arg_2 + 0x5c) != 0 &&
		*(long *)((byte *)local_2 + 0x14) != NONE &&
		*(long *)((byte *)local_2 + 0x14) != 0xffff)
	{
		result = actor_set_cover_pose_goal(arg_2, arg_0, arg_1, arg_6, false, &arg_7->point,
			&arg_7->facing, &arg_7->pose_type, &local_0);
		if (result)
		{
			arg_7->has_pose = true;
			arg_7->was_pose_accepted = false;
			arg_7->has_facing = true;
			arg_7->needs_position = false;
			goto done;
		}
		if (local_0)
			goto done;
	}
	{
		s_reference local_3 = actor_adopt_firing_position(arg_0, arg_1, arg_3, arg_4, arg_5, true);
		arg_7->needs_position = false;
		s_reference local_4 = g_firing_position_none;
		if (*(long *)&local_3 == *(long *)&local_4)
		{
			actor_get(arg_0)->can_update_path = false;
			result = false;
			goto done;
		}
		arg_7->has_pose = false;
		result = true;
		if (local_1->path_count > 0)
		{
			actor_update_path_location(arg_0);
			s_path_node_position const *local_6 = (s_path_node_position const *)((byte *)local_1 +
				0x52c + local_1->path_count * 0x1c);
			s_path_node_position const *local_7;
			if (local_1->path_count > 1)
				local_7 = (s_path_node_position const *)((byte *)local_1 +
					0x510 + local_1->path_count * 0x1c);
			else
				local_7 = (s_path_node_position const *)((byte *)local_1 + 0x27c);
			if (local_6 && local_7)
			{
				path_point_vector_between(local_6, local_7, &arg_7->facing);
				arg_7->facing.k = 0.0f;
				arg_7->has_facing = vector3f_normalize_get_length(&arg_7->facing) > g_math_real_zero;
			}
		}
	}
done:
	return result;
}


union s_cover_search_workspace
{
	short marker_types[32];
	s_firing_position_candidate_view candidate;
};

// Searches for cover using nearby object markers when available and starts moving to the selected position.
// @retail 0x1acb50
bool __stdcall actor_find_and_enter_cover(long arg_0, s_slot *arg_1)
{
	bool local_16 = false;
	s_actor_view *local_0 = actor_get(arg_0);
	s_actor_object_observation *local_1 = prop_state_get_from_ref((s_prop_datum *)prop_node_get(local_0->prop_index));
	bool local_2 = false;
	*(bool *)((byte *)arg_1 + 4) = false;
	((s_actor_cover_destination *)arg_1)->has_pose = false;
	long local_3 = local_0->unit_index;
	short local_4 = UNIT_MODE(local_3);
	if (local_4 != 7)
	{
		if (local_4 == 6)
			unit_request_by_type(local_3, 0x27);
		if (!REFERENCE_EQUAL(local_0->claimed_firing_position, g_firing_position_none))
			actor_remember_firing_position(arg_0, local_0->claimed_firing_position, false);
	}
	s_object_marker local_6[32];
	s_cover_search_workspace local_7;
	if (!ACTOR_VIEW_3C(local_0)->is_awaiting_squad)
		local_2 = actor_collect_object_cover_positions(arg_0, (point3f const *)((byte *)local_1 + 4), local_6, local_7.marker_types);
	s_firing_position_request local_8;
	memset(&local_8, 0, sizeof(local_8));
	local_8.type = 2;
	local_8.uses_target_attractor = true;
	local_8.pull_weight = 10.0f;
	local_8.attractor_radius = 3.0f;
	local_8.allows_random_fallback = true;
	local_8.allows_perches = true;
	s_object_marker *local_9 = local_2 ? local_6 : NULL;
	*(s_object_marker **)((byte *)&local_8 + 0x64) = local_9;
	byte *local_10 = ai_scratch_buffer_get();

	long local_12;
	bool local_13;
	s_reference local_14 = actor_find_firing_position(arg_0, &local_8, (s_firing_position_candidate_view *)&local_7.candidate,
		&local_12, local_10, &local_13);
	s_reference local_15 = g_firing_position_none;
	if (*(long *)&local_14 == *(long *)&local_15)
	{
		local_16 = false;
		actor_get(arg_0)->can_update_path = local_16;
	}
	else
		local_16 = actor_move_to_cover_position(arg_0, local_14, (s_actor_cover_pose const *)&local_7.candidate,
			local_10, local_13, local_12, (s_actor_cover_marker const *)local_9, (s_actor_cover_destination *)arg_1);
	ai_scratch_buffer_release(local_10);
	return local_16;
}

#include "actor_shared_records.h"
bool firing_position_is_suitable(long arg_0, s_reference arg_1, s_prop_search *arg_2);
bool __stdcall actor_find_and_enter_cover(long arg_0, s_slot *arg_1);

// Seeks a new position when exposed, checks it on the way and signals arrival once the unit is in cover.
// @retail 0x1acda0
bool __stdcall actor_behavior_cover_move(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    // the slot is read once at entry, as actor_behavior_cover_tick reads its own
    s_actor_cover_state *state = (s_actor_cover_state *)((byte *)*(s_slot *volatile *)&slot + sizeof(s_slot_header));
    volatile bool result = true;
    if (actor->is_swarm)
        return false;
    if (state->is_ready_to_leave)
    {
        result = false;
        return result;
    }
    s_prop_node_view *node = NULL;
    if (actor->prop_index != NONE)
        node = prop_node_get(actor->prop_index);
    if (state->exposure_grace_ticks > 0 || !state->needs_position && actor_has_arrived(actor_index) && !state->is_in_cover)
        actor_clear_recent_attacker_flags(actor_index);
    long unit_index;
    if (REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) ||
        state->is_in_cover && node && state->exposure_grace_ticks == 0 &&
        (unit_index = actor->unit_index, !unit_animation_blocks_new_action(unit_index)) && actor_cover_is_exposed(actor_index, (s_prop_datum_54 *)node))
    {
        state->needs_position = true;
        state->is_in_cover = false;
    }
    if (!state->needs_position)
    {
        bool active = actor_get(actor_index)->route_status == 2;
        if (active)
        {
            if (!state->is_in_cover &&
                (!state->has_pose || state->was_pose_accepted && (unit_index = actor->unit_index, !unit_animation_blocks_new_action(unit_index))))
            {
                if (node)
                    ai_dialogue_request_actor_line(0x8a, actor_index, NULL, node->object_index, NONE);
                if (!state->has_requested_reload)
                {
                    unit_request_by_type(actor->unit_index, 0);
                    state->has_requested_reload = true;
                }
                state->is_in_cover = true;
            }
        }
        else
            state->is_in_cover = active;
    }
    if (actor->can_update_path)
    {
        if (state->needs_position)
        {
            bool child_result = actor_find_and_enter_cover(actor_index, (s_slot *)state);
            result = child_result;
            return child_result;
        }
        if (actor_is_following_path(actor_index) && !REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
        {
            s_firing_position_request request;
            memset(&request, 0, sizeof(request));
            request.type = 2;
            request.uses_target_attractor = true;
            request.pull_weight = 10.0f;
            request.attractor_radius = 3.0f;
            request.allows_random_fallback = true;
            request.allows_perches = 1;
            if (!firing_position_is_suitable(actor_index, actor->claimed_firing_position, (s_prop_search *)&request))
                state->needs_position = true;
        }
    }
    return result;
}
