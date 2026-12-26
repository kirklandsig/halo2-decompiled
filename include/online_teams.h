/* The game manages clans through the online service's team requests. */

#ifndef ONLINE_TEAMS_H
#define ONLINE_TEAMS_H

#include <xtl.h>
#include <xonline.h>
#include "online_player_status_texts.h"

/* The service's privilege bits that each e_clan_rank adds to those of the rank below. */
#define k_clan_member_privileges 0x10
#define k_clan_change_members_privileges 0xc
#define k_clan_all_privileges 0xffffffff

enum { k_clan_maximum_members = 100 };

long __fastcall online_team_delete(XUID const *team, long controller_index);

enum e_clan_invite_answer
{
	_clan_invite_answer_no,
	_clan_invite_answer_yes,
	_clan_invite_answer_never
};

/* Answers the invitation to a clan with an e_clan_invite_answer. */
long __fastcall online_team_answer_recruit(XUID const *team, long controller_index, long answer);

long __fastcall online_team_member_remove(long controller_index, XUID const *team, XUID const *member);
void __fastcall online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);

/* Use the returned task index for online_team_members_enumerate_get_results and
   online_team_member_get_details. Both read results only once it is finished. */
long __fastcall online_team_members_enumerate(long controller_index, XUID const *team);

void __fastcall online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members);

#endif
