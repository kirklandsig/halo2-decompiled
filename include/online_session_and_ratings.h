/* The host advertises party and match sessions and answers probes from other machines. */

#ifndef ONLINE_SESSION_AND_RATINGS_H
#define ONLINE_SESSION_AND_RATINGS_H

#include "base_definitions.h"

class c_session_listing;
struct s_session_id;

/* Gives the session the id of its online listing, or none, when it has changed. */
void __fastcall session_listing_store_id(c_session_listing *listing);

/* Creates the id of a new online round, if signed in; false if it could not. */
bool __fastcall online_round_create_id(unsigned __int64 *created_id);

/* Gets the e_online_round_status of the online round of a game, whose id is given in two halves. */
long __stdcall online_round_get_status(long round_id_low, long round_id_high);

/* Ends any earlier online round and registers a new one for the session. A game's results belong to the
   round when they carry the same game_round_id. */
void __fastcall online_round_begin(
	const s_session_id *session_id, const s_session_id *round_key, __int64 game_round_id,
	bool teams_enabled);

/* What the service keeps of a player or team for each hopper. The statistic has the ID that is one higher.
   matchmaking_statistics_get_value looks up the first two. */
enum e_hopper_statistic
{
	_hopper_statistic_rating,
	_hopper_statistic_level,
	_hopper_statistic_highest_level,
	_hopper_statistic_games_played,
	_hopper_statistic_games_completed,
	_hopper_statistic_games_won,

	k_hopper_statistic_count
};

/* Gets an e_hopper_statistic of a local user in a hopper; false unless it is known. A statistic that is
   marked stale counts as unknown until it has been read again. */
bool __fastcall matchmaking_statistics_get_value(
	long hopper_index, long local_user_index, long statistic, long *value);

/* Reads up to four hoppers per user plus cached player settings. */
void __fastcall matchmaking_statistics_update(void);

/* Sends an empty report if results are missing, the hopper is unknown, the round ID differs or this
   machine is absent from the results. Failure to start the report ends the round. */
void __fastcall online_round_report_results(byte *results);

/* Follows the online round while signed in: polls the register and report tasks, and extends a registered
   round each time a third of its registration time has passed. A round that should end early is
   reported empty. */
void __fastcall online_round_update(void);

#endif
