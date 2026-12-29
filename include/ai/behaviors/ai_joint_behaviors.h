/* One actor leads a joint behavior and invites others. Each keeps a place in the joint
   and a behavior slot of its own. Groups choose a child behavior for each participant. */

#ifndef AI_JOINT_BEHAVIORS_H
#define AI_JOINT_BEHAVIORS_H

#include "base_definitions.h"
#include "actor_behavior_slots.h"
#include "slot_handler.h"

enum
{
	k_joint_invitation_priority_limit = 8,

	_participant_invited = 0,
	_participant_withdrawn, /* The actor declined or left. */
	_participant_rejected, /* The joint turned the actor away. */
	_participant_accepted
};

/* The state of a joint. Each participant's slot keeps the last one it saw. */
enum
{
	_joint_inviting = 0, /* waits for replies */
	_joint_active = 1, /* runs the behavior */
	_joint_ending = 2,
	_joint_too_few_participants = 3 /* ends because too few actors accepted */
};

/* An invitation as it travels to an actor. It names the behavior and the joint. The actor keeps it as an
   s_joint_invitation (actor_behavior_slots.h). */
struct s_joint_invitation_message
{
	short type; /* behavior type */
	byte unknown02[2];
	long joint_index;
	long expiration_time; /* in game ticks */
};

// The message as a candidate receives it in the AI's event system. The invitation starts at target_index in
// s_ai_event_payload and occupies its last 12 bytes.
struct s_joint_invitation_request
{
	long message_type;
	long stalk_prop_ref_index; /* Stalking sets this while gathering candidates. */
	s_joint_invitation_message invitation;
};

/* One place in the joint. An actor has room for four invitations. A new invitation takes the first
   free slot or the first slot past its expiration tick, whichever comes first. Priority does not
   matter in either case. If neither exists, the new invitation displaces the one with the lowest
   priority only if that priority is below both 8 and the new priority.
   Higher scores keep guests in an overfull joint. */
struct joint_participant
{
	long actor_index; /* NONE for an empty place */
	short status;
	short priority;
	real score;
};

/* The record in g_joint_states that the participants of a joint share. The first participant leads.
   s_joint_control_view starts each entry four bytes before its participant. s_actor_joint_state
   reads the leader and target directly. */
struct joint_state
{
	short salt;
	short state; /* _joint_inviting and the values after it */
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
CHECK_OFFSET(s_joint_participant_view, actor_index, 4);
CHECK_OFFSET(s_joint_control_view, participant_count, 0x7c);
CHECK_OFFSET(s_joint_control_view, is_ready_to_advance, 0x80);
CHECK_OFFSET(s_joint_behavior_state, joint_index, 0x10);

/* The functions down to joint_choose_behavior are callbacks in the behaviors' handlers. */

/* Returns true if the actor joins a joint or starts one with enough candidates.
   Serves behaviors without children. A group, which chooses a child behavior for each
   participant, uses joint_group_initiate. Returns false if there is no joint or the leader
   cannot gather enough candidates. Invitations last at least two ticks. */
bool __stdcall joint_initiate(long actor_index, s_slot *slot);

/* Takes the actor out of its joint, after the behavior's own leave callback has run. */
void __stdcall joint_leave(long actor_index, s_slot *slot);

/* Advances the joint and returns true if the actor should continue.
   Runs the update callback if participation continues and the callback exists.
   False ends this actor's participation. */
bool __stdcall joint_update(long actor_index, s_slot *slot);

/* Run the behavior's own tick or update_controls callback, if it has one. */
void __stdcall joint_tick(long actor_index, s_slot *slot);
void __stdcall joint_update_controls(long actor_index, s_slot *slot);

/* Returns true if the actor joins a joint group or starts one with enough candidates.
   A group chooses a child behavior for each participant. The conditions are those
   of joint_initiate. Groups use the same joint_leave. */
bool __stdcall joint_group_initiate(long actor_index, s_slot *slot);

/* Advances the joint and returns the group's choice for this actor.
   The group can choose a child behavior, keep the current child or end the group.
   If participation ends before the group chooses, returns g_ai_joint_behavior_done. */
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument candidate_slot);

/* Returns the index of a new joint led by the actor, or NONE if the pool is full
   or the actor has no clump, a group of nearby teammates.
   The behavior chooses where to look for guests. */
long joint_create(long actor_index);

/* Clears the invitation, withdraws the actor from the joint and always returns true. */
bool joint_decline(long actor_index, short invitation_index);

/* Returns true if the actor has room for an invitation and the joint adds it as a candidate.
   Checking the actor's room for invitations can displace one of lower priority even
   when the joint turns out to be full. */
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score);

/* Accepts the invitation for the actor and always returns true.
   Records the joint and participant indices in the actor's behavior slot
   and increases the accepted count. Sets the invitation type to NONE.
   The caller can still read the joint index until the slot is reused. */
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior);

/* Stores an invitation received as a message if the joint lists the actor and the actor has
   a free, expired or replaceable invitation slot. */
void __fastcall joint_on_invitation_event(long actor_index, s_joint_invitation_message const *invitation);

/* Turns a participant away and drops its invitation if it has not answered yet. */
void __fastcall joint_reject_participant(long joint_index, short participant_index);

/* Takes the actor of this behavior out of its joint. When the last participant leaves, open invitations
   are cleared and the joint is freed. */
void __fastcall joint_remove_participant(s_joint_behavior_state *behavior);

/* Returns the number of candidates whose answer is still open, including actors with no slot for the
   invitation. */
long __fastcall joint_count_invited_participants(joint_state const *joint);

/* Tells whether the actor holds an unexpired invitation to a behavior of this type. An invitation stops
   counting on its expiration tick. joint_choose_invitation_slot treats it as expired only on the following
   tick. */
bool __fastcall actor_has_joint_invitation(long actor_index, short type);

#endif
