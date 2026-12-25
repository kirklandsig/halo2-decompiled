/* Routes shots, explosions and messages to actors. */

#ifndef AI_EVENT_DISPATCH_H
#define AI_EVENT_DISPATCH_H

struct s_ai_unit_event;

/* Contact refreshes an existing prop reference and makes the actor look at the unit. Both perception
   priority and visibility are set to 3. */
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index);

// Only actor senders filter out hostile clumps in mode 2.
enum { k_skip_hearing_test = 0, k_apply_hearing_test = 1 };

enum
{
	_ai_dispatch_invited = 0,
	_ai_dispatch_own_clump = 1,
	_ai_dispatch_nearby_nonhostile = 2,
	_ai_dispatch_nearby_all = 3
};

void __stdcall ai_event_dispatch(
	long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);

#endif
