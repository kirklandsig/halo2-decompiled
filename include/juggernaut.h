/* In Juggernaut, a player takes the role by killing a juggernaut and scores points by killing players
   without the role. */

#ifndef JUGGERNAUT_H
#define JUGGERNAUT_H

struct s_juggernaut_globals;

extern s_juggernaut_globals *g_juggernaut_globals;

/* Tests the role bit for a player slot. The caller supplies the slot without its salt. */
bool __fastcall juggernaut_is(short player_index);

#endif
