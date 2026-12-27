// @flags /O2 /Gr
/* The online task that lists the teams (clans) a user belongs to. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_tasks.h"
#include "online_teams_enumerate.h"

// Starts an online task for the signed-in controller to list the teams of the user named by xuid, who may
// be another player. Returns the task index or NONE. Read the teams with online_teams_enumerate_get_results
// and their details with online_team_get_details.
// @retail 0xabc70
long online_teams_enumerate(long controller_index, XUID const *xuid)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);

		if (task)
		{
			if (SUCCEEDED(XOnlineTeamEnumerateByUserXUID(controller_index, *xuid, NULL,
				(XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_teams_enumerate;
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
