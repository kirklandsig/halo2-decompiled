/* How far this console has come with its online round. A round is one match as the online service knows it:
   each console registers for it, keeps the registration alive and reports the results.
   Each console shares its progress with the other session members. */

#ifndef ONLINE_ROUND_STATE_H
#define ONLINE_ROUND_STATE_H

#include "network_session_records.h"
#include "layout_checks.h"

/* The size of s_hopper_statistics_globals and the place of the round in it, for the files that do not know the
   whole record. */
enum { k_matchmaking_statistics_size = 0x70f8 };
#define ONLINE_ROUND_STATE_OFFSET 0x70c4

/* How far this console's round has come. While it is registered and the console is connected, the game requests an
   extension after each third of the registration time. */
enum e_online_round_state
{
	_online_round_state_none,
	_online_round_state_registering,
	_online_round_state_registered,
	_online_round_state_reporting
};

/* Why the last round ended. */
enum e_online_round_end_reason
{
	_online_round_end_reason_reported,
	_online_round_end_reason_registering_failed,
	_online_round_end_reason_reporting_failed,
	_online_round_end_reason_extending_failed,
	_online_round_end_reason_replaced      /* online_round_begin started another */
};

/* Each member sends this in s_session_member_properties::online_round_status. The session checks the round
   key first. For a matching game ID, online_round_get_status returns the current state or, once the
   round has ended, its outcome. */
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

/* The matchmaking statistics keep one round for this console. The service identifies it by
   session_id and round_key. The game uses results_round_id to check that the scores belong to it. */
struct s_online_round_state
{
	long end_reason;             /* e_online_round_end_reason, read when state is _online_round_state_none */
	long state;                  /* e_online_round_state */
	bool should_end_early;       /* online_round_update sends an empty report once registered */
	bool should_skip_statistics; /* tell the service to skip statistics even if results are available */
	s_session_id round_key;
	s_session_id session_id;
	long task;                   /* registration or report task index, or NONE */
	long extend_time;            /* network time in ms at registration or the last completed extension attempt */
	long extend_task;            /* While registered, the extension task index or NONE. Reporting can leave it set. */
	long unknown28;              /* nothing reads or sets it */
	s_session_id results_round_id;
};

CHECK_SIZE(s_online_round_state, 0x34);
CHECK_OFFSET(s_online_round_state, state, 0x04);
CHECK_OFFSET(s_online_round_state, should_end_early, 0x08);
CHECK_OFFSET(s_online_round_state, should_skip_statistics, 0x09);
CHECK_OFFSET(s_online_round_state, round_key, 0x0c);
CHECK_OFFSET(s_online_round_state, session_id, 0x14);
CHECK_OFFSET(s_online_round_state, task, 0x1c);
CHECK_OFFSET(s_online_round_state, extend_time, 0x20);
CHECK_OFFSET(s_online_round_state, extend_task, 0x24);
CHECK_OFFSET(s_online_round_state, unknown28, 0x28);
CHECK_OFFSET(s_online_round_state, results_round_id, 0x2c);

/* Network startup and shutdown clear the statistics and the round at the end of the block together. */
struct s_hopper_statistics_globals;
extern s_hopper_statistics_globals g_matchmaking_statistics;

/* This console's round, at the end of the statistics. Only online_session_and_ratings.cpp knows the whole record, so
   the round is reached by its offset. That file checks it against s_hopper_statistics_globals::round_state. */
#define ONLINE_ROUND ((s_online_round_state *)((byte *)&g_matchmaking_statistics + ONLINE_ROUND_STATE_OFFSET))

#endif
