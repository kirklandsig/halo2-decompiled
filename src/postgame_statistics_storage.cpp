// @flags /O1 /Ob0 /Gr /GL-
/* The rows of the postgame statistics screen, 16 players and 16 teams. They have a file of their own, apart
   from the constructors in postgame_statistics.cpp, to match the original's code. */
#include "postgame_statistics_storage.h"

s_postgame_player g_postgame_players[16];
s_postgame_team g_postgame_teams[16];
