/* Matchmaking probes and scores sessions from the online service. */

#ifndef ONLINE_SESSION_SEARCH_H
#define ONLINE_SESSION_SEARCH_H

/* What a search does (s_session_search::state). */
enum e_session_search_state
{
	_session_search_state_ended,
	_session_search_state_running,
	_session_search_state_stopped,
	_session_search_state_query_failed = 4,  /* the query of the online service did not start */
	_session_search_state_probe_failed = 5
};

struct s_online_match_session_info;
struct s_search_session;
struct s_session_search;
struct s_search_team_identity;

/* A lookup returns the first session and its slot counts even if the seven properties cannot be read. */
bool __fastcall online_match_get_found_session(long task_index, s_online_match_session_info *result);

long __fastcall online_match_session_delete(s_search_session const *session, bool *unavailable);

/* Marks as seen the result that belongs to a session, so that the search does not choose it again. */
void __fastcall session_search_mark_session(s_session_search *search, s_search_session const *session);

/* The first measured candidate at or above the minimum score wins once all candidates have measurements. */
bool __fastcall session_search_select(s_session_search *search, s_search_session *session);

/* The first query uses the party's levels within the hopper's limits. */
bool __fastcall session_search_start(
	s_session_search *search, long hopper_index, long party_size, long average_level, long maximum_level,
	long minimum_level, long downstream_bandwidth, long upstream_bandwidth,
	s_search_team_identity const *team_identity, long language);

/* Each update scores the latest replies before starting more probes or widening the search. */
void __fastcall session_search_update(s_session_search *search);

#endif
