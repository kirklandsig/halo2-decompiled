/* The session manager moves the party from the lobby into a game or a match and back.
   session_states.h declares its ten states in e_session_manager_state and their base class, c_session_state. */

#ifndef SESSION_STATE_MACHINE_H
#define SESSION_STATE_MACHINE_H

struct s_session_owner_view;

/* Checks queued join requests once, then runs the current state until its update returns false
   and no state change is pending. A pending change takes priority over another update.
   Requesting the current state calls neither leave nor enter. On exit the old state sees its successor.
   On entry the new state receives its predecessor and any data saved by session_owner_request_state. */
void __fastcall session_owner_update(s_session_owner_view *owner);

#endif
