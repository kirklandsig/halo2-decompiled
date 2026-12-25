/* The session client queues incoming join requests and builds the roster for a game. */

#ifndef NETWORK_SESSION_CLIENT_H
#define NETWORK_SESSION_CLIENT_H

#include "base_definitions.h"

class c_session_client;
struct s_session_request;
class c_network_game_session;

void __fastcall session_client_remove_request(c_session_client *client, s_session_request *request);

/* Members with map status 2 or lower still hold up the start. Each set bit in the optional output mask
   identifies one such member by index. */
bool __fastcall network_session_members_ready(c_network_game_session *session, dword *unready_mask);

/* A lost link follows the online sign-out path when a logon task exists. During a system link multiplayer
   game, it closes the party and match and shows a separate warning. */
void __stdcall network_sessions_on_link_lost(long unused);

#endif
