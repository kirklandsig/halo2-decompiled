/* Joint behaviors, which several actors carry out together. Declares the callbacks that the definitions of
   these behaviors (slot_handler.h) share, and the calls by which they set up their joints. */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "slot_owner.h"

/* These callbacks run a joint behavior that has no children. */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);
void __stdcall joint_leave(long actor_index, s_slot *slot);
bool __stdcall joint_update(long actor_index, s_slot *slot);
void __stdcall joint_activate(long actor_index, s_slot *slot);
void __stdcall joint_deactivate(long actor_index, s_slot *slot);

/* Behaviors that choose a child use these callbacks and share joint_leave with the others. */
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot);
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument active);

/* Individual behaviors use these calls to form a joint or respond to an invitation. */
struct s_joint_behavior_state;

long joint_create(long actor_index);
bool joint_decline(long actor_index, short invitation_index);
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

#endif
