/* The online task that lists the teams (clans) a user belongs to. */

#ifndef ONLINE_TEAMS_ENUMERATE_H
#define ONLINE_TEAMS_ENUMERATE_H

#include <xtl.h>
#include <xonline.h>

/* Starts the task and returns its index, or NONE. The results come from online_teams_enumerate_get_results
   and online_team_get_details. */
long __fastcall online_teams_enumerate(long controller_index, XUID const *xuid);

#endif
