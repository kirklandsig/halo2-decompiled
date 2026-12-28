/* Each actor keeps a stack of running behaviors, requests to run others and invitations to join
   another actor. This view of g_actors also shows the movement state a behavior can reset. */

#ifndef SLOT_OWNER_H
#define SLOT_OWNER_H

#include "base_definitions.h"

enum
{
	k_slot_local_bytes = 0x34,
	k_slot_stack_depth = 4,
	k_maximum_joint_invitations = 4,
	k_slot_request_count = 3
};

/* One behavior on the actor's stack. An empty slot has type NONE. The state is _slot_running (0),
   _slot_stopped (1) or _slot_failed (2) in actor_behavior.h. For a group, child_index is the position of the
   selected child in its list, or NONE. The time field records the game tick when the behavior started. The rest
   belongs to the behavior. */
struct s_slot
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time;
	byte local_variables[k_slot_local_bytes];
};

/* Where among its group's children a requested behavior is tried. */
enum e_insertion_mode
{
	_insertion_first = 0,
	_insertion_before = 1,
	_insertion_replace = 2,
	_insertion_after = 3,
	_insertion_last = 4
};

/* A request to run a behavior. actor_behavior_queue_request offers it as an extra child of group_type.
   insertion_mode (e_insertion_mode) puts it first, before, in place of, after or last.
   Before, in place of and after refer to the child of type reference_behavior_type. */
struct s_slot_entry
{
	short type; /* NONE for an empty request */
	short insertion_mode;
	short group_type;
	short reference_behavior_type;
	short remaining_ticks; /* Counts down after each successful behavior decision. */
	short priority; /* Determines which request a full queue drops. The child has its own priority. */
};

/* An invitation to a joint, a behavior that several actors carry out together. The actor keeps it until it
   accepts, declines or loses its place in the joint. The joint manages it in s_slot_owner_entry. */
struct s_joint_invitation
{
	short type; /* behavior type, or NONE for an empty invitation */
	short participant_index; /* index in joint_state::participants */
	long joint_index;
	long expiration_time; /* Game tick from which searches skip it. From the tick after, a new invitation can take the slot. */
};

/* The behavior stack and movement fields of s_actor_view in actor_datum.h. Groups precede their selected children. */
struct s_slot_owner_entry
{
	byte unknown0[0x7c];
	long clump_index; /* group of nearby actors on the same team, or NONE */
	byte next_actor_index_bytes[4];
	short activity_mode;
	byte unknown86[0xa];
	s_slot slots[k_slot_stack_depth];
	short current; /* index of the deepest behavior on the stack, or NONE */
	byte unknown192[2];
	s_joint_invitation joint_invitations[k_maximum_joint_invitations];
	s_slot_entry entries[k_slot_request_count];
	byte unknown1e8[0x4ac - 0x1e8];
	short goal_type;
	byte unknown4ae[0x56];
	short route_status;
	byte unknown506[2];
	short path_failure_count;
	byte unknown50a[2];
	byte has_valid_path;
	byte unknown50d[0x9f];
	long blocking_object_index; /* NONE when the route is clear */
	short obstacle_action;
	byte unknown5b2[2];
	short path_exclusion_mask;
	short saved_link_count;
	byte unknown5b8[0x2d0];
};

#endif
