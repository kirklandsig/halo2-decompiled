/* SLOT_OWNER.H: the elements (0x888 bytes) of the actor slot-owner data array
   g_actors, as seen by actor_behavior.cpp (the slots and their entries),
   actor_path_planning.cpp (the owner state) and ai_joint_behaviors.cpp (the joint
   invitations). Only the fields they touch are
   named. */

#ifndef SLOT_OWNER_H
#define SLOT_OWNER_H

#include "base_definitions.h"

struct s_slot
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time;
	byte local_variables[0x34];
};

struct s_slot_entry
{
	short type;
	short insertion_mode;
	short group_index;
	short reference_behavior_type;
	short remaining_ticks;
	short priority;
};

/* an invitation to join a joint behavior (ai_joint_behaviors.cpp) */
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
