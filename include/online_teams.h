/* The requests that manage clans, which Xbox Live calls teams. Requests to change a clan or list
   its members return a task index, or NONE if signed out or the request could not start.
   online_teams.cpp also defines online_team_create, online_team_member_set_rank,
   online_team_get_details and online_team_member_get_details. The files that call these four
   declare them. */

#ifndef ONLINE_TEAMS_H
#define ONLINE_TEAMS_H

#include <xtl.h>
#include <xonline.h>
#include "online_player_status_texts.h"

/* The service's privilege bits (dwPrivileges) for each e_clan_rank in online_player_status_texts.h.
   The lowest rank has no privileges. The right to invite adds k_clan_member_privileges.
   The right to change members adds the next mask too. A leader gets every bit. */
#define k_clan_member_privileges 0x10
#define k_clan_change_members_privileges 0xc
#define k_clan_all_privileges 0xffffffff

enum { k_clan_maximum_members = 100 };

enum e_clan_invite_answer
{
	_clan_invite_answer_no,
	_clan_invite_answer_yes,
	_clan_invite_answer_never
};

/* Disband the clan identified by team. */
long __fastcall online_team_delete(XUID const *team, long controller_index);

/* Answers the invitation to a clan with an e_clan_invite_answer. */
long __fastcall online_team_answer_recruit(XUID const *team, long controller_index, long answer);

/* Remove a member, leave the clan by supplying the user's own ID, or cancel a pending invitation
   by supplying the recruit's ID. */
long __fastcall online_team_member_remove(long controller_index, XUID const *team, XUID const *member);

/* Get the IDs of the clans a user belongs to, including partial results.
   Pass the task index from online_teams_enumerate in online_teams_enumerate.h.
   Supply the capacity of teams in count. Receive the number available so far,
   or zero while disconnected or without results. */
void __fastcall online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);

/* Start a request for the members of one clan. Return the task index, or NONE if the request cannot
   start. online_team_members_enumerate_get_results and online_team_member_get_details take that index.
   Both give results only while connected and once the task has finished without failing. */
long __fastcall online_team_members_enumerate(long controller_index, XUID const *team);

/* Get the account IDs of one clan's members. Supply the capacity of members in count.
   Receive zero until the task finishes successfully and the console is connected,
   then the number of members returned. */
void __fastcall online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members);

#endif
