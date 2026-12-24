// @flags /O2 /Ob1 /Gr
/* SESSION_STATE_MACHINE.CPP: one update of the session manager's state machine:
   the owner's helper first, then every requested change of state (the old
   state leaves, the new one enters with the request's data), then the
   current state's update, until it is done and no change is pending */

#include "base_definitions.h"
#include <xtl.h>
#include "session_states.h"
#include "party_and_match_sessions.h"

void __stdcall session_client_update_requests(void *object);
void session_owner_update(s_session_owner_view *owner);

// Answers join requests, changes the session state as asked and updates it until nothing is pending.
// @retail 0x6dec0
void session_owner_update(s_session_owner_view *owner)
{
	session_client_update_requests(owner->client);
	for (;;)
	{
		if (owner->failed)
		{
			owner->failed = false;

			long data_size = owner->data_size;
			void *data = data_size > 0 ? owner->data : NULL;
			long next = owner->error_code;
			long current = owner->mode;

			owner->is_changing_state = true;
			if (current != next)
			{
				c_session_state *from = owner->states[current];
				c_session_state *to = owner->states[next];

				from->leave((long)to);
				owner->mode = next;
				to->enter((long)from, data_size, (long)data);
			}
			owner->is_changing_state = false;
		}
		else
		{
			owner->is_updating_state = true;

			bool busy = owner->states[owner->mode]->update();

			owner->is_updating_state = false;
			if (!busy && !owner->failed)
				break;
		}
	}
}
