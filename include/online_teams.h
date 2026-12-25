/* The game manages clans through the online service's team requests. */

#ifndef ONLINE_TEAMS_H
#define ONLINE_TEAMS_H

#include <xtl.h>
#include <xonline.h>

long __fastcall online_team_delete(XUID const *team, long controller_index);

/* The invitation accepts three answers. Use 0 for no, 1 for yes and 2 for never. */
long __fastcall online_team_answer_recruit(XUID const *team, long controller_index, long answer);

long __fastcall online_team_member_remove(long controller_index, XUID const *team, XUID const *member);
void __fastcall online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);

/* Use the returned task index for online_team_members_enumerate_get_results and
   online_team_member_get_details. Both read results only at poll status 2. */
long __fastcall online_team_members_enumerate(long controller_index, XUID const *team);

void __fastcall online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members);

#endif
