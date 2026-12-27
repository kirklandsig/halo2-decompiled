// @flags /O2 /arch:SSE /Gr
/* The behaviors of a swarm's actor. It orders its creatures to attack, hold distance or scatter after losses.
   One creature can claim a fallen ally and approach the body ahead of the swarm's orders.
   Start at actor_behavior_swarm_choose and the table g_actor_behavior_swarm_children_table.
   Attack, hold distance and scatter each have a handler with three main callbacks.
   The priority says how much the actor wants to begin the behavior. The evaluate callback decides whether
   it continues. The update_movement callback gives the order that swarm_creature_steering.cpp carries out.
   A running behavior keeps its state in a slot of the actor. The three evaluators ignore the low byte
   of the candidate slot address passed by the chooser.
   The body claim trigger can assign a creature to a body without changing the actor's running behavior.
   A prop is the record that a group of actors shares for a known object or swarm.
   Each actor has its own reference to the prop. Two actors can have different references
   to the same target. A creature keeps its actor's reference to a body, while the prop
   records whether any creature has claimed it. */

#include "string_handles.h"
#include "base_definitions.h"
#include "damage.h"
#include "slot_handler.h"
#include "props.h"
#include "ai_object_iterators.h"
#include "actor_behavior.h"
#include "object_markers.h"
#include "object_datum.h"
#include "ai_clumps.h"
#include "swarm_behaviors.h"
#include "character_tag_accessors.h"
#include "actor_behavior_command_script.h"
#include "actor_props.h"
#include "actor_behavior_take_cover.h"
#include "simulation_entity_create.h"
#include "ai_clump_iterators.h"
#include "swarm.h"

enum
{
	// Alert states 3 through 9, on foot. A handler's mask holds the states of an actor in which it may run.
	k_swarm_behavior_state_mask = 0x7f8,
	k_swarm_root_child_count = 6,
	k_swarm_claim_body_timer_index = 0,
	k_revival_marker_capacity = 1,
	k_swarm_claim_body_actor_limit = 0xd
};

#define k_swarm_claim_body_delay_seconds 1.f
#define k_swarm_scatter_completion_fraction 0.75f
#define k_swarm_hold_distance_start_range 4.f
#define k_swarm_hold_distance_stop_range 6.f
#define k_swarm_maximum_distance_squared k_real_max

// What the scatter behavior keeps while it runs. The timer starts only after the last creature is far enough away.
struct s_swarm_scatter_slot
{
	s_slot_header header;
	bool all_clear;
	byte unknown0d;
	short elapsed_ticks;
	byte unknown10[0x40 - 0x10];
};
CHECK_SIZE(s_swarm_scatter_slot, 0x40);
CHECK_OFFSET(s_swarm_scatter_slot, elapsed_ticks, 0xe);

s_record_pool *g_swarms;

short g_actor_behavior_swarm_done = NONE;
short g_actor_behavior_swarm_continue = k_actor_result_continue;

short __stdcall actor_behavior_swarm_scatter_priority(long actor_index);
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_swarm_scatter_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_attack_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_hold_distance_priority(long actor_index);
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_hold_distance_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

// Each mask is copied into its handler at startup, by the initializer below the handler. That matches the original.
long g_actor_behavior_swarm_scatter_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_scatter =
{
	{
		_behavior_swarm_scatter, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_swarm_scatter_priority, actor_behavior_swarm_scatter_evaluate, 0, actor_behavior_swarm_scatter_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_scatter_update_movement
};
static c_slot_mask_initializer swarm_scatter_initialize_mask(
	g_actor_behavior_swarm_scatter.head.mask, g_actor_behavior_swarm_scatter_mask);

long g_actor_behavior_swarm_attack_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_attack =
{
	{
		_behavior_swarm_attack, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_target_priority, actor_behavior_swarm_attack_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_attack_update_movement
};
static c_slot_mask_initializer swarm_attack_initialize_mask(
	g_actor_behavior_swarm_attack.head.mask, g_actor_behavior_swarm_attack_mask);

long g_actor_behavior_swarm_hold_distance_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_hold_distance =
{
	{
		_behavior_swarm_hold_distance, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_swarm_hold_distance_priority, actor_behavior_swarm_hold_distance_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_hold_distance_update_movement
};
static c_slot_mask_initializer swarm_hold_distance_initialize_mask(
	g_actor_behavior_swarm_hold_distance.head.mask, g_actor_behavior_swarm_hold_distance_mask);

long g_actor_behavior_swarm_claim_body_mask = k_swarm_behavior_state_mask;

s_slot_trigger_handler g_actor_behavior_swarm_claim_body =
{
	_behavior_swarm_claim_body, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_swarm_claim_body_trigger
};
static c_slot_mask_initializer swarm_claim_body_initialize_mask(
	g_actor_behavior_swarm_claim_body.mask, g_actor_behavior_swarm_claim_body_mask);

// Earlier children can interrupt later ones. The body claim trigger resets its one-second timer
// whenever it runs, even if it finds no body.
s_slot_child g_actor_behavior_swarm_children_table[k_swarm_root_child_count] =
{
	{_behavior_command_script, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_claim_body, k_child_can_interrupt_flag, k_swarm_claim_body_timer_index, {0}, k_swarm_claim_body_delay_seconds, 0, 0},
	{_behavior_swarm_scatter, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_hold_distance, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_attack, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_hold_position, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
};

s_slot_group_handler g_actor_behavior_swarm_root =
{
	{
		_behavior_swarm_root, _slot_group, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, 0, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_swarm_choose, k_swarm_root_child_count, g_actor_behavior_swarm_children_table
};

// Gives scattering high priority when recent losses exceed the character's threshold.
// @retail 0x256260
short __stdcall actor_behavior_swarm_scatter_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);
	s_character_swarm_settings *character =
		(s_character_swarm_settings *)actor_get_character_swarm_settings(actor_index);

	if (character && swarm_get(actor->swarm_index)->recent_death_count > character->scatter_killed_count)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Clears the count of recent losses when scattering ends, so that the swarm has to lose more to scatter again.
// @retail 0x2562c0
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->swarm_index != NONE)
	{
		swarm_get(actor->swarm_index)->recent_death_count = 0;
	}
}

// The limits on inlining match the original's code.
#pragma inline_depth(0)
// Tells whether scattering goes on. Its timer starts once every creature is at least three quarters of the scatter
// range from the target. Scattering then lasts for the configured duration. Losing the target, swarm or settings
// ends it at once.
// @retail 0x256300
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	// With inlining disabled, spell out the actor and swarm lookups to avoid extra calls.
	s_actor_view *actor = ((s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view)));
	s_swarm_scatter_slot *state = (s_swarm_scatter_slot *)slot;
	short result;

	if (actor->prop_ref_index != NONE && actor->swarm_index != NONE)
	{
		s_character_swarm_settings *character =
			(s_character_swarm_settings *)actor_get_character_swarm_settings(actor_index);

		if (character)
		{
			result = g_actor_behavior_swarm_continue;
			if (state->all_clear)
			{
				state->elapsed_ticks++;
				if (state->elapsed_ticks * g_game_time_globals->seconds_per_tick >= character->scatter_duration_seconds)
				{
					result = g_actor_behavior_swarm_done;
				}
			}
			else
			{
				s_actor_object_observation *target_observation = prop_state_get_by_index(actor->prop_ref_index);
				real range = character->scatter_distance * k_swarm_scatter_completion_fraction;
				s_ai_object_iterator iterator;
				s_handler_object_view *object;

				iterator.index = NONE;
				iterator.next_index = ((s_swarm *)(g_swarms->data +
					(actor->swarm_index & k_record_pool_index_mask) * sizeof(s_swarm)))->first_creature_index;

				// One creature still near the target delays the timer for the entire swarm.
				while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
				{
					s_object_ai_data *creature;
					if (!object->controller_type && (creature = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL)
					{
						double delta_x = (double)target_observation->position.x - creature->position.x;
						double delta_y = (double)target_observation->position.y - creature->position.y;
						double delta_z = (double)target_observation->position.z - creature->position.z;
						double distance_squared = delta_z * delta_z;
						distance_squared += delta_x * delta_x;
						distance_squared += delta_y * delta_y;
						if (range > (real)sqrt(distance_squared))
						{
							break;
						}
					}
				}

				if (!object)
				{
					state->all_clear = true;
				}
			}
		}
		else
		{
			result = g_actor_behavior_swarm_done;
		}
	}
	else
	{
		result = g_actor_behavior_swarm_done;
	}
	return result;
}
#pragma inline_depth(255)

// Makes the swarm's creatures run from the target and spread out.
// @retail 0x256460
void __stdcall actor_behavior_swarm_scatter_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_order_type = _swarm_order_scatter;
	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->prop_ref_index;
}

// Lets the attack go on while the actor has a target.
// @retail 0x2564a0
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_swarm_done;

	if (actor_get(actor_index)->prop_ref_index != NONE)
	{
		result = g_actor_behavior_swarm_continue;
	}
	return result;
}

// Makes the swarm's creatures run at the target and leap at it.
// @retail 0x2564e0
void __stdcall actor_behavior_swarm_attack_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_order_type = _swarm_order_attack;
	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->prop_ref_index;
}

// A walk over the actors of a clump, a group of nearby actors of one team who share what they observe.
// It keeps next_index first. s_clump_member_iterator uses the reverse order.
struct s_swarm_ally_iterator
{
	long next_index;
	long index;
};

// Returns the next clump member or NULL at the end of the chain.
static inline s_actor_view *swarm_ally_iterator_next(s_swarm_ally_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_clump_actor_index;
	}
	return member;
}

// Tells whether a non-swarm ally in the actor's clump fights the same target within the given distance of it.
// @retail 0x256520
bool actor_has_ally_fighting_target(long actor_index, real range)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_datum *target = prop_ref_get(actor->prop_ref_index);
		s_swarm_ally_iterator iterator;
		s_actor_view *member;

		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = swarm_ally_iterator_next(&iterator)) != 0)
		{
			if (member != actor && !member->is_swarm && member->prop_ref_index != NONE)
			{
				s_prop_datum *ally_target = prop_ref_get(member->prop_ref_index);

				if (ally_target->prop_index == target->prop_index &&
					actor_behavior_find_level(iterator.index, _behavior_combat) != NONE &&
					range > ally_target->distance)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

// Gives holding distance high priority when a non-swarm ally fights the same target at close range.
// @retail 0x256620
short __stdcall actor_behavior_swarm_hold_distance_priority(long actor_index)
{
	short result = k_actor_priority_none;

	if (actor_has_ally_fighting_target(actor_index, k_swarm_hold_distance_start_range))
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Lets the swarm go on holding its distance while a non-swarm ally fights the same target nearby.
// The ally can move farther from the target than it had to be to start the order.
// @retail 0x256650
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_swarm_continue;

	if (!actor_has_ally_fighting_target(actor_index, k_swarm_hold_distance_stop_range))
	{
		result = g_actor_behavior_swarm_done;
	}
	return result;
}

// Orders the creatures to stay within a range of distances from the target.
// The character tag, the character definition stored in the map, sets the minimum and maximum distances.
// @retail 0x256680
void __stdcall actor_behavior_swarm_hold_distance_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->prop_ref_index;
	actor->swarm_order_type = _swarm_order_hold_distance;
}

// Chooses the behavior that the swarm runs next, with the priority rules that other groups share
// (actor_behavior_choose_prioritized). An earlier behavior in the table can interrupt the running child when its
// priority is high enough.
// @retail 0x256af0
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	return actor_behavior_choose_prioritized(actor_index, level, candidate_slot);
}

// Returns true if it finds a place on the body where a creature can attach for revival.
// A marker qualifies if its forward axis points upward. Prefer the first if both qualify.
// Set uses_first_marker only for the first marker and clear it if the search fails.
// @retail 0x2566c0
bool object_find_upward_marker(s_object_marker *markers, long object_index, bool *uses_first_marker)
{
	s_object_marker *marker = markers;
	bool result = false;
	bool first_marker_up = false;

	if (object_find_markers(object_index, _marker_revival_hold_0, markers, k_revival_marker_capacity, false) > 0 &&
		dot3f(&marker->matrix.forward, g_real_math_up3d) > 0.f)
	{
		result = true;
		first_marker_up = true;
	}
	else if (object_find_markers(object_index, _marker_revival_hold_1, markers, k_revival_marker_capacity, false) > 0 &&
		dot3f(&marker->matrix.forward, g_real_math_up3d) > 0.f)
	{
		result = true;
		first_marker_up = false;
	}

	if (uses_first_marker)
	{
		*uses_first_marker = first_marker_up;
	}
	return result;
}

// Tells whether the object has lost all of its body vitality.
PRIVATE __forceinline bool object_body_is_depleted(s_object_common_datum *object)
{
	return TEST_FIELD_BIT(object->body_depleted);
}

// Tells whether a prop is a body that a swarm creature can take over: a dead biped of an ally
// that the actor perceives or has just lost sight of. A body with both melee and firing
// restricted is of no use.
// @retail 0x256790
bool prop_ref_is_usable_body(long prop_ref_index)
{
	bool result = false;
	s_prop_datum *prop_ref = prop_ref_get(prop_ref_index);

	if (prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost && prop_ref->type == _prop_ally_body)
	{
		s_object_common_datum *object = (s_object_common_datum *)object_get(prop_ref->object_index);

		if (object_body_is_depleted(object) && object->object_type == _object_kind_biped &&
			(!(object->ai_combat_flags & k_combat_restriction_restrict_melee) ||
				!(object->ai_combat_flags & k_combat_restriction_no_firing)))
		{
			result = true;
		}
	}
	return result;
}

// Sends a creature to take over the body of a dead ally. Chooses the unclaimed usable body whose upward marker
// is closest to the actor and assigns it to the free creature nearest the body's origin. Does so only with AI
// active and at most 13 awake actors. Always returns NONE, even on success. The trigger proposes no new
// behavior for the actor because the assigned creature approaches the marker on its own.
// @retail 0x256810
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot)
{
	if (g_ai_shared_state->active && g_ai_shared_state->awake_actor_count <= k_swarm_claim_body_actor_limit)
	{
		long best_prop_ref_index = NONE;
		short best_uses_first_marker;
		s_actor_view *actor = actor_get(actor_index);
		real best_distance_squared = k_swarm_maximum_distance_squared;
		s_iterator prop_iterator;
		s_prop_datum *prop_ref;

		// Find the unclaimed usable body whose upward marker is closest to the actor.
		actor_prop_iterator_begin(actor_index, &prop_iterator);
		while ((prop_ref = (s_prop_datum *)actor_advance_contact_walk(&prop_iterator)) != NULL)
		{
			long index = prop_iterator.index;
			s_object_marker markers[k_revival_marker_capacity];
			bool uses_first_marker;

			if (prop_ref_is_usable_body(index) && !prop_get(prop_ref->prop_index)->is_body_claimed &&
				object_find_upward_marker(markers, prop_ref->object_index, &uses_first_marker))
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&actor->position, &markers->matrix.position, &delta);
				distance_squared = length_sq3f(&delta);
				if (best_distance_squared > distance_squared)
				{
					best_prop_ref_index = index;
					best_uses_first_marker = uses_first_marker;
					best_distance_squared = distance_squared;
				}
			}
		}

		if (best_prop_ref_index != NONE)
		{
			// Find the nearest unattached, unassigned creature in the swarm to that body.
			s_prop_datum *prop_ref = prop_ref_get(best_prop_ref_index);
			s_ai_prop *prop = prop_get(prop_ref->prop_index);
			s_ai_object_iterator iterator;
			s_handler_object_view *object;
			point3f origin;
			long best_object_index = NONE;
			real nearest_distance_squared = k_swarm_maximum_distance_squared;

			iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			object_get_world_position(prop_ref->object_index, &origin);
			while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
			{
				s_object_ai_data *creature;

				// The iterator's view gives the AI block offset. The slot view also names the parent.
				if (!object->controller_type && (creature = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL &&
					((s_slot_object_view *)object)->parent_index == NONE && creature->goal_prop_ref == NONE)
				{
					point3f point;
					vector3f delta;

					object_get_world_position(iterator.index, &point);
					vector3d_from_points3d(&point, &origin, &delta);
					if (nearest_distance_squared > length_sq3f(&delta))
					{
						best_object_index = iterator.index;
						nearest_distance_squared = length_sq3f(&delta);
					}
				}
			}

			// Assign the creature to the body and mark the body as claimed.
			if (best_object_index != NONE)
			{
				s_handler_object_view *best = handler_object_get(best_object_index);
				s_object_ai_data *creature = (s_object_ai_data *)(!best->controller_type ?
					(byte *)best + best->ai_offset : NULL);

				creature->goal_prop_ref = best_prop_ref_index;
				// The animation uses side zero for the first marker, one for the second.
				creature->body_marker_side = best_uses_first_marker == 0;
				prop->is_body_claimed = true;
			}
		}
	}
	return g_actor_behavior_swarm_done;
}
