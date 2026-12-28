/* In Juggernaut, a player takes the role by killing a juggernaut and scores points by killing players
   without the role. */

#ifndef JUGGERNAUT_H
#define JUGGERNAUT_H

struct s_juggernaut_globals;

/* The round state holds a mask of juggernauts and a mask of their teams. Clients rebuild the team mask. */
extern s_juggernaut_globals *g_juggernaut_globals;

/* Returns true if the player in this slot is a juggernaut. The slot, from 0 to 15, is the low 16 bits of a player's
   full index. The high 16 bits are the salt, which tells one user of a slot from the next. */
bool __fastcall juggernaut_is(short player_slot);

#endif
