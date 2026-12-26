/* The party keeps its own session while its players join the match. */

#ifndef MATCHMAKING_JOIN_H
#define MATCHMAKING_JOIN_H

class c_session_state;
class c_session_state_matchmaking;

/* Joins the match that the party leader has chosen, if the party is live and has a destination. Each machine closes
   any other match before requesting to join with its own players. A machine already in the destination skips the
   join. The leader requests places for the whole party, so followers leave their levels and ratings at NONE. */
void __fastcall matchmaking_follow_leader(c_session_state *context);

/* Enters the match or its postgame screen, or lets the party host request the start, which requires that this
   machine hosts the match too. Returns true for either, and when the party host reports that it does not host the
   match. Other players keep following the leader while waiting. */
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *state);

/* The party host advances when the whole party appears on the match roster. On timeout or loss of the match it
   marks the result as seen in any active search and resumes searching. Returns true on either mode change. */
bool __fastcall matchmaking_update_party_transfer(c_session_state_matchmaking *state);

/* Waits for the match host to start play. If this machine becomes the match host, it puts the match in departure
   mode, which asks the members to leave it, unless the match is already departing, disbanding or changing hosts. The
   party session survives, and on departure or loss of the match the party host resumes searching. Returns true on
   entry to the match or its postgame screen, or on a change of mode. */
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *state);

#endif
