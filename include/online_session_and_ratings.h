/* Keeps the party's online listing ID, registers and reports rounds, and updates local players'
   ratings and statistics for each playlist. */

#ifndef ONLINE_SESSION_AND_RATINGS_H
#define ONLINE_SESSION_AND_RATINGS_H

#include "base_definitions.h"

/* The service keeps these per player or team in each playlist. Statistic IDs start at one. */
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

/* When the party should advertise, copies a changed listing ID or clears it for an inactive listing. */
void __fastcall session_listing_store_id(c_session_listing *listing);

/* Asks Xbox Live for a new round ID. Returns false while disconnected or if the request fails. */
bool __fastcall online_round_create_id(unsigned __int64 *created_id);

/* Returns the round status or its final outcome. An ID that differs from the stored game round gives
   _online_round_status_none. */
long __stdcall online_round_get_status(long round_id_low, long round_id_high);

/* Ends any earlier online round and registers a new one for the session. A game's results belong to the
   round when they carry the same game_round_id. */
void __fastcall online_round_begin(
	const s_session_id *session_id, const s_session_id *round_key, __int64 game_round_id,
	bool teams_enabled);

/* Writes the requested statistic only if the hopper is valid, the data is current and the local user
   owns the cached statistics. Returns false otherwise. */
bool __fastcall matchmaking_statistics_get_value(
	long hopper_index, long local_user_index, long statistic, long *value);

/* While connected, reads up to four playlists per user at a time, refreshes settings for recent players
   and saves changes to local settings. */
void __fastcall matchmaking_statistics_update(void);

/* Sends an empty report if results are missing, the hopper is unknown, the round ID differs or this
   machine is absent from the results. Failure to start the report ends the round. */
void __fastcall online_round_report_results(byte *results);

/* While signed in, polls registration and reporting and requests an extension after each third
   of the registration period. Reports an empty result when the round must end early. */
void __fastcall online_round_update(void);

#endif
