/* In Juggernaut, a player takes the role by killing a juggernaut and scores points by killing players
   without the role. */

#ifndef JUGGERNAUT_H
#define JUGGERNAUT_H

struct s_juggernaut_globals;

/* The round state holds a mask of juggernauts and a mask of their teams. Clients rebuild the team mask. */
extern s_juggernaut_globals *g_juggernaut_globals;

/* Returns true if the player is a juggernaut. Supply a slot from 0 to 15 without its salt. */
bool __fastcall juggernaut_is(short player_index);

#endif
