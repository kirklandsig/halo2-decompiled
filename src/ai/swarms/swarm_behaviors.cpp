// @flags /O2 /arch:SSE /Gr
/* What a swarm does. A swarm is a group of creatures led by one actor, a character that the game controls.
   The actor orders them to attack, hold their distance or scatter after losses. It can also send one of them to
   take over the body of a dead ally.
   Start at g_actor_behavior_swarm_children_table, the list of behaviors, and actor_behavior_swarm_choose.
   A behavior's functions end in what they do: _priority says how much it wants to run, _evaluate whether it goes on,
   and _control gives the swarm its order for the tick. The one _trigger sends a creature to a body without
   changing what the swarm does.
   swarm_creature_steering.cpp carries the orders out. A creature follows attachment orders first, while it rides on
   an object, then its assignment to a body and only then the order for the swarm.
   A prop is the actors' shared record of an object or swarm. It notes that a body is claimed. A prop reference
   (prop_ref) is what one actor knows about a prop. The creature on its way to a body keeps the reference
   of its own actor. */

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
#include "creature_datum.h"

enum
{
	// Alert states 3 through 9, on foot. A handler's mask holds the states of an actor in which it may run.
	k_swarm_behavior_state_mask = 0x7f8,
	k_swarm_root_child_count = 6,
	k_swarm_claim_body_timer_index = 0,
	k_revival_marker_capacity = 1,
	k_swarm_claim_body_actor_limit = 13
};

#define k_swarm_claim_body_delay_seconds 1.f
#define k_swarm_scatter_completion_fraction 0.75f
#define k_swarm_hold_distance_start_range 4.f
#define k_swarm_hold_distance_stop_range 6.f
#define k_swarm_maximum_distance_squared k_real_max

// What the scatter behavior keeps in the actor's behavior slot while it runs. The timer, elapsed_ticks, starts once
// all creatures checked are far enough from the target (all_clear).
struct s_swarm_scatter_slot
{
	s_slot_header header;
	bool all_clear;
	byte unknown0d;
	short elapsed_ticks;
	byte unknown10[sizeof(s_slot) - 0x10];
};
CHECK_SIZE(s_swarm_scatter_slot, sizeof(s_slot));
CHECK_OFFSET(s_swarm_scatter_slot, elapsed_ticks, 0xe);

s_record_pool *g_swarms; // of s_swarm

// The answers of the evaluate functions: the behavior ends or goes on.
short g_actor_behavior_swarm_done = NONE;
short g_actor_behavior_swarm_continue = k_actor_result_continue;

short __stdcall actor_behavior_swarm_scatter_priority(long actor_index);
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_swarm_scatter_control(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_attack_control(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_hold_distance_priority(long actor_index);
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
void __stdcall actor_behavior_swarm_hold_distance_control(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

// The handlers of the behaviors. Their values stand in the order of the fields in slot_handler.h. A zero in the place
// of a callback means that the behavior lacks it.
// Each mask is copied into its handler at startup, by the initializer below the handler. That matches the original.
long g_actor_behavior_swarm_scatter_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_scatter =
{
	{
		_behavior_swarm_scatter, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_swarm_scatter_priority, actor_behavior_swarm_scatter_evaluate, 0, actor_behavior_swarm_scatter_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_scatter_control
};
static c_slot_mask_initializer swarm_scatter_initialize_mask(
	g_actor_behavior_swarm_scatter.head.mask, g_actor_behavior_swarm_scatter_mask);

long g_actor_behavior_swarm_attack_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_attack =
{
	{
		_behavior_swarm_attack, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_target_priority, actor_behavior_swarm_attack_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_attack_control
};
static c_slot_mask_initializer swarm_attack_initialize_mask(
	g_actor_behavior_swarm_attack.head.mask, g_actor_behavior_swarm_attack_mask);

long g_actor_behavior_swarm_hold_distance_mask = k_swarm_behavior_state_mask;

s_slot_action_handler g_actor_behavior_swarm_hold_distance =
{
	{
		_behavior_swarm_hold_distance, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_swarm_hold_distance_priority, actor_behavior_swarm_hold_distance_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_hold_distance_control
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

// The behaviors that the swarm's actor chooses from. Earlier ones can interrupt later ones, except the body check,
// whose trigger never names a behavior to run. More than one second must pass between body checks, even when no
// body turns up.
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
	s_character_swarm_settings *settings =
		(s_character_swarm_settings *)actor_get_character_swarm_settings(actor_index);

	if (settings && swarm_get(actor->swarm_index)->recent_death_count > settings->scatter_killed_count)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Clears the count of recent losses when scattering ends, so the swarm has to lose more to scatter again.
// @retail 0x2562c0
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->swarm_index != NONE)
	{
		swarm_get(actor->swarm_index)->recent_death_count = 0;
	}
}

// Nothing is inlined in the next function, to match the original's code.
#pragma inline_depth(0)
// Tells whether the swarm goes on scattering. It ends when the timer expires or the target, swarm or settings disappear.
// Timing starts when no creature checked is within three quarters of the scatter distance
// from the observed target. Each later evaluation counts one tick without retesting.
// @retail 0x256300
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	// The lookups of the actor and the swarm are written out. As inlining is off here, a helper would be a call.
	s_actor_view *actor = ((s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view)));
	s_swarm_scatter_slot *state = (s_swarm_scatter_slot *)slot;
	short result;

	if (actor->current_target_prop_ref_index != NONE && actor->swarm_index != NONE)
	{
		s_character_swarm_settings *settings =
			(s_character_swarm_settings *)actor_get_character_swarm_settings(actor_index);

		if (settings)
		{
			result = g_actor_behavior_swarm_continue;
			if (state->all_clear)
			{
				state->elapsed_ticks++;
				if (state->elapsed_ticks * g_game_time_globals->seconds_per_tick >= settings->scatter_duration_seconds)
				{
					result = g_actor_behavior_swarm_done;
				}
			}
			else
			{
				s_actor_object_observation *target_observation = prop_observation_get_by_index(actor->current_target_prop_ref_index);
				real range = settings->scatter_distance * k_swarm_scatter_completion_fraction;
				s_swarm_creature_iterator iterator;
				s_object_controller_view *object;

				iterator.index = NONE;
				iterator.next_index = ((s_swarm *)(g_swarms->data +
					(actor->swarm_index & k_record_pool_index_mask) * sizeof(s_swarm)))->first_creature_index;

				// One swarm creature inside the limit delays the timer for all.
				while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
				{
					// Controller type 0 is a swarm. The creature's AI data lies ai_offset bytes into its object.
					s_object_ai_data *creature_ai;
					if (!object->controller_type &&
						(creature_ai = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL)
					{
						double delta_x = (double)target_observation->position.x - creature_ai->position.x;
						double delta_y = (double)target_observation->position.y - creature_ai->position.y;
						double delta_z = (double)target_observation->position.z - creature_ai->position.z;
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

// Orders the swarm to run from the target and spread out.
// After three seconds, steering pulls retreating creatures back toward the swarm's center.
// @retail 0x256460
void __stdcall actor_behavior_swarm_scatter_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_order_type = _swarm_order_scatter;
	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->current_target_prop_ref_index;
}

// Lets the attack go on while the actor has a target.
// @retail 0x2564a0
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_swarm_done;

	if (actor_get(actor_index)->current_target_prop_ref_index != NONE)
	{
		result = g_actor_behavior_swarm_continue;
	}
	return result;
}

// Orders the swarm's creatures to run at the target and try to leap at it.
// @retail 0x2564e0
void __stdcall actor_behavior_swarm_attack_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_order_type = _swarm_order_attack;
	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->current_target_prop_ref_index;
}

// A walk over the actors of a clump, a group of nearby actors of one team who share what they observe.
// It keeps next_index first. s_clump_member_iterator uses the reverse order.
struct s_swarm_ally_iterator
{
	long next_index;
	long index;
};

// Steps to the next member of the clump and returns it, or NULL at the end of the chain.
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

// Tells whether an ally fights the actor's target from close by: another actor of its clump that leads no swarm, is in
// combat, has the same target and is less than range away from it.
// @retail 0x256520
bool actor_has_ally_fighting_target(long actor_index, real range)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_ref *target = prop_ref_get(actor->current_target_prop_ref_index);
		s_swarm_ally_iterator iterator;
		s_actor_view *member;

		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = swarm_ally_iterator_next(&iterator)) != 0)
		{
			if (member != actor && !member->is_swarm && member->current_target_prop_ref_index != NONE)
			{
				s_prop_ref *ally_target = prop_ref_get(member->current_target_prop_ref_index);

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

// Gives holding distance high priority when a non-swarm ally in the clump
// fights the same target from less than four world units away.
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

// Keeps the swarm at a distance while any non-swarm ally in the clump fights the same target
// from less than six world units away. The ally can change while the order runs.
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
void __stdcall actor_behavior_swarm_hold_distance_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->current_target_prop_ref_index;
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

// Finds a revival marker on a body, a place where a creature can attach to revive it, and returns true if there is one
// whose forward axis points upward. A body can have two, and the first is preferred. The optional uses_first_marker
// becomes true when the first is chosen and false otherwise, including on failure.
// markers has room for one marker and is written to even on failure.
// The object's parent can provide the marker.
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

// Returns true if the body is marked depleted.
PRIVATE __forceinline bool object_body_is_depleted(s_object_common_datum *object)
{
	return TEST_FIELD_BIT(object->body_depleted);
}

// Returns true if a creature can take over an allied biped's body that the actor perceives or has just lost track of.
// The body must be marked depleted and allow either melee or firing.
// The caller checks the claim and revival marker.
// @retail 0x256790
bool prop_ref_is_usable_body(long prop_ref_index)
{
	bool result = false;
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);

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

// Assigns a free creature to revive an unclaimed body with AI active and at most 13 actors awake.
// Compares the first upward-facing marker on each usable body and chooses the one nearest the actor.
// Then chooses the free creature nearest the body's origin.
// Always returns NONE, even on success. The trigger proposes no new behavior because the creature
// approaches the body on its own.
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
		s_prop_ref *prop_ref;

		// Compare one upward-facing marker per usable, unclaimed body.
		actor_prop_iterator_begin(actor_index, &prop_iterator);
		while ((prop_ref = (s_prop_ref *)actor_prop_iterator_step(&prop_iterator)) != NULL)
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
			s_prop_ref *prop_ref = prop_ref_get(best_prop_ref_index);
			s_ai_prop *prop = prop_get(prop_ref->prop_index);
			s_swarm_creature_iterator iterator;
			s_object_controller_view *object;
			point3f body_origin;
			long best_object_index = NONE;
			real nearest_distance_squared = k_swarm_maximum_distance_squared;

			iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			object_get_world_position(prop_ref->object_index, &body_origin);
			while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
			{
				s_object_ai_data *creature_ai;

				// The iterator's view of the creature has no parent_index, so the creature's own record is read for it.
				if (!object->controller_type &&
					(creature_ai = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL &&
					((s_creature_datum *)object)->parent_index == NONE && creature_ai->goal_prop_ref == NONE)
				{
					point3f creature_position;
					vector3f delta;

					object_get_world_position(iterator.index, &creature_position);
					vector3d_from_points3d(&creature_position, &body_origin, &delta);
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
				s_object_controller_view *best = object_controller_view_get(best_object_index);
				s_object_ai_data *creature_ai = (s_object_ai_data *)(!best->controller_type ?
					(byte *)best + best->ai_offset : NULL);

				creature_ai->goal_prop_ref = best_prop_ref_index;
				// The animation uses side zero for the first marker, one for the second.
				creature_ai->body_marker_side = best_uses_first_marker == 0;
				prop->is_body_claimed = true;
			}
		}
	}
	return g_actor_behavior_swarm_done;
}
