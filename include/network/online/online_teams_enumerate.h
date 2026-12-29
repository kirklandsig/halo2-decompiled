/* The online task that lists the teams (clans) a user belongs to. */

#ifndef ONLINE_TEAMS_ENUMERATE_H
#define ONLINE_TEAMS_ENUMERATE_H

#include <xtl.h>
#include <xonline.h>

/* Use the signed-in controller to look up the clans of xuid, which can belong to another player.
   Return the task index for online_teams_enumerate_get_results and online_team_get_details,
   or NONE if the request could not start. */
long __fastcall online_teams_enumerate(long controller_index, XUID const *xuid);

#endif
