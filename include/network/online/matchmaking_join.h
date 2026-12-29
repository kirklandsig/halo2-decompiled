/* Matchmaking moves the party's players into a match while keeping the party session alive.
   c_session_state_matchmaking::update calls one of the three update functions, by the mode of the party
   (e_network_session_mode). A true result asks for another update at once.
   For a match that the party host found, matchmaking_update_party_transfer tracks the transfer. Then
   matchmaking_update_joined_wait waits for the match host to start play.
   For a match that the party host opened, matchmaking_update_match_start requests the start. */

#ifndef MATCHMAKING_JOIN_H
#define MATCHMAKING_JOIN_H

class c_session_state;
class c_session_state_matchmaking;

/* Requests entry to the party host's chosen match for the players on this machine.
   The party must be live and have a destination. Any open match must have a session key
   so the machine can compare its ID with the destination. Each machine closes any other match first.
   A machine already in the chosen match or without local players skips the request.
   The party must have a session key when the machine copies its ID into the request.
   The party host requests places for the whole party, so followers leave their levels and ratings at NONE. */
void __fastcall matchmaking_follow_party_host(c_session_state *context);

/* Returns true when this machine requests entry to the game or its postgame screen, asks the match
   to start or reports that the party host does not host the match.
   The party host must also host the match to request the start.
   Other players keep following the party host while waiting. A request to join the host's
   match session alone leaves the result false. */
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *state);

/* Returns true when the party host switches to waiting for the match to start or resumes searching.
   The host makes the first change when the whole party appears on the match roster.
   On timeout or loss of the match, it marks the match as seen if it is still among the active search's
   measured results and resumes searching. */
bool __fastcall matchmaking_update_party_transfer(c_session_state_matchmaking *state);

/* Waits for the match host to start play and returns true on a request to enter the game or its
   postgame screen, or on a change of match or party mode.
   A request to join the party host's match session alone leaves the result false.
   If this machine becomes the match host, it puts the match in departure mode, which asks the members
   to leave it, unless the match is already departing, disbanding or changing hosts.
   The party session survives, and on departure or loss of the match the party host resumes searching. */
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *state);

#endif
