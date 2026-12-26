/* The party host searches for a match using the party's levels and bandwidth. */

#ifndef MATCHMAKING_SEARCH_H
#define MATCHMAKING_SEARCH_H

class c_session_state_matchmaking;

/* Searches for a match and requests places in the first qualifying session. The host can start searching while the
   previous match closes, but waits for it to close before requesting places. A search without the memory to start is
   tried again on the next update, while a query or a probe that fails ends matchmaking. A timeout or a finished
   search without a selection returns the party to the choice of hosting or searching. Returns true to ask for
   another update after a selection, a reported error or a return to that choice. */
bool __fastcall matchmaking_update_search(c_session_state_matchmaking *state);

#endif
