/* Groups teams into two sides for AI clumps and vocalization queues. */

#ifndef AI_TEAM_SIDES_H
#define AI_TEAM_SIDES_H

enum
{
	k_ai_player_team = 1,
	_ai_side_player = 0,
	_ai_side_other = 1,
	k_ai_side_count = 2
};

/* Returns 0 for team 1 and 1 for NONE. Other teams get 0 if allied with team 1 in campaign or
   if they do not oppose it in multiplayer. Otherwise they get 1. */
long __declspec(noinline) ai_team_get_side(short team);

#endif
