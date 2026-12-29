// @flags /O2 /arch:SSE /Gr
// Makes an actor leap onto the object blocking its view of the target.
// Start at actor_behavior_blocker_leap_priority for the jump test.
// actor_behavior_blocker_leap_control requests the jump and actor_behavior_blocker_leap_evaluate
// decides when landing recovery is over. s_blocker_leap_slot is the state that the behavior keeps
// in its slot on the actor's stack of running behaviors.
#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "actor_movement_goals.h"
#include "props.h"
#include "actor_behavior.h"
#include "actor_behavior_blocker_leap.h"
#include "object_markers.h"
#include "actor_behavior_deploy_weapon.h"
#include "ai_path_locations.h"
#include "actor_path_movement.h"
#include "character_tag_accessors.h"
#include "path_transitions.h"
#include "biped_airborne.h"
#include "actor_props.h"
#include "view_projection_and_weather.h"
#include "actor_path_maneuvers.h"
#include "simulation_entity_create.h"

#define k_blocker_range_squared 16.0f
#define k_blocker_speed_limit 0.1f
#define k_default_leap_margin 0.2f

struct s_blocker_leap_slot
{
	s_slot_header header;
	bool has_requested_leap;
	bool was_airborne;
	byte unknown0e[2];
	long blocker_index;
	long sector_index;
	s_location_view ground_location;
	byte unknown2c[0x40 - 0x2c];
};

CHECK_SIZE(s_blocker_leap_slot, sizeof(s_slot));
CHECK_OFFSET(s_blocker_leap_slot, blocker_index, 0x10);

bool actor_find_leap_point(point3f *point, long actor_index, long object_index);
void __stdcall actor_behavior_blocker_leap_control(long actor_index, s_slot *slot);

// Gives the leap high priority if the actor is a biped with a target and a nearby sight blocker and
// passes the jump test. Actors in jump height classes 7 and above pass without testing the jump arc.
// For other actors, the test starts at the actor's height, one bounding radius in the negative x
// direction from the landing point. It does not use the actor's actual horizontal position as the
// starting point.
// @retail 0x1be4b0
short __stdcall actor_behavior_blocker_leap_priority(long actor_index)
{
	struct
	{
		point3f origin;
		point3f point;
	} geometry;
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;
	if (actor->current_target_prop_ref_index != NONE && actor->sight_blocker_index != NONE)
	{
		if (object_get(actor->unit_index)->type == _object_kind_biped)
		{
			object_get_world_position(actor->sight_blocker_index, &geometry.point);
			real x = actor->position.x - geometry.point.x;
			real y = actor->position.y - geometry.point.y;
			real z = actor->position.z - geometry.point.z;
			real distance_squared = z * z;
			distance_squared += x * x;
			distance_squared += y * y;
			if (distance_squared < k_blocker_range_squared &&
				actor_find_leap_point(&geometry.point, actor_index, actor->sight_blocker_index))
			{
				geometry.origin = geometry.point;
				geometry.origin.x -= object_get(actor->sight_blocker_index)->bounds_radius;
				geometry.origin.z = actor->position.z;
				if (actor_can_jump_to_point(actor_index, &geometry.origin, &geometry.point))
				{
					result = k_actor_priority_high;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

// Decides whether to continue the leap through landing recovery. The actor needs a target and a saved blocker,
// which must stay nearly still until the jump request succeeds and hide the target until the actor is seen
// airborne. After recovery the actor requests a flinch facing the target if possible and the behavior ends.
// candidate_slot_byte is the low byte of the address of the slot for a replacement behavior. It is ignored here.
// @retail 0x1be6e0
short __stdcall actor_behavior_blocker_leap_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_blocker_leap_slot *state = (s_blocker_leap_slot *)slot_state_get(slot);
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->current_target_prop_ref_index != NONE && state->blocker_index != NONE &&
		(actor->sight_blocker_index == state->blocker_index || state->was_airborne))
	{
		vector3f const *velocity = &object_get(state->blocker_index)->velocity;
		if (state->has_requested_leap ||
			velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k <
				k_blocker_speed_limit * k_blocker_speed_limit)
		{
			result = g_actor_behavior_result_continue;
			s_slot_object_view *unit = object_get(actor->unit_index);
			// Only the biped record names the landing recovery state.
			if (unit->type == _object_kind_biped && state->was_airborne && !biped_is_airborne(actor->unit_index) &&
				((s_biped_record *)unit)->landing_kind == NONE)
			{
				point3f const *point = &prop_observation_get_by_index(actor->current_target_prop_ref_index)->position;
				point2f direction;
				direction.x = point->x - actor->position.x;
				direction.y = point->y - actor->position.y;
				if (normalize2d(&direction) > 0.0f)
					actor_request_animation(actor_index, _animation_flinch, (long const *)&direction);
				result = g_actor_behavior_result_none;
			}
		}
	}
	return result;
}

// Writes a landing point on the object and always returns true.
// Chooses the upward-facing leap marker whose origin is nearest to the actor.
// The marker defines a line segment. The actor lands at the nearest point on that segment,
// leaving room for the character's radius at both ends if the segment is long enough.
// Without a suitable marker, the landing point is the top of the bounding sphere.
// @retail 0x1be410
bool actor_find_leap_point(point3f *point, long actor_index, long object_index)
{
	s_slot_object_view *object = object_get(object_index);
	real margin = k_default_leap_margin;
	s_character_movement_view *character = (s_character_movement_view *)
		character_movement_settings_get(actor_get(actor_index)->character_index);
	byte marker[sizeof(s_object_marker)];

	if (character)
		margin = character->radius;
	if (!path_choose_leap_marker(actor_index, object_index, margin, (s_object_marker *)marker, point))
	{
		*point = object->bounds_center;
		point->z += object->bounds_radius;
	}
	return true;
}

// Returns true if the leap starts. The actor needs a target, an object blocking its view
// and a ground sector for that object. On success, saves the blocker and its ground
// location and clears the movement goal.
// @retail 0x1be630
bool __stdcall actor_behavior_blocker_leap_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_blocker_leap_slot *state = (s_blocker_leap_slot *)slot;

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

// Clears the actor's blindness flag when the behavior ends, even if it has not landed.
// The control callback makes the actor blind when its jump request succeeds.
// @retail 0x1be6b0
void __stdcall actor_behavior_blocker_leap_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->is_blind = false;
}

// Returns true if the leap behavior can continue, even while the actor is still on the ground.
// Moves the actor toward the object until a jump request succeeds, then watches for takeoff.
// Returns false to give up.
// @retail 0x1be840
bool __stdcall actor_behavior_blocker_leap_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_blocker_leap_slot *state = (s_blocker_leap_slot *)slot;

	if (state->blocker_index == NONE)
		result = false;
	else if (actor->sight_blocker_index == state->blocker_index || state->was_airborne)
	{
		if (state->has_requested_leap)
		{
			if (object_get(actor->unit_index)->type != _object_kind_biped)
				result = false;
			else if (biped_is_airborne(actor->unit_index))
				state->was_airborne = true;
		}
		else if (!actor_set_point_goal(actor_index, &state->ground_location.point,
			state->sector_index, state->blocker_index, false))
			result = false;
	}
	return result;
}

// Forgets the object when the locations stored for the current level geometry are cleared.
// @retail 0x1be9d0
void __stdcall actor_behavior_blocker_leap_reset(long actor_index, s_slot *slot)
{
	s_blocker_leap_slot *state = (s_blocker_leap_slot *)slot;

	state->blocker_index = NONE;
}

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_blocker_leap_mask = k_behavior_alert_states;

s_slot_action_handler g_actor_behavior_blocker_leap =
{
	{
		_behavior_blocker_leap, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_blocker_leap_priority, actor_behavior_blocker_leap_evaluate,
		actor_behavior_blocker_leap_start, actor_behavior_blocker_leap_stop, NONE, {0},
		0, 0, actor_behavior_clear_matching_slot_index, actor_behavior_blocker_leap_reset, 0, 0, 0
	},
	actor_behavior_blocker_leap_move, slot_proc_nothing, actor_behavior_blocker_leap_control
};
static c_slot_mask_initializer actor_blocker_leap_initialize_mask(
	g_actor_behavior_blocker_leap.head.mask, g_actor_behavior_blocker_leap_mask);

// Aim at the blocker while trying to jump. A successful jump request suppresses sight until the behavior
// stops. The next control update switches aim back to the target, even before the actor is seen airborne.
// @retail 0x1be8f0
void __stdcall actor_behavior_blocker_leap_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(actor->unit_index);
	s_blocker_leap_slot *state = (s_blocker_leap_slot *)slot;
	if ((actor->sight_blocker_index == state->blocker_index || state->was_airborne) && !state->has_requested_leap &&
		unit->type == _object_kind_biped && state->blocker_index != NONE)
	{
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_object;
		actor->aiming_target.object_index = state->blocker_index;
		point3f point;
		if (actor_find_leap_point(&point, actor_index, state->blocker_index) &&
			actor_try_jump_to_point(actor_index, NULL, &point, false))
		{
			actor->is_blind = true;
			state->has_requested_leap = true;
		}
	}
	else
	{
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_target;
	}
}
