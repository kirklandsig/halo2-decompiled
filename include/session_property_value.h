/* The party and match report search progress and countdowns to the matchmaking menu. */

#ifndef SESSION_PROPERTY_VALUE_H
#define SESSION_PROPERTY_VALUE_H

#include "layout_checks.h"

enum e_matchmaking_progress
{
	_matchmaking_progress_none,
	_matchmaking_progress_searching,            /* the step of the search and what it found so far */
	_matchmaking_progress_gathering,            /* remaining_gather_time, in seconds */
	_matchmaking_progress_waiting_to_start,     /* remaining_start_time, in seconds */
	_matchmaking_progress_waiting_for_members,  /* a machine does not have the map ready yet */

	k_matchmaking_progress_count
};

/* The session parameters carry the values for the current stage. Changing stages clears the rest. */
struct s_session_property_value
{
	long kind;                      /* an e_matchmaking_progress */
	long search_step;               /* Both step numbers range from 0 to 15. */
	long maximum_search_step;
	long valid_result_count;        /* Up to 63 results. */
	long public_player_count;       /* Up to 1023 players across the search results. */
	long remaining_gather_time;     /* Seconds, 0 to 1023. */
	long remaining_start_time;      /* Seconds, 0 to 1023. */
};
CHECK_SIZE(s_session_property_value, 0x1c);
CHECK_OFFSET(s_session_property_value, kind, 0x0);
CHECK_OFFSET(s_session_property_value, search_step, 0x4);
CHECK_OFFSET(s_session_property_value, maximum_search_step, 0x8);
CHECK_OFFSET(s_session_property_value, valid_result_count, 0xc);
CHECK_OFFSET(s_session_property_value, public_player_count, 0x10);
CHECK_OFFSET(s_session_property_value, remaining_gather_time, 0x14);
CHECK_OFFSET(s_session_property_value, remaining_start_time, 0x18);

#endif
