/* These records hold snapshots of multiplayer results. The host compares two snapshots
   and sends the changes so that the other machines can update their copies. */

#ifndef GAME_RESULTS_SNAPSHOT_H
#define GAME_RESULTS_SNAPSHOT_H

#include "base_definitions.h"
#include "globals.h"
#include "game_results_queries.h"
#include "machine_address.h"

enum
{
	k_results_start_time_offset = 0x20,
	k_results_end_time_offset = 0x28,
	k_results_range_count = 86
};

CHECK_LAYOUT(k_results_player_stride == k_results_statistic_count + k_game_medal_count
	+ k_results_damage_categories * (1 + k_results_category_statistics));

/* Each statistic has a range and a bit count for sending its value above the minimum.
   Table entries 0 through 44 cover player and team statistics, 45 through 51 cover damage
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
   s_grs_entry_source copies identity as one record. s_match_rating_entry reads standing as signed. */
struct s_game_results_team_entry
{
	byte active;
	byte standing;  /* 0 for first, 0xff before the team has a standing. s_match_rating_entry reads 0xff as signed NONE. */
	short score;    /* Round score clamped to 0 through 32767 during play.
	                   Total score clamped to the signed 16-bit range at the finish. */
	short matchmaking_level;
	byte unknown06[2];
	long matchmaking_rating;
	byte identity[sizeof(g_network_empty_identifier)];
};

/* A machine has a six-byte address and five flags. Bytes 6 through 9 mark a used slot,
   a connected machine, the current host and the host at the start of the game.
   s_grs_mac_source copies hardware_address as a single s_machine_address. */
struct s_game_results_machine
{
	byte hardware_address[sizeof(s_machine_address)];
	byte used;
	byte connected;
	byte is_host;
	byte was_initial_host;
	/* Meaning unknown. The game passes this flag on but never sets it. The results upload copies the whole byte. */
	byte extra_machine_flag;  /* sent as one bit */
};

CHECK_SIZE(s_game_results_machine, 11);
CHECK_OFFSET(s_game_results_machine, is_host, 8);

/* Each simulation view keeps the last snapshot sent or received. The player, team and machine
   arrays each hold 16 slots in four rows. The update functions visit them as one row of 16.
   Times are in seconds. entries holds the teams and addresses the machines. groups holds the counters of each
   player and counters the statistics of each team. pairs holds two counts for each ordered pair of players,
   kills and deaths. The counter layout matches s_game_results_counters. */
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
	s_game_results_team_entry entries[k_results_row_width][k_results_row_width];
	s_game_results_counter groups[k_results_slot_count][k_results_player_stride];
	s_game_results_counter pairs[k_results_slot_count][k_results_slot_count][k_results_pair_statistics];
	s_game_results_counter counters[k_results_slot_count][k_results_statistic_count];
	s_game_results_machine addresses[k_results_row_width][k_results_row_width];
};

/* The host sends just active and standing unless another field changed, including the score. */
struct s_game_results_player_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_player_view view;
};

/* A partial team update carries active, standing and score. Other changes require the full entry. */
struct s_entry_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_team_entry entry;
};

/* One team's statistics. If flag is set, the host sends a bit for every counter and the new
   value for each counter whose bit is set. */
struct s_counters_update
{
	byte flag;
	byte unknown01;
	s_game_results_counter counters[k_results_statistic_count];
};

/* The changes to the counters of one player.
   Each player has 45 statistics and 32 medal counts. Damage categories start eight counters
   apart in the snapshot. The update skips each category's flag word and carries its seven
   counters. The flag in entries says whether any of those seven counters changed. */
struct s_counter_group_update
{
	byte has_statistic_changes;
	byte unknown01;
	s_game_results_counter statistics[k_results_statistic_count];
	byte has_medal_changes;
	byte unknown5d;
	s_game_results_counter medals[k_game_medal_count];
	struct
	{
		byte flag;
		byte unknown01;
		s_game_results_counter counters[k_results_category_statistics];
	} entries[k_results_damage_categories];
};

/* The update for one ordered pair of players contains kills and deaths, in that order. */
struct s_pair_update
{
	byte flag;
	byte unknown01;
	s_game_results_counter counters[k_results_pair_statistics];
};

/* The host sends the whole machine entry when any field changes. */
struct s_address_update
{
	byte flag;
	s_game_results_machine address;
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
	s_entry_update entries[k_results_row_width][k_results_row_width];
	s_counter_group_update groups[k_results_slot_count];
	s_pair_update pairs[k_results_slot_count][k_results_slot_count];
	s_counters_update counters[k_results_slot_count];
	s_address_update addresses[k_results_row_width][k_results_row_width];
};

/* Each flag marks a recorded start or end time in seconds. */
struct s_flagged_value
{
	byte flag;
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

/* The recorder uses the team and machine entries above and supplies the player records for both times. */
#include "game_results_object.h"

#endif
