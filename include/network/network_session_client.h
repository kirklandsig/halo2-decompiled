/* The session client is the match host's queue of requests to join. The other two functions check whether every
   member has the map ready and handle loss of the network link. */

#ifndef NETWORK_SESSION_CLIENT_H
#define NETWORK_SESSION_CLIENT_H

#include "base_definitions.h"

class c_session_client;
struct s_session_request;
class c_network_game_session;

/* Unlink and free the request if it belongs to this queue. Pass a non-null request. */
void __fastcall session_client_remove_request(c_session_client *client, s_session_request *request);

/* Return true once every member has the map ready or is in the game. Each set bit in the optional
   mask identifies a member whose map is missing, still copying or failed to copy. */
bool __fastcall network_session_members_ready(c_network_game_session *session, dword *unready_mask);

/* Handle a lost network link. When a logon task exists, follow the online sign-out path in
   online_connection_lost_leave_sessions. Otherwise, during a system link multiplayer game, close the party
   and match and show a warning that the network session was lost. */
void __stdcall network_sessions_on_link_lost(long unused);

#endif
