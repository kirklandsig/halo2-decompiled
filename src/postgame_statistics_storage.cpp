// @flags /O1 /Ob0 /Gr /GL-
/* The postgame statistics screen has room for up to 16 players and 16 teams.
   The arrays stay separate from the constructors in postgame_statistics.cpp to match the original's code. */
#include "postgame_statistics_storage.h"
#include "record_pool.h"

s_postgame_player g_postgame_players[16];
s_postgame_team g_postgame_teams[16];
