// @flags /O2 /Gr
/* The game manages clans through the online service's team requests. Each request needs a connected
   user and returns a task index or NONE. To list a user's clans, start with online_teams_enumerate
   in online_teams_enumerate.cpp and read the results here with online_teams_enumerate_get_results.
   To list one clan's members, start with online_team_members_enumerate here.
   Team lists can supply results while the task runs, but member lists require successful completion. */

#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "online_tasks.h"
#include "online_teams.h"

enum
{
	// Only the combinations required for each rank are known.
	k_clan_leader_privilege_1 = 1,
	k_clan_leader_privilege_2 = 2,
	k_clan_change_members_privilege_1 = 4,
	k_clan_change_members_privilege_2 = 8
};

/* Returns the task, or null for NONE, a free slot or a slot whose task has another salt. This version of
   online_task_try_get extracts the salt before checking the slot index to match the original's code. */
static inline s_online_operation_record *online_task_try_get_salted(long task_index)
{
	s_online_operation_record *result = 0;

	if (task_index != NONE)
	{
		s_record_pool *tasks = g_online_tasks;
		long index = task_index & k_online_task_slot_mask;
		long salt = task_index >> k_online_task_salt_shift;

		if (index < tasks->high_water_index)
		{
			byte *record = tasks->data + tasks->size * index;

			if (((s_online_operation_record *)record)->salt != 0 && ((s_online_operation_record *)record)->salt == salt)
			{
				result = (s_online_operation_record *)record;
			}
		}
	}

	return result;
}

// @retail 0xabf10
long online_team_delete(XUID const *team, long controller_index)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);

		if (task)
		{
			if (SUCCEEDED(XOnlineTeamDelete(controller_index, *team, NULL, (XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_delete;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

/* Answers the invitation to a clan with an e_clan_invite_answer. */
// @retail 0xabfa0
long online_team_answer_recruit(XUID const *team, long controller_index, long answer)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get_salted(task_index);

		if (task)
		{
			XONLINE_PEER_ANSWER_TYPE type;

			switch (answer)
			{
			case _clan_invite_answer_no:
				type = XONLINE_PEER_ANSWER_NO;
				break;
			case _clan_invite_answer_yes:
				type = XONLINE_PEER_ANSWER_YES;
				break;
			case _clan_invite_answer_never:
				type = XONLINE_PEER_ANSWER_NEVER;
				break;
			default:
				__assume(0);
			}
			if (SUCCEEDED(XOnlineTeamMemberAnswerRecruit(controller_index, *team, type, NULL,
				(XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_answer_recruit;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

/* Sets a member's rank. The game keeps the e_clan_rank in the member's privileges field, and it is turned
   into the service's privilege bits here. */
// @retail 0xac360
long online_team_member_set_rank(long controller_index, XUID const *team, XONLINE_TEAM_MEMBER const *member)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get_salted(task_index);

		if (task)
		{
			XONLINE_TEAM_MEMBER_PROPERTIES properties = member->TeamMemberProperties;

			properties.dwPrivileges = 0;
			switch (member->TeamMemberProperties.dwPrivileges)
			{
			case _clan_rank_leader:
				properties.dwPrivileges = k_clan_all_privileges;
				break;
			case _clan_rank_may_change_members:
				properties.dwPrivileges |= k_clan_change_members_privileges;
				// Fall through to grant k_clan_member_privileges too.
			case _clan_rank_may_invite:
				properties.dwPrivileges |= k_clan_member_privileges;
			case _clan_rank_lowest:
				break;
			default:
				__assume(0);
			}
			if (SUCCEEDED(XOnlineTeamMemberSetProperties(controller_index, *team, member->xuidTeamMember, &properties,
				NULL, (XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_member_set_rank;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

/* Requests removal of a clan member and returns the task index or NONE.
   Supply the user's own ID to leave the clan or a recruit's ID to cancel an invitation. */
// @retail 0xac050
long online_team_member_remove(long controller_index, XUID const *team, XUID const *member)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);

		if (task)
		{
			if (SUCCEEDED(XOnlineTeamMemberRemove(controller_index, *team, *member, NULL,
				(XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_member_remove;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

// Gets the teams a user belongs to as soon as the task has results. The caller supplies the capacity in count
// and gets back the number of teams found so far.
// @retail 0xabd00
void online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams)
{
	s_online_operation_record *task = online_task_try_get_salted(task_index);
	DWORD result_count = 0;

	if (task && online_logon_connected())
	{
		long status = online_task_poll(task_index);

		if (status == _online_task_has_first_results || online_task_poll(task_index) == _online_task_finished)
		{
			result_count = *count;
			XOnlineTeamEnumerateGetResults((XONLINETASK_HANDLE)task->handle, &result_count, teams);
		}
	}
	*count = result_count;
}

// Gets a team's details as soon as the task has results, even before it finishes. Until then it clears details.
// @retail 0xabdb0
void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details)
{
	s_online_operation_record *task = online_task_try_get_salted(task_index);

	memset(details, 0, sizeof(XONLINE_TEAM));
	if (task && online_logon_connected())
	{
		long status = online_task_poll(task_index);

		if (status == _online_task_has_first_results || online_task_poll(task_index) == _online_task_finished)
		{
			XOnlineTeamGetDetails((XONLINETASK_HANDLE)task->handle, *team, details);
		}
	}
}

// Requests a new team with the user as its first member and every privilege granted to that member.
// @retail 0xabe60
long online_team_create(long controller_index, XONLINE_TEAM_PROPERTIES const *properties)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get_salted(task_index);

		if (task)
		{
			XONLINE_TEAM_MEMBER_PROPERTIES member;

			member.dwPrivileges = k_clan_all_privileges;
			member.TeamMemberDataSize = 0;
			if (SUCCEEDED(XOnlineTeamCreate(controller_index, properties, &member, k_clan_maximum_members, NULL,
				(XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_create;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

/* Starts the task that lists a team's members and returns its index or NONE.
   online_team_members_enumerate_get_results and online_team_member_get_details use that index
   once the task finishes successfully. */
// @retail 0xac110
long online_team_members_enumerate(long controller_index, XUID const *team)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get_salted(task_index);

		if (task)
		{
			// The game always passes 1 as the third argument. What it asks the service for is unknown.
			if (SUCCEEDED(XOnlineTeamMembersEnumerate(controller_index, *team, 1, NULL,
				(XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_team_members_enumerate;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}

	return task_index;
}

// Gets a team's members once the task finishes successfully. The caller supplies the capacity in count
// and gets back the number of members found, or zero until then.
// @retail 0xac1b0
void online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members)
{
	s_online_operation_record *task = online_task_try_get_salted(task_index);
	DWORD result_count = 0;

	if (task && online_logon_connected() && online_task_poll(task_index) == _online_task_finished)
	{
		result_count = *count;
		XOnlineTeamMembersEnumerateGetResults((XONLINETASK_HANDLE)task->handle, &result_count, members);
	}
	*count = result_count;
}

// Gets a team member's details after enumeration finishes, with the clan rank in dwPrivileges.
// A failed lookup leaves the member blank. All five low privileges qualify a leader, even though
// setting the rank grants every privilege.
// @retail 0xac250
void online_team_member_get_details(long task_index, XUID const *user_id, XONLINE_TEAM_MEMBER *member)
{
	s_online_operation_record *task = online_task_try_get_salted(task_index);

	memset(member, 0, sizeof(XONLINE_TEAM_MEMBER));
	if (task && online_logon_connected() && online_task_poll(task_index) == _online_task_finished)
	{
		if (SUCCEEDED(XOnlineTeamMemberGetDetails((XONLINETASK_HANDLE)task->handle, *user_id, member)))
		{
			DWORD privileges = member->TeamMemberProperties.dwPrivileges;

			if ((privileges & k_clan_leader_privilege_1) && (privileges & k_clan_leader_privilege_2) &&
				(privileges & k_clan_change_members_privilege_1) && (privileges & k_clan_change_members_privilege_2) &&
				(privileges & k_clan_member_privileges))
			{
				member->TeamMemberProperties.dwPrivileges = _clan_rank_leader;
			}
			else if ((privileges & k_clan_change_members_privilege_1) && (privileges & k_clan_change_members_privilege_2) &&
				(privileges & k_clan_member_privileges))
			{
				member->TeamMemberProperties.dwPrivileges = _clan_rank_may_change_members;
			}
			else
			{
				if (privileges & k_clan_member_privileges)
					member->TeamMemberProperties.dwPrivileges = _clan_rank_may_invite;
				else
					member->TeamMemberProperties.dwPrivileges = _clan_rank_lowest;
			}
		}
		else
		{
			memset(member, 0, sizeof(XONLINE_TEAM_MEMBER));
		}
	}
}
