// @flags /O2 /arch:SSE /Gr
/* Chooses a character's next action by following each behavior group's choice of child.
   Start at actor_behavior_run_decision_step to see how timers and requests affect the choice.
   Start at actor_behavior_tables_initialize to see how each actor class changes the groups' child lists.
   Each level of the actor's stack has a slot for one behavior. actor_behavior.cpp starts and stops them.
   A group chooses among children. A trigger can propose a behavior or act directly. An action has no children.
   A request is an extra child that an event offers to a group for some ticks.
   The candidate slot is an empty slot that the chooser passes along. A trigger or evaluator can prepare the
   state of the next behavior in it.
   A decision stamp identifies one decision step. A refusal marked with it lasts for this step alone.
   The three functions at the end are the ways to go through a group's children: once in order, in a
   circle or by priority. */

#include "bit_vector.h"
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "actor_behavior_choice.h"
#include "squads.h"
#include "actor_behavior.h"
#include "character_tag_accessors.h"
#include "command_scripts.h"
#include "object_datum.h"
#include "port_differences.h"

enum
{
	k_actor_behavior_class_count = 0x14,
	k_behavior_child_node_pool_size = 0x898,
	k_behavior_group_child_limit = 50
};

enum
{
	_linked_request_before = 0,
	_linked_request_replace = 1,
	_linked_request_after = 2
};

#define k_behavior_state_on_foot_shift 0
#define k_behavior_state_driver_shift 1
#define k_behavior_state_passenger_shift 2
#define k_behavior_state_movement_bit_shift 10

/* The set of allowed behavior types in a style tag, one bit per type. A command script, a character's
   vehicle entry and the character itself can each name a style. This is the same tag that actor_styles.h
   reads as s_ai_style. */
struct s_style_type_mask
{
	byte unknown00[0x38];
	dword enabled_types[k_behavior_type_mask_words];
};

// The low half of the vehicle index selects its header. The lookup stays inline to match the original code.
#define OBJECT_HEADER(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])

/* The requests for each group in this decision step. Each of the three rows has one entry per group.
   The counts say how many rows a group uses. They have one byte per behavior type and one extra byte.
   A set bit in the last array marks a group that has requests. The count of any other group is out of date. */
s_group_request_row g_actor_behavior_requests[k_slot_request_count];
byte g_actor_behavior_request_counts[k_slot_type_count + 1];
dword g_actor_behavior_requested_groups[k_behavior_type_mask_words];

s_behavior_type_set g_actor_behavior_default_types;

// This excludes negative results such as NONE. The table has empty entries in range, including zero.
#define BEHAVIOR_TYPE_IN_RANGE(type) ((type) >= 0 && (type) < k_slot_type_count)

/* Tests whether the deciding actor may use this behavior type. Each bit allows one type. */
PRIVATE __forceinline bool behavior_type_bit_set(short behavior_type)
{
	return (g_actor_behavior_allowed_types[behavior_type >> (long)k_behavior_type_word_shift] &
		(1 << (behavior_type & k_behavior_type_bit_mask))) != 0;
}

/* Whether a behavior may run now: it has not been refused in this decision step, its handler allows the
   actor's state, and the actor may use its type. */
#define BEHAVIOR_HANDLER_ENABLED(type) \
	(g_actor_behavior_handler_table[type]->disabled_decision_stamp != g_actor_behavior_decision_stamp && \
		(g_actor_behavior_handler_table[type]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && \
		behavior_type_bit_set(type))

// Merges the extra children of an actor class with a group's own children. Writes pointers to them in their final
// order and returns how many, at most 50. overrides is NULL if the class adds nothing to this group.
// Each extra child waits its turn in list order. Its insertion_mode determines where it goes.
// An _insertion_before entry holds back all later ones because this function never inserts it.
// @retail 0x1a6ea0
short actor_behavior_merge_children(s_child_node **out, s_child_override_list *overrides, s_child_node *nodes, short node_count)
{
	short last_child_type = g_actor_behavior_result_none;
	short override_index = 0;
	short out_count = 0;
	short node_index = 0;
	short override_count = 0;

	if (overrides)
		override_count = overrides->count;

	do
	{
		s_extra_child *extra_child = 0;

		// Only the next class override can claim this position.
		if (override_index < override_count)
		{
			extra_child = &overrides->entries[override_index];
			switch (extra_child->insertion_mode)
			{
			case _insertion_first:
				break;
			case _insertion_before:
				// This override blocks itself and all later overrides.
				extra_child = 0;
				break;
			case _insertion_after:
				if (last_child_type != extra_child->reference_behavior_type)
					extra_child = 0;
				break;
			case _insertion_replace:
				if (nodes[node_index].type == extra_child->reference_behavior_type)
					node_index++;
				else
					extra_child = 0;
				break;
			case _insertion_last:
				if (node_index < node_count)
					extra_child = 0;
				break;
			default:
				extra_child = 0;
				break;
			}
		}

		// The output points into the override list or the group's original child table.
		if (extra_child)
		{
			out[out_count] = &extra_child->node;
			override_index++;
		}
		else
		{
			// Later overrides can follow the last original child kept.
			if (node_index >= node_count)
				break;
			out[out_count] = &nodes[node_index];
			last_child_type = nodes[node_index].type;
			node_index++;
		}
		out_count++;
	}
	while (out_count < k_behavior_group_child_limit);
	return out_count;
}

// Marks each handler on the actor's stack with a new stamp, regardless of the slot's running state.
// The stamp advances on each call, independently of the decision stamp. No code in src/ or include/ reads it.
// @retail 0x1a6f70
void actor_behavior_stamp_running(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long stamp = ++g_actor_behavior_running_stamp;
	short level = 0;

	if (actor->deepest_slot_index >= 0)
	{
		do
		{
			short type = actor->slots[level].type;

			if (BEHAVIOR_TYPE_IN_RANGE(type))
				g_actor_behavior_handler_table[type]->running_stamp = stamp;
			level++;
		}
		while (level <= actor->deepest_slot_index);
	}
}

// Asks the running child of the group in this slot whether it goes on. Returns the continue result, the type of an
// eligible replacement, the abort result to end the group or NONE to choose again. out_selected_type gets the current
// or proposed type, or NONE. A child that asks to stop or switch is marked _slot_stopped, even if its replacement
// cannot run.
// @retail 0x1a7030
short actor_behavior_evaluate_child(long actor_index, short slot_index, long candidate_slot_address,
	short *out_selected_type)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot *slot = &actor->slots[slot_index];
	s_slot *child_slot = &actor->slots[slot_index + 1];
	short result = g_actor_behavior_result_none;
	short selected = NONE;

	if (child_slot->state == _slot_running && BEHAVIOR_TYPE_IN_RANGE(child_slot->type) &&
		slot->child_index != NONE && BEHAVIOR_HANDLER_ENABLED(child_slot->type))
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[child_slot->type];
		short evaluation_result;

		// Without an evaluation callback, the result is continue.
		// A callback that returns NONE stops the child.
		if (handler->evaluate_argument)
			evaluation_result = handler->evaluate_argument(actor_index, child_slot, candidate_slot_address);
		else
			evaluation_result = g_actor_behavior_result_continue;

		if (evaluation_result == g_actor_behavior_result_continue)
		{
			selected = child_slot->type;
			result = evaluation_result;
		}
		else
		{
			// The child stops even if its replacement cannot run.
			child_slot->state = _slot_stopped;
			if (BEHAVIOR_TYPE_IN_RANGE(evaluation_result))
			{
				if (BEHAVIOR_HANDLER_ENABLED(evaluation_result))
				{
					selected = evaluation_result;
					result = evaluation_result;
				}
				else
				{
					slot->child_index = NONE;
					result = g_actor_behavior_result_none;
				}
			}
			else
			{
				slot->child_index = NONE;
				// An ordinary stop leaves the group free to choose again.
				if (evaluation_result == g_actor_behavior_result_abort)
					result = evaluation_result;
				else
					result = g_actor_behavior_result_none;
			}
		}
	}
	else
	{
		slot->child_index = NONE;
	}

	*out_selected_type = selected;
	return result;
}

// Links the request first in the child's chain and marks it to be tried before the child.
PRIVATE __forceinline void behavior_node_link_before_child(s_child_node *child, s_child_node *request)
{
	request->next = child->next;
	child->next = request;
	request->order = _linked_request_before;
}

/* Links the request into the chain behind previous, in front of the first request of the same or higher order.
   previous is the child at first and then moves down its chain. */
PRIVATE __forceinline void behavior_node_link_by_order(s_child_node *previous, s_child_node *request, short order)
{
	if (previous->next)
	{
		do
		{
			if (!previous->next || previous->next->order >= order)
			{
				request->next = previous->next;
				previous->next = request;
				break;
			}
			previous = previous->next;
		}
		while (previous);
	}
	else
	{
		request->next = 0;
		previous->next = request;
	}
	request->order = order;
}

// Links the group's requests to its children and returns true if the group has any requests, even unmatched ones.
// The order field of a linked request puts it before the child (_linked_request_before), in its place or after it.
// actor_behavior_choose_best_child applies this order. There a request in the child's place rules out
// the child and the requests after it, even if that request is not scored or loses.
// @retail 0x1a71f0
bool actor_behavior_link_requests(short count, short group_type, s_child_node **children)
{
	bool result = false;

	if (g_actor_behavior_requested_groups[group_type >> (long)k_behavior_type_word_shift] &
		(1 << (group_type & k_behavior_type_bit_mask)))
	{
		result = true;
		short cleared_index;

		// Discard request links left by earlier decisions.
		for (cleared_index = 0; cleared_index < count; cleared_index++)
			children[cleared_index]->next = 0;

		long row;

		for (row = 0; row < g_actor_behavior_request_counts[group_type]; row++)
		{
			s_extra_child *extra_child = &g_actor_behavior_requests[row].entries[group_type];
			s_child_node *request = &extra_child->node;

			// Requests to go first or last need no match.
			if (extra_child->insertion_mode == _insertion_first)
			{
				behavior_node_link_before_child(children[0], request);
			}
			else if (extra_child->insertion_mode == _insertion_last)
			{
				behavior_node_link_by_order(children[count - 1], request, _linked_request_after);
			}
			else
			{
				short child_index;

				// Only the first matching child gets the request.
				for (child_index = 0; child_index < count; child_index++)
				{
					s_child_node *child = children[child_index];

					if (child->type == extra_child->reference_behavior_type)
					{
						if (extra_child->insertion_mode == _insertion_before)
							behavior_node_link_before_child(child, &extra_child->node);
						else if (extra_child->insertion_mode == _insertion_replace)
							behavior_node_link_by_order(child, &extra_child->node, _linked_request_replace);
						else if (extra_child->insertion_mode == _insertion_after)
							behavior_node_link_by_order(child, &extra_child->node, _linked_request_after);
						break;
					}
				}
			}
		}
	}
	return result;
}

/* Where the children of one group for one actor class stand in g_actor_behavior_child_nodes: the index of the
   first and their number. actor_behavior_tables_initialize fills these in. The index is NONE for a type that is
   no group. */
struct s_child_range
{
	short first_child_index;
	char count;
	byte unknown03;
};

s_child_range g_actor_behavior_children_table[k_slot_type_count][k_actor_behavior_class_count];
s_child_node *g_actor_behavior_child_nodes[k_behavior_child_node_pool_size];

/* Eight of the 20 actor classes add or replace children of some groups. Their lists follow.
   In CHILD_OVERRIDE, type is the behavior to add and insertion_mode says where it goes in the group's list.
   reference_type is the child that it follows or replaces, or NONE if it goes first.
   timer_index can limit when the chooser tries it. The group start timer ignores delay_seconds.
   Replacing a child with NONE leaves a node that can stop actor_behavior_choose_best_child
   when selected_type is also NONE. */
#define CHILD_OVERRIDE(insertion_mode, reference_type, type, timer_index, delay_seconds) \
	{ insertion_mode, reference_type, { type, k_child_can_interrupt_flag, timer_index, { 0 }, delay_seconds, 0, 0 } }

s_extra_child g_actor_behavior_elite_root_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_extra_child g_actor_behavior_elite_standby_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_elite_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_elite_root_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_elite_standby_overrides_table, 1 }
};

s_extra_child g_actor_behavior_grunt_root_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_extra_child g_actor_behavior_grunt_standby_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f)
};
s_extra_child g_actor_behavior_grunt_combat_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_grunt_override_lists_table[3] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_grunt_root_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_grunt_standby_overrides_table, 1 },
	{ _behavior_combat, { 0 }, g_actor_behavior_grunt_combat_overrides_table, 1 }
};

s_extra_child g_actor_behavior_jackal_root_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_after, _behavior_command_script, _behavior_hold_formation, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_jackal_override_lists_table[1] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_jackal_root_overrides_table, 1 }
};

s_extra_child g_actor_behavior_bugger_cover_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_cover_wait, _group_start_timer, k_group_start_unused_delay)
};
s_extra_child g_actor_behavior_bugger_standby_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_point_circuit, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_bugger_override_lists_table[2] =
{
	{ _behavior_cover_group, { 0 }, g_actor_behavior_bugger_cover_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_bugger_standby_overrides_table, 1 }
};

s_extra_child g_actor_behavior_marine_combat_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_marine_override_lists_table[1] =
{
	{ _behavior_combat, { 0 }, g_actor_behavior_marine_combat_overrides_table, 1 }
};

s_extra_child g_actor_behavior_flood_root_overrides_table[2] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_release_creature, NONE, 0.0f),
	CHILD_OVERRIDE(_insertion_replace, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_extra_child g_actor_behavior_flood_search_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_replace, _behavior_hold_position, NONE, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_flood_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_flood_root_overrides_table, 2 },
	{ _behavior_joint_search, { 0 }, g_actor_behavior_flood_search_overrides_table, 1 }
};

s_extra_child g_actor_behavior_sentinel_root_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_first, NONE, _behavior_choose_weapon, NONE, 0.0f)
};
s_extra_child g_actor_behavior_sentinel_combat_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_replace, _behavior_melee, _behavior_vehicle_melee, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_sentinel_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_sentinel_root_overrides_table, 1 },
	{ _behavior_combat, { 0 }, g_actor_behavior_sentinel_combat_overrides_table, 1 }
};

s_extra_child g_actor_behavior_juggernaut_root_overrides_table[1] =
{
	CHILD_OVERRIDE(_insertion_replace, _behavior_cover_group, _behavior_taunt, NONE, 0.0f)
};
s_child_override_list g_actor_behavior_juggernaut_override_lists_table[1] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_juggernaut_root_overrides_table, 1 }
};

/* All override lists of one actor class, one list for each group that the class changes. */
struct s_class_override_lists
{
	s_child_override_list *lists;
	short count;
	byte unknown06[2];
};

/* The index is s_actor_view::behavior_class, in the order of g_actor_types_table in actor_props.cpp.
   A class without lists uses each group's own children unchanged. */
s_class_override_lists g_actor_behavior_overrides_table[k_actor_behavior_class_count] =
{
	/*  0 */ { g_actor_behavior_elite_override_lists_table, 2 },
	/*  1 */ { g_actor_behavior_jackal_override_lists_table, 1 },
	/*  2 */ { g_actor_behavior_grunt_override_lists_table, 3 },
	/*  3 */ { 0, 0 },
	/*  4 */ { 0, 0 },
	/*  5 */ { 0, 0 },
	/*  6 */ { 0, 0 },
	/*  7 */ { g_actor_behavior_marine_override_lists_table, 1 },
	/*  8 */ { 0, 0 },
	/*  9 */ { g_actor_behavior_flood_override_lists_table, 2 },
	/* 10 */ { 0, 0 },
	/* 11 */ { 0, 0 },
	/* 12 */ { 0, 0 },
	/* 13 */ { g_actor_behavior_sentinel_override_lists_table, 2 },
	/* 14 */ { 0, 0 },
	/* 15 */ { 0, 0 },
	/* 16 */ { 0, 0 },
	/* 17 */ { 0, 0 },
	/* 18 */ { g_actor_behavior_bugger_override_lists_table, 2 },
	/* 19 */ { g_actor_behavior_juggernaut_override_lists_table, 1 },
};

/* Builds each group's child list for every actor class, merging the class overrides with the group's
   own children. Each list occupies a consecutive range in g_actor_behavior_child_nodes. */
// @retail 0x1a6d80
void actor_behavior_tables_initialize(void)
{
	short node_index = 0;
	short behavior_class;

	for (behavior_class = 0; behavior_class < k_actor_behavior_class_count; behavior_class++)
	{
		s_child_override_list *lists[k_slot_type_count];
		short override_index;
		short type;

		// Each override list names the group it changes.
		memset(lists, 0, sizeof(lists));
		for (override_index = 0; override_index < g_actor_behavior_overrides_table[behavior_class].count; override_index++)
			lists[g_actor_behavior_overrides_table[behavior_class].lists[override_index].group_type] =
				&g_actor_behavior_overrides_table[behavior_class].lists[override_index];

		// Only group handlers have a child list after the common header.
		for (type = 0; type < k_slot_type_count; type++)
		{
			s_slot_group_handler *handler = (s_slot_group_handler *)g_actor_behavior_handler_table[type];

			if (handler && handler->head.kind == _slot_group)
			{
				s_child_node *nodes[k_behavior_group_child_limit];
				// s_child_node is s_slot_child with a pointer for the next request.
				short count = actor_behavior_merge_children(nodes, lists[type],
					(s_child_node *)handler->children, (short)handler->child_count);

				g_actor_behavior_children_table[type][behavior_class].first_child_index = node_index;
				g_actor_behavior_children_table[type][behavior_class].count = (char)count;
				if (count > 0)
				{
					memcpy(&g_actor_behavior_child_nodes[node_index], nodes, count * sizeof(s_child_node *));
					node_index += count;
				}
			}
			else
			{
				g_actor_behavior_children_table[type][behavior_class].first_child_index = NONE;
				g_actor_behavior_children_table[type][behavior_class].count = 0;
			}
		}
	}
}

// Returns the group's children for the actor's class, sets count and links the group's requests to them.
// has_requests counts requests that match no child too. When it is false, the links are left from earlier decisions
// and mean nothing.
// @retail 0x1a73c0
s_child_node **actor_behavior_get_children(long actor_index, short group_type, bool *has_requests, short *count)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_handler const &handler = *g_actor_behavior_handler_table[group_type];
	s_child_node **nodes = &g_actor_behavior_child_nodes[g_actor_behavior_children_table[group_type][actor->behavior_class].first_child_index];
	short node_count = g_actor_behavior_children_table[group_type][actor->behavior_class].count;

	*has_requests = actor_behavior_link_requests(node_count, handler.index, nodes);
	*count = node_count;
	return nodes;
}

// Asks a child or request how much it wants to run now. Writes NONE and k_actor_priority_none if it may not run.
// An eligible group or action keeps its type even if its priority is zero or it has no priority callback.
// A trigger offers the type it selects at k_actor_priority_high, or nothing without an eligible selection.
// The child's timer_index can limit how often it is asked. NONE skips timing. _group_start_timer allows only the
// group's starting tick. 0 to 13 are timers of the actor. They allow the first check at once, and more than the delay
// must pass before the next. Each check restarts the timer, which children can share, even if the child loses.
// @retail 0x1a7430
void actor_behavior_get_child_priority(long actor_index, s_child_node *child, short *out_type, short *out_priority,
	s_slot *group_slot, long candidate_slot_address)
{
	short type = child->type;

	*out_type = NONE;
	*out_priority = k_actor_priority_none;
	if (!BEHAVIOR_TYPE_IN_RANGE(type))
		return;

	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	// Respect earlier refusals, the actor's state and its style.
	// The eligibility tests here and in the decision loop stay written out to match the original code.
	if (g_actor_behavior_handler_table[type]->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
		(g_actor_behavior_state_mask & handler->mask) != g_actor_behavior_state_mask ||
		!(g_actor_behavior_allowed_types[type >> (long)k_behavior_type_word_shift] &
			(1 << (type & k_behavior_type_bit_mask))))
		return;

	s_actor_view *actor = actor_get(actor_index);
	short timer = child->timer_index;
	s_game_time_globals *time = g_game_time_globals;

	// Timers limit checks to group startup or enforce a delay.
	if (timer != NONE)
	{
		if (timer == _group_start_timer && group_slot->time == time->game_time)
		{
			// On the first tick this child needs no delay check.
		}
		else if (child->timer_index >= 0 && child->timer_index < k_actor_child_timer_count)
		{
			long last_time = actor->times[timer];

			if (last_time != NONE && !((real)(time->game_time - last_time) * g_game_time_globals->seconds_per_tick > child->delay_seconds))
				return;
		}
		else
		{
			return;
		}
	}

	// A trigger can act without selecting a behavior. Its query follows the five shared handler fields.
	if (handler->kind == _slot_trigger)
	{
		short result = ((s_slot_trigger_handler *)handler)->query(actor_index, candidate_slot_address);

		if (BEHAVIOR_TYPE_IN_RANGE(result) && BEHAVIOR_HANDLER_ENABLED(result))
		{
			*out_type = result;
			*out_priority = k_actor_priority_high;
		}
	}
	else
	{
		*out_type = type;
		if (handler->priority)
			*out_priority = handler->priority(actor_index);
		else
			*out_priority = k_actor_priority_none;
	}

	// Reset the actor timer even if the query returns NONE or the child loses.
	timer = child->timer_index;
	if (timer >= 0 && timer < k_actor_child_timer_count)
		actor->times[timer] = g_game_time_globals->game_time;
}

// Returns the actor's state as a mask to compare with a handler's mask: the bit of its alert state, and bit 12 for a
// passenger, bit 11 for a driver or bit 10 for any other.
// @retail 0x1a7ad0
dword actor_behavior_get_state_mask(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long seat_shift = k_behavior_state_on_foot_shift;

	if (actor->is_passenger)
		seat_shift = k_behavior_state_passenger_shift;
	else if (actor->is_driver)
		seat_shift = k_behavior_state_driver_shift;
	return (1 << actor->alert_state_low_byte) | ((1 << (byte)seat_shift) << k_behavior_state_movement_bit_shift);
}

// Writes the set of behavior types the actor may use. A style specifies which types it allows.
// Starts with the command script's style override, the squad's allowed types or all types, in that order.
// A vehicle style restricts this set unless the actor is in a boarding seat. Without an applicable vehicle
// style, the character's own style restricts the set if present.
// @retail 0x1a7b30
void actor_behavior_get_allowed_types(long actor_index, s_behavior_type_set *result)
{
	s_actor_view *actor = actor_get(actor_index);
	s_tag_instance *tags = g_tag_instances;
	s_command_script *command_script;
	long command_script_index = actor->first_command_script_index;

	// The script lookup stays inline to match the original code.
	// The tag table stores both styles and character definitions as untyped bytes.
	if (command_script_index != NONE &&
		(command_script = (s_command_script *)(g_command_scripts->data +
			(command_script_index & k_command_script_index_mask) * sizeof(s_command_script)))->has_style_override)
	{
		s_style_type_mask *mask = (s_style_type_mask *)tags[command_script->style_tag_index & k_tag_index_mask].bytes;
		memcpy(result, mask->enabled_types, sizeof(*result));
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(actor->squad_index);
		memcpy(result, squad->enabled_types, sizeof(*result));
	}
	else
	{
		*result = g_actor_behavior_default_types;
	}

	if (actor->vehicle_index != NONE && !actor->is_in_boarding_seat)
	{
		s_object_common_datum *vehicle = OBJECT_HEADER(actor->vehicle_index)->object;
		s_character_vehicle_entry *vehicle_entry = actor_get_character_vehicle_entry(actor_index, vehicle->definition_index);

		if (vehicle_entry && vehicle_entry->style_tag_index != NONE)
		{
			bit_vector_intersect(result->words,
				((s_style_type_mask *)tags[vehicle_entry->style_tag_index & k_tag_index_mask].bytes)->enabled_types,
				result->words, k_slot_type_count);
			return;
		}
	}

	s_character_definition *character_definition = (s_character_definition *)tags[actor->character_index & k_tag_index_mask].bytes;

	if (character_definition->style_tag_index != NONE)
	{
		bit_vector_intersect(result->words, result->words,
			((s_style_type_mask *)tags[character_definition->style_tag_index & k_tag_index_mask].bytes)->enabled_types, k_slot_type_count);
	}
}

// Chooses what the actor does this tick and starts the behaviors chosen. Follows each group's choice from the actor
// root (_behavior_top) or swarm root (_behavior_swarm_root) until an action accepts or the search backs out of the
// root. A group that chooses no child or an unavailable child is disabled for this step. A child that cannot
// fit on the stack or fails to start is disabled so its parent can try again. Blocking retreat disables the retreat group.
// @retail 0x1a7cc0
void __stdcall actor_behavior_run_decision_step(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short level = 0;
	bool started = false;

	g_actor_behavior_decision_stamp++;
	// The style mask fills the whole array of permission words.
	actor_behavior_get_allowed_types(actor_index, (s_behavior_type_set *)g_actor_behavior_allowed_types);
	g_actor_behavior_state_mask = actor_behavior_get_state_mask(actor_index);

	// Sort the queued requests by the group they are for. The priority in the queue only decides which
	// requests survive a full queue. Groups and actions supply their own priorities. An eligible
	// behavior proposed by a trigger gets high priority.
	memset(g_actor_behavior_requested_groups, 0, sizeof(g_actor_behavior_requested_groups));
	for (short request_index = 0; request_index < k_slot_request_count; request_index++)
	{
		s_behavior_request *request = &actor->behavior_requests[request_index];

		if (request->type != NONE)
		{
			if (!(g_actor_behavior_requested_groups[request->group_type >> (long)k_behavior_type_word_shift] &
				(1 << (request->group_type & k_behavior_type_bit_mask))))
			{
				g_actor_behavior_requested_groups[request->group_type >> (long)k_behavior_type_word_shift] |=
					1 << (request->group_type & k_behavior_type_bit_mask);
				g_actor_behavior_request_counts[request->group_type] = 0;
			}
			s_extra_child *extra_child =
				&g_actor_behavior_requests[g_actor_behavior_request_counts[request->group_type]].entries[request->group_type];
			extra_child->insertion_mode = request->insertion_mode;
			extra_child->reference_behavior_type = request->reference_behavior_type;
			extra_child->node.type = request->type;
			extra_child->node.can_interrupt = true;
			extra_child->node.timer_index = NONE;
			extra_child->node.delay_seconds = 0.0f;
			extra_child->node.next = NULL;
			g_actor_behavior_request_counts[request->group_type]++;
		}
	}
	if (actor->is_retreat_blocked)
		g_actor_behavior_handler_table[_behavior_retreat_group]->disabled_decision_stamp = g_actor_behavior_decision_stamp;

	// The walk descends through chosen children and backs up one level when an action refuses.
	while (!started && level >= 0)
	{
		s_slot *slot = &actor->slots[level];
		short type = slot->type;

		if (!BEHAVIOR_TYPE_IN_RANGE(type))
		{
			type = actor->is_swarm ? _behavior_swarm_root : _behavior_top;
			if (!actor_behavior_start_at_level(actor_index, type, NULL, 0))
			{
				level--;
				continue;
			}
		}

		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		s_slot *current = level < k_actor_behavior_depth ? slot : NULL;

		// Give the parent another choice when this behavior cannot run.
		if (!BEHAVIOR_HANDLER_ENABLED(type))
		{
			level--;
			continue;
		}
		if (current->state == _slot_stopped)
		{
			handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			level--;
		}
		else if (handler->kind == _slot_action)
		{
			// Skip a refused action for the rest of this decision.
			// The action's decision callback is optional. Without it the action accepts.
			t_slot_start decision_check = ((s_slot_action_handler *)handler)->on_decision;

			if (!decision_check || decision_check(actor_index, current))
			{
				started = true;
			}
			else
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				current->state = _slot_failed;
				level--;
			}
		}
		else
		{
			// A group can keep its child or choose another.
			s_slot candidate_slot;
			memset(&candidate_slot, 0, sizeof(candidate_slot));
			// The choice callback receives the full slot address even where its declaration says bool.
			short choice = ((short (__stdcall *)(long, short, s_slot *))((s_slot_group_handler *)handler)->choose)(
				actor_index, level, &candidate_slot);

			if (choice == g_actor_behavior_result_none)
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}

			short next_type;
			s_slot_handler *next_handler;

			if (choice == g_actor_behavior_result_continue)
			{
				next_type = actor->slots[level + 1].type;
				next_handler = g_actor_behavior_handler_table[next_type];
			}
			else
			{
				next_type = choice;
				next_handler = g_actor_behavior_handler_table[choice];
			}

			// Even a continuing child must still be eligible.
			if (next_handler->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
				(next_handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
				!(g_actor_behavior_allowed_types[next_type >> (long)k_behavior_type_word_shift] &
					(1 << (next_type & k_behavior_type_bit_mask))))
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}
			if (choice == g_actor_behavior_result_continue)
			{
				level++;
				continue;
			}

			// A new child may need a parent higher up. The insertion test takes s_behavior_actor_view of the actor.
			short start_level = actor_behavior_get_insert_level(choice, (s_behavior_actor_view *)actor, level);
			// A group on the last level can read past the stack when it checks its child.
			// The PC version rejects the group so the parent chooses again.
			PORT_SET_IF(start_level == k_actor_behavior_depth - 1 && next_handler->kind == _slot_group, start_level, NONE);

			if (start_level != NONE && actor_behavior_start_at_level(actor_index, choice, &candidate_slot, start_level))
			{
				level = start_level;
				continue;
			}
			next_handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			/* With no level left, start_level is NONE and the console writes in front of the first slot. The PC version skips
			   the write. */
			PORT_IF(start_level != NONE)
			(start_level < k_actor_behavior_depth ? &actor->slots[start_level] : NULL)->state = _slot_failed;
		}
	}

	// Request timers advance only after an action accepts.
	if (started)
	{
		actor_behavior_tick_requests(actor_index);
		actor_behavior_stamp_running(actor_index);
	}
}

// Returns the slot at a valid level supplied by the caller, whether running or not.
static inline s_slot *actor_slot_get(long actor_index, short level)
{
	return &actor_get(actor_index)->slots[level];
}

/* Asks the children from first to last - 1 and their requests for their priorities and returns the type of the winner,
   or NONE. The first above k_actor_priority_minimum wins, else the first at it. Writes the winner's score and child
   index, or 0 and NONE. A winning request uses the index of the child it is linked to.
   selected_type is the running child or the replacement that it named, or NONE. Only requests and children allowed
   to interrupt can challenge it. A child of this type sets slot->child_index and ends the search. That holds for a
   child of type NONE too. A request in a child's place skips that test, the child and the requests after it.
   skip_first skips scoring the first child and requests before or in place of it. */
// @retail 0x1a75f0
short actor_behavior_choose_best_child(long actor_index, s_child_node **nodes, short first, short last, s_slot *slot,
	long candidate_slot_address, short selected_type, bool has_requests, bool skip_first, short *out_score, short *out_index)
{
	short best_result = g_actor_behavior_result_none;
	short best_score = k_actor_priority_none;
	short best_index = NONE;
	short node_index;

	for (node_index = first; node_index < last; node_index++)
	{
		s_child_node *request = NULL;
		short result;
		short score;

		// Consider requests that precede or replace this child.
		if (has_requests)
		{
			request = nodes[node_index]->next;
			if (request)
			{
				bool replaced = false;

				do
				{
					if (request->order >= _linked_request_after)
						break;
					if (!skip_first || node_index != first)
					{
						actor_behavior_get_child_priority(actor_index, request, &result, &score, slot, candidate_slot_address);
						if (score > best_score)
						{
							best_result = result;
							best_score = score;
							best_index = node_index;
							if (score > k_actor_priority_minimum)
								goto done;
						}
					}
					if (request->order == _linked_request_replace)
						replaced = true;
					request = request->next;
				}
				while (request);
				// A replacement also rules out requests after this child.
				if (replaced)
					continue;
			}
		}

		s_child_node *node = nodes[node_index];

		// Stop at the selected behavior before considering later children.
		if (selected_type == node->type)
		{
			slot->child_index = node_index;
			goto done;
		}
		// can_interrupt is the low byte of flags. The child needs more than the minimum priority to take over.
		if ((!skip_first || node_index != first) && (selected_type == NONE || node->can_interrupt))
		{
			actor_behavior_get_child_priority(actor_index, node, &result, &score, slot, candidate_slot_address);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > k_actor_priority_minimum)
					goto done;
			}
		}
		// Skipping the child's score still allows requests after it.
		for (; request; request = request->next)
		{
			actor_behavior_get_child_priority(actor_index, request, &result, &score, slot, candidate_slot_address);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > k_actor_priority_minimum)
					goto done;
			}
		}
	}
done:
	*out_score = best_score;
	*out_index = best_index;
	return best_result;
}

/* Chooses the next child in order. Returns its type, the continue result to keep the current child or NONE to end the
   group. The running child can abort the group or name an eligible replacement. With no child chosen before, the search
   starts at the beginning. Otherwise it goes on after the last one, if later children exist, and tries the requests
   linked after that child first. */
// @retail 0x1a77a0
short actor_behavior_choose_sequential(long actor_index, long candidate_slot_address, short level)
{
	short selected_type;
	short score;
	short count = 0;
	short chosen_index = NONE;
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot_address, &selected_type);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		s_child_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes,
				current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot_address,
				NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* Chooses the next child in cyclic order. Returns its type, the continue result to keep the current child or NONE to
   end the group. Works like actor_behavior_choose_sequential, but wraps to the children before the current one if none
   of the later children can run. */
// @retail 0x1a78a0
short actor_behavior_choose_looping(long actor_index, long candidate_slot_address, short level)
{
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short count = 0;
	short chosen_index = NONE;
	// The unused selected type shares the low half of the original actor_index parameter.
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot_address, (short *)&actor_index);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		short score;
		s_child_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes,
				current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot_address,
				NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result == g_actor_behavior_result_none && current_child_index > 0)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, 0, current_child_index, slot,
				candidate_slot_address, NONE, has_requests, false, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* Chooses the group's next behavior by priority. Returns its type, the continue result to keep the running child or
   NONE to end the group. The running child speaks first. Only requests or children that stand before it and are allowed
   to interrupt can override its answer, and only with more than the minimum priority.
   The caller passes the new slot's address in candidate_slot, so it is read as a long. */
// @retail 0x1a79e0
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short count = 0;
	s_slot *slot = actor_slot_get(actor_index, level);
	short selected_type;
	short result = actor_behavior_evaluate_child(actor_index, level, *(long *)&candidate_slot, &selected_type);

	if (result == g_actor_behavior_result_abort)
		return g_actor_behavior_result_none;

	bool has_requests;
	short score;
	short chosen_index;
	s_child_node **nodes = actor_behavior_get_children(actor_index, slot->type, &has_requests, &count);
	short choice = actor_behavior_choose_best_child(actor_index, nodes,
		0, selected_type == NONE ? count : slot->child_index, slot, *(long *)&candidate_slot,
		selected_type, has_requests, false, &score, &chosen_index);

	if ((result == g_actor_behavior_result_none && score > k_actor_priority_none) || score > k_actor_priority_minimum)
	{
		slot->child_index = chosen_index;
		return choice;
	}
	return result;
}
