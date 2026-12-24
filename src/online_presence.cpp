// @flags /O2 /Gr
/* Watches what other users are doing through an online task (type 33), and keeps a cache of the clan names of
   users that the menus show. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "globals.h"
#include "network_configuration_records.h"
#include <wchar.h>
#include "online_presence_cache.h"

/* the time in milliseconds by which cache entries grow old */
static inline dword presence_cache_time(void)
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

void online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);
void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
long online_teams_enumerate(long controller_index, XUID const *xuid);
long player_slot_find_signed_in(long mode);

// Stores the clan that the running task found for a user, then starts a task for the next user that waits for
// one. A user without a clan, and a failed task, leave an empty name and an id of 0 in the entry.
// @retail 0x8bf70
void presence_name_cache_update(s_presence_name_cache *cache)
{
	if (cache->task_index != NONE)
	{
		long state = online_task_poll(cache->task_index);
		switch (state)
		{
		case 0:
			break;
		case 1:
		case 2:
		{
			DWORD count = 8;
			XUID teams[8];
			online_teams_enumerate_get_results(cache->task_index, &count, teams);
			if ((long)count > 0)
			{
				XONLINE_TEAM details;
				online_team_get_details(cache->task_index, teams, &details);
				wchar_t *name = cache->pending->name;
				wcsncpy(name, details.TeamProperties.wszTeamName, 15);
				name[15] = 0;
				cache->pending->team = teams[0];
			}
			else
			{
				cache->pending->name[0] = 0;
				cache->pending->team.qwUserID = 0;
			}
			cache->pending->time = presence_cache_time();
			cache->pending->state = 3;
			cache->pending = 0;
			online_task_close(cache->task_index);
			cache->task_index = NONE;
			break;
		}
		default:
		{
			cache->pending->name[0] = 0;
			cache->pending->team.qwUserID = 0;
			cache->pending->time = presence_cache_time();
			cache->pending->state = 3;
			cache->pending = 0;
			online_task_close(cache->task_index);
			cache->task_index = NONE;
			break;
		}
		}
	}
	if (cache->task_index == NONE)
	{
		long controller = player_slot_find_signed_in(1);
		if (controller >= 0 && controller < 4)
		{
			for (long i = 0; i < 150; i++)
			{
				if (cache->entries[i].state == 1)
				{
					cache->task_index = online_teams_enumerate(controller, &cache->entries[i].user);
					if (cache->task_index != NONE)
					{
						cache->pending = &cache->entries[i];
						cache->entries[i].state = 2;
					}
					break;
				}
			}
		}
	}
}

// Finds the clan name and id of a user in the cache. If they are missing or too old, it returns false and
// marks an entry (for a new user the oldest one) for presence_name_cache_update to look up. With allow_stale
// an answer of any age is good, and nothing is looked up.
// @retail 0x8c150
bool __stdcall presence_name_cache_find_team(void *cache, long allow_stale, unsigned __int64 *user_id,
	void *name, unsigned __int64 *team_id)
{
	s_presence_name_cache_entry *entries = (s_presence_name_cache_entry *)cache;
	bool found = false;
	bool result = false;
	s_presence_name_cache_entry *oldest = 0;
	*(wchar_t *)name = 0;
	long i = 0;
	do
	{
		s_presence_name_cache_entry *entry = &entries[i];
		if ((!oldest || entry->time < oldest->time) && (entry->state == 3 || entry->state == 0))
			oldest = entry;
		if (user_id && *user_id == entry->user.qwUserID)
		{
			found = true;
			if (entry->state == 3)
			{
				long duration = g_network_configuration.team_cache_expiry_time * 1000;
				if (!allow_stale)
				{
					dword time = entry->time;
					if ((long)(presence_cache_time() - time) > duration)
					{
						entry->state = 1;
						break;
					}
				}
				wcsncpy((wchar_t *)name, entry->name, 15);
				((wchar_t *)name)[15] = 0;
				*(XUID *)team_id = entry->team;
				result = true;
			}
			break;
		}
		i++;
	} while (i < 150);
	if (!allow_stale && !found && oldest)
	{
		oldest->user = *(XUID *)user_id;
		oldest->state = 1;
	}
	return result;
}

/* Turns a user's presence state into the game's friend flags: 1 online, 2 has voice, 4 playing, 8 can be
   joined, 0x10 sent a friend request, 0x80 sent a game invitation (0x40 as well if it is for this title),
   0x200 sent a custom message, 0x400 sent a clan invitation, 0x1000 sent a competition reminder, 0x2000 a
   competition request. */
// @retail 0x8c280
dword online_presence_get_flags(DWORD state, DWORD title_id)
{
	dword flags = 0;
	bool same_title = false;

	if (state & XONLINE_PRESENCE_FLAG_ONLINE)
	{
		if (XOnlineTitleIdIsSameTitle(title_id) && online_logon_connected())
			same_title = true;
		else
			same_title = false;
		flags = 1;
	}
	if (state & XONLINE_PRESENCE_FLAG_JOINABLE)
		flags |= 8;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDREQUEST)
		flags |= 0x10;
	if (state & XONLINE_PRESENCE_FLAG_PLAYING)
		flags |= 4;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDINVITE)
	{
		flags |= 0x80;
		if (same_title)
			flags |= 0x40;
		else
			flags &= ~0x40;
	}
	if (state & XONLINE_PRESENCE_FLAG_VOICE)
		flags |= 2;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDTEAMRECRUIT)
		flags |= 0x400;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREMINDER)
		flags |= 0x1000;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREQUEST)
		flags |= 0x2000;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDTITLECUSTOM)
		flags |= 0x200;
	return flags;
}

// Starts the task (type 33) that watches the presence of other users for a controller, or returns NONE.
// @retail 0x8c320
long online_presence_task_new(DWORD controller_index)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);
		if (task)
		{
			if (SUCCEEDED(XOnlinePresenceInit(controller_index, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = 1;
				task->type = 33;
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

/* The lookup of online_task_try_get without its test for NONE. Written so to match the original's code. */
PRIVATE __forceinline s_online_operation_record *online_task_get_from_pool(long task_index, s_record_pool *pool)
{
 s_online_operation_record *task = 0;
 long slot_index = task_index & 0xffff;
 if (slot_index < pool->high_water_index)
 {
  byte *record = pool->data + pool->size * slot_index;
  short record_salt = *(short *)record;
  if (record_salt != 0 && record_salt == (task_index >> 16)) task = (s_online_operation_record *)record;
 }
 return task;
}

// Adds users to the ones the task watches, under a group id with which online_presence_get_latest reads them.
// @retail 0x8c3a0
void online_presence_add(long task_index, DWORD group_id, DWORD user_count, XUID *users)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE) task = online_task_get_from_pool(task_index, g_online_tasks);

	if (task && online_logon_connected())
		XOnlinePresenceAdd((XONLINETASK_HANDLE)task->handle, group_id, user_count, users);
}

// Sends the request for the added users to the online service.
// @retail 0x8c410
void online_presence_submit(long task_index)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task && online_logon_connected())
		XOnlinePresenceSubmit((XONLINETASK_HANDLE)task->handle);
}

// Reads the presence of a group of watched users. Their state is turned into the game's friend flags; without
// a result all entries are zero.
// @retail 0x8c470
void online_presence_get_latest(long task_index, DWORD group_id, DWORD count, XONLINE_PRESENCE *presences)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	memset(presences, 0, count * sizeof(XONLINE_PRESENCE));
	if (task && online_logon_connected())
	{
		long status = online_task_poll(task_index);
		if ((status == 1 || status == 2) && SUCCEEDED(XOnlinePresenceGetLatest((XONLINETASK_HANDLE)task->handle, group_id, count, presences)))
		{
			for (DWORD i = 0; i < count; i++)
				presences[i].dwUserState = online_presence_get_flags(presences[i].dwUserState, presences[i].dwTitleID);
		}
	}
}

// Tells whether a title id stands for this game.
// @retail 0x8c540
bool online_title_is_this_title(DWORD title_id)
{
	return (bool)XOnlineTitleIdIsSameTitle(title_id);
}

// Stops watching all users of the task.
// @retail 0x8c550
void online_presence_task_clear(long task_index)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task && online_logon_connected())
		XOnlinePresenceClear((XONLINETASK_HANDLE)task->handle);
}
