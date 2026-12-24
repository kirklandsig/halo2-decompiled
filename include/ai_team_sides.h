/* Groups teams into two sides for AI clumps and vocalization queues. */

#ifndef AI_TEAM_SIDES_H
#define AI_TEAM_SIDES_H

/* Returns 0 for team 1 and 1 for NONE. Other teams get 0 if allied with team 1 in campaign or
   if they do not oppose it in multiplayer. Otherwise they get 1. */
long __declspec(noinline) ai_team_get_side(short team);

#endif
