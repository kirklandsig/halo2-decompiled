// @flags /O2 /Ob1 /Gr
/* The mute lists that the online service keeps for each signed-in user: reading them, changing them and
   looking a player up. The file also holds a few short queries on the state of a game session. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "online_tasks.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include <string.h>

/* the task that starts the mute list service, and for each controller the task that reads its list, the muted
   users and their number (NONE until the list is read) */
struct s_online_mutelist_globals
{
	long startup_task;
	long tasks[MAXIMUM_PLAYERS_PER_MACHINE];
	XONLINE_MUTELISTUSER users[MAXIMUM_PLAYERS_PER_MACHINE][MAX_MUTELISTUSERS];
	long user_counts[MAXIMUM_PLAYERS_PER_MACHINE];
};

s_online_mutelist_globals g_online_mutelist_globals;

// Forgets this controller's list and read task index, plus the shared startup index. No tasks close.
// @retail 0x58a50
void online_mutelist_reset(long controller_index)
{
	g_online_mutelist_globals.startup_task = NONE;
	g_online_mutelist_globals.tasks[controller_index] = NONE;
	memset(g_online_mutelist_globals.users[controller_index], 0,
		sizeof(g_online_mutelist_globals.users[controller_index]));
	g_online_mutelist_globals.user_counts[controller_index] = NONE;
}

// Starts the mute list service through a task, once for all controllers. If that fails, the
// original closes startup_task, which is still NONE here, so the new task stays allocated.
// @retail 0x58a90
void online_mutelist_startup(long controller_index)
{
	if (g_online_mutelist_globals.startup_task == NONE)
	{
		long task_index = online_task_new_if_logged_on();
		if (task_index != NONE)
		{
			s_online_operation_record *task = online_task_from_index(task_index);
			if (task)
			{
				if (SUCCEEDED(XOnlineMutelistStartup(NULL, (PXONLINETASK_HANDLE)&task->handle)))
				{
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_mutelist_startup;
					task->controller_index = controller_index;
					g_online_mutelist_globals.startup_task = task_index;
				}
				else
				{
					online_task_close(g_online_mutelist_globals.startup_task);
					g_online_mutelist_globals.startup_task = NONE;
				}
			}
		}
	}
}

// Clears the cached list only if the controller has a stored read task index. Closes the shared startup
// task when no controller has a read task any more.
// @retail 0x58b00
void online_mutelist_dispose(long controller_index)
{
	long startup_task = g_online_mutelist_globals.startup_task;

	if (g_online_mutelist_globals.tasks[controller_index] != NONE)
	{
		online_task_close(g_online_mutelist_globals.tasks[controller_index]);
		g_online_mutelist_globals.tasks[controller_index] = NONE;
		g_online_mutelist_globals.user_counts[controller_index] = NONE;
		memset(g_online_mutelist_globals.users[controller_index], 0,
			sizeof(g_online_mutelist_globals.users[controller_index]));
	}
	if (startup_task != NONE && !online_task_exists(_online_task_type_mutelist_get, k_online_task_any_controller))
	{
		online_task_close(startup_task);
		g_online_mutelist_globals.startup_task = NONE;
	}
}

// Starts a task that reads a controller's mute list, unless its last one still exists. As in online_mutelist_startup, a failure leaves the new
// task allocated.
// @retail 0x58b70
void online_mutelist_get(long controller_index)
{
	if (g_online_mutelist_globals.tasks[controller_index] == NONE ||
		!online_task_from_index(g_online_mutelist_globals.tasks[controller_index]))
	{
		long task_index = online_task_new_if_logged_on();
		if (task_index != NONE)
		{
			s_online_operation_record *task = online_task_from_index(task_index);
			if (task)
			{
				g_online_mutelist_globals.user_counts[controller_index] = NONE;
				if (SUCCEEDED(XOnlineMutelistGet(controller_index, MAX_MUTELISTUSERS, NULL,
					(PXONLINETASK_HANDLE)&task->handle,
					g_online_mutelist_globals.users[controller_index],
						(DWORD *)&g_online_mutelist_globals.user_counts[controller_index])))
				{
					task->controller_index = controller_index;
					task->flags = _online_task_started_flag | _online_task_closes_itself_flag;
					task->type = _online_task_type_mutelist_get;
					g_online_mutelist_globals.tasks[controller_index] = task_index;
				}
				else
				{
					online_task_close(g_online_mutelist_globals.tasks[controller_index]);
					g_online_mutelist_globals.tasks[controller_index] = NONE;
				}
			}
		}
	}
}

// Mutes a user and reads the list again; does nothing until the list has been read once.
// @retail 0x58c10
void online_mutelist_add(long controller_index, const XUID *xuid)
{
	long count = g_online_mutelist_globals.user_counts[controller_index];

	if (online_logon_connected() && count != NONE && SUCCEEDED(XOnlineMutelistAdd(controller_index, *xuid)))
		online_mutelist_get(controller_index);
}

// Takes a user off the mute list and reads the list again; does nothing until the list has been read once.
// @retail 0x58c60
void online_mutelist_remove(long controller_index, const XUID *xuid)
{
	long count = g_online_mutelist_globals.user_counts[controller_index];

	if (online_logon_connected() && count != NONE && SUCCEEDED(XOnlineMutelistRemove(controller_index, *xuid)))
		online_mutelist_get(controller_index);
}

// Tells whether the user on this controller has muted a player.
// @retail 0x58cb0
bool online_mutelist_contains(long controller_index, const XUID *xuid)
{
	bool result = false;
	long count = g_online_mutelist_globals.user_counts[controller_index];
	if (count != NONE && TEST_FIELD_BIT(g_player_slots[controller_index].is_live_user))
	{
		for (long i = 0; i < count; i++)
		{
			if (memcmp(xuid, &g_online_mutelist_globals.users[controller_index][i].xuid, sizeof(*xuid)) == 0)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

// Tells whether this machine hosts the session, also while it hands the hosting over or leaves.
// @retail 0x58d20
inline bool c_network_game_session::is_session_host()
{
	bool result = false;
	long session_state = state;
	if (SESSION_STATE_IS_HOSTING(session_state))
	{
		result = true;
	}
	else
	{
		/* The original stores the state here without using it. */
		volatile long unused = session_state;
	}
	return result;
}

// Tells whether this machine is the leader of the established session.
// @retail 0x58d50
inline bool network_session_local_is_leader(c_network_game_session *session)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		result = session->local_member_index == session->leader_index;
	}
	return result;
}

// Tells whether the session is running with this machine in it, as host or as member.
// @retail 0x58d70
inline bool network_session_is_established(c_network_game_session *session)
{
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		return true;
	}
	return false;
}

/* Constructs the session manager; its states and its client have constructors of their own. */
// @retail 0x58e70
s_session_states::s_session_states()
{
}
