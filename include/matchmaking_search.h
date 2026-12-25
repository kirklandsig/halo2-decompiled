/* The party host searches for a match using the party's levels and bandwidth. */

#ifndef MATCHMAKING_SEARCH_H
#define MATCHMAKING_SEARCH_H

class c_session_state_matchmaking;

/* Once the previous match closes, the host asks the first qualifying session to reserve places. A timeout
   or a finished search with no selection sends the party back to the choice of hosting or joining. */
bool __fastcall matchmaking_update_search(c_session_state_matchmaking *state);

#endif
