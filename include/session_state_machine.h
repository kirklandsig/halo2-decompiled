/* The session manager checks queued join requests once per call. It then runs the current state
   until update returns false and no state change is pending. */

#ifndef SESSION_STATE_MACHINE_H
#define SESSION_STATE_MACHINE_H

struct s_session_owner_view;

/* Checks queued join requests once, then runs the current state until its update returns false
   and no state change is pending. A pending change takes priority over another update.
   Requesting the current state skips both callbacks. On exit the old state sees its successor.
   On entry the new state receives its predecessor and any data saved by session_owner_request_state. */
void __fastcall session_owner_update(s_session_owner_view *owner);

#endif
