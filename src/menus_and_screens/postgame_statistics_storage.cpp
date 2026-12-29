// @flags /O1 /Ob0 /Gr /GL-
/* The postgame statistics screen has 16 player rows and 16 team rows.
   postgame_statistics_build_rows fills them in standings order from the final results. */
#include "postgame_statistics_storage.h"

s_postgame_player g_postgame_players[k_postgame_row_limit];
s_postgame_team g_postgame_teams[k_postgame_row_limit];
