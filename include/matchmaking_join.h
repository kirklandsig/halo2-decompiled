/* The party keeps its own session while its players join the match. */

#ifndef MATCHMAKING_JOIN_H
#define MATCHMAKING_JOIN_H

class c_session_state;
class c_session_state_matchmaking;

/* A live party must have a destination. Each machine leaves any other match and waits for it to close
   before joining with its own players. A machine already in the destination skips the join. The leader
   reserves places for the whole party, so followers leave their levels and ratings at NONE. */
void __fastcall matchmaking_follow_leader(c_session_state *context);

/* Returns true on entering the match or its postgame screen, or when the party host requests the start
   or reports loss of match hosting. Other players keep following the leader while waiting. */
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *state);

/* The party host advances when the whole party appears on the match roster. On timeout or loss of the match it
   marks the result as seen in any active search and resumes searching. Returns true on either mode change. */
bool __fastcall matchmaking_update_party_transfer(c_session_state_matchmaking *state);

/* Waits for the match host to start play. Taking over the match triggers departure. On departure or loss of the
   match the party host resumes searching. Returns true on entry to the match or its postgame screen,
   or on a change of mode. */
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *state);

#endif
