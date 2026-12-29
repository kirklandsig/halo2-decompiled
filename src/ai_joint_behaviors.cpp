// @flags /O2 /Ob1 /arch:SSE /Gr
/* Joint behaviors let actors work together, for example to search for a target or turn a vehicle upright.
   The actor that starts one leads the joint and invites others. A higher priority invitation can
   displace an unanswered one. Start at joint_initiate, near the end. The functions before it
   manage the places in the joint and the invitations that each actor holds.
   joint_update_participation decides when the joint starts and which actors may continue.

   The leader and its guests both enter through joint_initiate, or joint_group_initiate for a group.
   The behavior's create callback accepts an invitation that the actor holds (joint_accept_invitation)
   or starts a new joint (joint_create). The first makes the actor a guest, the second the leader.

   An actor keeps each of its running behaviors in a slot (actor_behavior_slots.h). The slot type selects
   the callbacks. They read the slot as s_joint_behavior_state. After the header come is_initiator,
   which is true for the leader, the joint index and the last joint state this actor saw.
   Apart from these, an actor has four invitation slots, where invitations wait for its answer. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "actor_behavior_slots.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "record_pool.h"
#include "ai_dialogue_requests.h"

enum
{
	k_joint_leader_place = 0,
	k_first_guest_place = 1,
	k_minimum_invitation_ticks = 2
};

/* Largest finite real. Rejection requires a lower score. */
#define k_initial_lowest_score 3.4028235e38f

// A joint action updates the actor. A group chooses a child behavior for each actor.
// The definitions below give the callbacks in slot_handler.h their joint parameters and return types.
// Both layouts share the create and leave callback types and offsets.
// Only the leader gathers candidates.
// joint_choose_behavior receives the proposed behavior slot's address in candidate_slot.
// Its argument is a long on the port and a bool on the console. See t_slot_choice_argument
// in slot_handler.h. The choose_child declaration below uses bool on both builds, so the
// port converts the address to a truth value when it calls choose_child.
typedef long (__stdcall *t_joint_create)(long actor_index, s_joint_behavior_state *behavior);
typedef void (__stdcall *t_joint_proc)(long actor_index, s_joint_behavior_state *behavior, joint_state *joint);
typedef bool (__stdcall *t_joint_test)(long actor_index, s_joint_behavior_state *behavior, joint_state *joint);
typedef short (__stdcall *t_joint_gather)(long actor_index, long joint_index, s_joint_behavior_state *behavior,
	struct s_joint_invitation_request *request);
typedef short (__stdcall *t_joint_slot_proc)(long actor_index, short slot_index, bool candidate_slot, joint_state *joint);

struct s_joint_behavior_definition
{
	byte base[sizeof(s_slot_action_handler)]; /* The handler starts like that of an ordinary action. */
	t_joint_create create;
	t_joint_proc leave;
	t_joint_test update;
	t_joint_proc tick;
	t_joint_proc update_controls;
	t_joint_gather gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

struct s_joint_group_definition
{
	byte base[sizeof(s_slot_group_handler)]; /* The handler starts like that of an ordinary group. */
	t_joint_create create;
	t_joint_proc leave;
	t_joint_slot_proc choose_child;
	t_joint_gather gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

CHECK_OFFSET(s_joint_behavior_definition, create, 0x4c);
CHECK_OFFSET(s_joint_group_definition, create, 0x4c);

#define JOINT_DEFINITION(type) ((s_joint_behavior_definition *)g_actor_behavior_handler_table[(type)])
#define JOINT_GROUP_DEFINITION(type) ((s_joint_group_definition *)g_actor_behavior_handler_table[(type)])

CHECK_SIZE(s_joint_invitation_request, sizeof(s_ai_event_payload));

s_record_pool *g_joint_states;
short g_ai_joint_behavior_done = NONE;

// Both lookups use the slot number alone. Callers supply a live index.
#define JOINT_STATE(index) ((joint_state *)(g_joint_states->data + ((index) & k_record_pool_index_mask) * sizeof(joint_state)))
#define ACTOR_ENTRY(index) \
	((s_behavior_actor_view *)(g_actors->data + ((index) & k_record_pool_index_mask) * sizeof(s_behavior_actor_view)))

// Returns the index of a new joint with the actor as its leader and first participant.
// Returns NONE when the pool is full or the actor has no clump, a group of nearby teammates.
// The behavior chooses where to look for guests.
// @retail 0x26e940
long joint_create(long actor_index)
{
	long joint_index = NONE;

	if (ACTOR_ENTRY(actor_index)->clump_index != NONE)
	{
		joint_index = record_pool_allocate(g_joint_states);
		if (joint_index != NONE)
		{
			joint_state *joint = JOINT_STATE(joint_index);

			// The pool cleared the state to _joint_inviting. A guest's place counts as invited
			// only once joint_add_candidate gives it an actor.
			for (short i = k_first_guest_place; i < k_maximum_joint_participants; i++)
			{
				joint->participants[i].actor_index = NONE;
				joint->participants[i].status = _participant_invited;
			}
			joint->participants[k_joint_leader_place].actor_index = actor_index;
			joint->participants[k_joint_leader_place].status = _participant_accepted;
			joint->participant_count = 1;
		}
	}
	return joint_index;
}

// Returns the slot in which the actor holds an invitation to the joint, even an expired one, or NONE.
// @retail 0x26e9c0
short joint_find_invitation(long actor_index, long joint_index)
{
	short result = NONE;
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);

	for (short i = 0; i < k_maximum_joint_invitations; i++)
	{
		if (actor->joint_invitations[i].type != NONE && actor->joint_invitations[i].joint_index == joint_index)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Declines the actor's invitation and always returns true.
// Clears the invitation and marks the actor's place in the joint withdrawn.
// The joint uses _participant_rejected when it turns an actor away.
// Neither action changes the count of accepted participants.
// @retail 0x26ed40
bool joint_decline(long actor_index, short invitation_index)
{
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);
	s_joint_invitation *invitation = &actor->joint_invitations[invitation_index];
	joint_state *joint = JOINT_STATE(invitation->joint_index);

	joint->participants[invitation->participant_index].actor_index = NONE;
	joint->participants[invitation->participant_index].status = _participant_withdrawn;
	actor->joint_invitations[invitation_index].type = NONE;
	return true;
}

// Makes room for a new invitation and returns its slot in the actor's list, or NONE if there is no room.
// Takes the first free slot or declines the first invitation past its expiration tick, whichever comes
// first. Otherwise it declines the one with the lowest priority, if that is below both 8 and the new priority.
// @retail 0x26ea10
short joint_choose_invitation_slot(long actor_index, short priority)
{
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);
	short result = NONE;
	short lowest_priority = k_joint_invitation_priority_limit;
	short lowest_invitation = NONE;

	for (short i = 0; i < k_maximum_joint_invitations; i++)
	{
		s_joint_invitation *invitation = &actor->joint_invitations[i];

		if (invitation->type == NONE)
		{
			result = i;
			break;
		}
		if (invitation->expiration_time < g_game_time_globals->game_time)
		{
			joint_decline(actor_index, i);
			result = i;
			break;
		}

		joint_state *joint = JOINT_STATE(invitation->joint_index);

		if (joint->participants[invitation->participant_index].priority < lowest_priority)
		{
			lowest_priority = joint->participants[invitation->participant_index].priority;
			lowest_invitation = i;
		}
	}

	if (result == NONE && lowest_priority < priority && lowest_invitation != NONE)
	{
		joint_decline(actor_index, lowest_invitation);
		result = lowest_invitation;
	}
	return result;
}

// Returns true if the actor has room for an invitation and the joint adds it as a candidate.
// Checking the actor's slots can displace an existing invitation even if the joint
// turns out to be full. No slot is reserved, so delivery checks again.
// @retail 0x26eae0
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score)
{
	bool result = false;

	if (joint_choose_invitation_slot(actor_index, priority) != NONE)
	{
		joint_state *joint = JOINT_STATE(joint_index);
		short i = 0;

		// The place is read before the bounds check to match the original's code.
		while (joint->participants[i].actor_index != NONE && i < k_maximum_joint_participants)
			i++;
		if (i < k_maximum_joint_participants)
		{
			joint->participants[i].actor_index = actor_index;
			joint->participants[i].score = score;
			joint->participants[i].priority = priority;
			result = true;
		}
	}
	return result;
}

// Stores an invitation that reaches the actor as an AI message (ai_event_dispatch.cpp).
// Does so only if the joint lists the actor and a slot is available.
// joint_send_invitations stores invitations directly, without a message.
// @retail 0x26eb70
void joint_on_invitation_event(long actor_index, s_joint_invitation_message const *invitation)
{
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);
	joint_state *joint = JOINT_STATE(invitation->joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		if (joint->participants[i].actor_index == actor_index)
		{
			short invitation_index = joint_choose_invitation_slot(actor_index, joint->participants[i].priority);

			if (invitation_index != NONE)
			{
				actor->joint_invitations[invitation_index].joint_index = invitation->joint_index;
				actor->joint_invitations[invitation_index].type = invitation->type;
				actor->joint_invitations[invitation_index].expiration_time = invitation->expiration_time;
				actor->joint_invitations[invitation_index].participant_index = i;
				return;
			}
		}
	}
}

// Offers each listed actor except the leader an invitation. Actors without a suitable slot are skipped.
// @retail 0x26ec20
void joint_send_invitations(s_joint_invitation_message const *invitation, long leader_index)
{
	joint_state *joint = JOINT_STATE(invitation->joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		long actor_index = joint->participants[i].actor_index;

		if (actor_index != NONE && actor_index != leader_index)
		{
			s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);
			short invitation_index = joint_choose_invitation_slot(actor_index, joint->participants[i].priority);

			if (invitation_index != NONE)
			{
				actor->joint_invitations[invitation_index].joint_index = invitation->joint_index;
				actor->joint_invitations[invitation_index].type = invitation->type;
				actor->joint_invitations[invitation_index].expiration_time = invitation->expiration_time;
				actor->joint_invitations[invitation_index].participant_index = i;
			}
		}
	}
}

// Adds the actor to the count of accepted participants and always returns true.
// Records the joint and the actor's place in its behavior slot.
// Sets the invitation type to NONE. The caller can still read the joint index
// until the invitation slot is reused.
// @retail 0x26ecc0
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior)
{
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);
	s_joint_invitation *invitation = &actor->joint_invitations[invitation_index];
	joint_state *joint = JOINT_STATE(invitation->joint_index);
	short participant_index = invitation->participant_index;

	joint->participants[participant_index].status = _participant_accepted;
	behavior->participant_index = participant_index;
	behavior->is_initiator = false;
	behavior->joint_index = invitation->joint_index;
	joint->participant_count++;
	actor->joint_invitations[invitation_index].type = NONE;
	return true;
}

// Marks the participant as rejected. Only if its status is still _participant_invited
// does the actor decline the first invitation it holds for this joint, even an expired one.
// An accepted participant still counts until it leaves.
// @retail 0x26edb0
void joint_reject_participant(long joint_index, short participant_index)
{
	joint_participant *participant = &JOINT_STATE(joint_index)->participants[participant_index];

	if (participant->status == _participant_invited)
	{
		s_behavior_actor_view *actor = ACTOR_ENTRY(participant->actor_index);

		for (short i = 0; i < k_maximum_joint_invitations; i++)
		{
			s_joint_invitation *invitation = &actor->joint_invitations[i];

			if (invitation->type != NONE && invitation->joint_index == joint_index)
			{
				joint_decline(participant->actor_index, i);
				break;
			}
		}
	}
	participant->status = _participant_rejected;
}

// Removes the actor from its joint. The last counted participant frees the joint
// even if some invitees or their invitations can no longer be found.
// @retail 0x26ee40
void joint_remove_participant(s_joint_behavior_state *behavior)
{
	joint_state *joint = JOINT_STATE(behavior->joint_index);

	joint->participants[behavior->participant_index].actor_index = NONE;
	joint->participants[behavior->participant_index].status = _participant_withdrawn;
	if (--joint->participant_count == 0)
	{
		for (short i = 0; i < k_maximum_joint_participants; i++)
		{
			joint_participant *participant = &joint->participants[i];

			if (participant->actor_index != NONE && participant->status == _participant_invited)
			{
				// The actor's pool slot may have been reused. Cleanup checks that the invitee
				// still exists before clearing its first invitation to this joint.
				s_behavior_actor_view *actor = (s_behavior_actor_view *)datum_get_inlined(g_actors, participant->actor_index);

				if (actor)
				{
					short invitation_index = joint_find_invitation(participant->actor_index, behavior->joint_index);

					if (invitation_index != NONE)
					{
						actor->joint_invitations[invitation_index].type = NONE;
						actor->joint_invitations[invitation_index].joint_index = NONE;
						actor->joint_invitations[invitation_index].participant_index = NONE;
					}
				}
			}
		}
		record_pool_release(g_joint_states, behavior->joint_index);
	}
}

// Counts actors still marked invited, even with an expired or missing invitation.
// @retail 0x26ef40
long joint_count_invited_participants(joint_state const *joint)
{
	long count = 0;

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		if (joint->participants[i].actor_index != NONE && joint->participants[i].status == _participant_invited)
			count++;
	}
	return count;
}

// Tries to cancel invitations and rejects excess accepted guests, lowest scores first.
// The leader is exempt. Rejected guests still count toward participant_count until they leave.
// @retail 0x26ef70
void joint_limit_participants(long joint_index, short maximum_participants)
{
	joint_state *joint = JOINT_STATE(joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		joint_participant *participant = &joint->participants[i];

		if (participant->actor_index != NONE && participant->status == _participant_invited)
		{
			s_behavior_actor_view *actor = ACTOR_ENTRY(participant->actor_index);

			for (short j = 0; j < k_maximum_joint_invitations; j++)
			{
				// A cleared invitation can still match by its old joint index, as in the original.
				if (actor->joint_invitations[j].joint_index == joint_index)
				{
					joint_decline(participant->actor_index, j);
					break;
				}
			}
		}
	}

	// Only this local count falls with each rejection. A tie for lowest score rejects the earlier guest.
	short count = joint->participant_count;
	if (count > maximum_participants)
	{
		do
		{
			real lowest_score = k_initial_lowest_score;
			short lowest_participant = NONE;

			for (short j = k_first_guest_place; j < k_maximum_joint_participants; j++)
			{
				if (joint->participants[j].actor_index != NONE && joint->participants[j].status == _participant_accepted &&
					lowest_score > joint->participants[j].score)
				{
					lowest_score = joint->participants[j].score;
					lowest_participant = j;
				}
			}
			if (lowest_participant == NONE)
				break;
			joint_reject_participant(joint_index, lowest_participant);
		}
		while (--count > maximum_participants);
	}
}

// Advances the joint and returns true if this actor should continue. The leader waits until
// the timer runs out or nobody is still marked invited. The joint starts if enough actors
// have accepted, including the leader. Otherwise it ends. Guests check for rejection while waiting.
// @retail 0x26e3d0
bool joint_update_participation(long joint_index, short minimum_participants, short maximum_participants,
	s_joint_behavior_state *behavior)
{
	joint_state *joint = JOINT_STATE(joint_index);
	bool result = true;

	switch (joint->state)
	{
	case _joint_inviting:
		if (behavior->is_initiator)
		{
			short invited = (short)joint_count_invited_participants(joint);

			if (--behavior->timer <= 0 || invited == 0)
			{
				if (joint->participant_count >= minimum_participants)
				{
					// If accepted and invited actors together reach the maximum, the leader
					// tries to cancel invitations and trims excess guests. Below the maximum
					// the joint can start with replies pending.
					if (joint->participant_count + invited >= maximum_participants)
						joint_limit_participants(joint_index, maximum_participants);
					joint->state = _joint_active;
				}
				else
				{
					joint->state = _joint_too_few_participants;
					result = false;
				}
			}
		}
		else if (joint->participants[behavior->participant_index].status == _participant_rejected)
		{
			result = false;
		}
		// The rejection test repeats on fallthrough to match the original's code.
	case _joint_active:
		// A waiting guest checks for rejection on the transition to active.
		// A guest who joined an active joint already saved _joint_active at entry.
		if (behavior->state == _joint_inviting && !behavior->is_initiator &&
			joint->participants[behavior->participant_index].status == _participant_rejected)
			result = false;
		break;
	case _joint_ending:
	case _joint_too_few_participants:
		result = false;
		break;
	}

	behavior->state = joint->state;
	return result;
}

// Removes the actor from the joint after running any leave callback.
// @retail 0x26e600
void __stdcall joint_leave(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	joint_state *joint = JOINT_STATE(behavior->joint_index);

	if (joint)
	{
		s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->header.type);
		if (definition->leave)
			definition->leave(actor_index, behavior, joint);
		joint_remove_participant(behavior);
	}
}

// Advances the joint and returns true if the actor should continue.
// Returns false if participation ends. Otherwise the update callback decides,
// with true as the default when there is no callback.
// @retail 0x26e650
bool __stdcall joint_update(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	long joint_index = behavior->joint_index;
	joint_state *joint = JOINT_STATE(joint_index);
	s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->header.type);
	bool result = false;

	if (joint_update_participation(joint_index, definition->minimum_participants, definition->maximum_participants, behavior))
	{
		if (definition->update)
			result = definition->update(actor_index, behavior, joint);
		else
			result = true;
	}
	return result;
}

// Runs the behavior's tick callback, if it has one.
// @retail 0x26e6d0
void __stdcall joint_tick(long actor_index, s_slot *slot)
{
	s_joint_behavior_definition *definition = JOINT_DEFINITION(slot->type);
	if (definition->tick)
		definition->tick(actor_index, (s_joint_behavior_state *)slot,
			JOINT_STATE(((s_joint_behavior_state *)slot)->joint_index));
}

// Lets the behavior set the actor's controls, if it has a callback for that.
// @retail 0x26e710
void __stdcall joint_update_controls(long actor_index, s_slot *slot)
{
	s_joint_behavior_definition *definition = JOINT_DEFINITION(slot->type);
	if (definition->update_controls)
		definition->update_controls(actor_index, (s_joint_behavior_state *)slot,
			JOINT_STATE(((s_joint_behavior_state *)slot)->joint_index));
}

// Converts seconds to game ticks, rounded to a whole number.
PRIVATE inline long joint_invitation_ticks(real seconds)
{
	real fractional_ticks = g_game_time_globals->ticks_per_second * seconds;
	long ticks;

	__asm
	{
		fld fractional_ticks
		fistp ticks
	}
	return ticks;
}

// Returns true if the actor joins a joint or starts one with enough candidates.
// The create callback decides which. It returns the joint index, or NONE on failure, and must
// leave is_initiator and joint_index set in the slot. joint_accept_invitation sets both for a guest.
// After joint_create the callback sets them itself.
// The leader gathers candidates and invites them for the time set in the definition,
// at least 2 ticks. Without enough candidates the leader leaves and returns false.
// @retail 0x26e4b0
bool __stdcall joint_initiate(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	bool result = true;
	s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->header.type);
	long joint_index = NONE;

	if (definition->create)
		joint_index = definition->create(actor_index, behavior);
	if (joint_index == NONE)
	{
		result = false;
	}
	else
	{
		if (behavior->is_initiator)
		{
			s_joint_invitation_request request = { _ai_message_joint_invitation, NONE };
			long ticks;

			// Keep the repeated x87 conversion for the original compiler.
			ticks = joint_invitation_ticks(definition->invitation_seconds) > k_minimum_invitation_ticks ?
				joint_invitation_ticks(definition->invitation_seconds) : k_minimum_invitation_ticks;
			request.invitation.joint_index = joint_index;
			request.invitation.type = behavior->header.type;
			request.invitation.expiration_time = g_game_time_globals->game_time + ticks;

			// The leader already fills one place.
			result = definition->gather(actor_index, joint_index, behavior, &request) + 1 >= definition->minimum_participants;
			if (result)
			{
				behavior->timer = (short)ticks;
				joint_send_invitations(&request.invitation, actor_index);
			}
			else
			{
				joint_leave(actor_index, slot);
			}
		}

		if (result)
			behavior->state = JOINT_STATE(joint_index)->state;
	}
	return result;
}

// Returns true if the actor joins a joint group or starts one with enough candidates.
// A group chooses a child behavior. It follows the invitation rules of joint_initiate
// but reads its callbacks and limits from s_joint_group_definition.
// @retail 0x26e750
bool __stdcall joint_group_initiate(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	bool result = true;
	s_joint_group_definition *definition = JOINT_GROUP_DEFINITION(behavior->header.type);
	long joint_index = NONE;

	if (definition->create)
		joint_index = definition->create(actor_index, behavior);
	if (joint_index == NONE)
	{
		result = false;
	}
	else
	{
		if (behavior->is_initiator)
		{
			s_joint_invitation_request request = { _ai_message_joint_invitation, NONE };
			long ticks;

			// Keep the repeated x87 conversion for the original compiler.
			ticks = joint_invitation_ticks(definition->invitation_seconds) > k_minimum_invitation_ticks ?
				joint_invitation_ticks(definition->invitation_seconds) : k_minimum_invitation_ticks;
			request.invitation.joint_index = joint_index;
			request.invitation.type = behavior->header.type;
			request.invitation.expiration_time = g_game_time_globals->game_time + ticks;

			// The leader already fills one place.
			result = definition->gather(actor_index, joint_index, behavior, &request) + 1 >= definition->minimum_participants;
			if (result)
			{
				behavior->timer = (short)ticks;
				joint_send_invitations(&request.invitation, actor_index);
			}
			else
			{
				joint_leave(actor_index, slot);
			}
		}

		if (result)
			behavior->state = JOINT_STATE(joint_index)->state;
	}
	return result;
}

// Advances the joint and returns the group's choice for this actor.
// The group can choose a child behavior, keep the current child or end the group.
// If participation ends before the group chooses, returns g_ai_joint_behavior_done.
// @retail 0x26e8a0
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument candidate_slot)
{
	s_slot *slot = &ACTOR_ENTRY(actor_index)->slots[slot_index];
	s_joint_group_definition *definition = JOINT_GROUP_DEFINITION(slot->type);
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;

	if (joint_update_participation(behavior->joint_index, definition->minimum_participants,
		definition->maximum_participants, behavior))
		return definition->choose_child(actor_index, slot_index, candidate_slot, JOINT_STATE(behavior->joint_index));
	return g_ai_joint_behavior_done;
}

// Returns true if the actor holds an invitation to this behavior type before its expiration tick.
// joint_choose_invitation_slot treats it as expired only on the following tick.
// Pass a type other than NONE. Cleared slots can retain future expiration times.
// @retail 0x26f060
bool actor_has_joint_invitation(long actor_index, short type)
{
	bool result = false;
	s_behavior_actor_view *actor = ACTOR_ENTRY(actor_index);

	for (short i = 0; i < k_maximum_joint_invitations; i++)
	{
		if (actor->joint_invitations[i].type == type &&
			actor->joint_invitations[i].expiration_time > g_game_time_globals->game_time)
		{
			result = true;
			break;
		}
	}
	return result;
}
