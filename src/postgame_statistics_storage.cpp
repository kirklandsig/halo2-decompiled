// @flags /O1 /Ob0 /Gr /GL-
/* Retail startup passes the out-of-line constructors to the array iterator. */
#include "postgame_statistics_storage.h"

s_postgame_player g_postgame_players[16];
s_postgame_team g_postgame_teams[16];
