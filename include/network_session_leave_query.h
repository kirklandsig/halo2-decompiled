/* The session manager checks for a pending departure before starting another leave request. */

#ifndef NETWORK_SESSION_LEAVE_QUERY_H
#define NETWORK_SESSION_LEAVE_QUERY_H

class c_network_game_session;

/* A host can hand over the session and stay in it. States 7 and 8 count as leaving only if the machine
   also plans to leave after the handoff. */
bool __fastcall network_session_has_begun_leaving(c_network_game_session *s);

#endif
