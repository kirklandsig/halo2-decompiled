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
	k_results_slot_count = 16,
	k_results_player_stride = 0x1b5,
	k_results_statistic_count = 45,
	k_results_damage_categories = 45,
	k_results_category_statistics = 7,
	k_results_pair_statistics = 2,
	k_results_range_count = 86
};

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

extern s_counter_bits g_game_results_statistic_table[k_results_range_count];

/* Each entry records a team's standing and score. */
struct s_game_results_team_entry
{
	byte active;
	byte standing;
	short score;
	short matchmaking_level;
	byte unknown06[2];
	long matchmaking_rating;
	byte identity[12];
};

/* A machine has a six-byte address and five flags. Bytes 6 through 9 mark a used slot,
   a connected machine, the current host and the host at the start of the game. */
struct s_game_results_machine
{
	byte hardware_address[sizeof(s_machine_address)];
	byte used;
	byte connected;
	byte is_host;
	byte was_initial_host;
	byte unknown0a;
};

CHECK_SIZE(s_game_results_machine, 11);
CHECK_OFFSET(s_game_results_machine, is_host, 8);

/* Each snapshot occupies 0x4cc0 bytes. The game treats each 4 by 4 array as 16 consecutive slots.
   The players and groups belong to players. The entries and counters belong to teams. */
struct s_game_results_snapshot
{
	// In each player row, medals follow the ordinary statistics. A flag word precedes
	// the seven counters of each damage category.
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
	s_game_results_player_view players[4][4];
	s_game_results_team_entry entries[4][4];
	s_game_results_counter groups[k_results_slot_count][k_results_player_stride];
	s_game_results_counter pairs[k_results_slot_count][k_results_slot_count][k_results_pair_statistics];
	s_game_results_counter counters[k_results_slot_count][45];
	s_game_results_machine addresses[4][4];
};

/* A partial player update carries only the active flag and the standing stored in view.standing.
   A partial team update also carries the score. Other changes require the full record. */
struct s_game_results_player_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_player_view view;
};

struct s_entry_update
{
	byte changed;
	byte full;
	byte unknown02[2];
	s_game_results_team_entry entry;
};

struct s_counters_update
{
	byte flag;
	byte unknown01;
	s_game_results_counter counters[k_results_statistic_count];
};

/* Each player has 45 statistics and 32 medal counts. Damage categories start eight counters
   apart in the snapshot, but the update carries only seven counters per category. */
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

struct s_pair_update
{
	byte flag;
	byte unknown01;
	s_game_results_counter counters[k_results_pair_statistics];
};

struct s_address_update
{
	byte flag;
	s_game_results_machine address;
};

/* Only final results carry an end time. Applying an update leaves the snapshot's has_end_time intact. */
struct s_game_results_update
{
	byte has_start_time;
	byte unknown01[3];
	dword start_time;
	byte is_final;
	byte unknown09[3];
	dword end_time;
	s_game_results_player_update players[4][4];
	s_entry_update entries[4][4];
	s_counter_group_update groups[k_results_slot_count];
	s_pair_update pairs[k_results_slot_count][k_results_slot_count];
	s_counters_update counters[k_results_slot_count];
	s_address_update addresses[4][4];
};

/* Each flag marks a recorded start or end time in seconds. */
struct s_flagged_value
{
	byte flag;
	byte unknown01[3];
	dword value;
};

/* Both times share the header just before the player records. */
#define g_game_results_began_at (*(s_flagged_value *)(g_game_results_player_records.match_header + 0x20))
#define g_game_results_ended_at (*(s_flagged_value *)(g_game_results_player_records.match_header + 0x28))

#include "game_results_object.h"

#endif
