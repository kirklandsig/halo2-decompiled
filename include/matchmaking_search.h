/* The party host searches for a match using the party's levels and bandwidth. */

#ifndef MATCHMAKING_SEARCH_H
#define MATCHMAKING_SEARCH_H

class c_session_state_matchmaking;

/* Once the previous match closes, the host requests places in the first qualifying session. A timeout or an
   empty search returns the party to the choice of hosting or joining. Returns true on a selection, failure or
   return to that choice. */
bool __fastcall matchmaking_update_search(c_session_state_matchmaking *state);

#endif
