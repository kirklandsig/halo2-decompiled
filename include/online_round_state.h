#ifndef ONLINE_ROUND_STATE_H
#define ONLINE_ROUND_STATE_H

/* The state of the current online round: a game that is registered with the online service, which then
   receives its results. online_round_begin registers a round, online_round_update keeps the registration
   alive while the game runs, and online_round_report_results sends the results. */

#include "network_session_records.h"
#include "layout_checks.h"

/* What the round does now (s_online_round_state::state). */
enum e_online_round_state
{
	_online_round_state_none,
	_online_round_state_registering,
	_online_round_state_registered,        /* extended on a timer */
	_online_round_state_reporting
};

/* Why the last round ended (s_online_round_state::end_reason). */
enum e_online_round_end_reason
{
	_online_round_end_reason_reported,
	_online_round_end_reason_registering_failed,
	_online_round_end_reason_reporting_failed,
	_online_round_end_reason_extending_failed,
	_online_round_end_reason_replaced      /* online_round_begin started another */
};

/* Both in one number (online_round_get_status). Each member of a session reports it for the round of
   the session (s_session_parameters::online_round_status). */
enum e_online_round_status
{
	_online_round_status_none,             /* no round, or that of another game */
	_online_round_status_registering,
	_online_round_status_registered,
	_online_round_status_reporting,
	_online_round_status_reported,
	_online_round_status_registering_failed,
	_online_round_status_reporting_failed,
	_online_round_status_extending_failed,
	_online_round_status_replaced,

	k_online_round_status_count
};

struct s_online_round_state
{
	/* read by online_round_get_status while no round runs */
	long end_reason;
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

/* The round state is the end of g_matchmaking_statistics (online_session_and_ratings.cpp), which
   network_create_subsystems and network_shut_down_subsystems clear as one block. */
struct s_hopper_statistics_globals;
extern s_hopper_statistics_globals g_matchmaking_statistics;

enum { k_matchmaking_statistics_size = 0x70f8 };

#define ONLINE_ROUND_STATE_OFFSET 0x70c4
#define ONLINE_ROUND ((s_online_round_state *)((byte *)&g_matchmaking_statistics + ONLINE_ROUND_STATE_OFFSET))

CHECK_LAYOUT(offsetof(s_online_round_state, state) == 4 &&
	offsetof(s_online_round_state, should_end_early) == 8 && offsetof(s_online_round_state, should_skip_statistics) == 9 &&
	offsetof(s_online_round_state, round_key) == 0xc && offsetof(s_online_round_state, session_id) == 0x14 &&
	offsetof(s_online_round_state, task) == 0x1c && offsetof(s_online_round_state, extend_time) == 0x20 &&
	offsetof(s_online_round_state, extend_task) == 0x24 && offsetof(s_online_round_state, unknown_51053c) == 0x28 &&
	offsetof(s_online_round_state, results_round_id) == 0x2c && sizeof(s_online_round_state) == 0x34);

#endif
