/* A campaign for three or four players on one screen (campaign_players.cpp). The original game takes two at most; a
   player on a PC can ask for more (HALO2_PORT_CAMPAIGN_PLAYERS). Nothing here is in the matching build. */

#ifndef CAMPAIGN_PLAYERS_H
#define CAMPAIGN_PLAYERS_H

#if GAME_BUILD

#define MAXIMUM_CAMPAIGN_PLAYERS 4

/* How many players one screen's campaign takes: 2 unless the setting says 3 or 4. port/runtime/console.c answers; in
   a program without the port the answer is the original's. */
#ifdef PORT_CAMPAIGN_PLAYERS
extern "C" long __cdecl port_campaign_players(void) PORT_C_LABEL("port_campaign_players");
#else
inline long port_campaign_players(void) { return 2; }
#endif

/* Whether this is a campaign with more players than the levels are made for. */
bool __fastcall campaign_has_extra_players();

/* How many players the AI has something to keep about: two, or four in such a campaign (g_ai_player_records). */
long __fastcall campaign_ai_player_count();

/* the start of a level */
long __fastcall campaign_find_unit_to_start_beside(long player_index);
bool __fastcall campaign_start_beside_teammate(long player_index);

/* the players whom scripts know, and who goes with them */
bool __fastcall campaign_list_player_units(long list_index);
long __fastcall campaign_script_partner(long unit_index);
void __fastcall campaign_player_follows_to_flag(long follower_unit, long placed_unit, short flag_index);
void __fastcall campaign_players_hide_with_unit(long unit_index, bool hidden);

/* players kept back without their unit */
bool __fastcall campaign_unit_is_kept(long unit_index);
bool __fastcall campaign_player_has_fallen(long player_index);
void __fastcall campaign_release_kept_unit(long player_index);
void __fastcall campaign_retry_placement();
void __fastcall campaign_players_wait_for_rider(long rider_index);
bool __fastcall campaign_all_players_ride();

#endif

#endif
