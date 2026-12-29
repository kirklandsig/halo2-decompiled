/* Three to ten actors gather around a leader and advance together in a line or wedge. */

#ifndef ACTOR_BEHAVIOR_FORMATION_H
#define ACTOR_BEHAVIOR_FORMATION_H

#include "slot_handler.h"

union vector2f;
struct s_slot_joint_action_handler;

/* Each actor keeps this formation state in its behavior slot. joint_index selects the shared formation
   (the joint). The participant index identifies the actor. Its position_index can change when another
   actor claims its place.
   Only the initiator uses the fields from mode on. A script supplies the shape (0 for a line, 5 for a wedge)
   and two script point references for the route. invite_ai_index selects the group to draw candidates from,
   or NONE for the initiator's squad. Without a script, the initiator uses its squad and starts a wedge
   without a start point. */
struct s_formation_slot
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long joint_index;
	short last_joint_state; /* Last shared state this actor saw. */
	short reply_ticks_left; /* How long the leader can still wait for replies. */
	short participant_index;
	byte unknown1a[2];
	short position_index;
	short mode;
	long invite_ai_index;
	bool is_scripted;
	byte unknown25[3];
	long start_point_index;
	long end_point_index;
	byte unknown30[0x40 - 0x30];
};

CHECK_SIZE(s_formation_slot, sizeof(s_slot));
CHECK_OFFSET(s_formation_slot, participant_index, 0x18);
CHECK_OFFSET(s_formation_slot, position_index, 0x1c);
CHECK_OFFSET(s_formation_slot, start_point_index, 0x28);

/* Default heading when the route or the forward vector has no horizontal component. */
extern vector2f *g_real_math_unit_i2d;
extern s_slot_joint_action_handler g_actor_behavior_formation;

#endif
