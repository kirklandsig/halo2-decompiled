/* The party host searches for a match using the party's levels and bandwidth. */

#ifndef MATCHMAKING_SEARCH_H
#define MATCHMAKING_SEARCH_H

class c_session_state_matchmaking;

/* The host can start searching while the previous match closes. Once it closes, the host requests places
   in the first qualifying session. A timeout or a finished search without a selection returns the party to
   the choice of hosting or joining. A search error ends matchmaking. Returns true on a selection, reported
   error or return to that choice. */
bool __fastcall matchmaking_update_search(c_session_state_matchmaking *state);

#endif
