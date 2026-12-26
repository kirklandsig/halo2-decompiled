/* The session client queues join requests, checks map readiness and handles loss of the network link. */

#ifndef NETWORK_SESSION_CLIENT_H
#define NETWORK_SESSION_CLIENT_H

#include "base_definitions.h"

class c_session_client;
struct s_session_request;
class c_network_game_session;

/* Pass a non-null request. Unlink and free it if it belongs to this queue. */
void __fastcall session_client_remove_request(c_session_client *client, s_session_request *request);

/* Return true once every member has the map ready or is in the game. In the optional mask, a set bit
   names a member still missing, copying or unable to load the map. */
bool __fastcall network_session_members_ready(c_network_game_session *session, dword *unready_mask);

/* A lost link follows the online sign-out path when a logon task exists. During a system link multiplayer
   game, it closes the party and match and shows a separate warning. */
void __stdcall network_sessions_on_link_lost(long unused);

#endif
