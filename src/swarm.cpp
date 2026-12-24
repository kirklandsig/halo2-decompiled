// @flags /O2 /Gr
/* The swarms of the ai, chains of creatures that one actor drives (swarm.h): their storage and spawn slots,
   how creatures leave a swarm and how it is deleted, its bond with the actor, and orders to all of its
   creatures. */

#include "base_definitions.h"
#include "ai_object_iterators.h"
#include "globals.h"
#include "object_iterator.h"
#include "game_state_memory.h"
#include "props.h"
#include "swarm.h"
#include <string.h>

typedef char assert_swarm_prop_size[(sizeof(s_ai_prop) == 0xc4) ? 1 : -1];

/* Starts a walk over the swarms. While the ai is not active the iterator is left unset. */
// @retail 0x290c50
void swarm_iterator_new(s_swarm_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->records.data = g_swarms;
		iterator->records.index = NONE;
		iterator->records.datum_index = NONE;
		iterator->object_index = NONE;
	}
}

/* Starts with no actor, swarm or target and no wander direction yet. */
// @retail 0x28da50
void swarm_creature_initialize(s_object_ai_data *creature)
{
	creature->flags = 0;
	creature->actor_index = NONE;
	creature->prop_index = NONE;
	creature->next_creature_index = NONE;
	creature->index20 = NONE;
	creature->swarm_handle = NONE;
	point3f &position = creature->position;
	position = *g_real_math_origin3d;
	creature->goal_prop_ref = NONE;
	creature->is_gathering = false;
	creature->wander_elapsed = 0;
	creature->wander_duration = NONE;
	creature->wander_previous = *g_real_math_origin3d;
}

point3f *object_get_world_position(long object_index, point3f *result);

/* Takes a creature's position from its object, and whether it is attached to a parent. */
// @retail 0x28f890
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature)
{
	s_swarm_object *object = (s_swarm_object *)handler_object_get(object_index);
	object_get_world_position(object_index, &creature->position);
	creature->index20 = NONE;
	if (object->parent_index != NONE)
		creature->attached = true;
	else
		creature->attached = false;
}

/* the swarm data of a creature, or NULL if something other than a swarm controls it */
inline s_object_ai_data *object_ai_data(s_handler_object_view *object)
{
	return object->creature_controller_type ? NULL : (s_object_ai_data *)((byte *)object + object->ai_offset);
}

/* the same as object_ai_data, written another way to match the original's code */
__forceinline s_object_ai_data *object_ai_data_checked(s_handler_object_view *object)
{
	s_object_ai_data *result;
	if (!object->creature_controller_type)
		result = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		result = NULL;
	return result;
}

/* swarm_creature_iterator_next, inlined */
__forceinline s_handler_object_view *swarm_creature_iterator_step(s_ai_object_iterator *iterator)
{
	s_handler_object_view *object = NULL;
	if (iterator->next_index != NONE)
	{
		object = handler_object_get(iterator->next_index);
		iterator->index = iterator->next_index;
		s_object_ai_data *creature;
		if (!object->creature_controller_type && (creature = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL)
			iterator->next_index = creature->next_creature_index;
		else
			iterator->next_index = NONE;
	}
	return object;
}

// @retail 0x28fdf0
void swarm_creatures_clear_index20(long swarm_handle)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(handler_object_get(object_index));
		if (!creature)
			break;
		object_index = creature->next_creature_index;
		creature->index20 = NONE;
	}
}

// @retail 0x290bf0
void swarm_set_team(long swarm_handle, short team)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_handler_object_view *object = handler_object_get(object_index);
		s_object_ai_data *creature = object_ai_data(object);
		if (!creature)
			break;
		((s_swarm_object *)object)->team = team;
		object_index = creature->next_creature_index;
	}
}

/* Clears matching references to a prop in both the creature's target and its body claim. */
// @retail 0x28fd90
void swarm_forget_prop(long swarm_handle, long prop_index)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(handler_object_get(object_index));
		if (!creature)
			break;
		if (creature->prop_index == prop_index)
			creature->prop_index = NONE;
		if (creature->goal_prop_ref == prop_index)
			creature->goal_prop_ref = NONE;
		object_index = creature->next_creature_index;
	}
}

void object_wake_with_parents(long object_index);

/* Marks each creature of a swarm to be killed, without a reaction if flag6 is set, else in the normal way. */
// @retail 0x28e2b0
void swarm_creatures_set_object_flag(long swarm_handle, bool flag6)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_handler_object_view *object = handler_object_get(object_index);
		s_object_ai_data *creature = object_ai_data(object);
		if (!creature)
			break;
		if (flag6)
			((s_swarm_object *)object)->is_silent_kill_pending = true;
		else
			((s_swarm_object *)object)->is_kill_pending = true;
		object_wake_with_parents(object_index);
		object_index = creature->next_creature_index;
	}
}

/* Hands out the velocity of a creature's pending leap, once. */
// @retail 0x290190
bool swarm_creature_get_pending_velocity(long object_index, point3f *velocity)
{
	bool result = false;
	s_handler_object_view *object = handler_object_get(object_index);
	s_object_ai_data *creature = object_ai_data_checked(object);
	if (creature && creature->velocity_pending)
	{
		*velocity = creature->pending_velocity;
		creature->velocity_pending = false;
		result = true;
	}
	return result;
}

s_swarm_spawn_slot *g_swarm_spawn_slots;

void clump_on_object_deleted(long object_index);
void __stdcall object_request_deletion(long object_index);
void __stdcall actor_release_and_unlink(long actor_index, bool value);

/* Deletes a swarm and its creatures. The actor and the spawn slots that name the swarm let go of it. */
// @retail 0x28e200
void __stdcall swarm_delete(long swarm_handle)
{
	s_swarm *swarm = swarm_get(swarm_handle);
	if (swarm->creature_count > 0)
	{
		while (swarm->first_creature_index != NONE)
			swarm_remove_creature(swarm_handle, swarm->first_creature_index, true, false);
	}
	if (swarm->actor_index != NONE)
	{
		s_swarm_leader *actor = (s_swarm_leader *)actor_get(swarm->actor_index);
		if (actor->swarm_handle == swarm_handle)
			actor->swarm_handle = NONE;
	}
	if (swarm->spawn_slot_reference)
	{
		long slot_index = 0;
		do
		{
			if (g_swarm_spawn_slots[slot_index].swarm_handle == swarm_handle)
				g_swarm_spawn_slots[slot_index].swarm_handle = NONE;
			slot_index++;
		} while (slot_index < k_maximum_swarm_spawn_slots);
	}
	record_pool_release(g_swarms, swarm_handle);
}

/* Takes a creature out of its swarm and, if asked, deletes the creature. With delete_when_empty, the swarm
   and its actor go with the last creature. Returns false if the creature is not in the swarm. */
// @retail 0x28e390
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world, bool delete_when_empty)
{
	bool removed = false;
	s_swarm *swarm = swarm_get(swarm_handle);
	long *link = &swarm->first_creature_index;
	while (*link != NONE)
	{
		s_object_ai_data *creature = object_ai_data_checked(handler_object_get(*link));
		if (!creature)
			break;
		if (*link == object_index)
		{
			*link = creature->next_creature_index;
			((s_swarm_object *)handler_object_get(object_index))->orientation_pending = false;
			removed = true;
			creature = object_ai_data_checked(handler_object_get(object_index));
			if (remove_from_world)
			{
				clump_on_object_deleted(object_index);
				object_request_deletion(object_index);
			}
			if (creature)
			{
				creature->swarm_handle = NONE;
				creature->actor_index = NONE;
				creature->next_creature_index = NONE;
			}
			swarm->creature_count--;
			if (swarm->creature_count == 0 && delete_when_empty)
			{
				if (swarm->actor_index != NONE)
					actor_release_and_unlink(swarm->actor_index, 0);
				swarm_delete(swarm_handle);
			}
			break;
		}
		link = &creature->next_creature_index;
	}
	return removed;
}

/* Creates the storage of the swarms and the spawn slots in the game state. */
// @retail 0x28d930
void swarm_storage_initialize(void)
{
	g_swarms = data_new_inlined("swarm", 32, sizeof(s_swarm), 0, g_game_state_allocator);
	g_swarm_spawn_slots = (s_swarm_spawn_slot *)game_state_reserve_block(NULL, NULL, k_maximum_swarm_spawn_slots * sizeof(s_swarm_spawn_slot));
	for (long slot_index = 0; slot_index < k_maximum_swarm_spawn_slots; slot_index++)
	{
		g_swarm_spawn_slots[slot_index].count = 0;
		g_swarm_spawn_slots[slot_index].object_index = NONE;
	}
}

/* Frees the spawn slots of an object that goes away. */
// @retail 0x290b90
void swarm_spawn_slots_clear_object(long object_index)
{
	for (long slot_index = 0; slot_index < k_maximum_swarm_spawn_slots; slot_index++)
	{
		if (g_swarm_spawn_slots[slot_index].object_index == object_index)
		{
			if (g_swarm_spawn_slots[slot_index].swarm_handle != NONE)
				swarm_get(g_swarm_spawn_slots[slot_index].swarm_handle)->spawn_slot_reference = false;
			g_swarm_spawn_slots[slot_index].object_index = NONE;
			g_swarm_spawn_slots[slot_index].swarm_handle = NONE;
			g_swarm_spawn_slots[slot_index].count = 0;
		}
	}
}

/* Parts an actor from its swarm and the swarm's creatures. */
// @retail 0x28e160
void swarm_leader_detach(long actor_index)
{
	s_swarm_leader *actor = (s_swarm_leader *)actor_get(actor_index);
	if (actor->swarm_handle != NONE)
	{
		s_swarm *swarm = swarm_get(actor->swarm_handle);
		long swarm_handle = actor->swarm_handle;
		actor->swarm_handle = NONE;
		swarm->actor_index = NONE;
		s_ai_object_iterator iterator;
		iterator.next_index = swarm_get(swarm_handle)->first_creature_index;

		s_handler_object_view *object;
		while ((object = swarm_creature_iterator_step(&iterator)) != NULL)
		{
			s_object_ai_data *creature = object_ai_data_checked(object);
			if (creature)
				creature->actor_index = NONE;
		}
	}
}

/* Makes an actor the one that drives a swarm. Both are first parted from any other. */
// @retail 0x28e090
void __stdcall swarm_leader_attach(long actor_index, long swarm_handle)
{
	s_swarm_leader *actor = (s_swarm_leader *)actor_get(actor_index);
	s_swarm *swarm = swarm_get(swarm_handle);
	if (actor->swarm_handle != swarm_handle)
	{
		if (actor->swarm_handle != NONE)
			swarm_leader_detach(actor_index);
		long old_actor_index = swarm->actor_index;
		if (old_actor_index != NONE)
			swarm_leader_detach(old_actor_index);
		actor->swarm_handle = swarm_handle;
		swarm->actor_index = actor_index;
		s_ai_object_iterator iterator;
		iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
		s_handler_object_view *object;
		while ((object = swarm_creature_iterator_step(&iterator)) != NULL)
		{
			s_object_ai_data *creature = object_ai_data_checked(object);
			if (creature)
				creature->actor_index = actor_index;
		}
	}
}

/* Counts down to a creature's next leap, but not while a leap is pending or the creature is in the air. */
// @retail 0x28e5c0
void swarm_creature_update_countdown(long object_index, s_object_ai_data *creature)
{
	if (!creature->velocity_pending)
	{
		s_swarm_object *object = (s_swarm_object *)object_get(object_index);
		if (!(bool)object->paused && creature->countdown > 0)
			creature->countdown--;
	}
}

/* Returns the next creature of a swarm and keeps its index in the iterator, or returns NULL at the end. */
// @retail 0x290c80
s_handler_object_view *swarm_creature_iterator_next(s_ai_object_iterator *iterator)
{
	s_handler_object_view *object = NULL;

	if (iterator->next_index != NONE)
	{
		object = handler_object_get(iterator->next_index);
		iterator->index = iterator->next_index;

		s_object_ai_data *creature = object_ai_data_checked(object);
		if (creature)
			iterator->next_index = creature->next_creature_index;
		else
			iterator->next_index = NONE;
	}

	return object;
}

/* Unlinks all creatures of the map from their swarms and marks the storage of the swarms as not in use. */
// @retail 0x28d9d0
void swarm_unlink_all_creatures(void)
{
	s_object_table_cursor iterator;
	iterator.signature = 0x86868686;
	iterator.type_mask = 1 << k_object_type_creature;
	iterator.flags = 0;
	iterator.index = 0;
	iterator.object_index = NONE;
	s_handler_object_view *object;
	while ((object = (s_handler_object_view *)object_advance_walk(&iterator)) != NULL)
	{
		s_object_ai_data *creature = object_ai_data_checked(object);
		if (creature)
		{
			creature->swarm_handle = NONE;
			creature->actor_index = NONE;
			creature->next_creature_index = NONE;
		}
	}
	g_swarms->valid = false;
}

void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);

/* Gives a creature the default request, as creature_control_set_defaults makes it, but facing the way it
   faces now, and stops it from following requests. */
// @retail 0x28ff90
void swarm_creature_reset_orientation(long object_index)
{
	s_object_orientation_request request;
	memset(&request, 0, sizeof(request));
	request.forward = *g_real_math_forward3d;
	request.animation_mode = 0x6000086;
	request.animation_name = 0x400000c;
	request.up = *g_real_math_up3d;
	object_get_facing_in_world(object_index, &request.forward, &request.up);
	swarm_object_header_get(object_index)->object->orientation = request;
	swarm_object_header_get(object_index)->object->orientation_pending = false;
}

// @retail 0x290040
void swarm_reset_orientations(long swarm_handle)
{
	s_ai_object_iterator iterator;
	iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
	while (swarm_creature_iterator_step(&iterator))
		swarm_creature_reset_orientation(iterator.index);
}

/* Finds where a swarm's target is and how it moves. target_type is an e_swarm_target_type; the object of an
   actor is its unit. Returns false without a target. */
// @retail 0x28e4b0
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position, vector3f *velocity)
{
	bool result = false;
	*object_index = NONE;
	if (target_index != NONE)
	{
		switch (target_type)
		{
		case _swarm_target_type_object:
		{
			s_swarm_object *object = (s_swarm_object *)handler_object_get(target_index);
			*object_index = target_index;
			object_get_world_position(target_index, position);
			*velocity = object->velocity;
			result = true;
			break;
		}
		case _swarm_target_type_prop:
		{
			s_prop_node_view *node = prop_node_get(target_index);
			s_swarm_prop_state *state = (s_swarm_prop_state *)prop_node_state(node);
			*object_index = node->object_index;
			*position = state->position;
			*velocity = state->velocity;
			result = true;
			break;
		}
		case _swarm_target_type_actor:
		{
			s_swarm_leader *actor = (s_swarm_leader *)actor_get(target_index);
			*object_index = actor->unit_index;
			*position = actor->position;
			*velocity = actor->velocity;
			result = true;
			break;
		}
		default:
			*object_index = NONE;
			break;
		}
	}
	return result;
}

void creature_apply_impulse(long object_index, vector3f const *impulse);

// @retail 0x2901e0
void swarm_apply_impulse(long swarm_handle, vector3f const *impulse)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data_checked(handler_object_get(object_index));
		creature_apply_impulse(object_index, impulse);
		if (!creature)
			break;
		object_index = creature->next_creature_index;
	}
}

/* A creature goes away: another one may now claim the body that it was heading for, and it leaves its
   swarm. */
// @retail 0x28fd00
void swarm_creature_dispose(long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
	if (object->type == k_object_type_creature)
	{
		s_object_ai_data *creature = object_ai_data_checked(object);
		if (creature && creature->swarm_handle != NONE)
		{
			if (creature->goal_prop_ref != NONE)
			{
				long prop_index = prop_ref_get(creature->goal_prop_ref)->prop_index;
				prop_get(prop_index)->is_body_claimed = false;
				creature->target_state = NONE;
			}
			swarm_remove_creature(creature->swarm_handle, object_index, false, true);
		}
	}
}

struct s_creature_control_request;
void creature_control_set_defaults(s_creature_control_request *request);

/* Hands the facing, movement, leap and pending animation that the swarm code chose for a creature to its
   object as a request. */
// @retail 0x28f600
void swarm_creature_apply_orientation(long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
	if (!object->creature_controller_type)
	{
		s_object_ai_data *creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		if (creature)
		{
			s_object_orientation_request request;
			creature_control_set_defaults((s_creature_control_request *)&request);
			if (creature->velocity_pending)
				request.has_pending_velocity = true;
			else
				request.has_pending_velocity = false;
			request.can_attack = true;
			request.forward = creature->forward;
			request.up = creature->up;
			request.throttle = creature->throttle;
			if (creature->animation_pending)
			{
				request.animation_mode = creature->animation_name0;
				request.animation_name = creature->animation_name4;
				request.enabled = true;
				creature->animation_pending = false;
			}
			swarm_object_header_get(object_index)->object->orientation = request;
		}
	}
}
