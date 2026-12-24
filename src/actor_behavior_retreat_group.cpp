// @flags /O2 /arch:SSE /Gr
/* The retreat group (type 0x38), whose child behaviors take an actor away from its threat. Also the trigger
   of type 0x28, with which an actor that searches for its target gets an ally to support it. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"

/* What the group keeps in its slot. The triggers in actor_behavior_search_and_retreat.cpp fill it in when
   they request a retreat; callout_type is the line that the actor then says, or NONE for the usual one. */
struct s_slot_38
{
	s_slot_header header;
	bool has_retreat_request;
	byte unknown0d[3];
	long threat_prop_index;
	short callout_type;
	byte unknown16[0x40 - 0x16];
};

short __stdcall actor_behavior_priority_zero(long actor_index);
bool __stdcall actor_behavior_retreat_group_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
short actor_behavior_find_level(long owner_index, short type);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);

// Restores the actor's threat from the slot when it was cleared, and ends the retreat when both are gone.
// @retail 0x1b56b0
short __stdcall actor_behavior_retreat_group_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->threat_prop_index == NONE)
	{
		s_slot_38 *state = (s_slot_38 *)slot;

		if (state->threat_prop_index != NONE)
			actor->threat_prop_index = state->threat_prop_index;
		else
			result = g_actor_behavior_result_none;
	}
	return result;
}

// Takes the threat of the request, or the actor's target when there was none, and has the actor say the line
// of the request, 0x3d by default.
// @retail 0x1b5700
bool __stdcall actor_behavior_retreat_group_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_38 *state = (s_slot_38 *)slot;
	short type;

	if (state->has_retreat_request)
	{
		actor->threat_prop_index = state->threat_prop_index;
		type = state->callout_type;
	}
	else
	{
		actor->threat_prop_index = actor->prop_index;
		state->threat_prop_index = actor->prop_index;
		type = 0x3d;
	}
	if (type == NONE)
		type = 0x3d;
	if (actor->threat_prop_index != NONE)
		ai_dialogue_request_actor_line(type, actor_index, NULL, prop_node_get(actor->threat_prop_index)->object_index, NONE);
	return true;
}

// Clears the threat reference when the actor stops retreating.
// @retail 0x1b5790
void __stdcall actor_behavior_retreat_group_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->threat_prop_index = NONE;
}

// Keeps the actor in activity mode 5 during the retreat and chooses the child with the highest priority.
// @retail 0x1b57c0
short __stdcall actor_behavior_retreat_group_choose(long actor_index, short level, t_slot_choice_argument active)
{
	actor_get(actor_index)->activity_mode = 5;
	return actor_behavior_choose_prioritized(actor_index, level, active);
}

/* walks the actors of a clump (an element of g_clumps) */
struct s_actor_support_iterator
{
	long index;
	long next_index;
};

static inline s_actor_view *actor_support_next_clump_member(s_actor_support_iterator *iterator)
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

// Asks the nearest clump member within 4 units that searches for the same target (groups 0x22 and 0x1b) to
// support this actor (type 0xb) while it tracks the target (type 0x24). The request stays for one second. It
// is not made when such a member gives support already. The trigger itself never starts a behavior.
// @retail 0x1b57f0
short __stdcall actor_behavior_request_support_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && actor->clump_object_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->search_mode == 0)
		{
			real best_weight = 0.0f;
			long best_index = NONE;
			s_actor_support_iterator iterator;
			s_actor_view *other;

			iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
			while ((other = actor_support_next_clump_member(&iterator)) != 0)
			{
				long other_index = iterator.index;

				if (other != actor && other->prop_index != NONE)
				{
					s_prop_node_view *other_node = prop_node_get(other->prop_index);

					if (other_node->prop_index == node->prop_index &&
						(actor_behavior_find_level(other_index, 0x22) != NONE || actor_behavior_find_level(other_index, 0x1b) != NONE))
					{
						s_prop_view_fields *other_view = prop_node_view(other_node);

						if (other_view && other_view->search_mode == 0)
						{
							real distance = distance3d(&actor->position, &other->position);

							if (distance < 4.0f)
							{
								if (actor_behavior_find_level(other_index, 0xb) != NONE)
									goto done;

								real weight = 1.0f / (distance + 1.0f);

								if (weight > best_weight)
								{
									best_weight = weight;
									best_index = other_index;
								}
							}
						}
					}
				}
			}
			if (best_index != NONE)
			{
				s_actor_view *best = actor_get(best_index);

				best->support_ally_index = actor_index;
				best->support_behavior_type = 0x24;
				best->support_dialogue_type = 0x92;
				actor_behavior_queue_request(best_index, 0xb, g_game_time_globals->ticks_per_second, 3, 0x22, 0x23, 3);
			}
		}
	}
done:
	return g_actor_behavior_result_none;
}

/* the children of the group: throw a grenade, retreat, rally when that fails, and wait */
s_slot_child g_actor_behavior_retreat_group_child_table[4] =
{
	{0x39, 1, -2, {0}, -1.0f, 0, 0},
	{0x3a, 0, NONE, {0}, 0.0f, 0, 0},
	{0x4a, 0, NONE, {0}, 0.0f, 0, 0},
	{0x3b, 0, NONE, {0}, 0.0f, 0, 0},
};

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_retreat_group_mask = 0x1ffc;

s_slot_handler_1 g_actor_behavior_retreat_group =
{
	{
		0x38, 1, 0, -2, 0,
		actor_behavior_priority_zero, actor_behavior_retreat_group_evaluate, actor_behavior_retreat_group_start, actor_behavior_retreat_group_stop, 1, {0},
		0, actor_behavior_release_object, 0, 0, 0, 0, 0
	},
	actor_behavior_retreat_group_choose, 4, g_actor_behavior_retreat_group_child_table
};
static c_slot_mask_initializer actor_retreat_group_initialize_mask(g_actor_behavior_retreat_group.head.mask, g_actor_behavior_retreat_group_mask);

s_slot_handler_0 g_actor_behavior_request_support =
{
	0x28, 0, 0x7ff, -2, 0, actor_behavior_request_support_trigger
};
