/* Whether this machine is in a session. */

#ifndef NETWORK_SESSION_STATE_QUERIES_H
#define NETWORK_SESSION_STATE_QUERIES_H

class c_network_game_session;

/* True while this machine is a member or host, including while leaving, disbanding or handing over
   the session. False during a host election. */
bool __fastcall network_session_is_established(c_network_game_session *session);

#endif
