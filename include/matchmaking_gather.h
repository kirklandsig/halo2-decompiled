/* While a match fills up, the host checks the roster against the selected hopper and publishes the time
   left to join or start. */

#ifndef MATCHMAKING_GATHER_H
#define MATCHMAKING_GATHER_H

class c_session_state_matchmaking;

/* The host of a new match waits for its players and their registration before it assigns the teams. */
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state);

#endif
