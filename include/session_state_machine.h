/* The session manager handles queued join requests once per update. */

#ifndef SESSION_STATE_MACHINE_H
#define SESSION_STATE_MACHINE_H

struct s_session_owner_view;

/* State changes take priority over another update. The old state sees its successor on exit, and the new
   state receives its predecessor and the data saved by session_owner_request_state. */
void __fastcall session_owner_update(s_session_owner_view *owner);

#endif
