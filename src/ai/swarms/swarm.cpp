// @flags /O2 /Gr
// Manages the AI's swarms, chains of creatures that one actor can lead. An actor is a character that the game controls.
// Start at swarm_leader_attach to see how the actor takes charge of the swarm and its creatures.
// The file sets up swarm storage, deletes swarms, removes creatures and walks over swarm members. It gives one creature
// or all of them a team, an impulse, a request to die or to stand idle, and hands each creature its next movement.
// It also finds the place of a target and keeps the spawn slots. An effect reserves a slot to launch creatures from an
// object or a point in the world. A slot is free while its event duration is zero or less.
// See swarm_behaviors.cpp and swarm_creature_steering.cpp for the creatures' behavior.

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "ai_object_iterators.h"
#include "globals.h"
#include "object_iterator.h"
#include "game_state_memory.h"
#include "props.h"
#include "swarm.h"
#include <string.h>
#include "simulation_entity_create.h"
#include "record_pool.h"
#include "ai_clumps.h"
#include "object_deletion.h"
#include "actor_unit_management.h"
#include "object_attachment.h"
#include "creature_object_type.h"
#include "layout_checks.h"

CHECK_SIZE(s_ai_prop, 0xc4);

enum
{
	k_maximum_swarms = 32
};

/* Starts a walk over all swarms. Leaves the iterator untouched while the AI is inactive. */
// @retail 0x290c50
void swarm_iterator_new(s_swarm_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->records.data = g_swarms;
		iterator->records.index = NONE;
		iterator->records.datum_index = NONE;
		iterator->swarm_index = NONE;
	}
}

/* Initializes a creature without an actor, swarm or target.
   The first wander update with swarm settings picks a direction. Initialization leaves the current direction alone. */
// @retail 0x28da50
void swarm_creature_initialize(s_object_ai_data *creature)
{
	creature->flags = 0;
	creature->actor_index = NONE;
	creature->prop_ref_index = NONE;
	creature->next_creature_index = NONE;
	creature->bsp_location_index = NONE;
	creature->swarm_handle = NONE;
	point3f &position = creature->position;
	position = *g_real_math_origin3d;
	creature->goal_prop_ref = NONE;
	creature->is_gathering = false;
	creature->wander_elapsed = 0;
	creature->wander_duration = NONE;
	creature->wander_previous = *g_real_math_origin3d;
}

/* Takes a creature's position from its object, and whether it is attached to a parent. */
// @retail 0x28f890
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature)
{
	// The swarm view exposes the object's parent.
	s_swarm_object *object = (s_swarm_object *)object_controller_view_get(object_index);
	object_get_world_position(object_index, &creature->position);
	creature->bsp_location_index = NONE;
	if (object->parent_index != NONE)
		creature->attached = true;
	else
		creature->attached = false;
}

/* Returns the creature's AI data at its stored byte offset, or NULL without swarm control. */
inline s_object_ai_data *object_ai_data(s_object_controller_view *object)
{
	return object->controller_type ? NULL : (s_object_ai_data *)((byte *)object + object->ai_offset);
}

// Steps to the next creature of a swarm and returns it, or NULL at the end. Reads the link to the one after it at once,
// so that the caller may take the creature out of the swarm. An object without swarm data is the last one returned.
// The same as swarm_creature_iterator_next, written out inline to match the original's code.
__forceinline s_object_controller_view *swarm_creature_iterator_step(s_swarm_creature_iterator *iterator)
{
	s_object_controller_view *object = NULL;
	if (iterator->next_index != NONE)
	{
		object = object_controller_view_get(iterator->next_index);
		iterator->index = iterator->next_index;
		s_object_ai_data *creature;
		if (!object->controller_type && (creature = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL)
			iterator->next_index = creature->next_creature_index;
		else
			iterator->next_index = NONE;
	}
	return object;
}

/* Clears each creature's location index in the tree that divides the level into regions (BSP).
   Resetting the creature's position also clears it. Nothing reads the index, so its exact meaning is unknown. */
// @retail 0x28fdf0
void swarm_creatures_clear_bsp_locations(long swarm_handle)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(object_controller_view_get(object_index));
		if (!creature)
			break;
		object_index = creature->next_creature_index;
		creature->bsp_location_index = NONE;
	}
}

/* Sets the team of the swarm's creatures. */
// @retail 0x290bf0
void swarm_set_team(long swarm_handle, short team)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_controller_view *object = object_controller_view_get(object_index);
		s_object_ai_data *creature = object_ai_data(object);
		if (!creature)
			break;
		((s_swarm_object *)object)->team = team;
		object_index = creature->next_creature_index;
	}
}

/* Clears the swarm's references to a prop, the AI's record of an object, wherever a creature
   targets it or plans to take over its body. The body itself remains claimed. */
// @retail 0x28fd90
void swarm_forget_prop(long swarm_handle, long prop_ref_index)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(object_controller_view_get(object_index));
		if (!creature)
			break;
		if (creature->prop_ref_index == prop_ref_index)
			creature->prop_ref_index = NONE;
		if (creature->goal_prop_ref == prop_ref_index)
			creature->goal_prop_ref = NONE;
		object_index = creature->next_creature_index;
	}
}

/* Marks creatures for ordinary or silent death. For each sleeping creature, wakes it and its parents. */
// @retail 0x28e2b0
void swarm_request_creature_deaths(long swarm_handle, bool silent)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_controller_view *object = object_controller_view_get(object_index);
		s_object_ai_data *creature = object_ai_data(object);
		if (!creature)
			break;
		if (silent)
			((s_swarm_object *)object)->is_silent_kill_pending = true;
		else
			((s_swarm_object *)object)->is_kill_pending = true;
		object_wake_with_parents(object_index);
		object_index = creature->next_creature_index;
	}
}

/* Hands out the velocity of a creature's pending leap, once. On success, clears the pending flag and returns true.
   Returns false and leaves velocity untouched if no leap is pending. */
// @retail 0x290190
bool swarm_creature_get_pending_velocity(long object_index, point3f *velocity)
{
	bool result = false;
	s_object_controller_view *object = object_controller_view_get(object_index);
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

/* Deletes the swarm, marks its creatures for deletion and detaches its leader.
   Clears referenced spawn slots' swarm handles but keeps their event durations. */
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
		s_actor_view *actor = actor_get(swarm->actor_index);
		if (actor->swarm_index == swarm_handle)
			actor->swarm_index = NONE;
	}
	if (swarm->spawn_slot_reference)
	{
		long slot_index = 0;
		do
		{
			if (g_swarm_spawn_slots[slot_index].swarm_handle == swarm_handle)
				g_swarm_spawn_slots[slot_index].swarm_handle = NONE;
			slot_index++;
		}
		while (slot_index < k_maximum_swarm_spawn_slots);
	}
	record_pool_release(g_swarms, swarm_handle);
}

/* Takes a creature out of its swarm, clears its control flag and returns true. Returns false if the search along the
   chain does not reach it. An object without swarm data ends the search.
   With remove_from_world, also marks the creature for deletion. With delete_when_empty, removing the last
   creature releases the swarm and its actor. */
// @retail 0x28e390
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world, bool delete_when_empty)
{
	bool removed = false;
	s_swarm *swarm = swarm_get(swarm_handle);
	// link points at the head of the chain or at the preceding creature's next index, so that one assignment unlinks
	// either.
	long *link = &swarm->first_creature_index;
	while (*link != NONE)
	{
		s_object_ai_data *creature = object_ai_data_checked(object_controller_view_get(*link));
		if (!creature)
			break;
		if (*link == object_index)
		{
			*link = creature->next_creature_index;
			((s_swarm_object *)object_controller_view_get(object_index))->is_controlled = false;
			removed = true;
			creature = object_ai_data_checked(object_controller_view_get(object_index));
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
					actor_release_and_unlink(swarm->actor_index, false);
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
	g_swarms = data_new_inlined("swarm", k_maximum_swarms, sizeof(s_swarm), 0, g_game_state_allocator);
	g_swarm_spawn_slots = (s_swarm_spawn_slot *)game_state_reserve_block(NULL, NULL,
		k_maximum_swarm_spawn_slots * sizeof(s_swarm_spawn_slot));
	for (long slot_index = 0; slot_index < k_maximum_swarm_spawn_slots; slot_index++)
	{
		g_swarm_spawn_slots[slot_index].event_duration_ticks = 0;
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
			g_swarm_spawn_slots[slot_index].event_duration_ticks = 0;
		}
	}
}

// Detaches the actor. The swarm and its creatures stay alive without a leader.
// @retail 0x28e160
void swarm_leader_detach(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->swarm_index != NONE)
	{
		s_swarm *swarm = swarm_get(actor->swarm_index);
		long swarm_handle = actor->swarm_index;
		actor->swarm_index = NONE;
		swarm->actor_index = NONE;
		s_swarm_creature_iterator iterator;
		iterator.next_index = swarm_get(swarm_handle)->first_creature_index;

		s_object_controller_view *object;
		while ((object = swarm_creature_iterator_step(&iterator)) != NULL)
		{
			s_object_ai_data *creature = object_ai_data_checked(object);
			if (creature)
				creature->actor_index = NONE;
		}
	}
}

// Puts the actor in charge of the swarm and its creatures, breaking any previous partnerships.
// @retail 0x28e090
void __stdcall swarm_leader_attach(long actor_index, long swarm_handle)
{
	s_actor_view *actor = actor_get(actor_index);
	s_swarm *swarm = swarm_get(swarm_handle);
	if (actor->swarm_index != swarm_handle)
	{
		if (actor->swarm_index != NONE)
			swarm_leader_detach(actor_index);
		long old_actor_index = swarm->actor_index;
		if (old_actor_index != NONE)
			swarm_leader_detach(old_actor_index);
		actor->swarm_index = swarm_handle;
		swarm->actor_index = actor_index;
		s_swarm_creature_iterator iterator;
		iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
		s_object_controller_view *object;
		while ((object = swarm_creature_iterator_step(&iterator)) != NULL)
		{
			s_object_ai_data *creature = object_ai_data_checked(object);
			if (creature)
				creature->actor_index = actor_index;
		}
	}
}

/* Counts the wait for the creature's next leap at a target down by one tick. The wait does not go on while the
   creature is in the air or a leap is pending. Leaps away from a parent do not wait for it. */
// @retail 0x28e5c0
void swarm_creature_update_leap_cooldown(long object_index, s_object_ai_data *creature)
{
	if (!creature->velocity_pending)
	{
		s_swarm_object *object = (s_swarm_object *)object_get(object_index);
		if (!(bool)object->is_airborne && creature->leap_cooldown_ticks > 0)
			creature->leap_cooldown_ticks--;
	}
}

/* Steps to the next creature of a swarm, notes its index in the iterator and returns it, or NULL at the end.
   An object without swarm data is the last one returned. */
// @retail 0x290c80
s_object_controller_view *swarm_creature_iterator_next(s_swarm_creature_iterator *iterator)
{
	s_object_controller_view *object = NULL;

	if (iterator->next_index != NONE)
	{
		object = object_controller_view_get(iterator->next_index);
		iterator->index = iterator->next_index;

		s_object_ai_data *creature = object_ai_data_checked(object);
		if (creature)
			iterator->next_index = creature->next_creature_index;
		else
			iterator->next_index = NONE;
	}

	return object;
}

/* Clears the swarm links of all creatures of the map and marks the pool of swarms invalid. Frees neither. */
// @retail 0x28d9d0
void swarm_unlink_all_creatures(void)
{
	s_object_table_cursor iterator;
	iterator.signature = k_object_iterator_signature;
	iterator.type_mask = k_object_creature_flag;
	iterator.flags = 0;
	iterator.index = 0;
	iterator.object_index = NONE;
	s_object_controller_view *object;
	while ((object = (s_object_controller_view *)object_advance_walk(&iterator)) != NULL)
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

// Gives the creature a request to stand idle, facing as it does now, and ends its movement control.
// A running animation can continue.
// @retail 0x28ff90
void swarm_creature_request_idle(long object_index)
{
	s_creature_control_request request;
	memset(&request, 0, sizeof(request));
	request.forward = *g_real_math_forward3d;
	request.animation_mode = _animation_mode_default;
	request.animation_name = _animation_idle;
	request.up = *g_real_math_up3d;
	object_get_facing_in_world(object_index, &request.forward, &request.up);
	swarm_object_header_get(object_index)->object->request = request;
	swarm_object_header_get(object_index)->object->is_controlled = false;
}

/* Gives each creature of the swarm a request to stand idle, facing as it does now, and ends its movement control.
   An object without swarm data is the last one that gets the request. */
// @retail 0x290040
void swarm_request_idle(long swarm_handle)
{
	s_swarm_creature_iterator iterator;
	iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
	while (swarm_creature_iterator_step(&iterator))
		swarm_creature_request_idle(iterator.index);
}

/* Finds the target's object, its position and the point that a leap aims at: the center of an object's bounds, the
   sight point that was observed of a prop or an actor's head. target_index is an object index, an actor's prop
   reference or an actor index, by target_type. For NONE or an unknown type returns false and sets only object_index,
   to NONE. Even on success an actor can lack a unit, which leaves object_index at NONE. */
// @retail 0x28e4b0
bool swarm_target_get_location(long target_index, short target_type, long *object_index,
	point3f *position, vector3f *aim_point)
{
	bool result = false;
	*object_index = NONE;
	if (target_index != NONE)
	{
		switch (target_type)
		{
		case _swarm_target_type_object:
		{
			// s_swarm_object declares bounds_center as a vector, the type that aim_point points to.
			// The object still comes from object_controller_view_get.
			s_swarm_object *object = (s_swarm_object *)object_controller_view_get(target_index);
			*object_index = target_index;
			object_get_world_position(target_index, position);
			*aim_point = object->bounds_center;
			result = true;
			break;
		}
		case _swarm_target_type_prop:
		{
			s_prop_node_view *node = prop_node_get(target_index);
			s_prop_observation_view *state = prop_node_observation(node);
			*object_index = node->object_index;
			*position = state->position;
			aim_point->xyz = state->sight_point;
			result = true;
			break;
		}
		case _swarm_target_type_actor:
		{
			s_actor_view *actor = actor_get(target_index);
			*object_index = actor->unit_index;
			*position = actor->position;
			aim_point->xyz = actor->head_position;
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

/* Applies the full impulse to each creature in the swarm.
   Stops after pushing the first object without swarm data. */
// @retail 0x2901e0
void swarm_apply_impulse(long swarm_handle, vector3f const *impulse)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data_checked(object_controller_view_get(object_index));
		creature_apply_impulse(object_index, impulse);
		if (!creature)
			break;
		object_index = creature->next_creature_index;
	}
}

// Takes a creature that is going away out of its swarm and gives up its claim on a dead body.
// Removing the last member releases the swarm and its leader.
// @retail 0x28fd00
void swarm_creature_dispose(long object_index)
{
	s_object_controller_view *object = object_controller_view_get(object_index);
	if (object->type == _object_kind_creature)
	{
		s_object_ai_data *creature = object_ai_data_checked(object);
		if (creature && creature->swarm_handle != NONE)
		{
			if (creature->goal_prop_ref != NONE)
			{
				long prop_index = prop_ref_get(creature->goal_prop_ref)->prop_index;
				prop_get(prop_index)->is_body_claimed = false;
				creature->body_marker_side = NONE;
			}
			swarm_remove_creature(creature->swarm_handle, object_index, false, true);
		}
	}
}

// Turns a creature's next movement in its swarm data (facing, throttle, leap flag and a pending animation) into the
// request that its object follows. Hands the animation over only once.
// @retail 0x28f600
void swarm_creature_apply_request(long object_index)
{
	s_object_controller_view *object = object_controller_view_get(object_index);
	if (!object->controller_type)
	{
		s_object_ai_data *creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		if (creature)
		{
			s_creature_control_request request;
			creature_control_set_defaults(&request);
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
				request.animation_mode = creature->pending_animation_mode;
				request.animation_name = creature->pending_animation_name;
				request.animation_requested = true;
				creature->animation_pending = false;
			}
			swarm_object_header_get(object_index)->object->request = request;
		}
	}
}
