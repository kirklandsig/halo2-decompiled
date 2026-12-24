/* Tells on which side of the campaign a team is. */

#ifndef AI_TEAM_SIDES_H
#define AI_TEAM_SIDES_H

/* 0 when the team is the player's (1) or allied to it, else 1 */
long __declspec(noinline) ai_team_get_side(short team);

#endif
