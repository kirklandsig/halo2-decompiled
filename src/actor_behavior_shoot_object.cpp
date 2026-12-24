// @flags /O2 /arch:SSE /Gr
/* Two behaviors in which an actor shoots at an object instead of its target: at an obstacle on its path (type
   9) and at an object that hides the target (type 0x1d). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "prop_tracking_samples.h"

/* what the behavior against an obstacle keeps in its slot */
struct s_slot_09
{
	s_slot_header header;
	bool has_clear_shot;
	byte unknown0d[0x40 - 0xd];
};

/* the same without the slot's header */
struct s_slot_09_data
{
	bool has_clear_shot;
	byte unknown01[0x34 - 1];
};

/* an object's tag; the first byte of its first element holds flags */
struct s_object_tag_view
{
	byte unknown00[0x5c];
	long count;
	byte *elements;
};

bool __stdcall actor_behavior_shoot_obstacle_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_shoot_obstacle_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_shoot_blocker_control(long actor_index, s_slot *slot);
bool __stdcall actor_hold_position(long actor_index);

// Gives priority 3 while an object that the path planner wants shot (obstacle action 6) blocks the way and
// has vitality left.
// @retail 0x1be040
short __stdcall actor_behavior_shoot_obstacle_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->blocking_object_index != NONE && actor->obstacle_action == 6 && object_get(actor->blocking_object_index)->body_vitality > 0.0f)
		result = 3;
	return result;
}

// Gives up the firing position that the actor claimed.
// @retail 0x1be0b0
bool __stdcall actor_behavior_shoot_obstacle_start(long actor_index, s_slot *slot)
{
	if (*(long *)&actor_get(actor_index)->claimed_firing_position != *(long *)&g_firing_position_none)
		actor_claim_firing_position(actor_index, g_firing_position_none);
	return true;
}

// Continues while the obstacle has vitality left and the path planner still calls for shooting it.
// @retail 0x1be0f0
short __stdcall actor_behavior_shoot_obstacle_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_shoot_obstacle_priority(actor_index))
		result = g_actor_behavior_result_continue;
	return result;
}

point3f *object_get_world_position(long object_index, point3f *result);
short __stdcall ai_rate_line_of_sight(short type, point3f const *origin, point3f const *point, short team,
	long object_index, long count, bool unknown, bool unknown2, bool unknown3, long *blocking_object_index);

// On a path update, checks for a clear shot at the obstacle and returns false if there is no longer
// an obstacle marked for shooting. Between updates the previous clear shot result stands.
// @retail 0x1be120
bool __stdcall actor_behavior_shoot_obstacle_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_09_data *state = (s_slot_09_data *)slot->local_variables;

	if (actor->can_update_path)
	{
		result = false;
		if (actor->blocking_object_index != NONE && actor->obstacle_action == 6)
		{
			long object_index = actor->blocking_object_index;
			s_slot_object_view *object = object_get(actor->blocking_object_index);
			point3f position;
			s_actor_perception_origin origin;
			object_get_world_position(object_index, &position);
			state->has_clear_shot = false;
			if (actor_get_perception_origin(actor_index, &origin, &position) &&
				ai_rate_line_of_sight(*(short *)((byte *)&origin + 0x28), (point3f const *)&origin, &position,
					*(short *)((byte *)object + 0x2c), actor->blocking_object_index, 1, false, false, true, NULL) == 0)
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
	s_slot_09 *state = (s_slot_09 *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (state->has_clear_shot)
	{
		actor->should_stop_moving = true;
		if (actor->blocking_object_index != NONE)
		{
			s_slot_object_view *object = object_get(actor->blocking_object_index);

			actor->wants_to_fire = true;
			actor->has_point_target = true;
			actor->ignores_visibility = true;
			actor->requested_target_point = object->bounds_center;
			actor->target_output_index = NONE;
			actor->aiming_mode = 4;
			actor->aiming_direction_type = 6;
			actor->aiming_target.object_index = actor->blocking_object_index;
		}
	}
	else if (actor->blocking_object_index != NONE)
	{
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 6;
		actor->aiming_target.object_index = actor->blocking_object_index;
	}
}

// Stops the actor and has it fire at the object that hides its target.
// @retail 0x1be370
void __stdcall actor_behavior_shoot_blocker_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->is_moving)
		actor_hold_position(actor_index);
	if (actor->prop_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_slot_object_view *object = object_get(actor->sight_blocker_index);

		actor->wants_to_fire = true;
		actor->has_point_target = true;
		actor->ignores_visibility = true;
		actor->requested_target_point = object->bounds_center;
		actor->target_output_index = NONE;
	}
}

// Gives priority 3 while an object with vitality left hides the target, if bit 0 of the first element in the
// object's tag allows it.
// @retail 0x1be2b0
short __stdcall actor_behavior_shoot_blocker_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && actor->sight_blocker_index != NONE)
	{
		s_slot_object_view *object = object_get(actor->sight_blocker_index);
		s_object_tag_view *tag = (s_object_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes;

		if (tag->count > 0 && (tag->elements[0] & 1) && object->body_vitality > 0.0f)
			result = 3;
	}
	return result;
}

// Goes on for as long as such an object hides the target.
// @retail 0x1be340
short __stdcall actor_behavior_shoot_blocker_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_shoot_blocker_priority(actor_index) > 0)
		result = g_actor_behavior_result_continue;
	return result;
}

/* The actor states in which a behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for an
   actor on foot, driving or riding along. Each of these masks is copied into its handler at start-up. */
long g_actor_behavior_shoot_obstacle_mask = 0x7fe;

s_slot_handler_2 g_actor_behavior_shoot_obstacle =
{
	{
		9, 2, 0, -2, 0,
		actor_behavior_shoot_obstacle_priority, actor_behavior_shoot_obstacle_evaluate, actor_behavior_shoot_obstacle_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_shoot_obstacle_move, slot_proc_nothing, actor_behavior_shoot_obstacle_control
};
static c_slot_mask_initializer actor_shoot_obstacle_initialize_mask(g_actor_behavior_shoot_obstacle.head.mask, g_actor_behavior_shoot_obstacle_mask);

long g_actor_behavior_shoot_blocker_mask = 0x1ff8;

s_slot_handler_2 g_actor_behavior_shoot_blocker =
{
	{
		0x1d, 2, 0, -2, 0,
		actor_behavior_shoot_blocker_priority, actor_behavior_shoot_blocker_evaluate, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)slot_start_true, slot_proc_nothing, actor_behavior_shoot_blocker_control
};
static c_slot_mask_initializer actor_shoot_blocker_initialize_mask(g_actor_behavior_shoot_blocker.head.mask, g_actor_behavior_shoot_blocker_mask);
