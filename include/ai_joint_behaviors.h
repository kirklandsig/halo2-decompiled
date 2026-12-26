/* Joint behaviors, which several actors carry out together. Declares the callbacks that the definitions of
   these behaviors (slot_handler.h) share, and the calls by which they set up their joints. */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "slot_owner.h"
#include "slot_handler.h"

enum
{
	k_maximum_joint_participants = 10,
	k_maximum_joint_invitations = 4,
	k_lowest_participant_priority = 8,

	_participant_invited = 0,
	_participant_withdrawn,
	_participant_declined,
	_participant_accepted
};

/* Priority determines which invitations an actor keeps. Score determines who stays in an overfull joint. */
struct joint_participant
{
	long actor_index;
	short status;
	short priority;
	real score;
};

/* The first participant leads the joint. participant_count counts those who accepted and stayed.
   State 0 waits for answers and 1 runs the behavior. States 2 and 3 end it, with 3 indicating
   too few acceptances. */
struct joint_state
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	short participant_count;
	byte unknown7e[0xbc - 0x7e];
};

/* The initiator waits for replies until the timer runs out. */
struct s_joint_behavior_state
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long joint_index;
	short state;
	short timer;
	short participant_index;
};

CHECK_SIZE(joint_participant, 0xc);
CHECK_OFFSET(joint_participant, status, 4);
CHECK_SIZE(joint_state, 0xbc);
CHECK_OFFSET(joint_state, participants, 4);
CHECK_OFFSET(s_joint_behavior_state, joint_index, 0x10);

/* These callbacks run a joint behavior that has no children. */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);
void __stdcall joint_leave(long actor_index, s_slot *slot);
bool __stdcall joint_update(long actor_index, s_slot *slot);
void __stdcall joint_activate(long actor_index, s_slot *slot);
void __stdcall joint_deactivate(long actor_index, s_slot *slot);

/* Behaviors that choose a child use these callbacks and share joint_leave with the others. */
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot);
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument candidate_slot);

/* Individual behaviors use these calls to form a joint or respond to an invitation. */
long joint_create(long actor_index);
bool joint_decline(long actor_index, short invitation_index);
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

struct s_joint_header;

/* Takes an invitation that came as a message and puts it in a slot of the actor, if the joint lists the
   actor as a candidate. */
void __fastcall joint_on_invitation_event(long actor_index, s_joint_header const *invitation);

/* Turns a participant away and drops its invitation if it has not answered yet. */
void __fastcall joint_reject_participant(long joint_index, short participant_index);

/* Takes the actor of this behavior out of its joint. When the last participant leaves, open invitations
   are cleared and the joint is freed. */
void __fastcall joint_remove_participant(s_joint_behavior_state *behavior);

/* Counts the actors that have not answered their invitation yet. */
long __fastcall joint_count_invited_participants(joint_state const *joint);

/* Clears the deleted object from the sets of dynamic firing points it owned. */
void __fastcall dynamic_firing_points_on_object_deleted(long object_index);

/* An invitation stops counting on its expiration tick. joint_choose_invitation_slot treats it as expired
   only on the following tick. */
bool __fastcall actor_has_joint_invitation(long actor_index, short type);

#endif
