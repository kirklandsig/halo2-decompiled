/* The statistics screen that opens after a multiplayer game, and that the lobby opens again for the last
   game. */

#ifndef POSTGAME_STATISTICS_H
#define POSTGAME_STATISTICS_H

class c_ui_screen;
struct s_screen_parameters;

/* Copies the final results of a multiplayer game into the rows of the statistics screen. */
void __fastcall postgame_statistics_build_rows();

/* Creates the statistics screen that opens after a game and queues it in its window. */
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters);

/* Creates the statistics screen that the lobby opens for the last game, without voice icons and online
   actions. */
c_ui_screen *__stdcall postgame_last_game_statistics_screen_load(s_screen_parameters *parameters);

extern long g_postgame_player_count;
extern long g_postgame_team_count;

#endif
