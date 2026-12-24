/* AI_JOINT_BEHAVIORS.H: the joint behavior callbacks (ai_joint_behaviors.cpp) that
   the actor slot handlers of slot_handler.h call through their tables */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "slot_owner.h"

/* kind 2x handlers: start, stop and the three updates */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);
void __stdcall joint_leave(long actor_index, s_slot *slot);
bool __stdcall joint_update(long actor_index, s_slot *slot);
void __stdcall joint_activate(long actor_index, s_slot *slot);
void __stdcall joint_deactivate(long actor_index, s_slot *slot);

/* kind 1x handlers: start (stop is joint_leave) and choose */
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot);
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument active);

/* joints and invitations, called by the handlers' callbacks */
struct s_joint_behavior_state;

long joint_create(long actor_index);
bool joint_decline(long actor_index, short invitation_index);
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

#endif
