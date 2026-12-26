/* Keeps the party's online listing ID, registers and reports rounds, and updates local players'
   ratings and statistics for each playlist. */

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

/* When the party should advertise, copies a changed listing ID or clears it for an inactive listing. */
void __fastcall session_listing_store_id(c_session_listing *listing);

/* Asks Xbox Live for the round_key used for registration. Returns false while disconnected or if the request fails. */
bool __fastcall online_round_create_id(unsigned __int64 *created_id);

/* Pass the two halves of game_round_id from online_round_begin. Returns an e_online_round_status,
   including the final outcome after the round ends, or _online_round_status_none for a different ID. */
long __stdcall online_round_get_status(long game_round_id_low, long game_round_id_high);

/* Ends any earlier round and starts registration. round_key is the match's Xbox Live round ID.
   game_round_id is the game's own ID, used to match its results and look up the round's status. */
void __fastcall online_round_begin(
	const s_session_id *session_id, const s_session_id *round_key, __int64 game_round_id,
	bool teams_enabled);

/* Pass a local user index from 0 through 3 and an e_hopper_statistic. Neither index is checked.
   Writes the value and returns true only for a valid hopper with current data owned by that user.
   Otherwise returns false and leaves value untouched. */
bool __fastcall matchmaking_statistics_get_value(
	long hopper_index, long local_user_index, long statistic, long *value);

/* While connected, reads up to four playlists per user at a time, refreshes settings for recent players
   and saves changes to local settings. */
void __fastcall matchmaking_statistics_update(void);

/* Pass the results starting at g_game_results.valid, or NULL to report without statistics.
   An unknown hopper, a different game ID or a missing local machine also gives an empty report.
   Failure to start the report ends the round. */
void __fastcall online_round_report_results(s_match_player_rating_collection *results);

/* While signed in, polls registration and reporting and requests an extension after each third
   of the registration period. Reports an empty result when the round must end early. */
void __fastcall online_round_update(void);

#endif
