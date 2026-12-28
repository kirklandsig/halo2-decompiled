/* How a character chooses its next behavior. Each behavior group picks one of its children. The actor's
   class can add or replace children, and events or other behaviors can request extra ones.
   Start at actor_behavior_run_decision_step, which makes the choice for one tick. */

#ifndef ACTOR_BEHAVIOR_CHOICE_H
#define ACTOR_BEHAVIOR_CHOICE_H

#include "base_definitions.h"
#include "slot_handler.h"

enum { k_behavior_type_mask_words = 5 };

/* A child in a behavior group's list, or a request for one. s_slot_child in slot_handler.h describes the same bytes.
   A child with can_interrupt may take over from a running child. The chooser follows next as a pointer and
   reads the low short of order. */
struct s_action_node
{
	short type; /* child behavior type */
	union
	{
		short flags;
		bool can_interrupt;
	};
	short timer_index; /* NONE skips the delay, _group_start_timer (-2) allows only the group start tick, 0 to 13 select actor timers */
	byte unknown6[2];
	real delay_seconds; /* more than this must have elapsed since the actor timer was last set */
	s_action_node *next; /* first request for this child, or the next request in the chain */
	short order; /* linked request only, 0 before the child, 1 in its place, 2 after it */
	byte unknown12[2];
};

/* A child that a request or an actor class adds to a group. kind says where it goes among the group's own children.
   actor_behavior_choice.cpp names the kinds. _insertion_first (0) and _insertion_last (4) go first and last.
   _insertion_before (1), _insertion_replace (2) and _insertion_after (3) go before, replace or follow the child
   named by key. A class override of kind 1 blocks itself and all subsequent overrides. */
struct s_candidate_entry
{
	short kind;
	short key;
	s_action_node node;
};

/* Extra children for one actor class. type identifies their behavior group. */
struct s_candidate_list
{
	short type;
	byte unknown02[2];
	s_candidate_entry *entries;
	short count;
	byte unknown0a[2];
};

/* One row of g_actor_behavior_requests, rebuilt for the actor's current decision.
   Each group can have one request in each of the three rows. */
struct s_candidate_table
{
	s_candidate_entry entries[k_slot_type_count];
};

/* A set of behavior types, one bit per type, such as the types a style allows. */
struct s_behavior_type_set
{
	dword words[k_behavior_type_mask_words];
};

/* Has every type, for actors and squads without a style of their own. */
extern s_behavior_type_set g_actor_behavior_default_types;

/* Marks the handlers of all behaviors the actor runs now with a new stamp. */
void __fastcall actor_behavior_stamp_running(long actor_index);

/* Builds the child list of every behavior group for each actor class. Merges the group's own children
   with the overrides of the class. */
void __fastcall actor_behavior_tables_initialize(void);

/* Returns the actor's state as a mask, one bit for its alert state plus bit 12 for a passenger, 11 for a driver or
   10 otherwise. A behavior can run only if its handler's mask has both bits. */
dword __fastcall actor_behavior_get_state_mask(long actor_index);

/* Chooses what the actor does this tick and starts the chosen behaviors. Starts at the actor root
   (_behavior_top) or swarm root (_behavior_swarm_root) and follows each group's choice until an action
   accepts or the search backs out of the root. A behavior that refuses is disabled for this step, and
   its parent chooses again. */
void __stdcall actor_behavior_run_decision_step(long actor_index);

/* Chooses the next child of the group at this level of the actor's stack. Returns -2 to continue the
   running child, a behavior type to start or NONE if the group ends.
   candidate_slot_address is the address of an empty s_slot that becomes the state of the behavior that
   starts. The running child's evaluator and the triggers can write parameters there.
   The running child is evaluated first. An abort ends the group. When the child stops without naming
   a replacement, the later children are tried in order. */
short __fastcall actor_behavior_choose_sequential(long actor_index, long candidate_slot_address, short level);

/* Chooses the next child like actor_behavior_choose_sequential, but starts over at the end of the list. Returns -2
   to continue the running child, a behavior type to start or NONE to end the group.
   candidate_slot_address is the same as above. An abort ends the group. When the child stops
   without naming a replacement, the later children are tried first, then those before the current one. */
short __fastcall actor_behavior_choose_looping(long actor_index, long candidate_slot_address, short level);

#endif
