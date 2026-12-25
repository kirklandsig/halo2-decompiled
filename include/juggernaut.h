/* In Juggernaut, a player takes the role by killing a juggernaut and scores points by killing players
   without the role. */

#ifndef JUGGERNAUT_H
#define JUGGERNAUT_H

struct s_juggernaut_globals;

bool __fastcall juggernaut_is(short player_index);

extern s_juggernaut_globals *g_juggernaut_globals;

#endif
