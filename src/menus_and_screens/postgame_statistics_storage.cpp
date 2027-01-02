// @flags /O1 /Ob0 /Gr /GL-
/* postgame_statistics_build_rows stores up to 16 players in standings order.
   In team games it also fills the team rows, which have the same capacity. */
#include "postgame_statistics_storage.h"

s_postgame_player g_postgame_players[k_postgame_row_limit];
s_postgame_team g_postgame_teams[k_postgame_row_limit];
