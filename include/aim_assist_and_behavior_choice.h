/* Actors choose behaviors from the children of a group, with overrides for their character class
   and requests from other behaviors. Aim assistance ranks targets for a player's view and shot. */

#ifndef AIM_ASSIST_AND_BEHAVIOR_CHOICE_H
#define AIM_ASSIST_AND_BEHAVIOR_CHOICE_H

#include "base_definitions.h"
#include "slot_handler.h"

enum { k_behavior_type_mask_words = 5 };

/* A group's child, also read as s_slot_child. A child with can_interrupt may take over from
   a running child. The chooser follows next as a pointer and reads the low short of order. */
struct s_action_node
{
	short type; /* child behavior type */
	union
	{
		short flags;
		bool can_interrupt;
	};
	short timer_index; /* NONE skips the delay, -2 allows only the group start tick, 0 to 13 select actor timers */
	byte unknown6[2];
	real delay_seconds; /* more than this must have elapsed since the actor timer was last set */
	s_action_node *next; /* first request for this child, or the next request in the chain */
	short order; /* linked request only, 0 before the child, 1 in its place, 2 after it */
	byte unknown12[2];
};

/* A request or class override. Kinds 0 and 4 go first and last. Kinds 1, 2 and 3 go before,
   replace or follow the child named by key. A class override of kind 1 blocks itself and
   all subsequent overrides. */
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

/* The behavior types a style allows, one bit per type. */
struct s_flag_bits
{
	dword words[k_behavior_type_mask_words];
};

/* Flags 8 and 0x10 mark tracking modes 1 and 2, and 0x20 marks a weapon ready to track in mode 1. */
struct s_aim_assist_weapon_limits
{
	real primary_angle;
	real primary_range;
	real scaled_angle;
	real scaled_range;
	real outer_angle;
	dword flags;
	real secondary_angle;
	real secondary_range;
	real maximum_distance;
};

CHECK_OFFSET(s_aim_assist_weapon_limits, flags, 0x14);

struct s_aim_target;
struct s_unit_state_tail;

extern s_flag_bits g_actor_behavior_default_types;

/* Marks the handlers of all behaviors the actor runs now with a new stamp. */
void __fastcall actor_behavior_stamp_running(long owner_index);

/* Merge each behavior group's children with the overrides for each actor type. */
void __fastcall actor_behavior_tables_initialize(void);

/* Return one bit for the actor's alert state plus bit 12 for a passenger, 11 for a driver or 10 otherwise. */
dword __fastcall actor_behavior_get_state_mask(long owner_index);

/* Starts at the actor root (1) or swarm root (0x72) and follows each group's choice until an action
   accepts or the search backs out of the root. */
void __stdcall actor_behavior_run_decision_step(long actor_index);

/* Evaluate the running child at this group level, passing the candidate slot address to queries.
   Return -2 to continue or a behavior type to start. An abort ends the group. Otherwise, when
   the child stops, try later children in order. Return NONE if the group ends. */
short __fastcall actor_behavior_choose_sequential(long actor_index, long candidate_slot, short level);

/* As above, but if no later child qualifies, try those before the current one. */
short __fastcall actor_behavior_choose_looping(long actor_index, long candidate_slot, short level);

/* Chooses the aim target of a local player in a first person or following view. turn_rates gets the yaw
   and pitch rates, in radians per second, that keep the view on the moving target, and in k how
   strongly to apply them. Start with no target and zero rates. A target can affect the turn rates
   even if both weapon scores are zero and no object is returned. Mouse aiming sets k to zero. */
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates);

/* marker_target must point to the unit's full aim_target, including its point, flags and scores.
   Blend the direction from the shot origin (point) to the view ray's hit (128-unit trace) toward the target using the
   primary or secondary weapon score. Return true for full strength without seat cone clipping.
   In distributed play a stored target point sets the direction directly and returns true.
   A false result can still change direction. */
bool __fastcall player_adjust_shot_direction(
	long player_index, s_unit_state_tail const *marker_target, bool primary, point3f *point, vector3f *direction);

#endif
