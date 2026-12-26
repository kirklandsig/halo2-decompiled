/* The statistics screen that opens after a multiplayer game, and that the lobby opens again for the last
   game. */

#ifndef POSTGAME_STATISTICS_H
#define POSTGAME_STATISTICS_H

class c_ui_screen;
struct s_screen_parameters;

/* Counts for the sorted rows in postgame_statistics_storage.h. */
extern long g_postgame_player_count;
extern long g_postgame_team_count;

/* With no active game engine the previous report stays intact. Otherwise rebuilds the rows
   from the final results, leaving both lists empty if the results are invalid or unfinished. */
void __fastcall postgame_statistics_build_rows();

/* Queues and returns the end-of-game report, or returns null if allocation fails. */
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters);

/* Queues the last report for review in the lobby, without voice icons or online actions.
   Returns the screen or null if allocation fails. */
c_ui_screen *__stdcall postgame_last_game_statistics_screen_load(s_screen_parameters *parameters);

#endif
