// @flags /O2 /Gr
// Manages the AI's swarms, each a chain of creatures under one actor's orders.
// Links actors to swarms and their creatures, finds a swarm's target, passes each creature's orders
// to its object and removes creatures and swarms. Also manages swarm storage and spawn slots.
// An effect reserves a spawn slot to launch creatures from an object or a point in the world.
// The slot is free when the event duration reaches zero or falls below it.
// Start at swarm_leader_attach for the actor's link to the creatures. What the creatures do is decided in
// swarm_behaviors.cpp and swarm_creature_steering.cpp.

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

/* Starts a walk over the swarms. While the AI is not active the iterator is left unset. */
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

/* Gives a new creature its first state, with no actor, swarm or target and no wander direction yet. */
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
	// The handler view has the AI links. The swarm view exposes the parent, team and movement flags.
	s_swarm_object *object = (s_swarm_object *)handler_object_get(object_index);
	object_get_world_position(object_index, &creature->position);
	creature->bsp_location_index = NONE;
	if (object->parent_index != NONE)
		creature->attached = true;
	else
		creature->attached = false;
}

/* Returns the creature's swarm data, or NULL if something other than a swarm controls it.
   The swarm controller stores this record at a variable byte offset in the creature. */
inline s_object_ai_data *object_ai_data(s_handler_object_view *object)
{
	return object->controller_type ? NULL : (s_object_ai_data *)((byte *)object + object->ai_offset);
}

// Returns the next creature or NULL at the end, saving the next link before the caller changes the creature.
// This version of swarm_creature_iterator_next is inlined to match the original's code.
__forceinline s_handler_object_view *swarm_creature_iterator_step(s_ai_object_iterator *iterator)
{
	s_handler_object_view *object = NULL;
	if (iterator->next_index != NONE)
	{
		object = handler_object_get(iterator->next_index);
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
   Taking a creature's position anew clears it too. Nothing reads the index, so which part of
   the tree it identifies is unknown. */
// @retail 0x28fdf0
void swarm_creatures_clear_bsp_locations(long swarm_handle)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(handler_object_get(object_index));
		if (!creature)
			break;
		object_index = creature->next_creature_index;
		creature->bsp_location_index = NONE;
	}
}

/* Puts every creature of the swarm on a team. */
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

/* Clears a reference to a prop, the AI's record of an object, wherever a creature of the swarm holds it:
   as its target or as the body that it goes to take over. The body itself remains claimed. */
// @retail 0x28fd90
void swarm_forget_prop(long swarm_handle, long prop_ref_index)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_object_ai_data *creature = object_ai_data(handler_object_get(object_index));
		if (!creature)
			break;
		if (creature->prop_ref_index == prop_ref_index)
			creature->prop_ref_index = NONE;
		if (creature->goal_prop_ref == prop_ref_index)
			creature->goal_prop_ref = NONE;
		object_index = creature->next_creature_index;
	}
}

/* Marks every creature for death and wakes it to process the request. */
// @retail 0x28e2b0
void swarm_request_creature_deaths(long swarm_handle, bool silent)
{
	long object_index = swarm_get(swarm_handle)->first_creature_index;
	while (object_index != NONE)
	{
		s_handler_object_view *object = handler_object_get(object_index);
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

/* Returns true if it copies a pending leap velocity to velocity and clears the pending flag.
   Otherwise returns false and leaves velocity untouched. */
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

/* Deletes the swarm, marks its creatures for deletion and detaches its actor.
   Its spawn slots lose the swarm handle but retain the event duration. */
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

/* Returns true if it unlinks the creature from the swarm. Returns false if the creature is not in the chain.
   With remove_from_world, also marks the creature for deletion. With delete_when_empty, removing the last
   creature also releases the swarm and its actor. */
// @retail 0x28e390
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world, bool delete_when_empty)
{
	bool removed = false;
	s_swarm *swarm = swarm_get(swarm_handle);
	// link points to the head or to the preceding creature's next index, so either can be spliced out.
	long *link = &swarm->first_creature_index;
	while (*link != NONE)
	{
		s_object_ai_data *creature = object_ai_data_checked(handler_object_get(*link));
		if (!creature)
			break;
		if (*link == object_index)
		{
			*link = creature->next_creature_index;
			((s_swarm_object *)handler_object_get(object_index))->is_controlled = false;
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

// Takes the actor off its swarm. The swarm and its creatures stay alive without a leader.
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

// Puts the actor in charge of the swarm and of every creature in it, after any previous links of the two are broken.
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
		if (!(bool)object->is_airborne && creature->countdown > 0)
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

/* Unlinks all creatures of the map from their swarms and marks the storage of the swarms as not in use.
   The creatures themselves stay. */
// @retail 0x28d9d0
void swarm_unlink_all_creatures(void)
{
	s_object_table_cursor iterator;
	iterator.signature = k_object_iterator_signature;
	iterator.type_mask = k_object_creature_flag;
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

// Makes a creature stand idle where it faces, and stops it from following movement requests.
// @retail 0x28ff90
void swarm_creature_reset_orientation(long object_index)
{
	s_creature_control_request request;
	memset(&request, 0, sizeof(request));
	request.forward = *g_real_math_forward3d;
	request.animation_mode = _animation_mode_default;
	request.animation_name = _animation_idle;
	request.up = *g_real_math_up3d;
	object_get_facing_in_world(object_index, &request.forward, &request.up);
	swarm_object_header_get(object_index)->object->orientation = request;
	swarm_object_header_get(object_index)->object->is_controlled = false;
}

/* Makes every creature of the swarm stand idle where it faces. */
// @retail 0x290040
void swarm_reset_orientations(long swarm_handle)
{
	s_ai_object_iterator iterator;
	iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
	while (swarm_creature_iterator_step(&iterator))
		swarm_creature_reset_orientation(iterator.index);
}

/* Returns true if it supplies the target's object index, position and the point a creature aims for when it leaps.
   Pass an object index, an actor's reference to a prop or an actor index, according to target_type.
   For NONE or an unrecognized target type, sets object_index to NONE, leaves both points alone and returns false.
   The aim point is the bounds center for an object, the observed sight point for a prop
   and the head position for an actor. */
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
			// The swarm view gives the bounds center as a vector and keeps the handler lookup.
			s_swarm_object *object = (s_swarm_object *)handler_object_get(target_index);
			*object_index = target_index;
			object_get_world_position(target_index, position);
			*aim_point = object->bounds_center;
			result = true;
			break;
		}
		case _swarm_target_type_prop:
		{
			s_prop_node_view *node = prop_node_get(target_index);
			// prop_node_state exposes only the sight height. The full observation supplies all three coordinates.
			s_actor_object_observation *state = (s_actor_object_observation *)prop_node_state(node);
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

/* Pushes each creature of the swarm with the full impulse. */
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

// Takes a creature that is going away out of its swarm and gives up its claim on a body.
// Removing the last creature releases the swarm and its actor.
// @retail 0x28fd00
void swarm_creature_dispose(long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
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

// Passes a creature's facing, throttle and leap flag from its swarm data to its object, and a pending animation once.
// @retail 0x28f600
void swarm_creature_apply_orientation(long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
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
			swarm_object_header_get(object_index)->object->orientation = request;
		}
	}
}
