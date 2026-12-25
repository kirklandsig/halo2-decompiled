/* Each matchmaking hopper defines who can play together, when a match can start and which maps and game
   variants the host can choose. */

#ifndef MATCHMAKING_HOPPER_LIST_H
#define MATCHMAKING_HOPPER_LIST_H

#include "base_definitions.h"

struct s_matchmaking_hopper;
struct s_matchmaking_hopper_map_block;
enum { k_matchmaking_hopper_map_block_size = 0x15cb8 };

/* Types 1 and 2 set limits for the whole game. Types 3 through 5 set limits per team. */
long __fastcall matchmaking_hopper_get_minimum_players(s_matchmaking_hopper* p);

long __fastcall matchmaking_hopper_get_player_capacity(s_matchmaking_hopper* p);

/* Both team size limits are one for games without teams. */
long __fastcall matchmaking_hopper_minimum_team_size(s_matchmaking_hopper* p);

long __fastcall matchmaking_hopper_maximum_team_size(s_matchmaking_hopper* p);

/* A party forms a team of its own in type 5 and optionally in type 4. Both limits are zero when the hopper
   has no such teams. */
long __fastcall matchmaking_hopper_maximum_party_team(s_matchmaking_hopper* p);

long __fastcall matchmaking_hopper_minimum_party_team(s_matchmaking_hopper* p);

/* Type 3 uses a flag to allow a difference of one player. Types 4 and 5 store the allowed difference. */
long __fastcall matchmaking_hopper_get_maximum_imbalance(s_matchmaking_hopper* p);

/* Games without teams report NONE for the team count. */
long __fastcall matchmaking_hopper_get_team_count(s_matchmaking_hopper* p);

bool __fastcall matchmaking_hopper_is_party_limited(s_matchmaking_hopper* p);

/* In these hoppers one party can fill the entire game. */
bool __fastcall matchmaking_hopper_allows_any_party(s_matchmaking_hopper* p);

bool __fastcall matchmaking_hopper_has_teams(s_matchmaking_hopper* p);
bool __fastcall matchmaking_hopper_has_party_teams(s_matchmaking_hopper* p);

/* The count parameter is a rating from 0 to 127. The search works down from that rating while the upper
   limit of the next lower rating still includes it. */
long __fastcall matchmaking_hopper_lowest_matched_rating(long count, s_matchmaking_hopper *p);

long __fastcall matchmaking_hopper_get_start_delay(s_matchmaking_hopper *p, long place);

/* Type 2 admits solo players only. Type 4 sets a separate party cap and type 5 caps a party at one team. */
long __fastcall matchmaking_hopper_maximum_party_size(s_matchmaking_hopper *p);

bool __fastcall matchmaking_hopper_index_is_valid(long index);
bool __fastcall matchmaking_is_available(void);

/* State 1 includes time in the queue. The optional progress value runs from zero to one. */
bool __fastcall matchmaking_hopper_file_is_downloading(real *progress);

/* The menu compares this threshold with the controller's access level. An invalid hopper returns zero. */
long __fastcall matchmaking_hopper_get_required_level(long index);

/* This flag lets the menu list a hopper even when the player's access level is too low. */
bool __fastcall matchmaking_hopper_is_always_listed(long index);

/* Only the hopper descriptions stay in memory. The caller must supply a slot from 0 to 15 to locate the
   corresponding map block on disk. */
bool __fastcall matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block);

/* The menu reads the hopper name and description in the current language. Its UTF-16 buffers hold 16 and
   128 code units respectively. */
bool __fastcall matchmaking_hopper_get_name(long index, word *name);

bool __fastcall matchmaking_hopper_get_description(long index, word *description);

/* The first query checks the maps. An index of NONE returns 0. Other invalid choices return 3. */
long __fastcall matchmaking_hopper_get_map_status(long index);

/* The host draws a map and its game settings together. */
bool __fastcall matchmaking_hopper_choose_map(long index, long *map_id, byte *settings);

#endif
