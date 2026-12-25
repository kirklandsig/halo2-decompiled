/* The party stays together in session_a while its players join the match in session_b. */

#ifndef MATCHMAKING_JOIN_H
#define MATCHMAKING_JOIN_H

class c_session_state;
class c_session_state_matchmaking;

/* Each machine leaves any other match and joins the leader's destination with its own players. The leader
   arranges places for the whole party, so followers leave their levels and ratings at NONE. */
void __fastcall matchmaking_follow_leader(c_session_state *context);

/* The party host must also host the match to start it. Otherwise it ends matchmaking with mode 14. Other
   party members keep following the leader until the match starts. */
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *context);

/* The host waits for every party player to appear in the match roster. If the match disappears or the
   transfer times out, the host marks it as seen in any active search and resumes searching. */
bool __fastcall matchmaking_update_party_transfer(c_session_state_matchmaking *context);

/* The party waits for another host to start the match. If this machine takes over the match, it puts the
   session in departure mode (14). The party host resumes the search on departure or loss of the match. */
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *context);

#endif
