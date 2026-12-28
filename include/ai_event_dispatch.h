/* Actors react to contact, gunfire, explosions and messages. A broadcast can reach invitees,
   the sender's clump (actors that share targets) or nearby groups. */

#ifndef AI_EVENT_DISPATCH_H
#define AI_EVENT_DISPATCH_H

enum
{
	k_skip_hearing_test = 0,
	k_apply_hearing_test = 1
};

enum
{
	_ai_dispatch_invited = 0, /* Candidates of the joint event->data.joint_index who have not answered yet.
		A joint is a behavior that several actors carry out together. */
	_ai_dispatch_own_clump = 1, /* Requires a sender with a clump. */
	_ai_dispatch_nearby_nonhostile = 2,
	_ai_dispatch_nearby_all = 3
};

struct s_ai_unit_event;

/* Ask the actor to look at the unit and set overall and visual detection (and event detection
   if tracked) to high. This requires a prop reference, the actor's link to the clump's record
   of the unit. A stronger recent event keeps its timer. */
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index);

/* Deliver the event to the actors selected by dispatch_mode.
   Use the source object's position and its outermost parent's cluster (map region).
   Pass NONE for actor_index if the source has no actor.
   Only an actor sender filters hostile clumps in nearby nonhostile mode.
   Nearby clump centers must be less than 36 units away for messages or 46 for other events.
   Skipping the hearing test still excludes sleeping actors, deaf squads and actors outside
   the loaded map section.
   A clump passes team incidents straight to the allegiance system before testing listeners. */
void __stdcall ai_event_dispatch(
	long actor_index, long source_object_index, short dispatch_mode, bool test_hearing, s_ai_unit_event *event);

#endif
