/* Functions that read the rules, text and maps of matchmaking hoppers. Each hopper, a playlist, defines who can play
   together, when a match can start and which maps and game variants the host can choose.
   The functions up to matchmaking_hopper_maximum_party_size take the record of a hopper. Most of the others take its
   slot in the loaded list. matchmaking_hopper.h has the record, the hopper types and e_hopper_map_status. */

#ifndef MATCHMAKING_HOPPER_LIST_H
#define MATCHMAKING_HOPPER_LIST_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "languages.h"
#include "game_variant_validation.h"

enum
{
	k_matchmaking_hopper_map_block_size = 0x15cb8,
	k_hopper_map_limit = 100,
	k_hopper_map_name_length = 32
};

struct s_matchmaking_hopper;

/* A map with the rules to play on it (s_game_variant), and how often it is drawn in relation to the others.
   names holds a UTF-16 map name for each language. */
struct s_matchmaking_hopper_map_entry
{
	long unknown000;
	long map_id;
	char names[k_language_count][k_hopper_map_name_length * sizeof(wchar_t)];
	long weight;
	union
	{
		byte settings[k_game_variant_size];  /* copied as a whole when the host draws this map */
		s_game_variant variant;
	};
};
CHECK_SIZE(s_matchmaking_hopper_map_entry, 0x37c);

/* The maps of one hopper as they stand in the cache file. The host draws among the first map_count entries. */
struct s_matchmaking_hopper_map_block
{
	byte unknown0000[0x44];
	long map_count;
	s_matchmaking_hopper_map_entry maps[k_hopper_map_limit];
};
CHECK_SIZE(s_matchmaking_hopper_map_block, k_matchmaking_hopper_map_block_size);

/* Return the fewest and the most players of a whole match. With teams, each team limit is multiplied by the number
   of teams. */
long __fastcall matchmaking_hopper_get_minimum_players(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_get_player_capacity(s_matchmaking_hopper *hopper);

/* Return the fewest and the most players of one team. Both limits are one for games without teams. */
long __fastcall matchmaking_hopper_minimum_team_size(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_maximum_team_size(s_matchmaking_hopper *hopper);

/* Return the largest and the smallest size of a party that forms a team of its own. Both limits are zero when the
   hopper has no such teams. */
long __fastcall matchmaking_hopper_maximum_party_team(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_minimum_party_team(s_matchmaking_hopper *hopper);

/* Largest allowed difference in team sizes. Games without teams return zero. Unrestricted teams allow zero or
   one. */
long __fastcall matchmaking_hopper_get_maximum_imbalance(s_matchmaking_hopper *hopper);

/* Returns the number of teams, or NONE for games without teams. */
long __fastcall matchmaking_hopper_get_team_count(s_matchmaking_hopper *hopper);

/* Returns true when the rules restrict party size. Players must join alone, obey explicit party limits
   or bring a party that forms a team of its own. */
bool __fastcall matchmaking_hopper_is_party_limited(s_matchmaking_hopper *hopper);

/* True when a party of any size can join, up to one that fills the entire game. */
bool __fastcall matchmaking_hopper_allows_any_party(s_matchmaking_hopper *hopper);

/* True for games with teams. */
bool __fastcall matchmaking_hopper_has_teams(s_matchmaking_hopper *hopper);

/* True when the rules let a party form a team of its own. */
bool __fastcall matchmaking_hopper_has_party_teams(s_matchmaking_hopper *hopper);

/* Returns the bottom of the continuous range of levels that can play with the given level.
   The given level runs from 0 to 127. The search walks down from it and stops at the first lower
   level whose upper limit excludes it. */
long __fastcall matchmaking_hopper_lowest_matched_level(long level, s_matchmaking_hopper *hopper);

/* Returns the full start delay in milliseconds for the current player count. The host measures the delay
   from the last time the player count reached a new high. A full game has zero delay.
   Counts outside the player limits give k_matchmaking_hopper_no_start. */
long __fastcall matchmaking_hopper_get_start_delay(s_matchmaking_hopper *hopper, long player_count);

/* Returns the largest party allowed to join. The limit is one when players must join alone.
   Unrestricted games allow a party that fills the match. Other hoppers use the party or team limit. */
long __fastcall matchmaking_hopper_maximum_party_size(s_matchmaking_hopper *hopper);

/* Tells whether the slot has a usable hopper: an index from 0 to 15, an available list and valid rules. Any other
   index just returns false. */
bool __fastcall matchmaking_hopper_index_is_valid(long index);

/* True once the list of hoppers is there, downloaded or built in. Individual slots still need validation. */
bool __fastcall matchmaking_is_available(void);

/* True while the hopper list is downloading, including time in the queue. If supplied, progress receives the
   fraction downloaded, from 0 to 1, or zero while waiting or if the task cannot report progress.
   A false result leaves progress unchanged. */
bool __fastcall matchmaking_hopper_file_is_downloading(real *progress);

/* Returns the Bungie.net access level that every player needs, or zero for an invalid hopper. The menu compares it
   with the controller's access level. */
long __fastcall matchmaking_hopper_get_required_level(long index);

/* True when the menu lists the hopper even below the required access level. An invalid hopper returns false. */
bool __fastcall matchmaking_hopper_is_always_listed(long index);

/* Reads one hopper's maps and variants from disk and returns true if the read succeeds and the build
   accepts the map count. Only the hopper rules and text stay in memory. The slot must be from 0 to 15.
   Returns false if the list is unavailable, the hopper is invalid or the file cannot be opened,
   positioned or read. The PC version also rejects counts above k_hopper_map_limit.
   The original accepts any count. */
bool __fastcall matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block);

/* Both functions copy the hopper's text in the current language and return true for a valid slot.
   The UTF-16 buffers hold 16 code units for the name and 128 for the description.
   Both functions return false and leave the buffer alone for an invalid slot. */
bool __fastcall matchmaking_hopper_get_name(long index, word *name);

bool __fastcall matchmaking_hopper_get_description(long index, word *description);

/* Returns the cached e_hopper_map_status. An unknown status triggers a check of every map in the hopper.
   An unreadable map block counts as missing maps. NONE gives unknown. Other invalid indices give
   _hopper_map_status_invalid_hopper. */
long __fastcall matchmaking_hopper_get_map_status(long index);

/* Draws a map and its game variant for a match and returns true if it fills both outputs.
   The slot must be from 0 to 15, and settings needs room for k_game_variant_size bytes.
   The draw gives missing maps zero weight and limits each available map's weight to 1 through 1000.
   A failed read or draw returns false and leaves both outputs unchanged. */
bool __fastcall matchmaking_hopper_choose_map(long index, long *map_id, byte *settings);

#endif
