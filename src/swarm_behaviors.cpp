// @flags /O2 /arch:SSE /Gr
/* The swarm actor (0x72) can order an attack (0x73), hold distance (0x74) or scatter after losses
   (0x76). Claiming a fallen ally's body (0x75) assigns one creature directly. The function
   swarm_creature_update_steering gives that assignment priority over the swarm's orders. */

#include "string_handles.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "props.h"
#include "ai_object_iterators.h"
#include "actor_shared_records.h"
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
	_slot_handler_trigger = 0,
	_slot_handler_group = 1,
	_slot_handler_behavior = 2,

	_behavior_command_script = 4,
	_behavior_hold_position = 5,
	_behavior_combat_group = 0xe,
	_behavior_swarm_root = 0x72,
	_behavior_swarm_attack = 0x73,
	_behavior_swarm_hold_distance = 0x74,
	_behavior_swarm_claim_body = 0x75,
	_behavior_swarm_scatter = 0x76,

	_swarm_order_attack = 1,
	_swarm_order_hold_distance = 3,
	_swarm_order_scatter = 6,

	_behavior_result_continue = -2,
	k_slot_decision_stamp_initial = -2,
	k_slot_child_can_interrupt = 1,
	// Alert states 3 through 9, on foot.
	k_swarm_behavior_state_mask = 0x7f8,
	k_swarm_behavior_priority = 3,
	k_swarm_root_child_count = 6,
	k_swarm_claim_body_timer_index = 0,
	k_swarm_claim_body_actor_limit = 0xd
};

#define k_swarm_claim_body_delay_seconds 1.f
#define k_swarm_scatter_completion_fraction 0.75f
#define k_swarm_hold_distance_start_range 4.f
#define k_swarm_hold_distance_stop_range 6.f
#define k_combat_restriction_no_melee 1
#define k_combat_restriction_no_firing 2
#define k_swarm_maximum_distance_squared 3.4028235e38f

/* What the scatter behavior keeps in its slot. started is set once all creatures have got away; from then on
   timer counts the ticks. */
struct s_slot_76_state
{
	s_slot_header header;
	bool started;
	byte unknown0d;
	short timer;
	byte unknown10[0x40 - 0x10];
};

/* The character's settings for scattering: how many recent losses it takes to start, how far the creatures
   run, and for how many seconds they stay away. */
struct s_character_76_view
{
	short scatter_killed_count;
	byte unknown2[2];
	real range;
	real duration;
};

s_record_pool *g_swarms;

short g_actor_behavior_swarm_done = NONE;
short g_actor_behavior_swarm_continue = _behavior_result_continue;

short __stdcall actor_behavior_swarm_scatter_priority(long actor_index);
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool active);
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_swarm_scatter_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool active);
void __stdcall actor_behavior_swarm_attack_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_hold_distance_priority(long actor_index);
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool active);
void __stdcall actor_behavior_swarm_hold_distance_update_movement(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

// The mask of a handler holds the states of an actor in which it may run. An initializer below each handler
// copies the mask in at startup, to match the original.
long g_actor_behavior_swarm_scatter_mask = k_swarm_behavior_state_mask;

s_slot_handler_2 g_actor_behavior_swarm_scatter =
{
	{
		_behavior_swarm_scatter, _slot_handler_behavior, 0, k_slot_decision_stamp_initial, 0,
		actor_behavior_swarm_scatter_priority, actor_behavior_swarm_scatter_evaluate, 0, actor_behavior_swarm_scatter_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_scatter_update_movement
};
static c_slot_mask_initializer swarm_scatter_initialize_mask(g_actor_behavior_swarm_scatter.head.mask, g_actor_behavior_swarm_scatter_mask);

long g_actor_behavior_swarm_attack_mask = k_swarm_behavior_state_mask;

s_slot_handler_2 g_actor_behavior_swarm_attack =
{
	{
		_behavior_swarm_attack, _slot_handler_behavior, 0, k_slot_decision_stamp_initial, 0,
		actor_behavior_target_priority, actor_behavior_swarm_attack_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_attack_update_movement
};
static c_slot_mask_initializer swarm_attack_initialize_mask(g_actor_behavior_swarm_attack.head.mask, g_actor_behavior_swarm_attack_mask);

long g_actor_behavior_swarm_hold_distance_mask = k_swarm_behavior_state_mask;

s_slot_handler_2 g_actor_behavior_swarm_hold_distance =
{
	{
		_behavior_swarm_hold_distance, _slot_handler_behavior, 0, k_slot_decision_stamp_initial, 0,
		actor_behavior_swarm_hold_distance_priority, actor_behavior_swarm_hold_distance_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_hold_distance_update_movement
};
static c_slot_mask_initializer swarm_hold_distance_initialize_mask(g_actor_behavior_swarm_hold_distance.head.mask, g_actor_behavior_swarm_hold_distance_mask);

long g_actor_behavior_swarm_claim_body_mask = k_swarm_behavior_state_mask;

s_slot_handler_0 g_actor_behavior_swarm_claim_body =
{
	_behavior_swarm_claim_body, _slot_handler_trigger, 0, k_slot_decision_stamp_initial, 0, actor_behavior_swarm_claim_body_trigger
};
static c_slot_mask_initializer swarm_claim_body_initialize_mask(g_actor_behavior_swarm_claim_body.mask, g_actor_behavior_swarm_claim_body_mask);

// The behaviors to choose from, in order.
s_slot_child g_actor_behavior_swarm_children_table[k_swarm_root_child_count] =
{
	{_behavior_command_script, k_slot_child_can_interrupt, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_claim_body, k_slot_child_can_interrupt, k_swarm_claim_body_timer_index, {0}, k_swarm_claim_body_delay_seconds, 0, 0},
	{_behavior_swarm_scatter, k_slot_child_can_interrupt, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_hold_distance, k_slot_child_can_interrupt, NONE, {0}, 0.f, 0, 0},
	{_behavior_swarm_attack, k_slot_child_can_interrupt, NONE, {0}, 0.f, 0, 0},
	{_behavior_hold_position, k_slot_child_can_interrupt, NONE, {0}, 0.f, 0, 0},
};

s_slot_handler_1 g_actor_behavior_swarm_root =
{
	{
		_behavior_swarm_root, _slot_handler_group, NONE, k_slot_decision_stamp_initial, 0,
		actor_behavior_priority_minimum, 0, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_swarm_choose, k_swarm_root_child_count, g_actor_behavior_swarm_children_table
};

// Priority 3 when the swarm has lately lost more creatures than its character allows.
// @retail 0x256260
short __stdcall actor_behavior_swarm_scatter_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_character_76_view *character = (s_character_76_view *)actor_get_character_swarm_settings(actor_index);

	if (character && swarm_get(actor->swarm_index)->recent_death_count > character->scatter_killed_count)
	{
		result = k_swarm_behavior_priority;
	}
	return result;
}

// Clears the count of creatures that the swarm has lately lost.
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
// The timer starts once every creature is at least three quarters of the scatter range from the target.
// Scattering then lasts for the configured duration. Losing the target, swarm or settings ends it at once.
// @retail 0x256300
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = ((s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view)));
	s_slot_76_state *state = (s_slot_76_state *)slot;
	short result;

	if (actor->prop_ref_index != NONE && actor->swarm_index != NONE)
	{
		s_character_76_view *character = (s_character_76_view *)actor_get_character_swarm_settings(actor_index);

		if (character)
		{
			result = g_actor_behavior_swarm_continue;
			if (state->started)
			{
				state->timer++;
				if (state->timer * g_game_time_globals->seconds_per_tick >= character->duration)
				{
					result = g_actor_behavior_swarm_done;
				}
			}
			else
			{
				s_actor_object_observation *prop = prop_state_get_by_index(actor->prop_ref_index);
				real range = character->range * k_swarm_scatter_completion_fraction;
				s_ai_object_iterator iterator;
				s_handler_object_view *object;

				iterator.index = NONE;
				iterator.next_index = ((s_swarm *)(g_swarms->data + (actor->swarm_index & 0xffff) * sizeof(s_swarm)))->first_creature_index;

				while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
				{
					s_object_ai_data *creature;
					if (!object->unit_flags && (creature = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL)
					{
						double delta_x = (double)prop->position.x - creature->position.x;
						double delta_y = (double)prop->position.y - creature->position.y;
						double delta_z = (double)prop->position.z - creature->position.z;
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
					state->started = true;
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

// Goes on while the actor has a target.
// @retail 0x2564a0
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool active)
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

/* a walk over the actors of a clump */
struct s_swarm_ally_iterator
{
	long next_index;
	long index;
};

static inline s_actor_view *swarm_ally_iterator_next(s_swarm_ally_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_index;
	}
	return member;
}

// Tells whether another actor of the clump, not a swarm itself, fights the same target (behavior 0xe, combat)
// and is within range of it.
// @retail 0x256520
bool actor_has_ally_fighting_target(long actor_index, real range)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_datum *prop = prop_ref_get(actor->prop_ref_index);
		s_swarm_ally_iterator iterator;
		s_actor_view *member;

		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = swarm_ally_iterator_next(&iterator)) != 0)
		{
			if (member != actor && !member->is_swarm && member->prop_ref_index != NONE)
			{
				s_prop_datum *other = prop_ref_get(member->prop_ref_index);

				if (other->prop_index == prop->prop_index &&
					actor_behavior_find_level(iterator.index, _behavior_combat_group) != NONE &&
					range > other->distance)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

// Priority 3 when another actor of the clump fights the target from less than 4 units away.
// @retail 0x256620
short __stdcall actor_behavior_swarm_hold_distance_priority(long actor_index)
{
	short result = 0;

	if (actor_has_ally_fighting_target(actor_index, k_swarm_hold_distance_start_range))
	{
		result = k_swarm_behavior_priority;
	}
	return result;
}

// Goes on while another actor of the clump fights the target from less than 6 units away.
// @retail 0x256650
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_swarm_continue;

	if (!actor_has_ally_fighting_target(actor_index, k_swarm_hold_distance_stop_range))
	{
		result = g_actor_behavior_swarm_done;
	}
	return result;
}

// Makes the swarm's creatures keep between two distances from the target, which the character's settings
// give.
// @retail 0x256680
void __stdcall actor_behavior_swarm_hold_distance_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->swarm_target_type = _swarm_target_type_prop;
	actor->swarm_target_index = actor->prop_ref_index;
	actor->swarm_order_type = _swarm_order_hold_distance;
}

// @retail 0x256af0
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	return actor_behavior_choose_prioritized(actor_index, level, candidate_slot);
}

/* The body that a creature heads for, in its swarm data (s_object_ai_data in swarm.h). body_marker_side is 0
   for _marker_revival_hold_0 and 1 for _marker_revival_hold_1. */
struct s_swarm_creature_body_claim
{
	byte unknown00[0x50];
	long goal_prop_ref;
	short body_marker_side;
};

// Finds the one of a body's two markers that points up. facing is set if it is _marker_revival_hold_0.
// Returns false if neither does.
// @retail 0x2566c0
bool object_find_upward_marker(s_object_marker *markers, long object_index, bool *facing)
{
	s_object_marker *marker = markers;
	bool result = false;
	bool front = false;

	if (object_find_markers(object_index, _marker_revival_hold_0, markers, 1, false) > 0 &&
		dot3f(&marker->matrix.forward, g_real_math_up3d) > 0.f)
	{
		result = true;
		front = true;
	}
	else if (object_find_markers(object_index, _marker_revival_hold_1, markers, 1, false) > 0 &&
		dot3f(&marker->matrix.forward, g_real_math_up3d) > 0.f)
	{
		result = true;
		front = false;
	}

	if (facing)
	{
		*facing = front;
	}
	return result;
}

/* the fields of an object that prop_ref_is_usable_body reads */
struct s_prop_body_object_view
{
	byte unknown000[0x19];
	byte combat_restrictions;
	byte unknown01a[0xaa - 0x1a];
	byte type;
	byte unknownab[0x10a - 0xab];
	word bit0 : 1;
	word bit1 : 1;
	word body_depleted : 1;
	word unknown10a : 13;
};

PRIVATE __forceinline s_prop_datum *prop_ref_get_unchecked(long prop_ref_index)
{
	return (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * sizeof(s_prop_datum));
}

PRIVATE __forceinline bool object_body_is_depleted(s_prop_body_object_view *object)
{
	return TEST_FIELD_BIT(object->body_depleted);
}

// Tells whether a prop is a body that a swarm creature can take over: a dead biped of an ally
// that the actor perceives or has just lost sight of. A body that can neither melee nor fire
// (from destroyed parts) is of no use.
// @retail 0x256790
bool prop_ref_is_usable_body(long prop_ref_index)
{
	bool result = false;
	s_prop_datum *prop = prop_ref_get_unchecked(prop_ref_index);

	if (prop->state >= _prop_perceived && prop->state <= _prop_just_lost && prop->type == _prop_ally_body)
	{
		s_prop_body_object_view *object = (s_prop_body_object_view *)object_get(prop->object_index);

		if (object_body_is_depleted(object) && !object->type &&
			(!(object->combat_restrictions & k_combat_restriction_no_melee) || !(object->combat_restrictions & k_combat_restriction_no_firing)))
		{
			result = true;
		}
	}
	return result;
}

// With AI active and at most 13 active actors, chooses the unclaimed usable body whose upward marker
// is closest to the actor. It assigns the free creature nearest the body's origin and returns done
// immediately, leaving the creature to approach the marker.
// @retail 0x256810
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot)
{
	if (g_ai_shared_state->active && g_ai_shared_state->awake_actor_count <= k_swarm_claim_body_actor_limit)
	{
		long best_prop_ref_index = NONE;
		short front;
		s_actor_view *actor = actor_get(actor_index);
		real best_distance = k_swarm_maximum_distance_squared;
		s_iterator prop_iterator;
		s_prop_datum *prop_ref;

		// Find the unclaimed usable body whose upward marker is closest to the actor.
		actor_prop_iterator_begin(actor_index, &prop_iterator);
		while ((prop_ref = (s_prop_datum *)actor_advance_contact_walk(&prop_iterator)) != NULL)
		{
			long index = prop_iterator.index;
			s_object_marker markers[1];
			bool facing;

			if (prop_ref_is_usable_body(index) && !prop_get(prop_ref->prop_index)->is_body_claimed &&
				object_find_upward_marker(markers, prop_ref->object_index, &facing))
			{
				vector3f delta;
				real distance;

				vector3d_from_points3d(&actor->position, &markers->matrix.position, &delta);
				distance = length_sq3f(&delta);
				if (best_distance > distance)
				{
					best_prop_ref_index = index;
					front = facing;
					best_distance = distance;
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
			real nearest = k_swarm_maximum_distance_squared;

			iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			object_get_world_position(prop_ref->object_index, &origin);
			while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
			{
				s_swarm_creature_body_claim *data;

				if (!object->unit_flags && (data = (s_swarm_creature_body_claim *)((byte *)object + object->ai_offset)) != NULL &&
					((s_slot_object_view *)object)->parent_index == NONE && data->goal_prop_ref == NONE)
				{
					point3f point;
					vector3f delta;

					object_get_world_position(iterator.index, &point);
					vector3d_from_points3d(&point, &origin, &delta);
					if (nearest > length_sq3f(&delta))
					{
						best_object_index = iterator.index;
						nearest = length_sq3f(&delta);
					}
				}
			}

			// Assign the creature to the body and mark the body as claimed.
			if (best_object_index != NONE)
			{
				s_handler_object_view *best = handler_object_get(best_object_index);
				s_swarm_creature_body_claim *data = (s_swarm_creature_body_claim *)(!best->unit_flags ? (byte *)best + best->ai_offset : NULL);

				data->goal_prop_ref = best_prop_ref_index;
				data->body_marker_side = front == 0;
				prop->is_body_claimed = true;
			}
		}
	}
	return g_actor_behavior_swarm_done;
}
