// @flags /O2 /Ob1 /Gr
/* The session manager handles queued join requests once per update. It then runs the
   current state and any states it enters until no further work is pending. */

#include "party_and_match_sessions.h"
#include "session_state_machine.h"
#include "session_client_requests.h"

// Checks queued join requests once, then runs the current state until it requests no more work
// and no state change is pending. State changes take priority over another update.
// The old state sees its successor on exit. The new state receives its predecessor and the data
// saved by session_owner_request_state.
// @retail 0x6dec0
void session_owner_update(s_session_owner_view *owner)
{
	session_client_update_requests(owner->client);
	for (;;)
	{
		if (owner->state_change_pending)
		{
			owner->state_change_pending = false;

			long transition_size = owner->data_size;
			void *transition_data = transition_size > 0 ? owner->transition_data : NULL;
			long next = owner->requested_state;
			long current = owner->state;

			owner->is_changing_state = true;
			// A request for the current state clears the pending flag but skips both callbacks.
			if (current != next)
			{
				c_session_state *from = owner->states[current];
				c_session_state *to = owner->states[next];

				from->leave((long)to);
				owner->state = next;
				to->enter((long)from, transition_size, (long)transition_data);
			}
			owner->is_changing_state = false;
		}
		else
		{
			owner->is_updating_state = true;

			bool update_again = owner->states[owner->state]->update();

			owner->is_updating_state = false;
			if (!update_again && !owner->state_change_pending)
				break;
		}
	}
}
