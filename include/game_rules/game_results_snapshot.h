/* Snapshots of the results of a multiplayer match. The host compares two of them (s_game_results_snapshot)
   and sends the changes (s_game_results_update) so that the other machines can update their copies.
   g_game_results itself is in game_results_object.h. */

#ifndef GAME_RESULTS_SNAPSHOT_H
#define GAME_RESULTS_SNAPSHOT_H

#include "base_definitions.h"
#include "globals.h"
#include "game_results_queries.h"
#include "machine_address.h"

enum
{
	/* bytes into s_game_results_player_records::match_header */
	k_results_start_time_offset = 0x20,
	k_results_end_time_offset = 0x28,

	/* rows of g_game_results_statistic_table */
	k_results_range_count = k_first_medal_range + k_game_medal_count
};

CHECK_LAYOUT(k_results_player_stride == k_results_statistic_count + k_game_medal_count
	+ k_results_damage_categories * (1 + k_results_category_statistics));

/* A row of g_game_results_statistic_table: the range of one statistic and the number of bits that send its value
   above the minimum. Table entries 0 through 44 cover player and team statistics, 45 through 51 cover damage
   categories, 52 and 53 count kills and deaths between players, and 54 through 85 count medals. */
struct s_counter_bits
{
	char const *name;
	dword unknown04;
	word minimum;
	word maximum;
	long bits;
};

/* One team in the results: its score, its standing and its matchmaking data.
   At map setup, each team in the starting roster gets its first player's clan ID, playlist
   skill level and rating if the matchmaking playlist (hopper) makes each party a team
   and the player has a clan ID. Otherwise it gets a zero identity and NONE for both
   matchmaking values. Teams added during play skip this initialization.
   The upload copies identity as one record (s_grs_team_source in packed_game_results.cpp). */
struct s_game_results_team_entry
{
	byte active;
	/* 0 for first. Starting teams get 0xff until ranked. Teams added later can start at zero.
	   The ratings read the byte as signed, so 0xff is NONE there
	   (s_match_rating_entry in online_session_and_ratings.cpp). */
	byte standing;
	short score;    /* Round score clamped to 0 through 32767 during play.
	                   Total score clamped to the signed 16-bit range at the finish. */
	short matchmaking_level;
	byte unknown06[2];
	long matchmaking_rating;
	byte identity[sizeof(g_network_empty_identifier)];  /* the clan ID, or zeros */
};

/* A machine has a six-byte address and five flags. Bytes 6 through 9 mark a used slot,
   a connected machine, the current host and the host at the start of the game.
   The upload copies hardware_address as a single s_machine_address (s_grs_mac_source in packed_game_results.cpp). */
struct s_game_results_machine
{
	byte hardware_address[sizeof(s_machine_address)];
	byte used;
	byte connected;
	byte is_hosting;
	byte was_initial_host;
	/* Meaning unknown. The game passes this flag on but never sets it. The results upload copies the whole byte. */
	byte extra_machine_flag;  /* sent as one bit */
};

CHECK_SIZE(s_game_results_machine, 11);
CHECK_OFFSET(s_game_results_machine, is_hosting, 8);

/* The results of a match at one moment. Each distributed simulation view stands for one remote machine and keeps
   the last snapshot sent or received. The player, team and machine arrays each hold 16 slots in four rows. The update
   functions visit them as one row of 16. Times are in seconds. player_counters holds the statistics, medals and
   damage counts of each player, and team_counters the statistics of each team. pairs holds two counts for each
   ordered pair of players, kills and deaths. The three arrays of counters have the layout of
   s_game_results_counters. */
struct s_game_results_snapshot
{
	/* In each player row, medals follow the ordinary statistics. A flag word precedes
	   the seven counters of each damage category. */
	enum
	{
		k_medal_counter_offset = k_results_statistic_count,
		k_damage_counter_offset = k_medal_counter_offset + k_game_medal_count + 1,
		k_damage_counter_stride = k_results_category_statistics + 1
	};

	byte is_final;
	byte has_start_time;
	byte unknown02[2];
	dword start_time;
	byte has_end_time;
	byte unknown09[3];
	dword end_time;
	s_game_results_player_view players[k_results_row_width][k_results_row_width];
	s_game_results_team_entry teams[k_results_row_width][k_results_row_width];
	s_game_results_counter player_counters[k_results_slot_count][k_results_player_stride];
	s_game_results_counter pairs[k_results_slot_count][k_results_slot_count][k_results_pair_statistics];
	s_game_results_counter team_counters[k_results_slot_count][k_results_statistic_count];
	s_game_results_machine machines[k_results_row_width][k_results_row_width];
};

/* The change to one player. changed is set if anything differs. full is set if the host sends the whole view.
   It sends just active and standing unless another field changed, including the score. */
struct s_game_results_player_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_player_view view;
};

/* The change to one team. A partial update carries active, standing and score. Other changes require the
   full entry. */
struct s_team_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_team_entry team;
};

/* The changes to one team's statistics. If changed is set, the host sends a bit for every counter and the
   new value for each counter whose bit is set. */
struct s_team_counters_update
{
	byte changed;
	byte unknown01;
	s_game_results_counter counters[k_results_statistic_count];
};

/* The changes to the counters of one player.
   Each player has 45 statistics and 32 medal counts. Damage categories start eight counters
   apart in the snapshot. The update skips each category's flag word and carries its seven
   counters. */
struct s_player_counters_update
{
	byte has_statistic_changes;
	byte unknown01;
	s_game_results_counter statistics[k_results_statistic_count];
	byte has_medal_changes;
	byte unknown5d;
	s_game_results_counter medals[k_game_medal_count];
	struct
	{
		byte changed;  /* whether any of the seven counters changed */
		byte unknown01;
		s_game_results_counter counters[k_results_category_statistics];
	} damage_categories[k_results_damage_categories];
};

/* The update for one ordered pair of players contains kills and deaths, in that order. */
struct s_pair_update
{
	byte changed;
	byte unknown01;
	s_game_results_counter counters[k_results_pair_statistics];
};

/* The change to one machine. The host sends the whole entry when any field changes. */
struct s_results_machine_update
{
	byte changed;
	s_game_results_machine machine;
};

/* The host sends changes since the previous snapshot. Only final results carry an end time.
   Applying an update leaves the snapshot's has_end_time intact. */
struct s_game_results_update
{
	byte has_start_time;
	byte unknown01[3];
	dword start_time;
	byte is_final;
	byte unknown09[3];
	dword end_time;
	s_game_results_player_update players[k_results_row_width][k_results_row_width];
	s_team_update teams[k_results_row_width][k_results_row_width];
	s_player_counters_update player_counters[k_results_slot_count];
	s_pair_update pairs[k_results_slot_count][k_results_slot_count];
	s_team_counters_update team_counters[k_results_slot_count];
	s_results_machine_update machines[k_results_row_width][k_results_row_width];
};

/* The start or end time of a match in seconds. Recording the time locally sets the flag.
   A client can receive the end time without the flag being set. */
struct s_flagged_value
{
	byte is_set;
	byte unknown01[3];
	dword value;
};

extern s_counter_bits g_game_results_statistic_table[k_results_range_count];

/* The start and end time of the match: s_game_results::start_time and end_time. The macros reach them through the
   header of the player records, because the console's build keeps those records in a variable of their own. */
#define g_game_results_began_at \
	(*(s_flagged_value *)(g_game_results_player_records.match_header + (long)k_results_start_time_offset))
#define g_game_results_ended_at \
	(*(s_flagged_value *)(g_game_results_player_records.match_header + (long)k_results_end_time_offset))

/* game_results_object.h needs the team and machine types above. It supplies
   g_game_results_player_records for the two time macros. */
#include "game_results_object.h"

#endif
