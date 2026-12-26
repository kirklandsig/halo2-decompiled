/* While a match fills up, the host checks the roster against the selected hopper and publishes the time
   left to join or start. */

#ifndef MATCHMAKING_GATHER_H
#define MATCHMAKING_GATHER_H

class c_session_state_matchmaking;

/* The host waits for the roster, start delay, map readiness and round registration before assigning teams.
   Only a new high in player count restarts the gather and start timers. Returns true when the party advances
   to match start, goes back to choosing a role or reports an error. Other machines follow the leader. */
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state);

#endif
