/* While a match fills up, the host checks the roster against the selected hopper (a matchmaking playlist)
   and publishes the time left to join or start. */

#ifndef MATCHMAKING_GATHER_H
#define MATCHMAKING_GATHER_H

class c_session_state_matchmaking;

/* Advances matchmaking while players gather and returns true to request another update.
   The host waits for the roster, start delay, map readiness and round registration before assigning teams.
   Only a new high in player count restarts the gather and start timers. The host requests another update
   when the party advances to match start, goes back to choosing between hosting and searching or reports an error.
   Other machines follow the party host. */
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state);

#endif
