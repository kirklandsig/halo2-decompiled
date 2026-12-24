// @flags /O2 /arch:SSE /Gr
/* Actors take cover (type 0x2b) at a level firing position or an object marker and lean out to shoot
   (0x2c). Vehicles move to a position at the right range from their target (0x54). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "unit_requests.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "vector_products.h"

/* Cover and peek share a slot layout. A peek carries the slot back into cover only if the unit
   accepts the cover request after a hit. The timer counts ticks left in the current behavior. */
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

/* What the vehicle reposition behavior keeps in its slot. ticks counts the time beyond the preferred
   range. */
struct s_slot_54
{
	s_slot_header header;
	bool has_destination;
	byte unknown0d;
	short ticks;
	byte unknown10[0x40 - 0x10];
};

/* s_slot_54 without the slot header */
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

/* The pose mode of a unit, from its actions, whose offset is the short at +0x346: 0 is no pose, 5 a perch,
   6 in cover and 7 leaning out of cover. */
#define UNIT_MODE(unit_index) \
	(*(short *)((byte *)ai_object_get(unit_index) + 0x36 + *(short *)((byte *)ai_object_get(unit_index) + 0x346)))

#define ACTOR_VIEW_3C(actor) ((s_ai_actor_view_3c *)(actor))

/* The cover settings of the actor's character, as actor_get_character_cover_settings returns them. The time
   in cover lies between lower and upper seconds; a negative time means no limit. */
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

/* The same as random_real_between. The random value goes into a local first to match the original's code. */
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
bool __stdcall actor_behavior_vehicle_reposition_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_reposition_control(long actor_index, s_slot *slot);

/* s_slot_2c without the slot header, as some of the functions here read it */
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

// Adds a time to a timer, rounded to whole ticks. The parameter seconds is already in ticks.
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

// Sets a timer to a time, rounded to whole ticks. The parameter seconds is already in ticks.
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

/* ---- leaning out of cover (type 0x2c) ---- */

// Starts a peek of two to four seconds.
// @retail 0x1ac090
bool __stdcall actor_behavior_peek_start(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = (s_actor_cover_state *)slot->local_variables;

	local_1(g_game_time_globals->ticks_per_second * ((random_next_real(&g_random_seeds->deterministic_seed, 0, 0) + 1.0f) * 2.0f), &state->ticks);
	state->should_keep_pose = false;
	return true;
}

void actor_clear_recent_attacker_flags(long actor_index);

// A hit in a pose adds two to four seconds to the timer. If the unit accepts the cover request,
// it carries that timer into cover. Losing the pose starts cover afresh. If the peek expires
// instead, the unit leaves the pose and cannot choose cover again in this decision.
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

// Only an accepted return to cover after a hit preserves the pose. Otherwise the unit leaves
// the pose and releases its dynamic firing points unless it is waiting for its squad.
// @retail 0x1ac270
void __stdcall actor_behavior_peek_stop(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (!state->should_keep_pose)
	{
		s_actor_view *actor = actor_get(actor_index);
		long actor_unit_index = actor->unit_index;
		s_unit_request request;
		memset(&request, 0, sizeof(request));
		request.type = 0x27;
		unit_request_dispatch(actor_unit_index, &request);
		if (!ACTOR_VIEW_3C(actor)->is_awaiting_squad && ACTOR_VIEW_3C(actor)->record_index != NONE)
			dynamic_firing_points_set_owner(actor_index);
	}
}

// Asks a unit in cover to lean out. Succeeds at once when it already does, and fails in any other pose.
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

// @retail 0x1ac360
void __stdcall actor_behavior_peek_tick(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (state->ticks > 0)
		state->ticks--;
}

// Aims at the target and allows fire while the unit leans out of cover.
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

/* ---- staying in cover (type 0x2b) ---- */

// Priority 3 while the actor has a target, unless it is a swarm.
// @retail 0x1ac3f0
short __stdcall actor_behavior_cover_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && !actor->is_swarm)
		result = 3;
	return result;
}

// Chooses how long to stay in cover and delays the first call on the way there by one to three
// seconds. A peek can supply an initialized slot, in which case only should_keep_pose is cleared.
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

// Once the actor is ready to leave, goes on to a peek if it holds a cover pose and may peek, and else ends.
// An invitation to regroup in cover (type 0x36) also rules out the peek. Cover is barred for the rest of this
// decision either way.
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

// On the way to cover, times a call. In cover, an actor is ready to leave when it pursues aggressively, or
// when its time is over and its shield is back at the character's threshold, but not while its target is
// marked unreachable or the time has no limit. Without a target it is always ready.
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

// At the position, turns to the direction of the cover and takes the cover pose once within about 18 degrees
// of it; without a pose the actor crouches there. On the way it aims and fires at a target that is visible or
// was seen less than a second ago, and otherwise looks toward the target or in the direction of the cover.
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
					/* Copied through a union to match the original's code. */
					union s_cover_facing_components { dword components[3]; vector3f look_direction; };
					s_cover_facing_components facing_bits;
					facing_bits.look_direction = state->facing;
					dword facing_i = facing_bits.components[0];
					dword facing_j = facing_bits.components[1];
					dword facing_k = facing_bits.components[2];
					*(dword *)&request.cover_pose.facing.i = facing_i;
					request.cover_pose.cover_mode = state->pose_type;
					*(dword *)&request.cover_pose.facing.j = facing_j;
					*(dword *)&request.cover_pose.facing.k = facing_k;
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

// A threat level of 12 or more always exposes the actor. At lower levels, a perched unit is exposed
// if the target is less than two units away. Other units are exposed if the target is visible.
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

// Records when cover ends. Unless a peek follows, the unit leaves its cover or peek pose and
// releases its dynamic firing points if it is not waiting for its squad.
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

// Drops the chosen cover pose when the stored locations in the level are cleared.
// @retail 0x1ad4a0
void __stdcall actor_behavior_cover_forget_pose(long actor_index, s_slot *slot)
{
	s_slot_2c *state = (s_slot_2c *)slot;

	if (state->has_pose)
		state->has_pose = false;
}

/* ---- repositioning a vehicle (type 0x54) ---- */

// Tells whether the target is beyond the range that the character prefers in this vehicle, 20 units by
// default. Without settings for the vehicle it never is.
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

// Priority 3 while the actor has a target. The search of areas (type 0x26) uses it too.
// @retail 0x1ad550
short __stdcall actor_behavior_target_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->prop_index != NONE)
		result = 3;
	return result;
}

// @retail 0x1ad590
bool __stdcall actor_behavior_vehicle_reposition_start(long actor_index, s_slot *slot)
{
	s_slot_54 *state = (s_slot_54 *)slot;

	state->has_destination = false;
	state->ticks = 0;
	return true;
}

// Returns to combat (type 0xe) on arrival or once the target stays beyond the preferred range
// longer than allowed. Losing the vehicle, the target or the vehicle settings ends repositioning.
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

// Allows fire and asks for a boost when the next point of the route lies almost straight ahead and farther
// away than the settings' minimum, 4 units by default.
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

// Alert states 2 to 9, on foot or driving. Both handlers get this mask at startup, as in the original.
long g_actor_behavior_cover_mask = 0xffc;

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

// Alert states 2 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_reposition_mask = 0xbfc;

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

void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
bool vehicle_start_trick(long unit_index, long trick);
bool actor_is_following_path(long actor_index);

// The search sets a minimum target distance of the configured range (default 20) and prefers 10 more.
// For its first destination, a vehicle in steering mode 4 tries a trick if a flying target is nearly
// straight ahead and the goal is within 45 degrees ahead but over one unit left (trick 1) or right (2).
// @retail 0x1ad6a0
bool __stdcall actor_behavior_vehicle_reposition_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	s_slot_54 *slot_state = (s_slot_54 *)slot;
	if (actor->can_update_path)
	{
		if (slot_state->has_destination && actor_is_following_path(actor_index))
			goto done;
		s_tag_element_54 *vehicle_settings = (s_tag_element_54 *)actor_get_character_vehicle_entry(actor_index,
			ai_object_get(actor->vehicle_index)->definition_index);
		if (vehicle_settings)
		{
			byte *scratch = ai_scratch_buffer_get();
			s_firing_position_candidate_view candidate;
			bool path_found;
			s_reference reference;
			{
				long previous_owner_index;
				s_firing_position_request request;
				memset(&request, 0, sizeof(request));
				*(real *)((byte *)&request + 0x60) = 15.0f;
				request.type = 7;
				request.allows_random_fallback = true;
				request.prefers_forward_positions = true;
				real wanted_range = vehicle_settings->preferred_range > 0.0f ? vehicle_settings->preferred_range : 20.0f;
				request.minimum_travel_distance = wanted_range * 0.5f;
				request.minimum_target_distance = wanted_range;
				request.preferred_target_distance = wanted_range + 10.0f;
				reference = actor_find_firing_position(actor_index, &request, &candidate,
					&previous_owner_index, scratch, &path_found);
				reference = actor_adopt_firing_position(actor_index, reference, previous_owner_index, scratch, path_found, true);
			}
			s_reference no_position = g_firing_position_none;
			if (*(long *)&reference == *(long *)&no_position)
			{
				result = false;
				actor_get(actor_index)->can_update_path = result;
			}
			else
			{
				if (!slot_state->has_destination && actor->steering_mode == 4 && actor->prop_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(actor->prop_index);
					s_prop_state_view *target_state = prop_node_state(target);
					if (target->state >= 1 && target->state <= 2 && *(bool *)((byte *)target_state + 0x64))
					{
						long own_vehicle_index = actor->vehicle_index;
						vector3f vehicle_forward;
						vector3f vehicle_up;
						object_get_facing_in_world(own_vehicle_index, &vehicle_forward, &vehicle_up);
						vector3f target_direction;
						vector3d_from_points3d(&actor->position, &target_state->position, &target_direction);
						vector3f_normalize_get_length(&target_direction);
						real alignment = dot3f(&vehicle_forward, &target_direction);
						if (alignment > 0.9f)
						{
							vector3f destination_direction;
							vector3d_from_points3d(&actor->position, &candidate.point, &destination_direction);
							real destination_distance = vector3f_normalize_get_length(&destination_direction);
							alignment = dot3f(&vehicle_forward, &destination_direction);
							if (alignment > 0.707106769f)
							{
								vector3f side;
								cross3f(&vehicle_up, &vehicle_forward, &side);
								real side_offset = dot3f(&side, &destination_direction);
								side_offset *= destination_distance;
								long trick = 0;
								if (side_offset > 1.0f)
									trick = 1;
								else if (-1.0f > side_offset)
									trick = 2;
								if (trick)
									vehicle_start_trick(own_vehicle_index, trick);
							}
						}
					}
				}
				slot_state->has_destination = true;
			}
			ai_scratch_buffer_release(scratch);
		}
		else
			result = false;
	}
done:
	return result;
}

#include "object_markers.h"
#include "object_dispatch.h"

struct s_record_motion_view;
point3f *object_get_world_position(long object_index, point3f *result);
short __stdcall objects_search_by_radius(long mask, dword type_mask, void const *location,
	point3f const *position, real radius, long *objects, short maximum_count);
bool dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed);
short __stdcall dynamic_firing_points_collect_markers(long object_index, s_object_marker *markers, short *types, short capacity);
long dynamic_firing_points_find(long owner, short type);
long dynamic_firing_points_create_cover(long object_index);
void dynamic_firing_points_attach_actor(long record_index, long actor_index);
void dynamic_firing_points_detach_actor(long actor_index);
bool dynamic_firing_points_project_marker(long record_index, s_record_motion_view const *motion, short mode,
	point3f *reported_point, s_path_node_position *output, long *output_sector);
bool dynamic_firing_points_add_marker(long record_index, s_path_node_position const *point, short entry_index,
	short type, long owner, vector3f const *direction);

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

// Collects up to 32 markers and their types from the nearest eligible object in a four-unit search.
// An upright marker facing away from target_position lets the actor attach to the cover record.
// That counts as success even if no marker projects onto a path. Failure clears the cover owner.
// @retail 0x1ac610
bool __stdcall actor_collect_object_cover_positions(long actor_index, point3f const *target_position,
	s_object_marker *markers, short *marker_types)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor->unit_index != NONE)
	{
		s_ai_object *unit = (s_ai_object *)OBJECT_DATUM_GET(actor->unit_index);
		dword unit_location[2];
		unit_location[0] = *(dword *)((byte *)unit + 0x28);
		unit_location[1] = *(dword *)((byte *)unit + 0x2c);
		point3f unit_position;
		object_get_world_position(actor->unit_index, &unit_position);
		long object_indices[20];
		short object_count = objects_search_by_radius(1, 0x8c3, unit_location, &unit_position, 4.0f, object_indices, 20);
		if (object_count > 0)
		{
			long closest_object_index = NONE;
			real closest_distance_squared = 3.402823466e38f;
			for (short list_index = 0; list_index < object_count; ++list_index)
			{
				long object_index = object_indices[list_index];
				if (object_index != actor->unit_index)
				{
					s_ai_object *object = ai_object_get(object_index);
					s_cover_object_definition *object_definition = (s_cover_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
					if (object_definition->ai_property_count > 0 && (*object_definition->ai_properties & 4) && dynamic_firing_points_can_attach(actor_index, object_index, false))
					{
						vector3f offset;
						offset.i = object->position.x - unit->position.x;
						offset.j = object->position.y - unit->position.y;
						offset.k = object->position.z - unit->position.z;
						real distance_squared = offset.k * offset.k;
						distance_squared += offset.j * offset.j;
						distance_squared += offset.i * offset.i;
						if (closest_distance_squared > distance_squared)
						{
							closest_distance_squared = distance_squared;
							closest_object_index = object_index;
						}
					}
				}
			}
			if (closest_object_index != NONE)
			{
				short marker_count = dynamic_firing_points_collect_markers(closest_object_index, markers, marker_types, 32);
				if (marker_count > 0 && ((s_cover_pathfinding_view *)g_loaded_level_section)->pathfinding_count > 0 && ((s_cover_pathfinding_view *)g_loaded_level_section)->pathfinding)
				{
					long record_index = NONE;
					s_cover_location_record *record = NULL;
					for (short marker_index = 0; marker_index < marker_count; ++marker_index)
					{
						s_object_marker *marker = &markers[marker_index];
						vector3f target_offset;
						target_offset.i = target_position->x - marker->matrix.position.x;
						target_offset.j = target_position->y - marker->matrix.position.y;
						target_offset.k = target_position->z - marker->matrix.position.z;
						if (dot3f(g_real_math_up3d, &marker->matrix.forward) > 0.95f)
						{
							vector3f const *marker_direction = &marker->matrix.up;
							real target_alignment = marker_direction->k * target_offset.k;
							target_alignment += marker_direction->j * target_offset.j;
							target_alignment += marker_direction->i * target_offset.i;
							if (0.0f > target_alignment)
							{
								if (record_index == NONE)
								{
									record_index = dynamic_firing_points_find(closest_object_index, 1);
									if (record_index == NONE)
										record_index = dynamic_firing_points_create_cover(closest_object_index);
									if (record_index == NONE)
										break;
									dynamic_firing_points_set_owner(actor_index, closest_object_index);
									dynamic_firing_points_attach_actor(record_index, actor_index);
									record = (s_cover_location_record *)g_ai_dynamic_firing_points->data + (record_index & 0xffff);
									result = true;
								}
								if (record_index != NONE && !(record->active[marker_index >> 5] & (1UL << (marker_index & 31))))
								{
									s_path_node_position path_point;
									long sector_index;
									if (dynamic_firing_points_project_marker(record_index, (s_record_motion_view const *)marker,
										marker_types[marker_index], NULL, &path_point, &sector_index) && sector_index != NONE && sector_index != 0xffff)
										dynamic_firing_points_add_marker(record_index, &path_point, marker_index, marker_types[marker_index], sector_index, marker_direction);
								}
							}
						}
					}
				}
			}
		}
	}
	if (!result)
	{
		actor = actor_get(actor_index);
		if (*(long *)((byte *)actor + 0x3f8) != NONE)
		{
			if (*(long *)((byte *)actor + 0x3f4) != NONE)
				dynamic_firing_points_detach_actor(actor_index);
			*(long *)((byte *)actor + 0x3f8) = NONE;
			*(short *)((byte *)actor + 0x3fc) = 0;
		}
	}
	return result;
}

struct s_actor_cover_pose;
struct s_actor_cover_marker;
bool actor_set_cover_pose_goal(s_actor_cover_pose const *entries, long actor_index, s_reference reference, s_actor_cover_marker const *source,
	bool alternate, s_path_node_position *pose_point_out, vector3f *direction_out,
	signed char *type_out, bool *available_out);

/* s_slot_2c without the slot header, as the functions that choose the position read it */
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

// Sets out for the cover pose that goes with a firing position. If the position has none, the actor claims
// the position and will face back along the last stretch of its path. Fails when there is a pose but no path
// to it.
// @retail 0x1ac9e0
bool actor_move_to_cover_position(long actor_index, s_reference reference, s_actor_cover_pose const *pose,
	byte *scratch, bool path_found, long previous_owner_index, s_actor_cover_marker const *markers, s_actor_cover_destination *destination)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	bool pose_available = false;
	destination->has_facing = false;
	s_firing_position_definition_view *firing_position = firing_position_resolve_reference(reference);
	if (*(short const *)((byte const *)pose + 0x5c) != 0 &&
		*(long *)((byte *)firing_position + 0x14) != NONE &&
		*(long *)((byte *)firing_position + 0x14) != 0xffff)
	{
		result = actor_set_cover_pose_goal(pose, actor_index, reference, markers, false, &destination->point,
			&destination->facing, &destination->pose_type, &pose_available);
		if (result)
		{
			destination->has_pose = true;
			destination->was_pose_accepted = false;
			destination->has_facing = true;
			destination->needs_position = false;
			goto done;
		}
		if (pose_available)
			goto done;
	}
	{
		s_reference adopted_reference = actor_adopt_firing_position(actor_index, reference, previous_owner_index, scratch, path_found, true);
		destination->needs_position = false;
		s_reference no_position = g_firing_position_none;
		if (*(long *)&adopted_reference == *(long *)&no_position)
		{
			actor_get(actor_index)->can_update_path = false;
			result = false;
			goto done;
		}
		destination->has_pose = false;
		result = true;
		if (actor->path_count > 0)
		{
			actor_update_path_location(actor_index);
			s_path_node_position const *path_end = (s_path_node_position const *)((byte *)actor +
				0x52c + actor->path_count * 0x1c);
			s_path_node_position const *previous_point;
			if (actor->path_count > 1)
				previous_point = (s_path_node_position const *)((byte *)actor +
					0x510 + actor->path_count * 0x1c);
			else
				previous_point = (s_path_node_position const *)((byte *)actor + 0x27c);
			if (path_end && previous_point)
			{
				path_point_vector_between(path_end, previous_point, &destination->facing);
				destination->facing.k = 0.0f;
				destination->has_facing = vector3f_normalize_get_length(&destination->facing) > g_math_real_zero;
			}
		}
	}
done:
	return result;
}

/* The two uses of the same memory, which match the original's stack. */
union s_cover_search_workspace
{
	short marker_types[32];
	s_firing_position_candidate_view candidate;
};

// Looks for cover, with the markers of a nearby object among the choices, and sets out for it. A unit in a
// cover pose leaves it first and adds its old position to the recent ones; one that leans out of cover keeps
// its pose. The parameter state points past the slot header.
// @retail 0x1acb50
bool __stdcall actor_find_and_enter_cover(long actor_index, s_slot *state)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_object_observation *target_state = prop_state_get_from_ref((s_prop_datum *)prop_node_get(actor->prop_index));
	bool has_object_markers = false;
	*(bool *)((byte *)state + 4) = false;
	((s_actor_cover_destination *)state)->has_pose = false;
	long actor_unit_index = actor->unit_index;
	short pose_mode = UNIT_MODE(actor_unit_index);
	if (pose_mode != 7)
	{
		if (pose_mode == 6)
			unit_request_by_type(actor_unit_index, 0x27);
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
	}
	s_object_marker markers[32];
	s_cover_search_workspace workspace;
	if (!ACTOR_VIEW_3C(actor)->is_awaiting_squad)
		has_object_markers = actor_collect_object_cover_positions(actor_index, (point3f const *)((byte *)target_state + 4), markers, workspace.marker_types);
	s_firing_position_request request;
	memset(&request, 0, sizeof(request));
	request.type = 2;
	request.uses_target_attractor = true;
	request.pull_weight = 10.0f;
	request.attractor_radius = 3.0f;
	request.allows_random_fallback = true;
	request.allows_perches = true;
	s_object_marker *cover_markers = has_object_markers ? markers : NULL;
	*(s_object_marker **)((byte *)&request + 0x64) = cover_markers;
	byte *scratch = ai_scratch_buffer_get();

	long previous_owner_index;
	bool path_found;
	s_reference reference = actor_find_firing_position(actor_index, &request, (s_firing_position_candidate_view *)&workspace.candidate,
		&previous_owner_index, scratch, &path_found);
	s_reference no_position = g_firing_position_none;
	if (*(long *)&reference == *(long *)&no_position)
	{
		result = false;
		actor_get(actor_index)->can_update_path = result;
	}
	else
		result = actor_move_to_cover_position(actor_index, reference, (s_actor_cover_pose const *)&workspace.candidate,
			scratch, path_found, previous_owner_index, (s_actor_cover_marker const *)cover_markers, (s_actor_cover_destination *)state);
	ai_scratch_buffer_release(scratch);
	return result;
}

#include "actor_shared_records.h"
bool firing_position_is_suitable(long actor_index, s_reference reference, s_prop_search *search);
bool __stdcall actor_find_and_enter_cover(long actor_index, s_slot *state);

// Looks for new cover when the actor lacks a position or is exposed. An unsuitable position on the
// way triggers another search on the next path update. On taking cover the actor requests a call
// if it has a target and requests a reload (0) only the first time.
// @retail 0x1acda0
bool __stdcall actor_behavior_cover_move(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    // Read through a volatile pointer to match the original's code.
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
