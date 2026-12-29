// @flags /O2 /arch:SSE /Gr
// Actors in a clump (a group of nearby teammates) pause together once enough members of their class have
// joined the joint search. The class (behavior_class) is the kind of character, such as elite or grunt.
// No child table and no queued request in the source names this behavior.

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_behavior_group_pause.h"
#include "actor_behavior_command_script.h"

#define k_group_search_fraction 0.6f
#define k_group_pause_seconds 1.5f

struct s_group_pause_slot
{
	s_slot_header header;
	short elapsed_ticks;
	byte unknown0e[sizeof(s_slot) - 0xe];
};

CHECK_SIZE(s_group_pause_slot, sizeof(s_slot));

short g_actor_behavior_group_pause_continue = k_actor_result_continue;
short g_actor_behavior_group_pause_abort = k_actor_result_abort;

short __stdcall actor_behavior_group_pause_priority(long actor_index);
short __stdcall actor_behavior_group_pause_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
bool __stdcall actor_behavior_group_pause_start(long actor_index, s_slot *slot);

// The last three fields are empty. While it runs, the behavior chooses no movement and sets no controls.
s_slot_action_handler g_actor_behavior_group_pause =
{
	{
		_behavior_group_pause, _slot_action, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_group_pause_priority, actor_behavior_group_pause_evaluate, actor_behavior_group_pause_start, 0,
			NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};

// Returns the actor at the pool index without checking whether the slot is still occupied.
// Force the lookup inline here. Other callbacks use the ordinary inline actor_get.
PRIVATE __forceinline s_actor_view *actor_get_unchecked(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

// A walk over the members of a clump. index is the last actor found.
// This iterator keeps next_index first. The shared s_clump_member_iterator stores index first.
struct s_group_pause_member_iterator
{
	long next_index;
	long index;
};

static inline s_actor_view *actor_group_pause_next_member(s_group_pause_member_iterator *iterator);

// Gives the group pause high priority once enough members of the actor's behavior class in the clump
// have joint search on their behavior stack. The count includes the actor itself.
// @retail 0x256070
short __stdcall actor_behavior_group_pause_priority(long actor_index)
{
	s_actor_view *actor = actor_get_unchecked(actor_index);
	short result = k_actor_priority_none;

	if (actor->clump_index != NONE)
	{
		short class_count = 0;
		short searching_count = 0;
		s_group_pause_member_iterator iterator;
		s_actor_view *member;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = actor_group_pause_next_member(&iterator)) != 0)
		{
			if (member->behavior_class == actor->behavior_class)
			{
				class_count++;
				if (actor_behavior_find_level(iterator.index, _behavior_joint_search) != NONE)
					searching_count++;
			}
		}

		if ((real)searching_count / (real)class_count > k_group_search_fraction)
		{
			result = k_actor_priority_high;
		}
	}

	return result;
}

// Returns the next member of the clump, or NULL at the end.
static inline s_actor_view *actor_group_pause_next_member(s_group_pause_member_iterator *iterator)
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

// Start the pause and return true if the actor belongs to a clump.
// Use the longest elapsed pause in the whole clump, including actors of other classes.
// Start at zero if nobody else is pausing.
// @retail 0x256150
bool __stdcall actor_behavior_group_pause_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_group_pause_slot *state = (s_group_pause_slot *)slot;
	bool result = false;

	if (actor->clump_index != NONE)
	{
		state->elapsed_ticks = 0;

		s_group_pause_member_iterator iterator;
		s_actor_view *member;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = actor_group_pause_next_member(&iterator)) != 0)
		{
			if (member != actor)
			{
				short slot_index = actor_behavior_find_level(iterator.index, _behavior_group_pause);

				if (slot_index >= 0 && slot_index <= member->deepest_slot_index)
				{
					s_group_pause_slot *other = (s_group_pause_slot *)&member->slots[slot_index];
					if (other->elapsed_ticks > state->elapsed_ticks)
					{
						state->elapsed_ticks = other->elapsed_ticks;
					}
				}
			}
		}

		result = true;
	}
	return result;
}

// Ends the pause when its timer runs out. The abort result also ends the group behavior above it.
// @retail 0x256210
short __stdcall actor_behavior_group_pause_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_group_pause_slot *state = (s_group_pause_slot *)slot;
	short result = g_actor_behavior_group_pause_continue;

	state->elapsed_ticks++;

	if (state->elapsed_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_group_pause_seconds))
	{
		result = g_actor_behavior_group_pause_abort;
	}
	return result;
}
