/* One actor leads a joint behavior and invites others. Each keeps a place in the joint
   and a behavior slot of its own. Groups choose a child behavior for each participant.
   Deleting an object clears its name from the sets of dynamic firing points it owns. */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "slot_owner.h"
#include "slot_handler.h"

enum
{
	k_joint_invitation_priority_limit = 8,

	_participant_invited = 0,
	_participant_withdrawn, /* The actor declined or left. */
	_participant_declined, /* The joint turned the actor away. */
	_participant_accepted
};

/* An invitation identifies the behavior and joint and gives the expiration time in game ticks. */
struct s_joint_header
{
	short type;
	byte unknown02[2];
	long joint_index;
	long expiration_time;
};

// The invitation starts at target_index in s_ai_event_payload and occupies its last 12 bytes.
struct s_joint_invitation_request
{
	long message_type;
	long stalk_prop_ref_index; /* Stalking sets this while gathering candidates. */
	s_joint_header invitation;
};

/* One place in the joint. An invitation can displace another only if the old priority
   is below both 8 and the new priority. Higher scores keep guests in an overfull joint. */
struct joint_participant
{
	long actor_index; /* NONE for an empty place */
	short status;
	short priority;
	real score;
};

/* Shared record in g_joint_states. The first participant leads. State 0 waits for replies,
   1 runs the behavior, 2 ends it and 3 ends it for lack of participants.
   s_slot_target_list starts each entry four bytes before its participant. s_actor_joint_state
   reads the leader and target directly. */
struct joint_state
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	short participant_count; /* includes rejected guests who accepted but have yet to leave */
	byte unknown7e[2];
	/* At 0x80 vehicle entry shares an object index and rally shares a signal. */
	byte behavior_data[0xbc - 0x80];
};

/* The actor's behavior slot records its place in the joint and the last state it saw.
   s_formation_slot adds the actor's place in the formation after this header. */
struct s_joint_behavior_state
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long joint_index;
	short state;
	short timer; /* ticks the leader has left to wait for replies */
	short participant_index;
};

CHECK_SIZE(joint_participant, 0xc);
CHECK_OFFSET(joint_participant, status, 4);
CHECK_SIZE(joint_state, 0xbc);
CHECK_OFFSET(joint_state, participants, 4);
CHECK_OFFSET(joint_state, behavior_data, 0x80);
CHECK_OFFSET(s_actor_joint_state, leader_index, 4);
CHECK_OFFSET(s_actor_joint_state, target, 0x80);
CHECK_OFFSET(s_slot_target_entry, actor_index, 4);
CHECK_OFFSET(s_slot_target_list, participant_count, 0x7c);
CHECK_OFFSET(s_slot_target_list, is_ready_to_advance, 0x80);
CHECK_OFFSET(s_joint_behavior_state, joint_index, 0x10);

/* Join or start a behavior without children. Return false if there is no joint or the leader
   cannot gather enough candidates. Invitations last at least two ticks. */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);

/* Run the leave callback before releasing the place in the joint. */
void __stdcall joint_leave(long actor_index, s_slot *slot);

/* Advance the joint and run the update callback. False ends this actor's participation. */
bool __stdcall joint_update(long actor_index, s_slot *slot);

/* Run the optional activation or deactivation callback. Deactivation keeps the place in the joint. */
void __stdcall joint_activate(long actor_index, s_slot *slot);
void __stdcall joint_deactivate(long actor_index, s_slot *slot);

/* Join or start a group with the same success conditions. Groups share joint_leave. */
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot);

/* Return the chosen child or g_ai_joint_behavior_done when the actor must stop. */
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument candidate_slot);

/* Return a new joint led by the actor, or NONE if it has no clump or the pool is full. */
long joint_create(long actor_index);

/* Clear the invitation and withdraw the actor. Always returns true. */
bool joint_decline(long actor_index, short invitation_index);

/* Return true if the actor was added. Checking for room can displace a lower priority invitation
   even when the joint turns out to be full. */
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);

/* Transfer the invitation to the behavior slot and count the actor in. Always returns true. */
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

/* Store an invitation received as a message if the joint lists the actor and the actor has
   a free, expired or replaceable invitation slot. */
void __fastcall joint_on_invitation_event(long actor_index, s_joint_header const *invitation);

/* Turns a participant away and drops its invitation if it has not answered yet. */
void __fastcall joint_reject_participant(long joint_index, short participant_index);

/* Takes the actor of this behavior out of its joint. When the last participant leaves, open invitations
   are cleared and the joint is freed. */
void __fastcall joint_remove_participant(s_joint_behavior_state *behavior);

/* Count pending candidates in the joint, including actors with no slot for the invitation. */
long __fastcall joint_count_invited_participants(joint_state const *joint);

/* Clears the deleted object from the sets of dynamic firing points it owned. */
void __fastcall dynamic_firing_points_on_object_deleted(long object_index);

/* An invitation stops counting on its expiration tick. joint_choose_invitation_slot treats it as expired
   only on the following tick. */
bool __fastcall actor_has_joint_invitation(long actor_index, short type);

#endif
