/* The party host reports how the search for a match is going.
   The match host reports the wait for players and the delay before starting. */

#ifndef MATCHMAKING_PROGRESS_H
#define MATCHMAKING_PROGRESS_H

#include "layout_checks.h"

enum e_matchmaking_progress
{
	_matchmaking_progress_none,
	_matchmaking_progress_searching,            /* the step of the search and what its current query found */
	_matchmaking_progress_gathering,            /* remaining_gather_time, in seconds */
	_matchmaking_progress_waiting_to_start,     /* remaining_start_time, in seconds */
	_matchmaking_progress_waiting_for_members,  /* a machine does not have the map ready yet */

	k_matchmaking_progress_count
};

/* The session parameters carry the values for the current stage. Changing stages clears the rest. */
struct s_matchmaking_progress
{
	long kind;                      /* an e_matchmaking_progress */
	/* How often the search has widened the range of player levels, and how often it can. Both are clamped to 0
	   through 15. If the playlist allows a search at any level in the end, only the maximum counts that step. */
	long search_step;
	long maximum_search_step;
	long valid_result_count;        /* Valid sessions in this query, including those already seen. Clamped to 63. */
	long public_player_count;       /* Filled public slots in those sessions. Clamped to 1023. */
	long remaining_gather_time;     /* Seconds, 0 to 1023. */
	/* Seconds left in the playlist's start delay, clamped to 0 through 1023. It stays at 1023 while the
	   match has a number of players that it cannot start with. */
	long remaining_start_time;
};
CHECK_SIZE(s_matchmaking_progress, 0x1c);
CHECK_OFFSET(s_matchmaking_progress, kind, 0x0);
CHECK_OFFSET(s_matchmaking_progress, search_step, 0x4);
CHECK_OFFSET(s_matchmaking_progress, maximum_search_step, 0x8);
CHECK_OFFSET(s_matchmaking_progress, valid_result_count, 0xc);
CHECK_OFFSET(s_matchmaking_progress, public_player_count, 0x10);
CHECK_OFFSET(s_matchmaking_progress, remaining_gather_time, 0x14);
CHECK_OFFSET(s_matchmaking_progress, remaining_start_time, 0x18);

#endif
