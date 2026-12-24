// @flags /O2 /arch:SSE /Gr
/* The group pause (behavior 0x70): a short stop that the actors of a group make together once most of those
   of the same actor type are in a joint search. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"

/* The state of the behavior: the ticks since it started. */
struct s_slot_70_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[0x40 - 0xe];
};

short g_actor_behavior_group_pause_continue = -2;
short g_actor_behavior_group_pause_abort = -3;

short actor_behavior_find_level(long owner_index, short type);

short __stdcall actor_behavior_group_pause_priority(long actor_index);
short __stdcall actor_behavior_group_pause_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_group_pause_start(long actor_index, s_slot *slot);

s_slot_handler_2 g_actor_behavior_group_pause =
{
	{
		0x70, 2, 0x7ff, -2, 0,
		actor_behavior_group_pause_priority, actor_behavior_group_pause_evaluate, actor_behavior_group_pause_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};

PRIVATE __forceinline s_actor_view *actor_get_unchecked(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
}

struct s_clump_readiness_iterator
{
	long next_index;
	long index;
};

static inline s_actor_view *actor_group_pause_next_member(s_clump_readiness_iterator *iterator);

// Returns priority three when over 60 percent of the group's actors of the same actor type are in a joint
// search (behavior 0x1b).
// @retail 0x256070
short __stdcall actor_behavior_group_pause_priority(long actor_index)
{
	s_actor_view *actor = actor_get_unchecked(actor_index);
	short result = 0;

	if (actor->clump_object_index != NONE)
	{
		short count = 0;
		short ready_count = 0;
		s_clump_readiness_iterator iterator;
		s_actor_view *member;
		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = actor_group_pause_next_member(&iterator)) != 0)
		{
			if (member->behavior_class == actor->behavior_class)
			{
				count++;
				if (actor_behavior_find_level(iterator.index, 0x1b) != NONE)
					ready_count++;
			}
		}

		if ((real)ready_count / (real)count > 0.6f)
		{
			result = 3;
		}
	}

	return result;
}

/* The next actor of a group, or NULL at the end. */
static inline s_actor_view *actor_group_pause_next_member(s_clump_readiness_iterator *iterator)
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

// Starts the behavior with the longest time that another actor of the group has been in it, so that all of
// them stop together.
// @retail 0x256150
bool __stdcall actor_behavior_group_pause_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_70_state *state = (s_slot_70_state *)slot;
	bool result = false;

	if (actor->clump_object_index != NONE)
	{
	state->timer = 0;

	s_clump_readiness_iterator iterator;
	s_actor_view *member;
	iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
	iterator.index = NONE;
	while ((member = actor_group_pause_next_member(&iterator)) != 0)
	{
		if (member != actor)
		{
			short slot_index = actor_behavior_find_level(iterator.index, 0x70);

			if (slot_index >= 0 && slot_index <= member->current)
			{
				s_slot_70_state *other = (s_slot_70_state *)&member->slots[slot_index];
				if (other->timer > state->timer)
				{
					state->timer = other->timer;
				}
			}
		}
	}

		result = true;
	}
	return result;
}

// Ends the behavior after one and a half seconds with the abort result, which also ends the group behavior
// above it.
// @retail 0x256210
short __stdcall actor_behavior_group_pause_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_70_state *state = (s_slot_70_state *)slot;
	short result = g_actor_behavior_group_pause_continue;

	state->timer++;

	if (state->timer > real_to_long(g_game_time_globals->ticks_per_second * 1.5f))
	{
		result = g_actor_behavior_group_pause_abort;
	}
	return result;
}
