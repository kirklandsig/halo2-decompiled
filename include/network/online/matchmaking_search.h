/* The party host searches for a match using the party's levels and bandwidth. */

#ifndef MATCHMAKING_SEARCH_H
#define MATCHMAKING_SEARCH_H

class c_session_state_matchmaking;

/* Starts the party host's search, requests entry to the selected session and publishes the progress.
   This function does not advance the queries and probes. While the search is active, the caller runs
   session_search_update for that on each update.
   Returns true to request another update after a selection, a reported error or a return to the choice
   of hosting or searching.
   The host can search while the previous match closes. It waits for that match to close before
   requesting places in the first qualifying session. A search without the memory to start is tried
   again on the next update. A failed probe can rule out one host. If the search reports a failure
   and no session is selected, matchmaking ends. A timeout or a search that finishes normally without
   a selection returns the party to the choice of hosting or searching. */
bool __fastcall matchmaking_update_search(c_session_state_matchmaking *state);

#endif
