/* The behavior side of an actor (an element of g_actors, 0x888 bytes): the behaviors that it runs, its
   invitations to joint behaviors, the behaviors requested for it and the state of its movement.
   s_actor_view (slot_handler.h) shows the same actor with more of its fields. */

#ifndef SLOT_OWNER_H
#define SLOT_OWNER_H

#include "base_definitions.h"

/* Each slot holds one behavior. State 0 means running and 1 means stopped. For a group, child_index
   is the position of the selected child in its list, or NONE. The time field records the game tick
   when the behavior started. The rest belongs to the behavior. */
struct s_slot
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time;
	byte local_variables[0x34];
};

/* A behavior requested for the actor (actor_behavior_queue_request). For remaining_ticks it is offered as an
   extra child of the group whose type is group_index. insertion_mode says where among the children it goes,
   for some values relative to the child of type reference_behavior_type. */
struct s_slot_entry
{
	short type;
	short insertion_mode;
	short group_index;
	short reference_behavior_type;
	short remaining_ticks;
	short priority;
};

/* The participant_index selects the invited actor in the joint (ai_joint_behaviors.cpp). */
struct s_joint_invitation
{
	short type;
	short participant_index;
	long joint_index;
	long expiration_time;
};

struct s_slot_owner_entry
{
	byte unknown0[0x7c];
	long joint_index;
	byte unknown80[4];
	short readiness_mode;
	byte unknown86[0xa];
	s_slot slots[4];
	short current;
	byte unknown192[2];
	s_joint_invitation joint_invitations[4];
	s_slot_entry entries[3];
	byte unknown1e8[0x4ac - 0x1e8];
	short movement_goal_type;
	byte unknown4ae[0x56];
	short path_status;
	byte unknown506[2];
	short path_failure_count;
	byte unknown50a[2];
	byte has_valid_path;
	byte unknown50d[0x9f];
	long blocking_object_index;
	short obstacle_action;
	byte unknown5b2[2];
	short path_exclusion_mask;
	short saved_link_count;
	byte unknown5b8[0x2d0];
};

#endif
