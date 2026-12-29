/* The part of an actor that its behaviors use. An actor is a character that the game controls. It keeps a stack of
   running behaviors, requests to run others and invitations to a behavior that several actors share. An s_slot is
   one level of the stack and an s_behavior_request is one request. s_behavior_actor_view is the actor, a view of its
   record in g_actors (s_actor_view in actor_datum.h). It also shows the movement state that a behavior can reset. */

#ifndef ACTOR_BEHAVIOR_SLOTS_H
#define ACTOR_BEHAVIOR_SLOTS_H

#include "base_definitions.h"

enum
{
	k_slot_local_bytes = 0x34,
	k_slot_stack_depth = 4,
	k_maximum_joint_invitations = 4,
	k_slot_request_count = 3
};

/* One level of the actor's stack: a behavior and its state. */
struct s_slot
{
	short type; /* _behavior_... in actor_behavior.h, or NONE for an empty slot */
	short state; /* _slot_running (0), _slot_stopped (1) or _slot_failed (2) in actor_behavior.h */
	/* For a group, the position of the selected child in its list, or NONE. A selected request has the position of
	   the child that it is linked to. */
	short child_index;
	byte unknown6[2];
	long time; /* The game tick when the behavior started, NONE in a slot that was never used. */
	byte local_variables[k_slot_local_bytes]; /* These belong to the behavior, which has a record of its own for them. */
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
   Before, in place of and after refer to the first child of type reference_behavior_type. Without one the group
   does not try the request. */
struct s_behavior_request
{
	short type; /* NONE for an empty request */
	short insertion_mode;
	short group_type;
	short reference_behavior_type;
	short remaining_ticks; /* Counts down after each successful behavior decision. */
	short priority; /* Determines which request a full queue drops. The child has its own priority. */
};

/* An invitation to a joint, a behavior that several actors carry out together. The actor keeps it until it
   accepts, declines or loses its place in the joint. The joint manages it in s_behavior_actor_view. */
struct s_joint_invitation
{
	short type; /* behavior type, or NONE for an empty invitation */
	short participant_index; /* index in joint_state::participants */
	long joint_index;
	/* Game tick from which searches by type skip it. From the tick after, any new invitation can take the slot.
	   Before that, only one of higher priority can. */
	long expiration_time;
};

/* The behavior stack and movement fields of s_actor_view in actor_datum.h, which has names for most of the bytes that
   are unknown here. The outermost behavior comes first in slots. */
struct s_behavior_actor_view
{
	byte unknown0[0x7c];
	long clump_index; /* group of nearby actors on the same team, or NONE */
	long next_clump_actor_index; /* next actor of that group, or NONE */
	short activity_mode; /* _activity_inactive through _activity_retreat in actor_datum.h */
	byte unknown86[0xa];
	s_slot slots[k_slot_stack_depth];
	short deepest_slot_index; /* index of the deepest behavior on the stack, or NONE */
	byte unknown192[2];
	s_joint_invitation joint_invitations[k_maximum_joint_invitations];
	s_behavior_request behavior_requests[k_slot_request_count];
	byte unknown1e8[0x4ac - 0x1e8];
	short goal_type; /* _goal_none through _goal_prop in actor_path_movement.h */
	byte unknown4ae[0x56];
	short route_status; /* k_route_none through k_route_incomplete in actor_path_movement.h */
	byte unknown506[2];
	short path_failure_count;
	byte unknown50a[2];
	byte has_valid_path;
	byte unknown50d[0x9f];
	long blocking_object_index; /* NONE when the route is clear */
	short obstacle_action; /* _obstacle_jump through _obstacle_friendly_vehicle in actor_path_maneuvers.h, or NONE */
	byte unknown5b2[2];
	short path_exclusion_mask;
	short saved_link_count;
	byte unknown5b8[0x2d0];
};

#endif
