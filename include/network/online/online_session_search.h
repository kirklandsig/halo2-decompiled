/* Searches for games that fit a party, measures the connection to each host and selects a session to join.
   The game can also read the result of a lookup by session ID. A host can remove its own listing. */

#ifndef ONLINE_SESSION_SEARCH_H
#define ONLINE_SESSION_SEARCH_H

#include <xtl.h>
#include "layout_checks.h"

/* What a search does (s_session_search::state). */
enum e_session_search_state
{
	_session_search_state_ended,             /* the search exhausts the allowed ranges or reaches the result limit */
	_session_search_state_running,
	_session_search_state_stopped,           /* session_search_stop interrupts a running search */
	_session_search_state_query_failed = 4,  /* the query of the online service did not start */
	_session_search_state_probe_failed = 5   /* Never set. The search tests for a zero handle, but qos_lookup fails with NONE. */
};

struct s_online_match_session_info;
struct s_session_search;
struct s_search_team_identity;

/* The session that a search has chosen, with what the party needs to join it. The party copies this session into
   its join destination. */
struct s_search_session
{
	long uses_local_addresses;
	XNKID id;
	XNKEY key;
	XNADDR address;
	long median_round_trip_time;    /* milliseconds */
};
CHECK_SIZE(s_search_session, 0x44);

/* Copies the first session that a completed lookup found and returns true, while connected. Missing or unreadable
   properties stay zero. Returns false without changing result if no session is available. */
bool __fastcall online_match_get_found_session(long task_index, s_online_match_session_info *result);

/* Deletes the host's listing by ID. Returns the deletion task or NONE. Writes true to unavailable if
   the service reports an unknown session and false otherwise. If true, the host can discard the listing
   immediately. */
long __fastcall online_match_session_delete(s_online_match_session_info const *session, bool *unavailable);

/* Keeps the search from choosing a session again. During an active search, marks the first measured result matching
   the session ID in the host's reply as seen and drops it as a candidate. If it was unseen, saves its listing ID for
   later queries unless already recorded or the seen list is full. */
void __fastcall session_search_mark_session(s_session_search *search, s_search_session const *session);

/* Reports how far the search has widened the range of player levels and counts the valid sessions and
   their public players, including sessions already seen. Each step widens the range by one level
   within the playlist limits. A playlist that allows an unrestricted query adds one to last_step.
   That query reports the maximum level expansion as step. An inactive search leaves all four outputs unchanged. */
void __fastcall session_search_get_progress(
	s_session_search *search, long *step, long *last_step, long *session_count, long *player_count);

/* Chooses the session to join. Copies it to session and returns true when a measured candidate meets the minimum
   score and enough measurements are ready. Otherwise returns false and leaves session alone.
   Waits for all candidates or, after the partial results delay, a quarter rounded down.
   A null session tests readiness only. */
bool __fastcall session_search_select(s_session_search *search, s_search_session *session);

/* Starts a party search and returns true if the search's active flag is set. The first query uses
   the party's levels within the playlist limits. The flag stays set on query failure and stays
   unchanged on allocation failure.
   hopper_index is a valid playlist slot, and both probe handles of the search record are NONE before
   the call. Both rates are the party's best host bandwidths in bits per second. language is an e_language.
   Pass the party's shared team identity if it has one. */
bool __fastcall session_search_start(
	s_session_search *search, long hopper_index, long party_size, long average_level, long maximum_level,
	long minimum_level, long downstream_bandwidth, long upstream_bandwidth,
	s_search_team_identity const *team_identity, long language);

/* Runs one step of an active search: collects and scores replies before probing more hosts or widening the search. */
void __fastcall session_search_update(s_session_search *search);

#endif
