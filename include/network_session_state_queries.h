/* Tells whether a session is live, which means that this machine is in it and has its roster and settings. */

#ifndef NETWORK_SESSION_STATE_QUERIES_H
#define NETWORK_SESSION_STATE_QUERIES_H

class c_network_game_session;

/* True while this machine is a member or host, including while leaving, disbanding or handing over
   the session. False during a host election. */
bool __fastcall network_session_is_live(c_network_game_session *session);

#endif
