#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "globals.h"
#include "online_tasks.h"

// @flags /O2 /Gr

/* ONLINE_TEAMS_ENUMERATE.CPP: the online task that enumerates the teams (clans) of a
   signed-in user */

// Starts the online task that lists the teams of a user; returns its index, or -1.
// @retail 0xabc70
long online_teams_enumerate(long controller_index, XUID const *xuid)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);

		if (task)
		{
			if (SUCCEEDED(XOnlineTeamEnumerateByUserXUID(controller_index, *xuid, NULL, (XONLINETASK_HANDLE *)&task->handle)))
			{
				task->flags = 1;
				task->type = 0x17;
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
