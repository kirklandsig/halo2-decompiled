// @flags /O2 /arch:SSE /Gr
/* The blocker leap behavior (type 0x20): the actor goes to the object that hides its target and leaps onto
   it. */
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_movement_goals.h"
#include "props.h"

/* what the behavior keeps in its slot */
struct s_slot_20
{
	s_slot_header header;
	bool has_leapt;
	bool was_airborne;
	byte unknown0e[2];
	long blocker_index;
	long sector_index;
	s_location_view ground_location;
	byte unknown2c[0x40 - 0x2c];
};

short __stdcall actor_behavior_blocker_leap_priority(long actor_index);
short __stdcall actor_behavior_blocker_leap_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_blocker_leap_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
bool __stdcall actor_behavior_blocker_leap_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_blocker_leap_control(long actor_index, s_slot *slot);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
void actor_reset_movement_goal(long index);

/* the start of a character's movement settings */
struct s_character_a50
{
	byte unknown00[4];
	real radius;
};

long character_movement_settings_get(long index);
bool path_choose_leap_marker(long actor_index, long object_index, real distance, void *path, point3f *point);
bool biped_is_airborne(long object_index);

s_actor_object_observation *prop_state_get_by_index(long prop_ref_index);
real normalize2d(point2f *v);
bool actor_request_animation(long actor_index, long animation, long const *target);
bool actor_find_leap_point(point3f *point, long actor_index, long object_index);
point3f *object_get_world_position(long object_index, point3f *result);
bool actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target);

// Gives priority 3 if a biped is less than 4 units from the blocker and a test jump can reach the
// landing point. The test starts at the actor's height, one bounding radius in the negative x direction
// from the landing point. It does not use the actor's actual horizontal position.
// @retail 0x1be4b0
short __stdcall actor_behavior_blocker_leap_priority(long actor_index)
{
	struct { point3f origin; point3f point; } geometry;
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;
	if (actor->prop_index != NONE && actor->sight_blocker_index != NONE)
	{
		if (object_get(actor->unit_index)->type == 0)
		{
			object_get_world_position(actor->sight_blocker_index, &geometry.point);
			real x = actor->position.x - geometry.point.x;
			real y = actor->position.y - geometry.point.y;
			real z = actor->position.z - geometry.point.z;
			real distance = z * z;
			distance += x * x;
			distance += y * y;
			if (distance < 16.0f && actor_find_leap_point(&geometry.point, actor_index, actor->sight_blocker_index))
			{
				geometry.origin = geometry.point;
				geometry.origin.x -= object_get(actor->sight_blocker_index)->bounds_radius;
				geometry.origin.z = actor->position.z;
				if (actor_can_jump_to_point(actor_index, &geometry.origin, &geometry.point))
				{
					result = 3;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

// Requires a target and a saved blocker. Until a jump succeeds, the blocker's speed must be below 0.1.
// Once the actor has been seen airborne, the blocker no longer has to hide the target. After landing
// recovery the actor requests an animation toward the target if possible and the behavior ends.
// @retail 0x1be6e0
short __stdcall actor_behavior_blocker_leap_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_20 *state = (s_slot_20 *)slot_state_get(slot);
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_index != NONE && state->blocker_index != NONE &&
		(actor->sight_blocker_index == state->blocker_index || state->was_airborne))
	{
		vector3f const *velocity = &object_get(state->blocker_index)->velocity;
		if (state->has_leapt || velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k < 0.1f * 0.1f)
		{
			result = g_actor_behavior_result_continue;
			s_slot_object_view *unit = object_get(actor->unit_index);
			if (unit->type == 0 && state->was_airborne && !biped_is_airborne(actor->unit_index) &&
				*(short *)((byte *)unit + 0x34c) == NONE)
			{
				point3f const *point = &prop_state_get_by_index(actor->prop_index)->position;
				point2f direction;
				direction.x = point->x - actor->position.x;
				direction.y = point->y - actor->position.y;
				if (normalize2d(&direction) > 0.0f)
					actor_request_animation(actor_index, 0x700002c, (long const *)&direction);
				result = g_actor_behavior_result_none;
			}
		}
	}
	return result;
}

// Uses the nearest upward-facing leap marker, allowing the character's radius at the ends of its span.
// Falls back to the top of the bounding sphere if no marker qualifies. Always returns true.
// @retail 0x1be410
bool actor_find_leap_point(point3f *point, long actor_index, long object_index)
{
	s_slot_object_view *object = object_get(object_index);
	real distance = 0.2f;
	s_character_a50 *character = (s_character_a50 *)character_movement_settings_get(actor_get(actor_index)->character_index);
	byte path[0x70];

	if (character)
		distance = character->radius;
	if (!path_choose_leap_marker(actor_index, object_index, distance, path, point))
	{
		*point = object->bounds_center;
		point->z += object->bounds_radius;
	}
	return true;
}

// Saves the blocker and its ground location, then clears the movement goal. A missing ground sector
// prevents the leap from starting.
// @retail 0x1be630
bool __stdcall actor_behavior_blocker_leap_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_slot_20 *state = (s_slot_20 *)slot;

		path_find_root_ground_point(actor->sight_blocker_index, &state->sector_index, &state->ground_location);
		if (state->sector_index != NONE)
		{
			state->blocker_index = actor->sight_blocker_index;
			actor_reset_movement_goal(actor_index);
			result = true;
		}
	}
	return result;
}

// Restores perception even if the behavior ends before the actor lands.
// @retail 0x1be6b0
void __stdcall actor_behavior_blocker_leap_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->is_perception_suppressed = false;
}

// Moves the actor toward the object until it leaps, then notes when it is in the air. Returns false to give
// up.
// @retail 0x1be840
bool __stdcall actor_behavior_blocker_leap_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_20 *state = (s_slot_20 *)slot;

	if (state->blocker_index == NONE)
		result = false;
	else if (actor->sight_blocker_index == state->blocker_index || state->was_airborne)
	{
		if (state->has_leapt)
		{
			if (object_get(actor->unit_index)->type != 0)
				result = false;
			else if (biped_is_airborne(actor->unit_index))
				state->was_airborne = true;
		}
		else if (!actor_set_point_goal(actor_index, &state->ground_location.point, state->sector_index, state->blocker_index, false))
			result = false;
	}
	return result;
}

// Forgets the object when the locations stored for the current level geometry are cleared.
// @retail 0x1be9d0
void __stdcall actor_behavior_blocker_leap_reset(long actor_index, s_slot *slot)
{
	s_slot_20 *state = (s_slot_20 *)slot;

	state->blocker_index = NONE;
}

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_blocker_leap_mask = 0x1ff8;

s_slot_handler_2 g_actor_behavior_blocker_leap =
{
	{
		0x20, 2, 0, -2, 0,
		actor_behavior_blocker_leap_priority, actor_behavior_blocker_leap_evaluate, actor_behavior_blocker_leap_start, actor_behavior_blocker_leap_stop, NONE, {0},
		0, 0, actor_behavior_release_object, actor_behavior_blocker_leap_reset, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_blocker_leap_move, slot_proc_nothing, actor_behavior_blocker_leap_control
};
static c_slot_mask_initializer actor_blocker_leap_initialize_mask(g_actor_behavior_blocker_leap.head.mask, g_actor_behavior_blocker_leap_mask);

bool actor_try_jump_to_point(long actor_index, signed char const *types, point3f const *target, bool force);

// Makes the actor aim at the object and launches it as soon as the leap can reach. From then on it aims at
// its target, and its perception is suppressed until the behavior stops.
// @retail 0x1be8f0
void __stdcall actor_behavior_blocker_leap_control(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *unit = object_get(actor->unit_index);
    s_slot_20 *state = (s_slot_20 *)slot;
    if ((actor->sight_blocker_index == state->blocker_index || state->was_airborne) && !state->has_leapt &&
        unit->type == 0 && state->blocker_index != NONE)
    {
        actor->aiming_mode = 3;
        actor->aiming_direction_type = 6;
        *(long *)&actor->aiming_target = state->blocker_index;
        point3f point;
        if (actor_find_leap_point(&point, actor_index, state->blocker_index) && actor_try_jump_to_point(actor_index, NULL, &point, false))
        {
            actor->is_perception_suppressed = true;
            state->has_leapt = true;
        }
    }
    else
    {
        actor->aiming_mode = 3;
        actor->aiming_direction_type = 2;
    }
}
