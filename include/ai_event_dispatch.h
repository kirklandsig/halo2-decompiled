/* Routes shots, explosions and messages to actors. */

#ifndef AI_EVENT_DISPATCH_H
#define AI_EVENT_DISPATCH_H

struct s_ai_unit_event;

/* Contact refreshes an existing prop reference and makes the actor look at the unit. Both perception
   priority and visibility are set to 3. */
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index);

/* Mode 0 targets invited actors and mode 1 targets the sender's clump. */
void __stdcall ai_event_dispatch(
	long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);

#endif
