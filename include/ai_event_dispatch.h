/* Actors react to contact, gunfire, explosions and messages. A broadcast can reach invitees,
   the sender's clump or nearby groups. */

#ifndef AI_EVENT_DISPATCH_H
#define AI_EVENT_DISPATCH_H

enum
{
	k_skip_hearing_test = 0,
	k_apply_hearing_test = 1
};

enum
{
	_ai_dispatch_invited = 0,
	_ai_dispatch_own_clump = 1,
	_ai_dispatch_nearby_nonhostile = 2,
	_ai_dispatch_nearby_all = 3
};

struct s_ai_unit_event;

/* Ignore contact without a prop reference. Otherwise raise both detection levels and ask
   the actor to look at the unit. A stronger recent event keeps its timer. */
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index);

/* Use the source object's position and its outermost parent's cluster. Pass NONE for a source
   without an actor. Only an actor sender filters hostile clumps in the nearby nonhostile mode.
   With test_hearing set, listeners must be able to hear the event. */
void __stdcall ai_event_dispatch(
	long actor_index, long source_object_index, short dispatch_mode, bool test_hearing, s_ai_unit_event *event);

#endif
