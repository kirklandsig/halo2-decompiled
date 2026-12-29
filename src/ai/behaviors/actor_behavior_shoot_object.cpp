// @flags /O2 /arch:SSE /Gr
// Two behaviors in which an actor shoots an object that is in the way. shoot_obstacle clears the actor's route.
// Path planning queues it. shoot_blocker clears the actor's view of its target. A joint search can choose it.

#include "actor_behavior_shoot_object.h"
#include "actor_behavior.h"
#include "actor_movement_goals.h"
#include "actor_path_maneuvers.h"
#include "ai_visibility_probes.h"
#include "firing_position_ownership.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "prop_tracking_samples.h"
#include "simulation_entity_create.h"

enum
{
	k_object_shoot_blocker_flag = 1
};

// The movement callback saves the line-of-sight test for the next control update.
struct s_shoot_obstacle_state
{
	bool has_clear_shot;
	byte unknown01[sizeof(s_slot) - sizeof(s_slot_header) - 1];
};

struct s_shoot_obstacle_slot
{
	s_slot_header header;
	s_shoot_obstacle_state obstacle;
};
CHECK_SIZE(s_shoot_obstacle_slot, sizeof(s_slot));
CHECK_OFFSET(s_shoot_obstacle_slot, obstacle, 0xc);

// Gives high priority to shooting a route obstacle while the path planner calls for it and the obstacle has vitality
// left.
// @retail 0x1be040
short __stdcall actor_behavior_shoot_obstacle_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->blocking_object_index != NONE && actor->obstacle_action == _obstacle_shoot &&
		object_get(actor->blocking_object_index)->body_vitality > 0.0f)
		result = k_actor_priority_high;
	return result;
}

// Starts clearing the route and always returns true.
// Releases the actor's firing position if it has one.
// @retail 0x1be0b0
bool __stdcall actor_behavior_shoot_obstacle_start(long actor_index, s_slot *slot)
{
	if (!REFERENCE_EQUAL(actor_get(actor_index)->claimed_firing_position, g_firing_position_none))
		actor_claim_firing_position(actor_index, g_firing_position_none);
	return true;
}

// Continues while the obstacle has vitality left and the path planner still calls for shooting it.
// @retail 0x1be0f0
short __stdcall actor_behavior_shoot_obstacle_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_shoot_obstacle_priority(actor_index))
		result = g_actor_behavior_result_continue;
	return result;
}

// Returns true to continue unless a path update finds no obstacle marked for shooting.
// On a path update, records separately whether the actor has a clear shot.
// Between updates the previous clear shot result stands.
// @retail 0x1be120
bool __stdcall actor_behavior_shoot_obstacle_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_shoot_obstacle_state *state = &((s_shoot_obstacle_slot *)slot)->obstacle;

	if (actor->can_update_path)
	{
		result = false;
		if (actor->blocking_object_index != NONE && actor->obstacle_action == _obstacle_shoot)
		{
			long object_index = actor->blocking_object_index;
			s_slot_object_view *object = object_get(actor->blocking_object_index);
			point3f position;
			s_actor_perception_origin origin;
			object_get_world_position(object_index, &position);
			state->has_clear_shot = false;

			// A swarm tests from the creature nearest the obstacle. The full object record supplies the cluster.
			if (actor_get_perception_origin(actor_index, &origin, &position) &&
				ai_rate_line_of_sight(origin.location.cluster_index, &origin.sight_point, &position,
					((s_object_common_datum *)object)->location.cluster_index, actor->blocking_object_index,
					_sight_probe_offset_source, false, false, true, NULL) == _sight_clear)
				state->has_clear_shot = true;
			result = true;
		}
	}
	return result;
}

// Makes the actor aim at the obstacle, and stop and fire at it when the line is clear.
// @retail 0x1be1e0
void __stdcall actor_behavior_shoot_obstacle_control(long actor_index, s_slot *slot)
{
	s_shoot_obstacle_slot *state = (s_shoot_obstacle_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (state->obstacle.has_clear_shot)
	{
		actor->should_stop_moving = true;
		if (actor->blocking_object_index != NONE)
		{
			s_slot_object_view *object = object_get(actor->blocking_object_index);

			actor->wants_to_fire = true;
			actor->has_point_target = true;
			actor->ignores_visibility = true;
			actor->requested_target_point = object->bounds_center;
			actor->target_binding_index = NONE;
			actor->aiming_mode = _actor_aim_to_fire;
			actor->aiming_direction_type = _actor_direction_object;
			actor->aiming_target.object_index = actor->blocking_object_index;
		}
	}
	else if (actor->blocking_object_index != NONE)
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_object;
		actor->aiming_target.object_index = actor->blocking_object_index;
	}
}

// Makes the actor fire at the center of the object that hides its target, whether or not the actor is moving.
// A moving actor is also asked to stop (actor_hold_position). In forward flight it gets its present position
// as a point to pass through instead.
// @retail 0x1be370
void __stdcall actor_behavior_shoot_blocker_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->is_moving)
		actor_hold_position(actor_index);
	if (actor->current_target_prop_ref_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_slot_object_view *object = object_get(actor->sight_blocker_index);

		actor->wants_to_fire = true;
		actor->has_point_target = true;
		actor->ignores_visibility = true;
		actor->requested_target_point = object->bounds_center;
		actor->target_binding_index = NONE;
	}
}

// Gives high priority to shooting an object that hides the target if it has vitality left
// and its first AI property allows it.
// @retail 0x1be2b0
short __stdcall actor_behavior_shoot_blocker_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_slot_object_view *object = object_get(actor->sight_blocker_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;

		if (definition->ai_properties.count > 0 &&
			(((s_object_ai_properties *)definition->ai_properties.address)->flags_low & k_object_shoot_blocker_flag) &&
			object->body_vitality > 0.0f)
			result = k_actor_priority_high;
	}
	return result;
}

// Continues while an object that hides the target has vitality left and its AI flags allow shooting it.
// @retail 0x1be340
short __stdcall actor_behavior_shoot_blocker_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_shoot_blocker_priority(actor_index) > k_actor_priority_none)
		result = g_actor_behavior_result_continue;
	return result;
}

// Alert states 1 to 9 on foot for a path obstacle; 3 to 9 on foot, driving or riding for a sight blocker.
long g_actor_behavior_shoot_obstacle_mask = k_alert_on_foot_mask;

s_slot_action_handler g_actor_behavior_shoot_obstacle =
{
	{
		_behavior_shoot_obstacle, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_shoot_obstacle_priority, actor_behavior_shoot_obstacle_evaluate,
		actor_behavior_shoot_obstacle_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_shoot_obstacle_move, slot_proc_nothing, actor_behavior_shoot_obstacle_control
};
static c_slot_mask_initializer actor_shoot_obstacle_initialize_mask(
	g_actor_behavior_shoot_obstacle.head.mask, g_actor_behavior_shoot_obstacle_mask);

long g_actor_behavior_shoot_blocker_mask = k_behavior_alert_states;

s_slot_action_handler g_actor_behavior_shoot_blocker =
{
	{
		_behavior_shoot_blocker, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_shoot_blocker_priority, actor_behavior_shoot_blocker_evaluate, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	slot_start_true, slot_proc_nothing, actor_behavior_shoot_blocker_control
};
static c_slot_mask_initializer actor_shoot_blocker_initialize_mask(
	g_actor_behavior_shoot_blocker.head.mask, g_actor_behavior_shoot_blocker_mask);
