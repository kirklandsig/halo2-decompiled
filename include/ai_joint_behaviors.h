/* Joint behaviors, which several actors carry out together. Declares the callbacks that the definitions of
   these behaviors (slot_handler.h) share, and the calls by which they set up their joints. */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "slot_owner.h"

/* callbacks for a behavior without child behaviors: start, stop, update and the change of being active */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);
void __stdcall joint_leave(long actor_index, s_slot *slot);
bool __stdcall joint_update(long actor_index, s_slot *slot);
void __stdcall joint_activate(long actor_index, s_slot *slot);
void __stdcall joint_deactivate(long actor_index, s_slot *slot);

/* callbacks for a behavior that chooses a child behavior: start and choose; joint_leave stops it as well */
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot);
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument active);

/* joints and invitations, for the callbacks of the single behaviors */
struct s_joint_behavior_state;

long joint_create(long actor_index);
bool joint_decline(long actor_index, short invitation_index);
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

#endif
