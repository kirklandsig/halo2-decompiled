// @flags /O2 /Gr
/* Watches what friends and clan members are doing online and caches players' clan names for the menus.
   The lists share a presence task, with a separate group for each list. The clan name cache handles
   one request at a time. Start at online_presence_task_new for the lists and at clan_name_cache_update
   for the cache. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "online_tasks.h"
#include "globals.h"
#include "network_configuration_records.h"
#include "online_clan_name_cache.h"
#include "online_teams.h"
#include "online_teams_enumerate.h"
#include "player_slots.h"
#include "online_player_status_texts.h"
#include "online_presence.h"

enum { k_milliseconds_per_second = 1000 };

void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);

/* Gives the time by which cache entries age: milliseconds on the network clock, which can be held fixed. */
static inline dword presence_cache_time(void)
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

// Follows the running lookup and stores the user's first clan in the cache as soon as results arrive, then starts one
// for the next queued user. A failed task or an empty list leaves a cached answer with an empty name and a clan ID of
// zero.
// @retail 0x8bf70
void clan_name_cache_update(s_clan_name_cache *cache)
{
	// Finish the outstanding lookup before starting another.
	if (cache->task_index != NONE)
	{
		long state = online_task_poll(cache->task_index);
		switch (state)
		{
		case _online_task_started:
			break;
		case _online_task_has_first_results:
		case _online_task_finished:
		{
			DWORD count = k_maximum_clans_of_a_user;
			XUID teams[k_maximum_clans_of_a_user];
			online_teams_enumerate_get_results(cache->task_index, &count, teams);
			if ((long)count > 0)
			{
				XONLINE_TEAM details;
				online_team_get_details(cache->task_index, teams, &details);
				wchar_t *name = cache->pending->name;
				wcsncpy(name, details.TeamProperties.wszTeamName, k_clan_name_length - 1);
				name[k_clan_name_length - 1] = 0;
				cache->pending->team = teams[0];
			}
			else
			{
				cache->pending->name[0] = 0;
				cache->pending->team.qwUserID = 0;
			}
			cache->pending->time = presence_cache_time();
			cache->pending->state = _clan_name_cache_entry_known;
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
			cache->pending->state = _clan_name_cache_entry_known;
			cache->pending = 0;
			online_task_close(cache->task_index);
			cache->task_index = NONE;
			break;
		}
		}
	}

	// Use the first signed-in non-guest slot to look up the next queued player.
	if (cache->task_index == NONE)
	{
		long controller = player_slot_find_signed_in(_signed_in_player_not_guest);
		if (controller >= 0 && controller < k_player_slot_count)
		{
			for (long i = 0; i < k_clan_name_cache_size; i++)
			{
				if (cache->entries[i].state == _clan_name_cache_entry_queued)
				{
					cache->task_index = online_teams_enumerate(controller, &cache->entries[i].user);
					if (cache->task_index != NONE)
					{
						cache->pending = &cache->entries[i];
						cache->entries[i].state = _clan_name_cache_entry_being_looked_up;
					}
					break;
				}
			}
		}
	}
}

// Looks up a user's clan name and ID in the cache. Returns true even for a cached answer with no clan.
// With allow_stale, accepts any age and queues nothing. Otherwise tries to queue missing or expired answers.
// A false return leaves the name empty and team_id untouched.
// @retail 0x8c150
bool __stdcall clan_name_cache_find_team(s_clan_name_cache *cache, long allow_stale, const XUID *user_id,
	wchar_t *name, XUID *team_id)
{
	s_clan_name_cache_entry *entries = cache->entries;
	bool user_in_cache = false;
	bool answer_available = false;
	s_clan_name_cache_entry *oldest = 0;
	name[0] = 0;

	// Only free and completed slots can be reused without losing a request.
	long i = 0;
	do
	{
		s_clan_name_cache_entry *entry = &entries[i];
		if ((!oldest || entry->time < oldest->time) && (entry->state == _clan_name_cache_entry_known ||
			entry->state == _clan_name_cache_entry_free))
			oldest = entry;
		if (user_id && user_id->qwUserID == entry->user.qwUserID)
		{
			user_in_cache = true;
			if (entry->state == _clan_name_cache_entry_known)
			{
				long expiry_ms = g_network_configuration.team_cache_expiry_time * k_milliseconds_per_second;
				if (!allow_stale)
				{
					dword cached_at = entry->time;
					if ((long)(presence_cache_time() - cached_at) > expiry_ms)
					{
						entry->state = _clan_name_cache_entry_queued;
						break;
					}
				}
				wcsncpy(name, entry->name, k_clan_name_length - 1);
				name[k_clan_name_length - 1] = 0;
				*team_id = entry->team;
				answer_available = true;
			}
			break;
		}
		i++;
	} while (i < k_clan_name_cache_size);

	// A read that accepts stale answers never starts a lookup.
	if (!allow_stale && !user_in_cache && oldest)
	{
		// As in the original, a new lookup dereferences user_id even if the search skipped a null ID.
		oldest->user = *user_id;
		oldest->state = _clan_name_cache_entry_queued;
	}
	return answer_available;
}

// Competition notifications occupy the next two bits after the clan invitations.
enum
{
	_friend_flag_competition_reminder_bit = 12,
	_friend_flag_competition_request_bit = 13
};

/* Turns the state of another user into friend flags (e_friend_flag_bit). A game invitation counts as one from this
   title if this console is connected and the sender is online in it. */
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
		flags = 1 << _friend_flag_online_bit;
	}
	if (state & XONLINE_PRESENCE_FLAG_JOINABLE)
		flags |= 1 << _friend_flag_joinable_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDREQUEST)
		flags |= 1 << _friend_flag_received_friend_request_bit;
	if (state & XONLINE_PRESENCE_FLAG_PLAYING)
		flags |= 1 << _friend_flag_playing_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDINVITE)
	{
		flags |= 1 << _friend_flag_received_game_invite_bit;
		if (same_title)
			flags |= 1 << _friend_flag_received_game_invite_in_this_title_bit;
		else
			flags &= ~(1 << _friend_flag_received_game_invite_in_this_title_bit);
	}
	if (state & XONLINE_PRESENCE_FLAG_VOICE)
		flags |= 1 << _friend_flag_has_voice_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDTEAMRECRUIT)
		flags |= 1 << _friend_flag_received_clan_invite_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREMINDER)
		flags |= 1 << _friend_flag_competition_reminder_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREQUEST)
		flags |= 1 << _friend_flag_competition_request_bit;
	if (state & XONLINE_PRESENCE_FLAG_RECEIVEDTITLECUSTOM)
		flags |= 1 << _friend_flag_has_message_bit;
	return flags;
}

// Starts the task that watches the presence of other users for a controller, or returns NONE.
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
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_presence;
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

/* Gets a task from its slot in the pool, or null. The slot's salt changes when another task takes the slot, so an
   index with an old salt finds nothing. The caller checks for NONE before the pool lookup to match the original's
   code. */
PRIVATE __forceinline s_online_operation_record *online_task_get_from_pool(long task_index, s_record_pool *pool)
{
	s_online_operation_record *task = 0;
	// The low half selects the slot. The high half must match its current salt.
	long slot_index = task_index & k_online_task_slot_mask;
	if (slot_index < pool->high_water_index)
	{
		byte *record = pool->data + pool->size * slot_index;
		short record_salt = ((s_online_operation_record *)record)->salt;
		if (record_salt != 0 && record_salt == (task_index >> k_online_task_salt_shift))
			task = (s_online_operation_record *)record;
	}
	return task;
}

// Adds users to the ones the task watches, under a group id with which online_presence_get_latest reads them.
// @retail 0x8c3a0
void online_presence_add(long task_index, DWORD group_id, DWORD user_count, XUID *users)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE)
		task = online_task_get_from_pool(task_index, g_online_tasks);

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

// Reads what the users of one group are doing now. Clears presences first, so they stay empty until the task has
// results. A successful read replaces each user's state with the game's friend flags.
// @retail 0x8c470
void online_presence_get_latest(long task_index, DWORD group_id, DWORD count, XONLINE_PRESENCE *presences)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	memset(presences, 0, count * sizeof(XONLINE_PRESENCE));
	if (task && online_logon_connected())
	{
		long status = online_task_poll(task_index);
		if ((status == _online_task_has_first_results || status == _online_task_finished) &&
			SUCCEEDED(XOnlinePresenceGetLatest((XONLINETASK_HANDLE)task->handle, group_id, count, presences)))
		{
			for (DWORD i = 0; i < count; i++)
				presences[i].dwUserState = online_presence_get_flags(presences[i].dwUserState, presences[i].dwTitleID);
		}
	}
}

// Tells whether a title ID stands for this game.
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
