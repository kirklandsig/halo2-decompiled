/* Keeps the party's online listing ID, registers and reports rounds, and updates local players'
   ratings and statistics for each playlist.
   A round is one match as the online service knows it: each console registers for it, keeps the registration
   alive and reports the results. online_round_state.h has its states. */

#ifndef ONLINE_SESSION_AND_RATINGS_H
#define ONLINE_SESSION_AND_RATINGS_H

#include "base_definitions.h"

/* Each playlist keeps these statistics per player or team. The cache uses these zero-based indices.
   The service's statistic ID is the index plus one. */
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

class c_session_listing;
struct s_session_id;
struct s_match_player_rating_collection;

/* Gives the party session the ID of its online listing, or clears it while nothing is listed. Does nothing unless the
   party should advertise. */
void __fastcall session_listing_store_id(c_session_listing *listing);

/* Makes a new random round ID in created_id and returns true. Pass this ID to online_round_begin as round_key.
   Returns false while disconnected or if the library fails to make one. */
bool __fastcall online_round_create_id(unsigned __int64 *created_id);

/* Returns the e_online_round_status of a game's round, including the final outcome after the round ends, or
   _online_round_status_none for a different ID. The ID is the game_round_id from online_round_begin in two halves. */
long __stdcall online_round_get_status(long game_round_id_low, long game_round_id_high);

/* Ends any earlier round and starts registration. round_key is the match's Xbox Live round ID.
   game_round_id is the game's own ID, used to match its results and look up the round's status. */
void __fastcall online_round_begin(
	const s_session_id *session_id, const s_session_id *round_key, __int64 game_round_id,
	bool teams_enabled);

/* Returns true and writes the requested e_hopper_statistic if the hopper is valid and its current data
   belongs to the local user. A hopper is a matchmaking playlist. Otherwise returns false and leaves
   value untouched. local_user_index runs from 0 through 3. Neither it nor statistic is checked. */
bool __fastcall matchmaking_statistics_get_value(
	long hopper_index, long local_user_index, long statistic, long *value);

/* Keeps the local users' statistics up to date. While connected, reads up to four playlists per user at a time,
   refreshes the cached settings of recent players and sends local changes to the online service. */
void __fastcall matchmaking_statistics_update(void);

/* Starts reporting the results of a round. Both callers make sure first that it is registered. results is the part of
   the game's results that starts at g_game_results.valid, or NULL to report without statistics. An unknown hopper, a
   different game ID or a missing local machine also gives an empty report. Failure to start the report ends the
   round. */
void __fastcall online_round_report_results(s_match_player_rating_collection *results);

/* Checks registration and reporting and keeps this console's round registered while signed in.
   Requests an extension after each third of the registration period. Reports an empty result when
   the round must end early. */
void __fastcall online_round_update(void);

#endif
