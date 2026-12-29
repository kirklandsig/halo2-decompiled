/* The statistics screen that opens after a multiplayer game, and that the lobby opens again for the last
   game. */

#ifndef POSTGAME_STATISTICS_H
#define POSTGAME_STATISTICS_H

class c_ui_screen;
struct s_screen_parameters;

/* Counts for the sorted rows in postgame_statistics_storage.h. */
extern long g_postgame_player_count;
extern long g_postgame_team_count;

/* Builds the player and team rows of the report from the final results of the game. Both lists come out
   empty if the results are invalid or unfinished. With no active game engine the previous report
   stays intact. */
void __fastcall postgame_statistics_build_rows();

/* Creates the end-of-game report and queues it in the requested window. Returns the screen, or null if
   allocation fails. If no window fits the request, the screen is freed at once and the pointer
   returned is no longer valid. */
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters);

/* Queues the last report for review in the lobby, without voice icons or online actions.
   Returns the screen, or null if allocation fails. If no window fits the request, the screen is freed
   at once and the pointer returned is no longer valid. */
c_ui_screen *__stdcall postgame_last_game_statistics_screen_load(s_screen_parameters *parameters);

#endif
