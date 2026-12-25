/* Carries the players and machines of the running game over into the options of the next one, as when a
   campaign goes on to its next level. */

#ifndef GAME_OPTIONS_PLAYERS_H
#define GAME_OPTIONS_PLAYERS_H

struct s_player_settings_snapshot;

void __fastcall game_options_store_players(s_player_settings_snapshot *snapshot);

#endif
