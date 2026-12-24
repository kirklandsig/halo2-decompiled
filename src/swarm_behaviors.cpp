// @flags /O2 /arch:SSE /Gr
/* The behavior of an actor that drives a swarm (type 0x72) and the four that it chooses from: attack the
   target (0x73), keep a distance from it (0x74), send a creature to take over the body of a fallen ally
   (0x75), and scatter after losses (0x76). They only give the swarm an order; swarm_creature_update_steering
   carries it out for each creature. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "props.h"
#include "ai_object_iterators.h"
#include "actor_shared_records.h"
#include "ai_clumps.h"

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

short g_actor_behavior_swarm_done = -1;
short g_actor_behavior_swarm_continue = -2;

void *actor_get_character_swarm_settings(long actor_index);
short actor_behavior_find_level(long owner_index, short type);
s_actor_object_observation *prop_state_get_by_index(long prop_ref_index);
short __stdcall actor_behavior_target_priority(long actor_index);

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
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument active);

// The mask of a handler holds the states of an actor in which it may run. An initializer below each handler
// copies the mask in at startup, to match the original.
long g_actor_behavior_swarm_scatter_mask = 0x7f8;

s_slot_handler_2 g_actor_behavior_swarm_scatter =
{
	{
		0x76, 2, 0, -2, 0,
		actor_behavior_swarm_scatter_priority, actor_behavior_swarm_scatter_evaluate, 0, actor_behavior_swarm_scatter_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_scatter_update_movement
};
static c_slot_mask_initializer swarm_scatter_initialize_mask(g_actor_behavior_swarm_scatter.head.mask, g_actor_behavior_swarm_scatter_mask);

long g_actor_behavior_swarm_attack_mask = 0x7f8;

s_slot_handler_2 g_actor_behavior_swarm_attack =
{
	{
		0x73, 2, 0, -2, 0,
		actor_behavior_target_priority, actor_behavior_swarm_attack_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_attack_update_movement
};
static c_slot_mask_initializer swarm_attack_initialize_mask(g_actor_behavior_swarm_attack.head.mask, g_actor_behavior_swarm_attack_mask);

long g_actor_behavior_swarm_hold_distance_mask = 0x7f8;

s_slot_handler_2 g_actor_behavior_swarm_hold_distance =
{
	{
		0x74, 2, 0, -2, 0,
		actor_behavior_swarm_hold_distance_priority, actor_behavior_swarm_hold_distance_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_swarm_hold_distance_update_movement
};
static c_slot_mask_initializer swarm_hold_distance_initialize_mask(g_actor_behavior_swarm_hold_distance.head.mask, g_actor_behavior_swarm_hold_distance_mask);

long g_actor_behavior_swarm_claim_body_mask = 0x7f8;

s_slot_handler_0 g_actor_behavior_swarm_claim_body =
{
	0x75, 0, 0, -2, 0, actor_behavior_swarm_claim_body_trigger
};
static c_slot_mask_initializer swarm_claim_body_initialize_mask(g_actor_behavior_swarm_claim_body.mask, g_actor_behavior_swarm_claim_body_mask);

// The behaviors to choose from, in order. Type 4 carries out a command script and type 5 holds the position.
s_slot_child g_actor_behavior_swarm_children_table[6] =
{
	{4, 1, -1, {0}, 0.f, 0, 0},
	{0x75, 1, 0, {0}, 1.f, 0, 0},
	{0x76, 1, -1, {0}, 0.f, 0, 0},
	{0x74, 1, -1, {0}, 0.f, 0, 0},
	{0x73, 1, -1, {0}, 0.f, 0, 0},
	{5, 1, -1, {0}, 0.f, 0, 0},
};

s_slot_handler_1 g_actor_behavior_swarm_root =
{
	{
		0x72, 1, NONE, -2, 0,
		actor_behavior_priority_minimum, 0, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_swarm_choose, 6, g_actor_behavior_swarm_children_table
};

// Priority 3 when the swarm has lately lost more creatures than its character allows.
// @retail 0x256260
short __stdcall actor_behavior_swarm_scatter_priority(long actor_index)
{
	short result = 0;
	s_handler_actor_view *actor = (s_handler_actor_view *)actor_get(actor_index);
	s_character_76_view *character = (s_character_76_view *)actor_get_character_swarm_settings(actor_index);

	if (character && perception_get(actor->perception_index)->recent_loss_count > character->scatter_killed_count)
	{
		result = 3;
	}
	return result;
}

// Clears the count of creatures that the swarm has lately lost.
// @retail 0x2562c0
void __stdcall actor_behavior_swarm_scatter_stop(long actor_index, s_slot *slot)
{
	s_handler_actor_view *actor = (s_handler_actor_view *)actor_get(actor_index);

	if (actor->perception_index != NONE)
	{
		perception_get(actor->perception_index)->recent_loss_count = 0;
	}
}

// The limits on inlining match the original's code.
#pragma inline_depth(0)
// Goes on until every creature is farther from the target than three quarters of the character's range, and
// for the character's duration after that. Ends at once without a target.
// @retail 0x256300
short __stdcall actor_behavior_swarm_scatter_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = ((s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view)));
	s_slot_76_state *state = (s_slot_76_state *)slot;
	short result;

	if (actor->prop_index != NONE && ((s_handler_actor_view *)actor)->perception_index != NONE)
	{
		s_character_76_view *character = (s_character_76_view *)actor_get_character_swarm_settings(actor_index);

		if (character)
		{
			result = g_actor_behavior_swarm_continue;
			if (state->started)
			{
				state->timer++;
				if (state->timer * g_game_time_globals->rate >= character->duration)
				{
					result = g_actor_behavior_swarm_done;
				}
			}
			else
			{
				s_actor_object_observation *prop = prop_state_get_by_index(actor->prop_index);
				real range = character->range * 0.75f;
				s_ai_object_iterator iterator;
				s_handler_object_view *object;

				iterator.index = NONE;
				iterator.next_index = ((s_perception_datum *)(g_swarms->data + (((s_handler_actor_view *)actor)->perception_index & 0xffff) * sizeof(s_perception_datum)))->object_index;

				while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
				{
					byte *data;
					if (!object->creature_controller_type && (data = (byte *)object + object->ai_offset) != NULL)
					{
						double delta_x = (double)prop->position.x - *(real *)(data + 0x14);
						double delta_y = (double)prop->position.y - *(real *)(data + 0x18);
						double delta_z = (double)prop->position.z - *(real *)(data + 0x1c);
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

	actor->swarm_order_type = 6;
	actor->swarm_target_type = 2;
	actor->swarm_target_index = actor->prop_index;
}

// Goes on while the actor has a target.
// @retail 0x2564a0
short __stdcall actor_behavior_swarm_attack_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_swarm_done;

	if (actor_get(actor_index)->prop_index != NONE)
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

	actor->swarm_order_type = 1;
	actor->swarm_target_type = 2;
	actor->swarm_target_index = actor->prop_index;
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

	if (actor->prop_index != NONE && actor->clump_object_index != NONE)
	{
		s_prop_datum *prop = prop_ref_get(actor->prop_index);
		s_swarm_ally_iterator iterator;
		s_actor_view *member;

		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = swarm_ally_iterator_next(&iterator)) != 0)
		{
			if (member != actor && !member->is_swarm && member->prop_index != NONE)
			{
				s_prop_datum *other = prop_ref_get(member->prop_index);

				if (other->prop_index == prop->prop_index &&
					actor_behavior_find_level(iterator.index, 0xe) != NONE &&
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

	if (actor_has_ally_fighting_target(actor_index, 4.f))
	{
		result = 3;
	}
	return result;
}

// Goes on while another actor of the clump fights the target from less than 6 units away.
// @retail 0x256650
short __stdcall actor_behavior_swarm_hold_distance_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_swarm_continue;

	if (!actor_has_ally_fighting_target(actor_index, 6.f))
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

	actor->swarm_target_type = 2;
	actor->swarm_target_index = actor->prop_index;
	actor->swarm_order_type = 3;
}

// Chooses the best of the behaviors that a swarm can have.
// @retail 0x256af0
short __stdcall actor_behavior_swarm_choose(long actor_index, short level, t_slot_choice_argument active)
{
	return actor_behavior_choose_prioritized(actor_index, level, active);
}

/* a marker that object_find_markers fills in, as read here */
struct s_swarm_body_marker
{
	byte unknown00[0x3c];
	vector3f forward;
	byte unknown48[0x60 - 0x48];
	point3f position;
	byte unknown6c[0x70 - 0x6c];
};

/* the field of g_ai_shared_state that is read here */
struct s_ai_active_actor_count
{
	byte unknown000[0x36a];
	short active_actor_count;
};

/* The body that a creature heads for, in its swarm data (s_object_ai_data in swarm.h). body_marker_side is 0
   for the body's marker 0xf0005b4 and 1 for 0xe0005b5. */
struct s_swarm_creature_body_claim
{
	byte unknown00[0x50];
	long prop_ref_index;
	short body_marker_side;
};

point3f *object_get_world_position(long object_index, point3f *result);

// Finds the one of a body's two markers that points up. facing is set if it is the first, 0xf0005b4. Returns
// false if neither does.
// @retail 0x2566c0
bool object_find_upward_marker(s_object_marker *markers, long object_index, bool *facing)
{
	s_swarm_body_marker *marker = (s_swarm_body_marker *)markers;
	bool result = false;
	bool front = false;

	if (object_find_markers(object_index, 0xf0005b4, markers, 1, false) > 0 &&
		dot3f(&marker->forward, g_real_math_up3d) > 0.f)
	{
		result = true;
		front = true;
	}
	else if (object_find_markers(object_index, 0xe0005b5, markers, 1, false) > 0 &&
		dot3f(&marker->forward, g_real_math_up3d) > 0.f)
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
	word is_body_depleted : 1;
	word unknown10a : 13;
};

PRIVATE __forceinline s_prop_datum *prop_ref_get_unchecked(long prop_ref_index)
{
	return (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * sizeof(s_prop_datum));
}

PRIVATE __forceinline bool object_body_is_depleted(s_prop_body_object_view *object)
{
	return TEST_FIELD_BIT(object->is_body_depleted);
}

// Tells whether a prop is a body that a swarm creature can take over: a dead biped of an ally (prop type 7)
// that the actor perceives or has just lost sight of. A body with both bits 0 and 1 of its combat
// restrictions set, which destroyed parts of it set, is of no use.
// @retail 0x256790
bool prop_ref_is_usable_body(long prop_ref_index)
{
	bool result = false;
	s_prop_datum *prop = prop_ref_get_unchecked(prop_ref_index);

	if (prop->state >= 1 && prop->state <= 2 && prop->type == 7)
	{
		s_prop_body_object_view *object = (s_prop_body_object_view *)object_get(prop->object_index);

		if (object_body_is_depleted(object) && !object->type &&
			(!(object->combat_restrictions & 1) || !(object->combat_restrictions & 2)))
		{
			result = true;
		}
	}
	return result;
}

struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

// Finds the usable body nearest to the actor that no one has claimed and that has a marker pointing up, and
// sends the free creature nearest to it there. It does so only while no more than 13 actors are active. The
// behavior itself never runs: the result always says that it is done.
// @retail 0x256810
short __stdcall actor_behavior_swarm_claim_body_trigger(long actor_index, s_slot *slot)
{
	if (g_ai_shared_state->active && ((s_ai_active_actor_count *)g_ai_shared_state)->active_actor_count <= 0xd)
	{
		long best_prop_ref_index = NONE;
		short front;
		s_actor_view *actor = actor_get(actor_index);
		real best_distance = 3.4028235e38f;
		s_iterator prop_iterator;
		s_prop_datum *prop_ref;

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

				vector3d_from_points3d(&actor->position, &((s_swarm_body_marker *)markers)->position, &delta);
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
			s_prop_datum *prop_ref = prop_ref_get(best_prop_ref_index);
			s_ai_prop *prop = prop_get(prop_ref->prop_index);
			s_ai_object_iterator iterator;
			s_handler_object_view *object;
			point3f origin;
			long best_object_index = NONE;
			real nearest = 3.4028235e38f;

			iterator.next_index = perception_get(((s_handler_actor_view *)actor)->perception_index)->object_index;
			object_get_world_position(prop_ref->object_index, &origin);
			while ((object = swarm_creature_iterator_next(&iterator)) != NULL)
			{
				s_swarm_creature_body_claim *data;

				if (!object->creature_controller_type && (data = (s_swarm_creature_body_claim *)((byte *)object + object->ai_offset)) != NULL &&
					((s_slot_object_view *)object)->parent_index == NONE && data->prop_ref_index == NONE)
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

			if (best_object_index != NONE)
			{
				s_handler_object_view *best = handler_object_get(best_object_index);
				s_swarm_creature_body_claim *data = (s_swarm_creature_body_claim *)(!best->creature_controller_type ? (byte *)best + best->ai_offset : NULL);

				data->prop_ref_index = best_prop_ref_index;
				data->body_marker_side = front == 0;
				prop->is_body_claimed = true;
			}
		}
	}
	return g_actor_behavior_swarm_done;
}
