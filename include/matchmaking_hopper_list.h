/* Each matchmaking hopper defines who can play together, when a match can start and which maps and game
   variants the host can choose. */

#ifndef MATCHMAKING_HOPPER_LIST_H
#define MATCHMAKING_HOPPER_LIST_H

#include "base_definitions.h"

enum { k_matchmaking_hopper_map_block_size = 0x15cb8 };

struct s_matchmaking_hopper;
struct s_matchmaking_hopper_map_block;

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

/* The lowest rating that can meet a player with this one, from 0 to 127. */
long __fastcall matchmaking_hopper_lowest_matched_rating(long rating, s_matchmaking_hopper *hopper);

/* Milliseconds to wait for more players. A full game starts immediately. Counts outside the player limits give
   k_matchmaking_hopper_no_start. */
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

/* Only the hopper descriptions stay in memory. The caller must supply a slot from 0 to 15 to locate the
   corresponding map block on disk. */
bool __fastcall matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block);

/* The name and description use the current language. Their UTF-16 buffers hold 16 and 128 code units
   respectively. Both functions return false and leave the buffer alone for an invalid slot. */
bool __fastcall matchmaking_hopper_get_name(long index, word *name);

bool __fastcall matchmaking_hopper_get_description(long index, word *description);

/* Returns an e_hopper_map_status, checking the maps on the first query. NONE gives unknown. Other invalid
   indices give _hopper_map_status_invalid_hopper. */
long __fastcall matchmaking_hopper_get_map_status(long index);

/* Selects a local map by weight and copies its ID and game variant to the caller. Returns false without
   changing either output if the block cannot be read or no map is selected. */
bool __fastcall matchmaking_hopper_choose_map(long index, long *map_id, byte *settings);

#endif
