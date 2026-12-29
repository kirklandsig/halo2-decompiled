// @flags /O2 /arch:SSE /Gr
/* An actor with a projectile stuck to its unit runs about in panic. No group lists this behavior as a child.
   actor_update_tracked_hazard in prop_tracking_and_hazards.cpp queues a request for it while a projectile is
   attached. The damage code in actor_lifecycle.cpp does so when enough projectiles of the kind that combines
   on its victim (combines_attached_projectiles in the projectile's tag) are attached.
   Start at actor_behavior_flee_projectile_start. */

#include "object_kinds.h"
#include "unit_request_ticks.h"
#include "unit_record.h"
#include "actor_behavior.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "path_sector_traces.h"
#include "axis_rotation.h"
#include "actor_behavior_flee_projectile.h"
#include "path_node_bindings.h"
#include "vector_magnitudes.h"
#include "pathfinding_surfaces.h"
#include "unit_object_type.h"
#include "unit_requests.h"
#include "ai_path_locations.h"

enum
{
	k_flee_seconds = 10,
	k_flee_direction_count = 8,
	k_unit_wander_flag = 1 << _unit_wander_bit, /* in unit_flags, set by unit_begin_wandering */
	_animation_mode_retreat = 0x4000089
};

/* World units for each of the traces that look for open ground. */
#define k_flee_trace_distance 5.f
#define k_flee_inverse_trace_distance 0.2f
#define k_flee_after_detachment_seconds 0.5f

/* What the behavior remembers while the actor flees. */
struct s_flee_projectile_slot
{
	s_slot_header header;
	short remaining_ticks;
	byte unknown0e[2];
	vector3f run_direction; /* The direction the actor requests before the unit adds its wander angle. */
	real unknown1c;
};

CHECK_SIZE(s_flee_projectile_slot, 0x20);
CHECK_OFFSET(s_flee_projectile_slot, remaining_ticks, 0xc);
CHECK_OFFSET(s_flee_projectile_slot, run_direction, 0x10);

short g_actor_behavior_flee_projectile_done = NONE;
short g_actor_behavior_flee_projectile_continue = k_actor_result_continue;

short __stdcall actor_behavior_flee_projectile_priority(long actor_index);
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot);

s_slot_action_handler g_actor_behavior_flee_projectile =
{
	{
		_behavior_flee_projectile, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_flee_projectile_priority, actor_behavior_flee_projectile_evaluate,
		actor_behavior_flee_projectile_start, actor_behavior_flee_projectile_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	slot_start_true, 0, actor_behavior_flee_projectile_update_movement
};

// Gives fleeing high priority whenever the actor has a unit. It does not test for a projectile.
// The code that queues the request for this behavior has done that.
// @retail 0x2551c0
short __stdcall actor_behavior_flee_projectile_priority(long actor_index)
{
	short priority = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);
	priority = actor->unit_index == NONE ? priority : k_flee_request_priority;
	return priority;
}

// Scores a direction from 0 to 2 by how far its trace got and how closely it follows the actor's heading.
static inline real direction_score(vector3f const *forward_direction, vector3f const *turned_direction, real distance)
{
	// Keep both pointer copies for the original compiler.
	vector3f const *forward = forward_direction;
	vector3f const *direction = turned_direction;
	real alignment = dot3f(forward, direction) + 1.f;
	real reach = distance * k_flee_inverse_trace_distance;
	return alignment * reach;
}

// Choose a direction to run in and start up to ten seconds of flight. The unit wanders away from
// that direction by a changing angle and runs the way it faces. Return true if the actor has a unit
// and a horizontal heading that can be normalized. Use that heading as a fallback.
// With ground contact and a valid sector, the actor tries eight directions and
// favors open paths close to its forward direction.
// If none scores above zero it keeps the initial heading.
// @retail 0x2551f0
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;
	bool result = false;

	if (actor->unit_index == NONE)
	{
		goto done;
	}

	// The horizontal heading is the fallback. The traces below start from the full forward vector.
	state->remaining_ticks = g_game_time_globals->ticks_per_second * k_flee_seconds;
	state->run_direction = actor->forward;
	state->run_direction.k = 0.f;
	if (vector3f_normalize_get_length(&state->run_direction) > 0.f)
	{
		if (path_can_use_ground_contact(actor->unit_index))
		{
			actor_update_path_location(actor_index);
			if (actor->path_location.sector_index != NONE)
			{
				s_pathfinding_data *pathfinding = pathfinding_get_current_block();
				real best_score = 0.f;
				bool found = false;
				vector3f forward;
				vector3f best_direction;

				// Test one full turn in eighths. An actor on a moving object, such as a lift, stands on one of that
				// object's nodes. The traces run in the node's frame.
				path_node_vector_from_world(actor->path_location.point.binding_index, &actor->forward, &forward);
				for (short turn = 0; turn < k_flee_direction_count; turn++)
				{
					real angle = (real)turn * k_unit_eighth_turn;
					vector3f direction = forward;
					s_path_trace_result trace;

					vector3d_rotate_about_axis(&direction, g_real_math_up3d, (real)sin(angle), (real)cos(angle));
					path_trace_sectors(actor->path_location.sector_index, &actor->path_location.point.point, &trace, pathfinding,
						&actor->path_location.point.point, NONE, &direction, k_flee_trace_distance, 0);

					real score = direction_score(&forward, &direction, trace.distance);
					if (score > best_score)
					{
						best_score = score;
						best_direction = direction;
						found = true;
					}
				}

				if (found)
				{
					// The winning direction goes through the same world-to-node conversion a second time, as in the
					// original. On a turned object the actor can therefore run the wrong way.
					path_node_vector_from_world(actor->path_location.point.binding_index, &best_direction, &state->run_direction);
				}
			}
		}

		// Start wandering and release any pose that would keep the unit in place.
		unit_begin_wandering(actor->unit_index);
		s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
		if (UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_none)
		{
			unit_request_by_type(actor->unit_index, _unit_request_exit_pose);
		}
		result = true;
	}
done:
	return result;
}

// Ends the unit's wandering when the actor stops fleeing.
// @retail 0x255520
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot)
{
	dword *flags = &object_controller_view_get(actor_get(actor_index)->unit_index)->unit_flags;
	*flags &= ~k_unit_wander_flag;
}

// Returns continue until the flight timer runs out, then NONE.
// A unit with no projectile still attached gets at most another half second to run.
// @retail 0x255570
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;
	short result = g_actor_behavior_flee_projectile_continue;

	state->remaining_ticks--;
	if (state->remaining_ticks <= 0)
	{
		return g_actor_behavior_flee_projectile_done;
	}

	if (state->remaining_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_flee_after_detachment_seconds))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE)
		{
			long child_index = object_controller_view_get(actor->unit_index)->first_child_index;

			while (child_index != NONE)
			{
				s_object_controller_view *child = object_controller_view_get(child_index);
				if (child->type == _object_kind_projectile)
				{
					return result;
				}
				child_index = child->next_object_index;
			}

			state->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_flee_after_detachment_seconds);
		}
	}

	return result;
}

// Runs directly along the chosen direction without planning a route.
// @retail 0x255660
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;

	actor->direct_movement_vector = state->run_direction;
	actor->requested_animation_mode = _animation_mode_retreat;
	actor->has_direct_movement = true;
}
