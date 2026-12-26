/* Each matchmaking hopper defines who can play together, when a match can start and which maps and game
   variants the host can choose. */

#ifndef MATCHMAKING_HOPPER_LIST_H
#define MATCHMAKING_HOPPER_LIST_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "languages.h"
#include "saved_game_variant_types.h"

enum
{
	k_matchmaking_hopper_map_block_size = 0x15cb8,
	k_hopper_map_limit = 100,
	k_hopper_map_name_length = 32
};

struct s_matchmaking_hopper;

/* A map with the rules to play on it (s_game_variant), and how often it is drawn in relation to the others */
struct s_matchmaking_hopper_map_entry
{
	long unknown000;
	long map_id;
	char names[k_language_count][k_hopper_map_name_length * sizeof(wchar_t)];
	long weight;
	byte settings[k_game_variant_size];
};
CHECK_SIZE(s_matchmaking_hopper_map_entry, 0x37c);

struct s_matchmaking_hopper_map_block
{
	byte unknown0000[0x44];
	long map_count;
	s_matchmaking_hopper_map_entry maps[k_hopper_map_limit];
};
CHECK_SIZE(s_matchmaking_hopper_map_block, k_matchmaking_hopper_map_block_size);

/* Player limits cover the whole match. Each team limit is multiplied by the number of teams. */
long __fastcall matchmaking_hopper_get_minimum_players(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_get_player_capacity(s_matchmaking_hopper *hopper);

/* Both team size limits are one for games without teams. */
long __fastcall matchmaking_hopper_minimum_team_size(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_maximum_team_size(s_matchmaking_hopper *hopper);

/* The size of a party that forms a team of its own. Both limits are zero when the hopper has no such teams. */
long __fastcall matchmaking_hopper_maximum_party_team(s_matchmaking_hopper *hopper);

long __fastcall matchmaking_hopper_minimum_party_team(s_matchmaking_hopper *hopper);

/* Largest allowed difference in team sizes. Games without teams return zero. Unrestricted teams allow zero or
   one. */
long __fastcall matchmaking_hopper_get_maximum_imbalance(s_matchmaking_hopper *hopper);

/* Games without teams report NONE for the team count. */
long __fastcall matchmaking_hopper_get_team_count(s_matchmaking_hopper *hopper);

/* Solo games, games with party limits and games where a party forms a team restrict party size. */
bool __fastcall matchmaking_hopper_is_party_limited(s_matchmaking_hopper *hopper);

/* In these hoppers one party can fill the entire game. */
bool __fastcall matchmaking_hopper_allows_any_party(s_matchmaking_hopper *hopper);

bool __fastcall matchmaking_hopper_has_teams(s_matchmaking_hopper *hopper);

/* True when the rules let a party form a team of its own. */
bool __fastcall matchmaking_hopper_has_party_teams(s_matchmaking_hopper *hopper);

/* Supply a level from 0 to 127. Walk down from it until the next lower level's upper limit excludes it.
   Return the lowest level reached. */
long __fastcall matchmaking_hopper_lowest_matched_level(long level, s_matchmaking_hopper *hopper);

/* Milliseconds to wait for more players since the roster last reached a new high. A full game has zero
   delay. Counts outside the player limits give k_matchmaking_hopper_no_start. */
long __fastcall matchmaking_hopper_get_start_delay(s_matchmaking_hopper *hopper, long player_count);

/* Largest party allowed to join. Solo games allow one player, unrestricted games allow a full match and other
   hoppers use the party or team limit. */
long __fastcall matchmaking_hopper_maximum_party_size(s_matchmaking_hopper *hopper);

/* Requires a slot from 0 to 15, an available list and valid rules in that slot. */
bool __fastcall matchmaking_hopper_index_is_valid(long index);

/* True once the hopper request has data. Individual slots still need validation. */
bool __fastcall matchmaking_is_available(void);

/* Queued requests count as downloads. Only a pending request asks for the optional progress fraction (0 to 1). */
bool __fastcall matchmaking_hopper_file_is_downloading(real *progress);

/* The menu compares this threshold with the controller's access level. An invalid hopper returns zero. */
long __fastcall matchmaking_hopper_get_required_level(long index);

/* Allows listing below the required access level. An invalid hopper returns false. */
bool __fastcall matchmaking_hopper_is_always_listed(long index);

/* The hopper rules and text stay in memory. The maps and variants are read from disk. Supply a slot from
   0 to 15 and room for k_matchmaking_hopper_map_block_size bytes. Returns false if the list is unavailable,
   the hopper is invalid or the file cannot be opened, positioned or read. */
bool __fastcall matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block);

/* The name and description use the current language. Their UTF-16 buffers hold 16 and 128 code units
   respectively. Both functions return false and leave the buffer alone for an invalid slot. */
bool __fastcall matchmaking_hopper_get_name(long index, word *name);

bool __fastcall matchmaking_hopper_get_description(long index, word *description);

/* Returns the cached e_hopper_map_status. An unknown status triggers a check of every map in the hopper.
   An unreadable map block counts as missing maps. NONE gives unknown. Other invalid indices give
   _hopper_map_status_invalid_hopper. */
long __fastcall matchmaking_hopper_get_map_status(long index);

/* Supply a slot from 0 to 15 and room for k_game_variant_size bytes in settings. The draw gives missing
   maps zero weight and limits each available map's weight to 1 through 1000. Returns the chosen map ID
   and variant through the outputs. A failed read or draw returns false and leaves both outputs unchanged. */
bool __fastcall matchmaking_hopper_choose_map(long index, long *map_id, byte *settings);

#endif
