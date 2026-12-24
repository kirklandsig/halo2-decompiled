#ifndef ONLINE_ROUND_STATE_H
#define ONLINE_ROUND_STATE_H

/* The state of the current online round: a game that is registered with the online service, which then
   receives its results. online_round_begin registers a round, online_round_update keeps the registration
   alive while the game runs, and online_round_report_results sends the results. */

#include "network_session_records.h"
#include <stddef.h>

struct s_online_round_state
{
	/* why the last round ended, read by online_round_get_status while no round runs: 0 reported, 1
	   registering failed, 2 reporting failed, 3 extending failed, 4 replaced by a new round
	   (online_round_begin) */
	long end_reason;
	/* 0 no round, 1 registering, 2 registered (extended on a timer), 3 reporting */
	long state;
	/* set while a round runs when it has to end early: online_round_update then reports a registered round
	   without results */
	bool should_end_early;
	/* When true, the last argument to online_round_report suppresses all statistics. */
	bool should_skip_statistics;
	/* the key the round is registered with; reporting and extending the round pass it again */
	s_session_id round_key;
	/* the id of the session the round belongs to */
	s_session_id session_id;
	/* the pending register or report task */
	long task;
	/* Registration starts the timer in milliseconds. Each completed extension attempt resets it,
	   even when the service is unavailable. */
	long extend_time;
	/* the pending extend task */
	long extend_task;
	long unknown_51053c;
	/* the id that online_round_begin is given for the game; results belong to this round only if they carry
	   it (at offset 0x130) */
	s_session_id results_round_id;
};

/* The round state is the end (0x34 bytes) of the 0x70f8 bytes at g_matchmaking_statistics, which
   network_create_subsystems and network_shut_down_subsystems clear as one block. */
struct s_search_value_globals;
extern s_search_value_globals g_matchmaking_statistics;

typedef char assert_online_round_state[(offsetof(s_online_round_state, state) == 4 &&
	offsetof(s_online_round_state, should_end_early) == 8 && offsetof(s_online_round_state, should_skip_statistics) == 9 &&
	offsetof(s_online_round_state, round_key) == 0xc && offsetof(s_online_round_state, session_id) == 0x14 &&
	offsetof(s_online_round_state, task) == 0x1c && offsetof(s_online_round_state, extend_time) == 0x20 &&
	offsetof(s_online_round_state, extend_task) == 0x24 && offsetof(s_online_round_state, unknown_51053c) == 0x28 &&
	offsetof(s_online_round_state, results_round_id) == 0x2c && sizeof(s_online_round_state) == 0x34) ? 1 : -1];

#endif
