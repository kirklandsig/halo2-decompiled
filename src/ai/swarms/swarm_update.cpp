// @flags /O2 /Gr /arch:SSE
// The tick of a swarm: swarm_update moves its creatures and forgets old losses. The other functions here
// handle creatures that take over dead bipeds, and hand the velocity of a leap to the creature's object.

#include "ai_object_iterators.h"
#include "globals.h"
#include "props.h"
#include "swarm.h"
#include "swarm_update.h"
#include "swarm_creature_steering.h"
#include "swarm_creature_motion.h"
#include "actor_swarm_conversion.h"
#include "ai_clumps.h"
#include "actor_object_knowledge.h"

#define k_swarm_death_reset_seconds 2.0f

/* Returns the next creature's object, saves its index and advances to the following creature.
   Returns NULL at the end. This is the inline form of swarm_creature_iterator_next. */
PRIVATE __forceinline s_object_controller_view *swarm_creature_iterator_advance(s_swarm_creature_iterator *iterator)
{
	s_object_controller_view *object = NULL;
	if (iterator->next_index != NONE)
	{
		object = object_controller_view_get(iterator->next_index);
		iterator->index = iterator->next_index;
		s_object_ai_data *creature = object_ai_data_checked(object);
		iterator->next_index = creature ? creature->next_creature_index : NONE;
	}
	return object;
}

/* Moves the creatures of an actor's swarm. Three passes steer all creatures, add wander, then hand each one its
   request. Before that it clears the loss count once more than two seconds have passed since the last loss. */
// @retail 0x28f700
void __stdcall swarm_update(long actor_index)
{
	s_swarm_leader *actor = swarm_leader_get(actor_index);
	s_swarm *swarm = swarm_get(actor->swarm_index);
	if ((real)(g_game_time_globals->game_time - swarm->last_death_time) * g_game_time_globals->seconds_per_tick >
		k_swarm_death_reset_seconds)
		swarm->recent_death_count = 0;

	s_swarm_creature_iterator iterator;
	iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
	while (swarm_creature_iterator_advance(&iterator) != NULL)
	{
		long object_index = iterator.index;
		swarm_creature_update_steering(actor_index, object_index);
	}

	iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
	while (swarm_creature_iterator_advance(&iterator) != NULL)
	{
		long object_index = iterator.index;
		swarm_creature_apply_wander(actor_index, object_index);
	}

	iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
	while (swarm_creature_iterator_advance(&iterator) != NULL)
	{
		long object_index = iterator.index;
		swarm_creature_apply_request(object_index);
	}
}

/* Revives the dead biped that a creature rides and tries to give it an actor in the swarm leader's squad.
   If the creature belongs to a swarm, removes it from the swarm and requests its deletion even if actor creation fails.
   If the leader belongs to a clump, a group of nearby actors of one team who share what they observe,
   the new actor joins it. If the leader has a target, the game then tries to pass the leader's
   observation of that target to the new actor. With or without a clump, if the leader is eligible
   for cleanup, the game may also remove the new actor when no player is near it or sees it. */
// @retail 0x28fe50
void __stdcall swarm_creature_convert_parent_unit(long object_index)
{
	s_object_controller_view *object = object_controller_view_get(object_index);
	s_object_ai_data *creature = object_ai_data_checked(object);
	if (creature)
	{
		long parent_index = ((s_swarm_object *)object)->parent_index;
		if (parent_index != NONE)
		{
			s_swarm_object_header *parent_header = swarm_object_header_get(parent_index);
			if (parent_header->type == _object_kind_biped)
			{
				short squad_index = NONE;
				s_swarm_object *parent = parent_header->object;
				s_swarm_leader *leader = NULL;
				if (creature->actor_index != NONE)
				{
					leader = swarm_leader_get(creature->actor_index);
					squad_index = (short)leader->squad_index;
				}

				// Only a dead biped is revived. body_marker_side tells which revival marker of the body faces
				// upward, and selects the animation variant.
				if (TEST_FIELD_BIT(parent->body_depleted))
				{
					long created_actor_index = actor_revive_ridden_body(((s_swarm_object *)object)->team, parent_index,
						creature->body_marker_side, (short)squad_index);
					if (leader)
					{
						if (leader->clump_index != NONE && created_actor_index != NONE)
						{
							clump_enroll_member(leader->clump_index, created_actor_index);
							if (leader->prop_ref_index != NONE)
							{
								long prop_object_index = prop_ref_get(leader->prop_ref_index)->object_index;
								actor_update_object_knowledge(created_actor_index, prop_object_index, NONE, NONE,
									creature->actor_index, leader->prop_ref_index);
							}
						}
						if (leader->is_cleanup_eligible && created_actor_index != NONE)
							swarm_leader_get(created_actor_index)->is_cleanup_eligible = true;
					}

					// Remove the creature from its swarm even if the actor could not be created.
					if (creature->swarm_handle != NONE)
						swarm_remove_creature(creature->swarm_handle, object_index, true, true);
				}
			}
		}
	}
}

// Returns true when it copies the creature's pending leap velocity and clears the pending request.
// Returns false if a swarm does not control the creature or no velocity is waiting.
// @retail 0x211680
bool creature_get_pending_launch_velocity(long object_index, point3f *velocity)
{
	// The velocity output pointer is stored on the stack to match the original's code.
	point3f *const *velocity_reference = &velocity;
	s_creature_datum *creature = (s_creature_datum *)OBJECT_DATUM_AT(object_index);
	bool result = false;
	if (creature->controller_type == _creature_controller_swarm)
		result = swarm_creature_get_pending_velocity(object_index, *velocity_reference);
	return result;
}

// Lets a swarm creature revive the dead biped that it rides when its animation has ended
// (swarm_creature_convert_parent_unit).
// @retail 0x2116c0
void creature_on_animation_end(long object_index, long current_mode, long current_set)
{
	/* The addresses of the two unused parameters are taken to match the original's code. */
	long const *mode_reference = &current_mode;
	long const *set_reference = &current_set;
	s_creature_datum *creature = (s_creature_datum *)OBJECT_DATUM_AT(object_index);
	if (creature->controller_type == _creature_controller_swarm)
		swarm_creature_convert_parent_unit(object_index);
}
