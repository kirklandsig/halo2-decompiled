// @flags /O2 /Ob1 /arch:SSE /Gr
/* Allocates task slots, updates and closes online service requests and lets callers poll their status. Also keeps
   the logon status, reports the user's state and receives notifications. The wait screen gets its titles and
   descriptions here. Start at online_tasks_update, at the end. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "data_array.h"
#include "data_slot_walk.h"
#include "globals.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include "window_channels.h"
#include "online_clan_name_cache.h"
#include "record_pool.h"
#include "record_pool_slot.h"
#include "transport_state.h"
#include "online_presence.h"
#include "online_messages.h"
#include "player_slot_state.h"
#include "network_bandwidth_estimate.h"
#include "transport.h"
#include "online_logon.h"
#include "online_logon_finish.h"
#include "online_content.h"
#include "online_friends.h"

enum { k_maximum_online_tasks = 24 };

/* the clan names of players, filled by clan_name_cache_update */
s_clan_name_cache g_online_clan_name_cache = { { 0 }, NONE, 0 };

/* the network addresses of the two machines that count as development machines */
const s_machine_address g_online_development_address_table[2] =
{
	{ 0x00, 0x0d, 0x3a, 0x5d, 0xd1, 0xf1 },
	{ 0x00, 0x50, 0xf2, 0x10, 0x52, 0x20 },
};
bool g_online_is_development_machine;

// Creates the online task pool, checks the console address and clears the clan name cache.
// @retail 0x6b3e0
void online_tasks_initialize(void)
{
	g_online_tasks = data_new_inlined("online tasks", k_maximum_online_tasks, sizeof(s_online_operation_record), 0,
		g_memory_virtual_allocator);
	g_online_tasks->valid = true;
	record_pool_release_all(g_online_tasks);
	online_check_development_address();
	memset(g_online_clan_name_cache.entries, 0, sizeof(g_online_clan_name_cache.entries));
	g_online_clan_name_cache.task_index = NONE;
}

// Gets the status of a task (e_online_task_state). A failed logon can still report started.
// @retail 0x6b5d0
long online_task_poll(long task_index)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	long status;

	if (!task)
		status = _online_task_gone;
	else if (task->flag_bits.finished)
		status = task->flag_bits.failed ? _online_task_failed : _online_task_finished;
	else if (task->flag_bits.has_results)
		status = _online_task_has_first_results;
	else if (task->flag_bits.started)
		status = _online_task_started;
	else
		status = _online_task_not_started;
	return status;
}

// Reserves a task slot or returns NONE. The caller starts the request and sets the flags and type.
// @retail 0x6b6f0
inline long online_task_new(void)
{
	long task_index = record_pool_allocate(g_online_tasks);

	if (task_index != NONE)
	{
		s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data + (task_index & (int)k_online_task_slot_mask);
		task->handle = 0;
		task->type = NONE;
		task->controller_index = NONE;
		task->flags = 0;
	}
	return task_index;
}

// Gets the type of a task, without testing that it still exists.
// @retail 0x6b7e0
long online_task_get_type(long task_index)
{
	return ((s_online_operation_record *)g_online_tasks->data)[task_index & (int)k_online_task_slot_mask].type;
}

// Starts a walk just before the first task slot.
static inline void online_task_iterator_new(s_record_pool_iterator *iterator)
{
	iterator->data = g_online_tasks;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

/* Finds the first occupied slot at or after index, or NONE. The volatile read makes the original
   compiler check the pool's high water mark again at each slot. */
PRIVATE __forceinline long online_tasks_next_used_index(s_record_pool *pool, long index)
{
	long result = NONE;
	if (index >= 0)
	{
		for (; index < *(const volatile long *)&pool->high_water_index; index++)
		{
			if (pool->bitmap[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
			{
				result = index;
				break;
			}
		}
	}
	return result;
}

/* Returns the next occupied task or null at the end. The iterator saves both the slot number
   and the task index. The high half of the index, the salt, distinguishes successive uses of a slot. */
PRIVATE __forceinline s_online_operation_record *online_task_iterator_advance(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long absolute_index = online_tasks_next_used_index(pool, iterator->index + 1);
	s_online_operation_record *task;
	if (absolute_index != NONE)
	{
		task = (s_online_operation_record *)(pool->data + pool->size * absolute_index);
		iterator->index = absolute_index;
		iterator->datum_index = (task->salt << (int)k_online_task_salt_shift) | absolute_index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		task = 0;
	}
	return task;
}

/* Gets the index of the first task of a type for a controller, or NONE. NONE and k_online_task_any_controller
   stand for any controller. */
// @retail 0x6b800
long online_task_find(long type, long controller_index)
{
	s_record_pool_iterator iterator;
	s_online_operation_record *task;
	long result = NONE;

	online_task_iterator_new(&iterator);
	while ((task = online_task_iterator_advance(&iterator)) != 0)
	{
		if (task->type == type && (task->controller_index == controller_index || controller_index == NONE ||
			controller_index == k_online_task_any_controller))
		{
			result = iterator.datum_index;
			break;
		}
	}
	return result;
}

/* Tells whether there is a task of a type for a controller: 1 or 0. Several callers compare the result
   with 2 to limit the number of tasks, so their limit never applies. */
// @retail 0x6b890
long online_task_exists(long type, long controller_index)
{
	s_record_pool_iterator iterator;
	s_online_operation_record *task;
	long result = 0;

	online_task_iterator_new(&iterator);
	while ((task = (s_online_operation_record *)slot_walk_advance(&iterator)) != 0)
	{
		long task_type = task->type;
		long const &task_type_reference = task_type;
		if (task_type_reference == type && (task->controller_index == controller_index || controller_index == NONE ||
			controller_index == k_online_task_any_controller))
		{
			result = 1;
			break;
		}
	}
	return result;
}

/* The place of the walk that closes all tasks. It holds the pool twice, because the original's code finds the occupied
   slots through iterator.data and reads the tasks through data. Nothing sets or reads the field called task. */
struct s_online_task_iterator
{
	s_record_pool *data;
	s_online_operation_record *task;
	s_record_pool_iterator iterator;
};

// Starts the disposal walk with both references to the task pool.
static __forceinline void online_task_iterator_begin(s_online_task_iterator *iterator)
{
	online_task_iterator_new(&iterator->iterator);
	iterator->data = g_online_tasks;
}

/* Returns the next occupied task or null at the end. Keeps the task index in the iterator
   so the caller can close the current task during the walk. */
static __forceinline s_online_operation_record *online_task_iterator_step(s_online_task_iterator *iterator)
{
	long index = data_next_absolute_index_inlined(iterator->iterator.data, iterator->iterator.index + 1);
	s_record_pool_slot *result;

	if (index != NONE)
	{
		result = (s_record_pool_slot *)(iterator->data->data + iterator->data->size * index);
		iterator->iterator.index = index;
		iterator->iterator.datum_index = (result->salt << (int)k_online_task_salt_shift) | index;
	}
	else
	{
		iterator->iterator.index = iterator->data->maximum_count;
		iterator->iterator.datum_index = NONE;
		result = 0;
	}
	// The slot header with the salt starts each task record.
	return (s_online_operation_record *)result;
}

/* Closes all tasks, in passes. Some tasks wait until few enough are left. The logon is
   the last of all, and the startup of the mute lists waits until nothing reads them any more. */
// @retail 0x6b950
void online_tasks_dispose_all(void)
{
	while (g_online_tasks->actual_count > 0)
	{
		s_online_task_iterator iterator;
		s_online_operation_record *task;

		online_task_iterator_begin(&iterator);
		while ((task = online_task_iterator_step(&iterator)) != 0)
		{
			bool dispose = true;

			/* Presence, friends, change of users and logon can close with four, three, two and one tasks left. */
			switch (task->type)
			{
			case _online_task_type_logon:
				dispose = g_online_tasks->actual_count == 1;
				break;
			// The logon may still be there.
			case _online_task_type_change_users:
				dispose = g_online_tasks->actual_count <= 2;
				break;
			// So may the change of the users.
			case _online_task_type_friends:
				dispose = g_online_tasks->actual_count <= 3;
				break;
			case _online_task_type_mutelist_startup:
				dispose = !online_task_exists(_online_task_type_mutelist_get, k_online_task_any_controller);
				break;
			// The logon, change of users and friends tasks may still be running.
			case _online_task_type_presence:
				dispose = g_online_tasks->actual_count <= 4;
				break;
			case _online_task_type_friends_enumerate:
			case _online_task_type_friend_request:
			case _online_task_type_friend_request_by_name:
			case _online_task_type_match_search:
			case _online_task_type_match_session_create:
			case _online_task_type_match_session_delete:
			case _online_task_type_match_session_find:
			case _online_task_type_match_session_update:
			case _online_task_type_mutelist_get:
			case _online_task_type_check_new_content:
			case _online_task_type_unused_14:
			case _online_task_type_unused_15:
			case _online_task_type_unused_16:
			case _online_task_type_unused_17:
			case _online_task_type_stats_read:
			case _online_task_type_stats_write:
			case _online_task_type_unused_20:
			case _online_task_type_unused_21:
			case _online_task_type_feedback:
			case _online_task_type_teams_enumerate:
			case _online_task_type_team_create:
			case _online_task_type_team_delete:
			case _online_task_type_unused_26:
			case _online_task_type_team_recruit:
			case _online_task_type_team_recruit_by_name:
			case _online_task_type_team_answer_recruit:
			case _online_task_type_team_member_set_rank:
			case _online_task_type_team_member_remove:
			case _online_task_type_team_members_enumerate:
			case _online_task_type_unused_34:
			case _online_task_type_send_message:
			case _online_task_type_send_game_invite:
			case _online_task_type_answer_game_invite:
			case _online_task_type_message_details:
			case _online_task_type_message_attachment:
			case _online_task_type_result_query:
			case _online_task_type_storage_upload_from_memory:
			case _online_task_type_storage_download_to_memory:
			case _online_task_type_unused_43:
			case _online_task_type_storage_file:
				dispose = true;
				break;
			default:
				break;
			}
			if (dispose)
				online_task_close(iterator.iterator.datum_index);
		}
	}
}

// Closes all online tasks, releases the pool and clears any pending clan lookup.
// @retail 0x6b450
void online_tasks_dispose(void)
{
	online_tasks_dispose_all();
	data_dispose(g_online_tasks);
	// As in the original, a pending clan lookup checks its task after the pool is disposed.
	if (g_online_clan_name_cache.task_index != NONE)
	{
		online_task_close(g_online_clan_name_cache.task_index);
		g_online_clan_name_cache.task_index = NONE;
	}
}

// Gets the task with the given index, or null if it is gone.
// @retail 0x6b910
s_online_operation_record *online_task_from_index(long task_index)
{
	return online_task_try_get(task_index);
}

// Returns the wait screen's title string id, 0 for a missing task or NONE for a type without a title.
// The title ids start at 0x61f and the description ids at 0x64c. Both sequences follow the task types
// but skip _online_task_type_result_query. The high byte holds the string length.
// @retail 0x6ba80
long online_task_get_title(long task_index)
{
	long result = 0;
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		switch (task->type)
		{
		case _online_task_type_logon:
			result = 0x700061f;
			break;
		case _online_task_type_change_users:
			result = 0x14000620;
			break;
		case _online_task_type_friends:
			result = 0x11000621;
			break;
		case _online_task_type_friends_enumerate:
			result = 0x15000622;
			break;
		case _online_task_type_friend_request:
			result = 0x10000623;
			break;
		case _online_task_type_friend_request_by_name:
			result = 0x1c000624;
			break;
		case _online_task_type_match_search:
			result = 0xe000625;
			break;
		case _online_task_type_match_session_create:
			result = 0x10000626;
			break;
		case _online_task_type_match_session_delete:
			result = 0x10000627;
			break;
		case _online_task_type_match_session_find:
			result = 0x16000628;
			break;
		case _online_task_type_match_session_update:
			result = 0x10000629;
			break;
		case _online_task_type_mutelist_startup:
			result = 0x1200062a;
			break;
		case _online_task_type_mutelist_get:
			result = 0x1600062b;
			break;
		case _online_task_type_check_new_content:
			result = 0x1900062c;
			break;
		case _online_task_type_unused_14:
			result = 0x1400062d;
			break;
		case _online_task_type_unused_15:
			result = 0x1600062e;
			break;
		case _online_task_type_unused_16:
			result = 0x1200062f;
			break;
		case _online_task_type_unused_17:
			result = 0x11000630;
			break;
		case _online_task_type_stats_read:
			result = 0xb000631;
			break;
		case _online_task_type_stats_write:
			result = 0xb000632;
			break;
		case _online_task_type_unused_20:
			result = 0xd000633;
			break;
		case _online_task_type_unused_21:
			result = 0x13000634;
			break;
		case _online_task_type_feedback:
			result = 0x15000635;
			break;
		case _online_task_type_teams_enumerate:
			result = 0x11000636;
			break;
		case _online_task_type_team_create:
			result = 0xd000637;
			break;
		case _online_task_type_team_delete:
			result = 0xd000638;
			break;
		case _online_task_type_unused_26:
			result = 0xd000639;
			break;
		case _online_task_type_team_recruit:
			result = 0x1400063a;
			break;
		case _online_task_type_team_recruit_by_name:
			result = 0x2100063b;
			break;
		case _online_task_type_team_answer_recruit:
			result = 0x1500063c;
			break;
		case _online_task_type_team_member_set_rank:
			result = 0x1f00063d;
			break;
		case _online_task_type_team_member_remove:
			result = 0x1400063e;
			break;
		case _online_task_type_team_members_enumerate:
			result = 0x1800063f;
			break;
		case _online_task_type_presence:
			result = 0xa000640;
			break;
		case _online_task_type_unused_34:
			result = 0x10000641;
			break;
		case _online_task_type_send_message:
			result = 0xe000642;
			break;
		case _online_task_type_send_game_invite:
			result = 0x1a000643;
			break;
		case _online_task_type_answer_game_invite:
			result = 0x1c000644;
			break;
		case _online_task_type_message_details:
			result = 0x1a000645;
			break;
		case _online_task_type_message_attachment:
			result = 0x1d000646;
			break;
		case _online_task_type_storage_upload_from_memory:
			result = 0x1f000647;
			break;
		case _online_task_type_storage_download_to_memory:
			result = 0x21000648;
			break;
		case _online_task_type_unused_43:
			result = 0x20000649;
			break;
		case _online_task_type_storage_file:
			result = 0x2200064a;
			break;
		case _online_task_type_unused_45:
			result = 0xf00064b;
			break;
		default:
			result = NONE;
			break;
		}
	}
	return result;
}

// Returns the wait screen's description string id, 0 for a missing task or NONE for a type without a description.
// The ids start at 0x64c and follow the task types in the same order as the title ids of online_task_get_title.
// @retail 0x6bd10
long online_task_get_description(long task_index)
{
	long result = 0;
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		switch (task->type)
		{
		case _online_task_type_logon:
			result = 0x700064c;
			break;
		case _online_task_type_change_users:
			result = 0x1400064d;
			break;
		case _online_task_type_friends:
			result = 0x1100064e;
			break;
		case _online_task_type_friends_enumerate:
			result = 0x1500064f;
			break;
		case _online_task_type_friend_request:
			result = 0x10000650;
			break;
		case _online_task_type_friend_request_by_name:
			result = 0x1c000651;
			break;
		case _online_task_type_match_search:
			result = 0xe000652;
			break;
		case _online_task_type_match_session_create:
			result = 0x10000653;
			break;
		case _online_task_type_match_session_delete:
			result = 0x10000654;
			break;
		case _online_task_type_match_session_find:
			result = 0x16000655;
			break;
		case _online_task_type_match_session_update:
			result = 0x10000656;
			break;
		case _online_task_type_mutelist_startup:
			result = 0x12000657;
			break;
		case _online_task_type_mutelist_get:
			result = 0x16000658;
			break;
		case _online_task_type_check_new_content:
			result = 0x19000659;
			break;
		case _online_task_type_unused_14:
			result = 0x1400065a;
			break;
		case _online_task_type_unused_15:
			result = 0x1600065b;
			break;
		case _online_task_type_unused_16:
			result = 0x1200065c;
			break;
		case _online_task_type_unused_17:
			result = 0x1100065d;
			break;
		case _online_task_type_stats_read:
			result = 0xb00065e;
			break;
		case _online_task_type_stats_write:
			result = 0xb00065f;
			break;
		case _online_task_type_unused_20:
			result = 0xd000660;
			break;
		case _online_task_type_unused_21:
			result = 0x13000661;
			break;
		case _online_task_type_feedback:
			result = 0x15000662;
			break;
		case _online_task_type_teams_enumerate:
			result = 0x11000663;
			break;
		case _online_task_type_team_create:
			result = 0xd000664;
			break;
		case _online_task_type_team_delete:
			result = 0xd000665;
			break;
		case _online_task_type_unused_26:
			result = 0xd000666;
			break;
		case _online_task_type_team_recruit:
			result = 0x14000667;
			break;
		case _online_task_type_team_recruit_by_name:
			result = 0x21000668;
			break;
		case _online_task_type_team_answer_recruit:
			result = 0x15000669;
			break;
		case _online_task_type_team_member_set_rank:
			result = 0x1f00066a;
			break;
		case _online_task_type_team_member_remove:
			result = 0x1400066b;
			break;
		case _online_task_type_team_members_enumerate:
			result = 0x1800066c;
			break;
		case _online_task_type_presence:
			result = 0xa00066d;
			break;
		case _online_task_type_unused_34:
			result = 0x1000066e;
			break;
		case _online_task_type_send_message:
			result = 0xe00066f;
			break;
		case _online_task_type_send_game_invite:
			result = 0x1a000670;
			break;
		case _online_task_type_answer_game_invite:
			result = 0x1c000671;
			break;
		case _online_task_type_message_details:
			result = 0x1a000672;
			break;
		case _online_task_type_message_attachment:
			result = 0x1d000673;
			break;
		case _online_task_type_storage_upload_from_memory:
			result = 0x1f000674;
			break;
		case _online_task_type_storage_download_to_memory:
			result = 0x21000675;
			break;
		case _online_task_type_unused_43:
			result = 0x20000676;
			break;
		case _online_task_type_storage_file:
			result = 0x22000677;
			break;
		case _online_task_type_unused_45:
			result = 0xf000678;
			break;
		default:
			result = NONE;
			break;
		}
	}
	return result;
}

// Sets g_online_is_development_machine by checking the console's network address.
// Development machines use test files in online storage.
// @retail 0x6bfa0
void online_check_development_address(void)
{
	bool development = false;

	for (dword i = 0; i < NUMBEROF(g_online_development_address_table); i++)
	{
		if (!memcmp(g_transport_and_bandwidth_globals.hardware_address, &g_online_development_address_table[i],
			sizeof(s_machine_address)))
		{
			development = true;
			break;
		}
	}
	g_online_is_development_machine = development;
}

long g_online_logon_task_index = NONE;
long g_online_last_logon_status = _online_logon_failed;
bool g_online_logon_message_waiting;

// Gets the status of the logon (e_online_logon_status). Can mark the task failed.
// Without a task it returns the last status saved in g_online_last_logon_status.
// @retail 0x6cd50
long online_task_get_logon_status(long task_index)
{
	long result;
	s_online_operation_record *task;
	void *handle;
	if (task_index == NONE)
	{
		result = g_online_last_logon_status;
		goto return_status;
	}
	task = online_task_from_index(task_index);
	if (!task)
		return g_online_last_logon_status;
	// User changes and failed logons keep their own status.
	if (task->type == _online_task_type_change_users)
		return task->result;
	if (task->flag_bits.failed)
		return task->result;
	handle = task->handle;
	if (!handle || handle == (void *)NONE)
	{
		result = _online_logon_failed;
		goto store_status;
	}
	// Without transport the game reports a lost connection immediately.
	if (!transport_is_started())
	{
		task->flag_bits.failed = true;
		task->result = _online_logon_connection_lost;
		result = _online_logon_connection_lost;
		goto store_status;
	}
	// Only an established connection counts as a successful logon.
	switch (XOnlineLogonTaskGetResults((XONLINETASK_HANDLE)handle))
	{
	case XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE:
		result = _online_logon_service_unreachable;
		break;
	case XONLINE_E_LOGON_CONNECTION_LOST:
		result = _online_logon_connection_lost;
		break;
	case XONLINE_E_LOGON_INVALID_USER:
		result = _online_logon_invalid_user;
		break;
	case XONLINE_E_LOGON_KICKED_BY_DUPLICATE_LOGON:
		result = _online_logon_signed_in_elsewhere;
		break;
	case XONLINE_E_LOGON_SERVERS_TOO_BUSY:
		result = _online_logon_servers_busy;
		break;
	case XONLINE_E_LOGON_UPDATE_REQUIRED:
		result = _online_logon_update_required;
		break;
	case XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT:
		result = _online_logon_account_needs_attention;
		break;
	case XONLINE_S_LOGON_USER_HAS_MESSAGE:
		g_online_logon_message_waiting = true;
		// Falls through: a user with a message counts as a failure here.
	default:
		result = _online_logon_failed;
		break;
	case XONLINE_S_LOGON_CONNECTION_ESTABLISHED:
		result = _online_logon_connected;
		goto store_status;
	case S_OK:
		result = _online_logon_in_progress;
		goto store_status;
	}
	task->flag_bits.failed = true;
	task->result = result;
store_status:
	g_online_last_logon_status = result;
return_status:
	return result;
}

// Lets the service go on with a task's request and returns the result: k_online_error_not_connected without a
// connection, and E_FAIL if there is no request; the logon itself needs only the transport.
// @retail 0x6c670
HRESULT online_task_continue(s_online_operation_record *task)
{
	HRESULT result = E_FAIL;
	if (task && task->handle && task->handle != (void *)NONE)
	{
		if (task->type == _online_task_type_logon && transport_is_started() || online_logon_connected())
			result = XOnlineTaskContinue((XONLINETASK_HANDLE)task->handle);
		else
			result = k_online_error_not_connected;
	}
	return result;
}

// Advances the request and returns the result from online_task_continue.
// Updates the task flags to show whether results are available or the request has finished or failed.
// @retail 0x6c450
HRESULT online_task_update(s_online_operation_record *task)
{
	HRESULT result = online_task_continue(task);
	if (SUCCEEDED(result))
	{
		switch (result)
		{
		case XONLINETASK_S_RUNNING:
		case XONLINETASK_S_RUNNING_IDLE:
			break;
		case XONLINETASK_S_RESULTS_AVAIL:
			task->flags |= _online_task_has_results_flag;
			break;
		case XONLINETASK_S_SUCCESS:
			{}
			// The original's code has a case of its own for success. Other successful results also finish the task.
		default:
			task->flags = (task->flags & ~_online_task_started_flag) | _online_task_finished_flag;
			break;
		}
	}
	else
	{
		task->flags =
			(task->flags & ~_online_task_started_flag) | (_online_task_finished_flag | _online_task_failed_flag);
	}
	return result;
}

// Closes the service request and frees its task slot. Ignores a stale index.
// Before closing the request, runs the friends task until idle or failed, finishes a friends
// enumeration, or clears presence if still connected, depending on the task type.
// @retail 0x6b640
void online_task_close(long task_index)
{
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task)
	{
		void *handle = task->handle;
		if (handle && handle != (void *)NONE)
		{
			switch (task->type)
			{
			case _online_task_type_friends:
			{
				HRESULT result = S_OK;
				do
				{
					if (result == XONLINETASK_S_RUNNING_IDLE)
						break;
					result = online_task_continue(task);
				} while (SUCCEEDED(result));
			}
				break;
			case _online_task_type_friends_enumerate:
				if (SUCCEEDED(XOnlineFriendsEnumerateFinish((XONLINETASK_HANDLE)handle)))
					online_task_continue(task);
				break;
			case _online_task_type_presence:
				online_presence_task_clear(task_index);
				break;
			}
			XOnlineTaskClose((XONLINETASK_HANDLE)task->handle);
			task->handle = 0;
		}
		record_pool_release(g_online_tasks, task_index);
	}
}

// Reserves a task slot and returns its index, or NONE if signed out or the pool is full.
// @retail 0x6b730
long online_task_new_if_logged_on(void)
{
	if (online_logon_connected())
		return online_task_new();
	return NONE;
}

// Closes a task and takes a new one with the same index, type and controller, ready to be started again.
// @retail 0x6b780
void online_task_restart(long task_index)
{
	s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data + (task_index & (int)k_online_task_slot_mask);
	long type = task->type;
	long controller_index = task->controller_index;
	online_task_close(task_index);
	long new_index = datum_new_at_index_with_salt(g_online_tasks, task_index);
	s_online_operation_record *new_task = (s_online_operation_record *)g_online_tasks->data + (new_index & (int)k_online_task_slot_mask);
	new_task->type = type;
	new_task->controller_index = controller_index;
	new_task->flags = 0;
}

// Writes the e_online_logon_status and returns true if the logon index is set.
// If the index is NONE, writes the cached status and returns false.
// @retail 0x6c7c0
bool online_get_logon_status(long *status)
{
	bool valid = g_online_logon_task_index != NONE;
	*status = online_task_get_logon_status(g_online_logon_task_index);
	return valid;
}

// Tells whether the logon to the online service is established.
// @retail 0x6c7e0
bool online_is_logged_on()
{
	return online_logon_connected();
}

// Gets how open the network address translation is (e_online_nat_type).
// @retail 0x6b550
long online_get_nat_type(void)
{
	long nat_type = _online_nat_type_unknown;
	if (online_logon_connected())
	{
		switch (XOnlineGetNatType())
		{
		case XONLINE_NAT_OPEN:
			nat_type = _online_nat_type_open;
			break;
		case XONLINE_NAT_MODERATE:
			nat_type = _online_nat_type_moderate;
			break;
		case XONLINE_NAT_STRICT:
			nat_type = _online_nat_type_strict;
			break;
		}
	}
	return nat_type;
}

// Sends a user's state to the service for friends to see only if the logon is connected.
// Checking the connection can mark the logon task failed.
// state_data points to an s_online_presence. state_flags holds XONLINE_FRIENDSTATE_FLAG bits.
// A null session pointer sends an all-zero session ID.
// @retail 0x6d040
void online_set_notification_state(const XNKID *session_id, DWORD user_index, BYTE *state_data, DWORD state_flags)
{
	if (online_logon_connected())
	{
		XNKID id;
		if (session_id)
			id = *session_id;
		else
			memset(&id, 0, sizeof(id));
		XOnlineNotificationSetState(user_index, state_flags, id, k_online_notification_state_size, state_data);
	}
}

/* Asks the service for a notification for a controller. Fills result and returns true if there is one.
   Returns false and leaves result alone if there is none, for a guest or without a connection.
   If the message is missing from the inbox, result->entry stays zeroed and the function still returns true. */
// @retail 0x6d080
bool online_notification_receive(long controller, s_notification_message *result)
{
	bool found = false;
	if (!player_slot_is_guest(controller) && online_logon_connected())
	{
		XONLINE_NOTIFICATION_EX_INFO notification;
		DWORD state_flags;
		found = XOnlineGetNotificationEx(controller, &notification, &state_flags) != FALSE;
		if (found)
		{
			// Unrecognized notifications appear as plain messages.
			switch (notification.bMessageType)
			{
			case _online_message_type_plain:
				result->type = _notification_type_plain;
				break;
			case _online_message_type_friend_request:
				result->type = _notification_type_friend_request;
				break;
			case _online_message_type_game_invite:
				result->type = _notification_type_game_invite;
				break;
			case _online_message_type_clan_invite:
				result->type = _notification_type_clan_invite;
				break;
			case _online_message_type_5:
				result->type = _notification_type_service_5;
				break;
			case _online_message_type_6:
				result->type = _notification_type_service_6;
				break;
			case _online_message_type_7:
				result->type = _notification_type_service_7;
				break;
			default:
				result->type = _notification_type_plain;
				break;
			}
			result->id = notification.dwMessageID;
			memset(&result->entry, 0, sizeof(result->entry));
			result->has_text = (notification.dwNotifyFlags & _online_message_text_flag) != 0;
			result->has_voice = (notification.dwNotifyFlags & _online_message_voice_flag) != 0;
			result->has_service_bit_8 = (notification.dwNotifyFlags & _online_message_service_bit_8_flag) != 0;
			result->has_service_high_flags = (notification.dwNotifyFlags & k_online_message_service_high_flags) != 0;
			// The inbox supplies the message that matches the notification.
			s_online_message_entry entries[k_maximum_messages];
			long count = k_maximum_messages;
			online_messages_enumerate(controller, entries, &count);
			for (long i = 0; i < count; i++)
			{
				if (entries[i].message_id == result->id)
				{
					result->entry = entries[i];
					break;
				}
			}
		}
	}
	return found;
}

#include "session_channel_observer.h"

/* Marks the logon task finished and failed. Keeps an existing error status.
   A pending or connected status becomes a failure without a known reason. */
static __forceinline void online_task_logon_failed(s_online_operation_record *task)
{
	task->flag_bits.finished = true;
	task->flag_bits.failed = true;
	if (task->result == _online_logon_in_progress || task->result == _online_logon_connected)
		task->result = _online_logon_failed;
}

// Advances sign-in and returns true if the caller may continue updating other tasks.
// Starts bandwidth control on the first connection. Returns false if the task is already finished,
// transport is down or the logon status reports failure. If online_logon_finish fails, the task is
// marked failed but this update still returns true.
// @retail 0x6c2a0
bool online_logon_task_update(s_online_operation_record *task, long task_index)
{
	if (!g_transport_globals.initialized || !g_transport_globals.started)
		task->flag_bits.finished = true;
	bool result = !task->flag_bits.finished;
	if (result)
	{
		online_task_continue(task);
		switch (online_task_get_logon_status(task_index))
		{
		case _online_logon_in_progress:
			break;
		case _online_logon_connected:
			if (!task->flag_bits.has_results)
			{
				g_transport_and_bandwidth_globals.observer->bandwidth_control_enabled = true;
				g_transport_and_bandwidth_globals.is_estimation_enabled = true;
				bandwidth_estimate_recalculate();
				transport_reset();
				if (online_logon_finish(task))
					task->flag_bits.has_results = true;
				else
					online_task_logon_failed(task);
			}
			break;
		default:
			online_task_logon_failed(task);
			result = false;
			break;
		}
	}
	return result;
}

/* What the service returns for a change of the logged-on users, besides the errors of a logon. */
#define k_change_users_pending 0x1513f0
#define k_change_users_done 0x1513f1

/* Advances the change of signed-in users and returns true while it is pending or if it succeeds.
   Saves the result as a logon status. Every failure marks the task finished and failed. */
// @retail 0x6c360
bool online_change_logon_task_update(s_online_operation_record *task)
{
	bool result = false;
	switch (online_task_continue(task))
	{
	case XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE:
		task->result = _online_logon_service_unreachable;
		break;
	case XONLINE_E_LOGON_SERVERS_TOO_BUSY:
		task->result = _online_logon_servers_busy;
		break;
	case XONLINE_E_LOGON_UPDATE_REQUIRED:
		task->result = _online_logon_update_required;
		break;
	case XONLINE_E_LOGON_INVALID_USER:
		task->result = _online_logon_invalid_user;
		break;
	case (long)k_change_users_error_of_a_user:
	{
		long status = online_task_get_change_logon_status(task);
		task->result = _online_logon_failed;
		// This user status has the same value as _online_logon_account_needs_attention.
		if (status == _online_logon_users_need_management)
			task->result = status;
	}
		break;
	case S_OK:
	case k_change_users_pending:
		task->result = _online_logon_in_progress;
		result = true;
		break;
	case k_change_users_done:
		task->flag_bits.finished = true;
		task->result = _online_logon_connected;
		if (online_logon_finish(task))
			result = true;
		else
		{
			task->flag_bits.failed = true;
			if (task->result == _online_logon_in_progress || task->result == _online_logon_connected)
				task->result = _online_logon_failed;
		}
		break;
	default:
		task->result = _online_logon_failed;
		break;
	}
	if (!result)
	{
		task->flag_bits.finished = true;
		task->flag_bits.failed = true;
	}
	return result;
}

/* What the service returns for _online_task_type_check_new_content when there is something new to download. */
#define k_new_content_available 0x153101

// Updates one task according to its type and returns true if the caller may proceed to the next task.
// Only the main logon task can stop the walk by returning false.
// A task that closes itself stays for one more update after it ends.
// @retail 0x6c560
bool online_task_update_by_type(s_online_operation_record *task, long task_index)
{
	bool result = true;
	if ((task->flags & _online_task_started_flag) && !(task->flags & _online_task_finished_flag))
	{
		switch (task->type)
		{
		case _online_task_type_logon:
			result = online_logon_task_update(task, task_index);
			break;
		case _online_task_type_change_users:
			online_change_logon_task_update(task);
			break;
		// The friends list restarts on errors other than disconnection.
		case _online_task_type_friends:
		{
			HRESULT status = online_task_update(task);
			if (FAILED(status) && status != (HRESULT)k_online_error_not_connected)
				online_friends_startup();
		}
			break;
		// File transfers report their outcome to the waiting request.
		case _online_task_type_storage_upload_from_memory:
		case _online_task_type_storage_download_to_memory:
		case _online_task_type_unused_43:
		case _online_task_type_storage_file:
		{
			HRESULT status = online_task_update(task);
			if (!(task->flags & _online_task_started_flag))
				online_file_task_finished(status, task_index);
		}
			break;
		case _online_task_type_check_new_content:
		{
			HRESULT status = online_task_update(task);
			if ((task->flags & _online_task_finished_flag) && status == k_new_content_available)
				g_online_offering_has_unseen_downloads = true;
		}
			break;
		default:
			online_task_update(task);
			break;
		}
	}
	// Tasks that close themselves wait one update.
	if (task->flags & _online_task_finished_flag)
	{
		if (task->flags & _online_task_closes_itself_flag)
			task->flags = (task->flags & ~_online_task_closes_itself_flag) | _online_task_close_next_flag;
		else if (task->flags & _online_task_close_next_flag)
			online_task_close(task_index);
	}
	return result;
}

/* Finds the first occupied slot at or after index, or NONE. It keeps the count and the bits in locals, unlike
   online_tasks_next_used_index: the original's code has both forms. */
static __forceinline long online_task_next_absolute_index(s_record_pool *data, long index)
{
	long result = NONE;
	if (index >= 0 && index < data->high_water_index)
	{
		long count = data->high_water_index;
		dword *bits = data->bitmap;
		do
		{
			if (bits[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
			{
				result = index;
				break;
			}
			index++;
		} while (index < count);
	}
	return result;
}

// Returns the next occupied task or null and saves its index for the update loop.
static __forceinline s_online_operation_record *online_task_next(s_record_pool_iterator *iterator, s_record_pool *data)
{
	long index = online_task_next_absolute_index(iterator->data, iterator->index + 1);
	s_online_operation_record *result;
	if (index != NONE)
	{
		result = (s_online_operation_record *)(data->data + data->size * index);
		iterator->index = index;
		iterator->datum_index = (result->salt << (int)k_online_task_salt_shift) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

// Updates the online tasks and the clan name cache while sign-in is pending or connected.
// If the logon task stops the walk, the remaining tasks are skipped but the cache still gets its update.
// @retail 0x6b4a0
void online_tasks_update(void)
{
	if (g_online_logon_task_index != NONE)
	{
		long status = online_task_get_logon_status(g_online_logon_task_index);
		if (status >= _online_logon_in_progress && status <= _online_logon_connected)
		{
			s_record_pool_iterator iterator;
			s_online_operation_record *task;
			online_task_iterator_new(&iterator);
			s_record_pool *data = g_online_tasks;
			while ((task = online_task_next(&iterator, data)) != 0)
			{
				if (!online_task_update_by_type(task, iterator.datum_index))
					break;
			}
			clan_name_cache_update(&g_online_clan_name_cache);
		}
	}
}
