// @flags /O2 /Ob1 /arch:SSE /Gr
/* Joint behaviors, which several actors carry out together. The actor that starts one leads the joint and
   invites others. An invited actor keeps the invitation in one of its four slots until it accepts or declines
   it or the invitation expires. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_owner.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "record_pool.h"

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

/* A joint (an element of g_joint_states). The first participant is the leader; participant_count counts those
   who have accepted and not left. The states are 0 waiting for answers, 1 under way, 2 and 3 over (3: too few
   accepted). */
struct joint_state
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	short participant_count;
	byte unknown7e[0xbc - 0x7e];
};

/* An invitation identifies the behavior and joint and gives the expiration time in game ticks. */
struct s_joint_header
{
	short type;
	byte unknown02[2];
	long joint_index;
	long expiration_time;
};

/* An actor's slot (s_slot) while it runs a joint behavior. waiting is set for the actor that sends the
   invitations, and timer counts down the ticks that it still waits for answers. */
struct s_joint_behavior_state
{
	short type;
	byte unknown02[2];
	long joint_index;
	long expiration_time;
	bool waiting;
	byte unknown0d[3];
	long state_joint_index;
	short state;
	short timer;
	short participant_index;
};

/* The callbacks in the definitions of joint behaviors (g_actor_behavior_handler_table). create joins or
   creates a joint and returns its index; gather adds candidates and returns how many. The two layouts
   differ after the create callback. The second is for behaviors that choose a child behavior. */
typedef long (__stdcall *t_joint_create)(long actor_index, s_joint_behavior_state *behavior);
typedef void (__stdcall *t_joint_proc)(long actor_index, s_joint_behavior_state *behavior, joint_state *joint);
typedef bool (__stdcall *t_joint_test)(long actor_index, s_joint_behavior_state *behavior, joint_state *joint);
typedef short (__stdcall *t_joint_gather)(long actor_index, long joint_index, s_joint_behavior_state *behavior, struct s_joint_invitation_request *request);
typedef short (__stdcall *t_joint_slot_proc)(long actor_index, short slot_index, bool active, joint_state *joint);

struct s_joint_behavior_definition
{
	byte unknown00[0x4c];
	t_joint_create create;
	t_joint_proc leave;
	t_joint_test update;
	t_joint_proc activate;
	t_joint_proc deactivate;
	t_joint_gather gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

struct s_joint_behavior_definition_b
{
	byte unknown00[0x4c];
	t_joint_create create;
	byte unknown50[4];
	t_joint_slot_proc update;
	t_joint_gather gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

#define JOINT_DEFINITION(type) ((s_joint_behavior_definition *)g_actor_behavior_handler_table[(type)])
#define JOINT_DEFINITION_B(type) ((s_joint_behavior_definition_b *)g_actor_behavior_handler_table[(type)])

/* Message type 5 carries the invitation in the last three words of s_ai_event_payload. */
struct s_joint_invitation_request
{
	long unknown00;
	long unknown04;
	s_joint_header invitation;
};

/* A set of dynamic firing points, as joint_clear_references reads it. joint_index is really the index of the
   object that the points belong to. */
struct s_joint_reference
{
	short salt;
	byte unknown02[2];
	long joint_index;
};

s_record_pool *g_joint_states;
s_record_pool *g_ai_dynamic_firing_points;
short g_ai_joint_behavior_done = NONE;

#define JOINT_STATE(index) ((joint_state *)(g_joint_states->data + ((index) & 0xffff) * sizeof(joint_state)))
#define ACTOR_ENTRY(index) ((s_slot_owner_entry *)(g_actors->data + ((index) & 0xffff) * sizeof(s_slot_owner_entry)))

// Creates a joint with the actor as its leader and first participant. Returns NONE for an actor without a
// clump or when the pool is full. In s_slot_owner_entry, joint_index holds the actor's clump index.
// @retail 0x26e940
long joint_create(long actor_index)
{
	long joint_index = NONE;

	if (ACTOR_ENTRY(actor_index)->joint_index != NONE)
	{
		joint_index = record_pool_allocate(g_joint_states);
		if (joint_index != NONE)
		{
			joint_state *joint = JOINT_STATE(joint_index);

			for (short i = 1; i < k_maximum_joint_participants; i++)
			{
				joint->participants[i].actor_index = NONE;
				joint->participants[i].status = _participant_invited;
			}
			joint->participants[0].actor_index = actor_index;
			joint->participants[0].status = _participant_accepted;
			joint->participant_count = 1;
		}
	}
	return joint_index;
}

// Returns the slot in which the actor holds an invitation to the joint, or NONE.
// @retail 0x26e9c0
short joint_find_invitation(long actor_index, long joint_index)
{
	short result = NONE;
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);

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

// Drops an invitation of the actor and takes the actor out of that joint. Always returns true.
// @retail 0x26ed40
bool joint_decline(long actor_index, short invitation_index)
{
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);
	s_joint_invitation *invitation = &actor->joint_invitations[invitation_index];
	joint_state *joint = JOINT_STATE(invitation->joint_index);

	joint->participants[invitation->participant_index].actor_index = NONE;
	joint->participants[invitation->participant_index].status = _participant_withdrawn;
	actor->joint_invitations[invitation_index].type = NONE;
	return true;
}

// Takes the first free slot or declines the first invitation past its expiration tick, whichever comes
// first. Otherwise it replaces the lowest priority only if it is below both 8 and the new priority.
// Returns NONE if no slot qualifies.
// @retail 0x26ea10
short joint_choose_invitation_slot(long actor_index, short priority)
{
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);
	short result = NONE;
	short lowest_priority = k_lowest_participant_priority;
	short lowest_index = NONE;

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
			lowest_index = i;
		}
	}

	if (result == NONE && lowest_priority < priority && lowest_index != NONE)
	{
		joint_decline(actor_index, lowest_index);
		result = lowest_index;
	}
	return result;
}

// Lists a candidate for a later invitation. Checking the actor's slots can displace an existing
// invitation even if the joint turns out to be full.
// @retail 0x26eae0
bool joint_add_candidate(long joint_index, long actor_index, short priority, real score)
{
	bool result = false;

	if (joint_choose_invitation_slot(actor_index, priority) != NONE)
	{
		joint_state *joint = JOINT_STATE(joint_index);
		short i = 0;

		// The slot is read before the bounds check to match the original's code.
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

// Takes an invitation that came as a message and puts it in a slot of the actor, if the joint lists the
// actor as a candidate.
// @retail 0x26eb70
void joint_on_invitation_event(long actor_index, s_joint_header const *behavior)
{
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);
	joint_state *joint = JOINT_STATE(behavior->joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		if (joint->participants[i].actor_index == actor_index)
		{
			short invitation_index = joint_choose_invitation_slot(actor_index, joint->participants[i].priority);

			if (invitation_index != NONE)
			{
				actor->joint_invitations[invitation_index].joint_index = behavior->joint_index;
				actor->joint_invitations[invitation_index].type = behavior->type;
				actor->joint_invitations[invitation_index].expiration_time = behavior->expiration_time;
				actor->joint_invitations[invitation_index].participant_index = i;
				return;
			}
		}
	}
}

// Offers each listed actor except the leader an invitation. Actors without a suitable slot are skipped.
// @retail 0x26ec20
void joint_send_invitations(s_joint_header const *behavior, long leader_index)
{
	joint_state *joint = JOINT_STATE(behavior->joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		long actor_index = joint->participants[i].actor_index;

		if (actor_index != NONE && actor_index != leader_index)
		{
			s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);
			short invitation_index = joint_choose_invitation_slot(actor_index, joint->participants[i].priority);

			if (invitation_index != NONE)
			{
				actor->joint_invitations[invitation_index].joint_index = behavior->joint_index;
				actor->joint_invitations[invitation_index].type = behavior->type;
				actor->joint_invitations[invitation_index].expiration_time = behavior->expiration_time;
				actor->joint_invitations[invitation_index].participant_index = i;
			}
		}
	}
}

// Has the actor accept an invitation: it becomes a participant of the joint. Always returns true.
// @retail 0x26ecc0
bool joint_accept_invitation(long actor_index, short invitation_index, s_joint_behavior_state *behavior)
{
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);
	s_joint_invitation *invitation = &actor->joint_invitations[invitation_index];
	joint_state *joint = JOINT_STATE(invitation->joint_index);
	short participant_index = invitation->participant_index;

	joint->participants[participant_index].status = _participant_accepted;
	behavior->participant_index = participant_index;
	behavior->waiting = false;
	behavior->state_joint_index = invitation->joint_index;
	joint->participant_count++;
	actor->joint_invitations[invitation_index].type = NONE;
	return true;
}

// Turns a participant away and drops its invitation if it has not answered yet.
// @retail 0x26edb0
void joint_reject_participant(long joint_index, short participant_index)
{
	joint_participant *participant = &JOINT_STATE(joint_index)->participants[participant_index];

	if (participant->status == _participant_invited)
	{
		s_slot_owner_entry *actor = ACTOR_ENTRY(participant->actor_index);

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
	participant->status = _participant_declined;
}

// Takes the actor of this behavior out of its joint. When the last participant leaves, open invitations are
// cleared and the joint is freed.
// @retail 0x26ee40
void joint_remove_participant(s_joint_behavior_state *behavior)
{
	joint_state *joint = JOINT_STATE(behavior->state_joint_index);

	joint->participants[behavior->participant_index].actor_index = NONE;
	joint->participants[behavior->participant_index].status = _participant_withdrawn;
	if (--joint->participant_count == 0)
	{
		for (short i = 0; i < k_maximum_joint_participants; i++)
		{
			joint_participant *participant = &joint->participants[i];

			if (participant->actor_index != NONE && participant->status == _participant_invited)
			{
				s_slot_owner_entry *actor = (s_slot_owner_entry *)datum_get_inlined(g_actors, participant->actor_index);

				if (actor)
				{
					short invitation_index = joint_find_invitation(participant->actor_index, behavior->state_joint_index);

					if (invitation_index != NONE)
					{
						actor->joint_invitations[invitation_index].type = NONE;
						actor->joint_invitations[invitation_index].joint_index = NONE;
						actor->joint_invitations[invitation_index].participant_index = NONE;
					}
				}
			}
		}
		record_pool_release(g_joint_states, behavior->state_joint_index);
	}
}

// Counts the actors that have not answered their invitation yet.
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

// Clears an object from the sets of dynamic firing points that belong to it. Despite the names here,
// joint_index is the index of an object that is being deleted.
// @retail 0x26e370
void joint_clear_references(long joint_index)
{
	s_record_pool_iterator iterator;
	s_joint_reference *reference;

	iterator.data = g_ai_dynamic_firing_points;
	iterator.index = NONE;
	while ((reference = (s_joint_reference *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (reference->joint_index == joint_index)
			reference->joint_index = NONE;
	}
}

// Cancels outstanding invitations and rejects the lowest scoring accepted participants above the limit.
// The leader is exempt. Rejected participants still count toward participant_count until they leave.
// @retail 0x26ef70
void joint_limit_participants(long joint_index, short maximum_participants)
{
	joint_state *joint = JOINT_STATE(joint_index);

	for (short i = 0; i < k_maximum_joint_participants; i++)
	{
		joint_participant *participant = &joint->participants[i];

		if (participant->actor_index != NONE && participant->status == _participant_invited)
		{
			s_slot_owner_entry *actor = ACTOR_ENTRY(participant->actor_index);

			for (short j = 0; j < k_maximum_joint_invitations; j++)
			{
				if (actor->joint_invitations[j].joint_index == joint_index)
				{
					joint_decline(participant->actor_index, j);
					break;
				}
			}
		}
	}

	short count = joint->participant_count;
	if (count > maximum_participants)
	{
		do
		{
			real lowest_score = 3.4028235e38f;
			short lowest_index = NONE;

			for (short j = 1; j < k_maximum_joint_participants; j++)
			{
				if (joint->participants[j].actor_index != NONE && joint->participants[j].status == _participant_accepted &&
					lowest_score > joint->participants[j].score)
				{
					lowest_score = joint->participants[j].score;
					lowest_index = j;
				}
			}
			if (lowest_index == NONE)
				break;
			joint_reject_participant(joint_index, lowest_index);
		}
		while (--count > maximum_participants);
	}
}

// Moves the joint on and tells whether this actor goes on with it. While the leader waits, the joint starts
// once all have answered or the time is up; with too few participants it ends instead. Others stop when
// they have been turned away.
// @retail 0x26e3d0
bool joint_update_participation(long joint_index, short minimum_participants, short maximum_participants, s_joint_behavior_state *behavior)
{
	joint_state *joint = JOINT_STATE(joint_index);
	bool result = true;

	switch (joint->state)
	{
	case 0:
		if (behavior->waiting)
		{
			short invited = (short)joint_count_invited_participants(joint);

			if (--behavior->timer <= 0 || invited == 0)
			{
				if (joint->participant_count >= minimum_participants)
				{
					if (joint->participant_count + invited >= maximum_participants)
						joint_limit_participants(joint_index, maximum_participants);
					joint->state = 1;
				}
				else
				{
					joint->state = 3;
					result = false;
				}
			}
		}
		else if (joint->participants[behavior->participant_index].status == _participant_declined)
		{
			result = false;
		}
		// The rejection test repeats on fallthrough to match the original's code.
	case 1:
		if (behavior->state == 0 && !behavior->waiting &&
			joint->participants[behavior->participant_index].status == _participant_declined)
			result = false;
		break;
	case 2:
	case 3:
		result = false;
		break;
	}

	behavior->state = joint->state;
	return result;
}

// Stops a joint behavior: lets the behavior clean up, then takes the actor out of the joint.
// @retail 0x26e600
void __stdcall joint_leave(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	joint_state *joint = JOINT_STATE(behavior->state_joint_index);

	if (joint)
	{
		s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->type);
		if (definition->leave)
			definition->leave(actor_index, behavior, joint);
		joint_remove_participant(behavior);
	}
}

// Updates a joint behavior. Returns false when the actor should stop.
// @retail 0x26e650
bool __stdcall joint_update(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	long joint_index = behavior->state_joint_index;
	joint_state *joint = JOINT_STATE(joint_index);
	s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->type);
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

// @retail 0x26e6d0
void __stdcall joint_activate(long actor_index, s_slot *slot)
{
	s_joint_behavior_definition *definition = JOINT_DEFINITION(((s_joint_behavior_state *)slot)->type);
	if (definition->activate)
		definition->activate(actor_index, (s_joint_behavior_state *)slot,
			JOINT_STATE(((s_joint_behavior_state *)slot)->state_joint_index));
}

// @retail 0x26e710
void __stdcall joint_deactivate(long actor_index, s_slot *slot)
{
	s_joint_behavior_definition *definition = JOINT_DEFINITION(((s_joint_behavior_state *)slot)->type);
	if (definition->deactivate)
		definition->deactivate(actor_index, (s_joint_behavior_state *)slot,
			JOINT_STATE(((s_joint_behavior_state *)slot)->state_joint_index));
}

PRIVATE inline long joint_invitation_ticks(real seconds)
{
	real value = g_game_time_globals->ticks_per_second * seconds;
	long ticks;

	__asm
	{
		fld value
		fistp ticks
	}
	return ticks;
}

// Starts a joint behavior. The actor joins or creates a joint; if it leads, it gathers candidates and
// invites them for the time set in the definition, at least 2 ticks. Without enough candidates it leaves
// again and returns false.
// @retail 0x26e4b0
bool __stdcall joint_initiate(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	bool result = true;
	s_joint_behavior_definition *definition = JOINT_DEFINITION(behavior->type);
	long joint_index = NONE;

	if (definition->create)
		joint_index = definition->create(actor_index, behavior);
	if (joint_index == NONE)
	{
		result = false;
	}
	else
	{
		if (behavior->waiting)
		{
			s_joint_invitation_request request = { 5, NONE };
			long ticks;

			ticks = joint_invitation_ticks(definition->invitation_seconds) > 2 ? joint_invitation_ticks(definition->invitation_seconds) : 2;
			request.invitation.joint_index = joint_index;
			request.invitation.type = behavior->type;
			request.invitation.expiration_time = g_game_time_globals->game_time + ticks;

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

// The same as joint_initiate, for behaviors that choose a child behavior. Their definition has the other
// layout.
// @retail 0x26e750
bool __stdcall joint_initiate_b(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;
	bool result = true;
	s_joint_behavior_definition_b *definition = JOINT_DEFINITION_B(behavior->type);
	long joint_index = NONE;

	if (definition->create)
		joint_index = definition->create(actor_index, behavior);
	if (joint_index == NONE)
	{
		result = false;
	}
	else
	{
		if (behavior->waiting)
		{
			s_joint_invitation_request request = { 5, NONE };
			long ticks;

			ticks = joint_invitation_ticks(definition->invitation_seconds) > 2 ? joint_invitation_ticks(definition->invitation_seconds) : 2;
			request.invitation.joint_index = joint_index;
			request.invitation.type = behavior->type;
			request.invitation.expiration_time = g_game_time_globals->game_time + ticks;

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

// Lets the behavior choose its child behavior while the actor may go on with the joint. Otherwise returns
// g_ai_joint_behavior_done.
// @retail 0x26e8a0
short __stdcall joint_choose_behavior(long actor_index, short slot_index, t_slot_choice_argument active)
{
	s_slot *slot = &ACTOR_ENTRY(actor_index)->slots[slot_index];
	s_joint_behavior_definition_b *definition = JOINT_DEFINITION_B(slot->type);
	s_joint_behavior_state *behavior = (s_joint_behavior_state *)slot;

	if (joint_update_participation(behavior->state_joint_index, definition->minimum_participants, definition->maximum_participants, behavior))
		return definition->update(actor_index, slot_index, active, JOINT_STATE(behavior->state_joint_index));
	return g_ai_joint_behavior_done;
}

// An invitation stops counting on its expiration tick. joint_choose_invitation_slot treats it as
// expired only on the following tick.
// @retail 0x26f060
bool actor_has_joint_invitation(long actor_index, short type)
{
	bool result = false;
	s_slot_owner_entry *actor = ACTOR_ENTRY(actor_index);

	for (short i = 0; i < k_maximum_joint_invitations; i++)
	{
		if (actor->joint_invitations[i].type == type && actor->joint_invitations[i].expiration_time > g_game_time_globals->game_time)
		{
			result = true;
			break;
		}
	}
	return result;
}
