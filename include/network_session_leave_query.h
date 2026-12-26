/* The session manager checks for a pending departure before starting another leave request. */

#ifndef NETWORK_SESSION_LEAVE_QUERY_H
#define NETWORK_SESSION_LEAVE_QUERY_H

class c_network_game_session;

/* Return true if this machine has begun to leave the session. Canceling a join, leaving as a peer
   and disbanding all count. During handoff or transition, a host counts as leaving only if it
   plans to depart after the handoff. */
bool __fastcall network_session_has_begun_leaving(c_network_game_session *session);

#endif
