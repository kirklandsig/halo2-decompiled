/* The lists from which an ai behavior group chooses its children, and the settings by which aiming candidates
   are sorted (aim_assist_and_behavior_choice.cpp). Only the fields in use are named. The actor (s_actor_view)
   and the behavior handlers are in slot_handler.h; g_actor_behavior_handler_table is in
   actor_behavior.cpp. */

#ifndef AIM_ASSIST_AND_BEHAVIOR_CHOICE_H
#define AIM_ASSIST_AND_BEHAVIOR_CHOICE_H

#include "base_definitions.h"
#include "slot_handler.h"

/* A child of a behavior group, with the layout of s_slot_child (slot_handler.h). key is its behavior type. A
   child with can_interrupt set may take over from one that runs. timer_index and delay_seconds hold it back
   (actor_behavior_get_child_priority). next and order link requested behaviors to a child
   (actor_behavior_link_requests). */
struct s_action_node
{
	short key;
	union
	{
		short flags;
		bool can_interrupt;
	};
	short timer_index;
	byte unknown6[2];
	real delay_seconds;
	s_action_node *next;
	short order;
	byte unknown12[2];
};

/* For requests, kind 0 goes first and 4 goes last. Kinds 1, 2 and 3 go before, in place of or after
   the child named by key. For actor type overrides, actor_behavior_merge_children inserts kind 0
   immediately and leaves kind 1 and all later entries unused. */
struct s_candidate_entry
{
	short kind;
	short key;
	s_action_node node;
};

/* the extra children that an actor type gives to one group; type is the group's behavior type */
struct s_candidate_list
{
	short type;
	byte unknown02[2];
	s_candidate_entry *entries;
	short count;
	byte unknown0a[2];
};

/* one requested behavior for each group, by the group's behavior type */
struct s_candidate_table
{
	s_candidate_entry entries[0x83];
};

/* a set of behavior types, one bit for each of the 0x83 types */
struct s_flag_bits
{
	dword d[5];
};

/* the weapon's aim limits (s_sort_weight_view) as the sorting reads them, only for their flags */
struct s_sort_globals
{
	byte unknown00[0x14];
	dword flags;
};

#endif
