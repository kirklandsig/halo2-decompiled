// @flags /O2 /Ob1 /arch:SSE /Gr
/* The online tasks: up to 24 requests to the online service at a time, which are created here, updated
   once per update of the network, polled by the code that waits for them, and closed. Also the state of the
   logon. */

#include "transport_and_player_cache.h"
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
#include "online_presence_cache.h"

/* the team names of other users, filled by presence_name_cache_update */
s_presence_name_cache g_online_presence_name_cache = { { 0 }, NONE, 0 };

/* the network addresses of the two machines that count as development machines */
const s_online_address g_online_development_address_table[2] =
{
	{ 0x00, 0x0d, 0x3a, 0x5d, 0xd1, 0xf1 },
	{ 0x00, 0x50, 0xf2, 0x10, 0x52, 0x20 },
};
bool g_online_is_development_machine;

// @retail 0x6b3e0
void online_tasks_initialize(void)
{
	g_online_tasks = data_new_inlined("online tasks", 24, sizeof(s_online_operation_record), 0, g_memory_virtual_allocator);
	g_online_tasks->valid = true;
	record_pool_release_all(g_online_tasks);
	online_check_development_address();
	memset(g_online_presence_name_cache.entries, 0, sizeof(g_online_presence_name_cache.entries));
	g_online_presence_name_cache.task_index = NONE;
}

// Gets the status of a task: 0 started, 1 running with results already there, 2 finished, 3 failed, 4 not
// started, 5 gone.
// @retail 0x6b5d0
long online_task_poll(long task_index)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	long status;

	if (!task)
		status = 5;
	else if (task->flag_bits.finished)
		status = task->flag_bits.failed ? 3 : 2;
	else if (task->flag_bits.running)
		status = 1;
	else
		if (task->flag_bits.started)
			status = 0;
		else
			status = 4;
	return status;
}

// Reserves a task slot or returns NONE. The caller starts the request and sets the flags and type.
// @retail 0x6b6f0
inline long online_task_new(void)
{
	long task_index = record_pool_allocate(g_online_tasks);

	if (task_index != NONE)
	{
		s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data + (task_index & 0xffff);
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
	return ((s_online_operation_record *)g_online_tasks->data)[task_index & 0xffff].type;
}

static inline void online_task_iterator_new(s_record_pool_iterator *iterator)
{
	iterator->data = g_online_tasks;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

/* finds the next used place of the pool from index on, or NONE. The volatile read is written this way to
   match the original's code. */
PRIVATE __forceinline long online_tasks_next_used_index(s_record_pool *pool, long index)
{
 long result = NONE;
 if (index >= 0)
 {
  for (; index < *(const volatile long *)&pool->high_water_index; index++)
  {
   if (pool->bitmap[index >> 5] & (1 << (index & 0x1f)))
   { result = index; break; }
  }
 }
 return result;
}

/* Saves the slot number and the task index including its salt. Returns null at the end. */
PRIVATE __forceinline byte *online_task_iterator_advance(s_record_pool_iterator *iterator)
{
 s_record_pool *pool = iterator->data;
 long absolute_index = online_tasks_next_used_index(pool, iterator->index + 1);
 byte *task;
 if (absolute_index != NONE)
 {
  task = pool->data + pool->size * absolute_index;
  iterator->index = absolute_index;
  iterator->datum_index = (*(short *)task << 16) | absolute_index;
 }
 else
 {
  iterator->index = pool->maximum_count;
  iterator->datum_index = NONE;
  task = 0;
 }
 return task;
}

/* gets the index of the first task of a type for a controller (NONE or 0xff match any controller), or NONE */
// @retail 0x6b800
long online_task_find(long type, long controller_index)
{
	s_record_pool_iterator iterator;
	s_online_operation_record *task;
	long result = NONE;

	online_task_iterator_new(&iterator);
	while ((task = (s_online_operation_record *)online_task_iterator_advance(&iterator)) != 0)
	{
		if (task->type == type && (task->controller_index == controller_index || controller_index == NONE || controller_index == 0xff))
		{
			result = iterator.datum_index;
			break;
		}
	}
	return result;
}

/* tells whether there is a task of a type for a controller: 1 or 0. Several callers compare the result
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
		long const &kept = task_type;
		if (kept == type && (task->controller_index == controller_index || controller_index == NONE || controller_index == 0xff))
		{
			result = 1;
			break;
		}
	}
	return result;
}

/* a walk over the tasks that keeps the pool a second time, to match the original's code */
struct s_online_task_iterator
{
	s_record_pool *data;
	s_online_operation_record *task;
	s_record_pool_iterator iterator;
};

static __forceinline void online_task_iterator_begin(s_online_task_iterator *iterator)
{
	online_task_iterator_new(&iterator->iterator);
	iterator->data = g_online_tasks;
}

/* Keeps the task index in the iterator so the caller can close the current task during the walk. */
static __forceinline s_online_operation_record *online_task_iterator_step(s_online_task_iterator *iterator)
{
	long index = data_next_absolute_index_inlined(iterator->iterator.data, iterator->iterator.index + 1);
	byte *result;

	if (index != NONE)
	{
		result = iterator->data->data + iterator->data->size * index;
		iterator->iterator.index = index;
		iterator->iterator.datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->iterator.index = iterator->data->maximum_count;
		iterator->iterator.datum_index = NONE;
		result = 0;
	}
	return (s_online_operation_record *)result;
}

/* Closes tasks in passes. Presence (33), friends (2), changing users (1) and logon (0) can close
   when at most 4, 3, 2 and 1 tasks remain, respectively. Mute list startup (11) waits until all
   mute list tasks (12) are gone. */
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

			switch (task->type)
			{
			case 0:
				dispose = g_online_tasks->actual_count == 1;
				break;
			case 1:
				dispose = g_online_tasks->actual_count <= 2;
				break;
			case 2:
				dispose = g_online_tasks->actual_count <= 3;
				break;
			case 11:
				dispose = !online_task_exists(12, 0xff);
				break;
			case 33:
				dispose = g_online_tasks->actual_count <= 4;
				break;
			case 3:
			case 4:
			case 5:
			case 6:
			case 7:
			case 8:
			case 9:
			case 10:
			case 12:
			case 13:
			case 14:
			case 15:
			case 16:
			case 17:
			case 18:
			case 19:
			case 20:
			case 21:
			case 22:
			case 23:
			case 24:
			case 25:
			case 26:
			case 27:
			case 28:
			case 29:
			case 30:
			case 31:
			case 32:
			case 34:
			case 35:
			case 36:
			case 37:
			case 38:
			case 39:
			case 40:
			case 41:
			case 42:
			case 43:
			case 44:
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

// @retail 0x6b450
void online_tasks_dispose(void)
{
	online_tasks_dispose_all();
	data_dispose(g_online_tasks);
	if (g_online_presence_name_cache.task_index != NONE)
	{
		online_task_close(g_online_presence_name_cache.task_index);
		g_online_presence_name_cache.task_index = NONE;
	}
}

// Gets the task with the given index, or null if it is gone.
// @retail 0x6b910
s_online_operation_record *online_task_from_index(long task_index)
{
	return online_task_try_get(task_index);
}

// Gets the string for the title of the wait screen, by the task's type; 0 if the task is gone and NONE for a
// type without one.
// @retail 0x6ba80
long online_task_get_title(long task_index)
{
	long result = 0;
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		switch (task->type)
		{
		case 0:
			result = 0x700061f;
			break;
		case 1:
			result = 0x14000620;
			break;
		case 2:
			result = 0x11000621;
			break;
		case 3:
			result = 0x15000622;
			break;
		case 4:
			result = 0x10000623;
			break;
		case 5:
			result = 0x1c000624;
			break;
		case 6:
			result = 0xe000625;
			break;
		case 7:
			result = 0x10000626;
			break;
		case 8:
			result = 0x10000627;
			break;
		case 9:
			result = 0x16000628;
			break;
		case 10:
			result = 0x10000629;
			break;
		case 11:
			result = 0x1200062a;
			break;
		case 12:
			result = 0x1600062b;
			break;
		case 13:
			result = 0x1900062c;
			break;
		case 14:
			result = 0x1400062d;
			break;
		case 15:
			result = 0x1600062e;
			break;
		case 16:
			result = 0x1200062f;
			break;
		case 17:
			result = 0x11000630;
			break;
		case 18:
			result = 0xb000631;
			break;
		case 19:
			result = 0xb000632;
			break;
		case 20:
			result = 0xd000633;
			break;
		case 21:
			result = 0x13000634;
			break;
		case 22:
			result = 0x15000635;
			break;
		case 23:
			result = 0x11000636;
			break;
		case 24:
			result = 0xd000637;
			break;
		case 25:
			result = 0xd000638;
			break;
		case 26:
			result = 0xd000639;
			break;
		case 27:
			result = 0x1400063a;
			break;
		case 28:
			result = 0x2100063b;
			break;
		case 29:
			result = 0x1500063c;
			break;
		case 30:
			result = 0x1f00063d;
			break;
		case 31:
			result = 0x1400063e;
			break;
		case 32:
			result = 0x1800063f;
			break;
		case 33:
			result = 0xa000640;
			break;
		case 34:
			result = 0x10000641;
			break;
		case 35:
			result = 0xe000642;
			break;
		case 36:
			result = 0x1a000643;
			break;
		case 37:
			result = 0x1c000644;
			break;
		case 38:
			result = 0x1a000645;
			break;
		case 39:
			result = 0x1d000646;
			break;
		case 41:
			result = 0x1f000647;
			break;
		case 42:
			result = 0x21000648;
			break;
		case 43:
			result = 0x20000649;
			break;
		case 44:
			result = 0x2200064a;
			break;
		case 45:
			result = 0xf00064b;
			break;
		default:
			result = NONE;
			break;
		}
	}
	return result;
}

// Gets the string for the description of the wait screen, in the same way as online_task_get_title.
// @retail 0x6bd10
long online_task_get_description(long task_index)
{
	long result = 0;
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		switch (task->type)
		{
		case 0:
			result = 0x700064c;
			break;
		case 1:
			result = 0x1400064d;
			break;
		case 2:
			result = 0x1100064e;
			break;
		case 3:
			result = 0x1500064f;
			break;
		case 4:
			result = 0x10000650;
			break;
		case 5:
			result = 0x1c000651;
			break;
		case 6:
			result = 0xe000652;
			break;
		case 7:
			result = 0x10000653;
			break;
		case 8:
			result = 0x10000654;
			break;
		case 9:
			result = 0x16000655;
			break;
		case 10:
			result = 0x10000656;
			break;
		case 11:
			result = 0x12000657;
			break;
		case 12:
			result = 0x16000658;
			break;
		case 13:
			result = 0x19000659;
			break;
		case 14:
			result = 0x1400065a;
			break;
		case 15:
			result = 0x1600065b;
			break;
		case 16:
			result = 0x1200065c;
			break;
		case 17:
			result = 0x1100065d;
			break;
		case 18:
			result = 0xb00065e;
			break;
		case 19:
			result = 0xb00065f;
			break;
		case 20:
			result = 0xd000660;
			break;
		case 21:
			result = 0x13000661;
			break;
		case 22:
			result = 0x15000662;
			break;
		case 23:
			result = 0x11000663;
			break;
		case 24:
			result = 0xd000664;
			break;
		case 25:
			result = 0xd000665;
			break;
		case 26:
			result = 0xd000666;
			break;
		case 27:
			result = 0x14000667;
			break;
		case 28:
			result = 0x21000668;
			break;
		case 29:
			result = 0x15000669;
			break;
		case 30:
			result = 0x1f00066a;
			break;
		case 31:
			result = 0x1400066b;
			break;
		case 32:
			result = 0x1800066c;
			break;
		case 33:
			result = 0xa00066d;
			break;
		case 34:
			result = 0x1000066e;
			break;
		case 35:
			result = 0xe00066f;
			break;
		case 36:
			result = 0x1a000670;
			break;
		case 37:
			result = 0x1c000671;
			break;
		case 38:
			result = 0x1a000672;
			break;
		case 39:
			result = 0x1d000673;
			break;
		case 41:
			result = 0x1f000674;
			break;
		case 42:
			result = 0x21000675;
			break;
		case 43:
			result = 0x20000676;
			break;
		case 44:
			result = 0x22000677;
			break;
		case 45:
			result = 0xf000678;
			break;
		default:
			result = NONE;
			break;
		}
	}
	return result;
}

// Tells by its network address whether this is a development machine; those use test files in online storage.
// @retail 0x6bfa0
void online_check_development_address(void)
{
	bool development = false;

	for (dword i = 0; i < sizeof(g_online_development_address_table) / sizeof(g_online_development_address_table[0]); i++)
	{
		if (!memcmp(g_transport_and_bandwidth_globals.hardware_address, &g_online_development_address_table[i], sizeof(s_online_address)))
		{
			development = true;
			break;
		}
	}
	g_online_is_development_machine = development;
}

bool transport_is_started(void);
void online_presence_task_clear(long task_index);

long g_online_logon_task_index = NONE;
long g_online_last_logon_status = 10;
bool g_online_logon_message_waiting;

// Gets the status of the logon: 0 in progress, 1 connected, 2 the account needs attention, 3 an update is
// required, 4 the service cannot be reached, 5 the connection was lost, 6 invalid user, 7 the user logged on
// elsewhere, 8 the servers are busy, 10 any other failure. Without a task it is the last status that was
// found.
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
	if (task->type == 1) return task->result;
	if (task->flag_bits.failed) return task->result;
	handle = task->handle;
	if (!handle || handle == (void *)NONE)
	{
		result = 10;
		goto store_status;
	}
	if (!transport_is_started())
	{
		task->flag_bits.failed = true;
		task->result = 5;
		result = 5;
		goto store_status;
	}
	switch (XOnlineLogonTaskGetResults((XONLINETASK_HANDLE)handle))
	{
	case XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE: result = 4; break;
	case XONLINE_E_LOGON_CONNECTION_LOST: result = 5; break;
	case XONLINE_E_LOGON_INVALID_USER: result = 6; break;
	case XONLINE_E_LOGON_KICKED_BY_DUPLICATE_LOGON: result = 7; break;
	case XONLINE_E_LOGON_SERVERS_TOO_BUSY: result = 8; break;
	case XONLINE_E_LOGON_UPDATE_REQUIRED: result = 3; break;
	case XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT: result = 2; break;
	case XONLINE_S_LOGON_USER_HAS_MESSAGE: g_online_logon_message_waiting = true;
	// The message sets the flag but also falls through to failure status 10.
	default: result = 10; break;
	case XONLINE_S_LOGON_CONNECTION_ESTABLISHED: result = 1; goto store_status;
	case S_OK: result = 0; goto store_status;
	}
	task->flag_bits.failed = true;
	task->result = result;
store_status:
	g_online_last_logon_status = result;
return_status:
	return result;
}

// Lets the service go on with a task's request and returns the result. Without a connection it is 0x80151000,
// and E_FAIL if there is no request; the logon itself needs only the transport.
// @retail 0x6c670
HRESULT online_task_continue(s_online_operation_record *task)
{
	HRESULT result = E_FAIL;
	if (task && task->handle && task->handle != (void *)NONE)
	{
		if (task->type == 0 && transport_is_started() || online_logon_connected())
			result = XOnlineTaskContinue((XONLINETASK_HANDLE)task->handle);
		else
			result = 0x80151000;
	}
	return result;
}

// Running and idle leave the flags unchanged. Available results set bit 1 without ending the task.
// Completion clears the started bit and sets the finished bit, plus the failure bit on error.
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
			task->flags |= 2;
			break;
		case XONLINETASK_S_SUCCESS:
			{} // Falls through. The separate case is written this way to match the original's code.
		default:
			task->flags = (task->flags & ~1) | 4;
			break;
		}
	}
	else
	{
		task->flags = (task->flags & ~1) | 0x24;
	}
	return result;
}

// Before releasing the slot, runs the friends task until idle or failed, finishes a friends enumeration,
// or clears presence if still connected, depending on the task type.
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
			case 2:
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
			case 3:
				if (SUCCEEDED(XOnlineFriendsEnumerateFinish((XONLINETASK_HANDLE)handle)))
					online_task_continue(task);
				break;
			case 0x21:
				online_presence_task_clear(task_index);
				break;
			}
			XOnlineTaskClose((XONLINETASK_HANDLE)task->handle);
			task->handle = 0;
		}
		record_pool_release(g_online_tasks, task_index);
	}
}

// Takes a free task if the logon is established; otherwise NONE.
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
	s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data + (task_index & 0xffff);
	long type = task->type;
	long controller_index = task->controller_index;
	online_task_close(task_index);
	long new_index = datum_new_at_index_with_salt(g_online_tasks, task_index);
	s_online_operation_record *new_task = (s_online_operation_record *)g_online_tasks->data + (new_index & 0xffff);
	new_task->type = type;
	new_task->controller_index = controller_index;
	new_task->flags = 0;
}

// Gets the status of the logon; false if there is no logon task, and then it is the last status.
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

// Gets how open the network address translation is: 1 open, 2 moderate, 3 strict, 0 unknown or not logged on.
// @retail 0x6b550
long online_get_nat_type(void)
{
	long nat_type = 0;
	if (online_logon_connected())
	{
		switch (XOnlineGetNatType())
		{
		case XONLINE_NAT_OPEN:
			nat_type = 1;
			break;
		case XONLINE_NAT_MODERATE:
			nat_type = 2;
			break;
		case XONLINE_NAT_STRICT:
			nat_type = 3;
			break;
		}
	}
	return nat_type;
}

// Reports four bytes of user state. A null session pointer sends an all-zero session ID.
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
		XOnlineNotificationSetState(user_index, state_flags, id, 4, state_data);
	}
}

void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
bool player_slot_is_guest(long index);

/* Checks for a notification for a connected, non-guest user. A notification returns true even if
   its message is missing from the list, in which case the message entry stays zeroed. */
// @retail 0x6d080
bool online_notification_receive(long controller, s_channel_message *result)
{
	bool found = false;
	if (!player_slot_is_guest(controller) && online_logon_connected())
	{
		XONLINE_NOTIFICATION_EX_INFO notification;
		DWORD state_flags;
		found = XOnlineGetNotificationEx(controller, &notification, &state_flags) != FALSE;
		if (found)
		{
			switch (notification.bMessageType)
			{
			case 1: result->type = 0; break;
			case 2: result->type = 1; break;
			case 3: result->type = 2; break;
			case 4: result->type = 3; break;
			case 5: result->type = 4; break;
			case 6: result->type = 5; break;
			case 7: result->type = 6; break;
			default: result->type = 0; break;
			}
			result->id = notification.dwMessageID;
			memset(&result->entry, 0, sizeof(result->entry));
			result->flags[0] = (notification.dwNotifyFlags & 8) != 0;
			result->flags[1] = (notification.dwNotifyFlags & 4) != 0;
			result->flags[2] = (notification.dwNotifyFlags & 0x100) != 0;
			result->flags[3] = (notification.dwNotifyFlags & 0xff000000) != 0;
			s_entry entries[125];
			long count = 125;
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

void bandwidth_estimate_recalculate(void);
void transport_reset(void);
long online_task_get_change_logon_status(s_online_operation_record *task);
bool __stdcall online_logon_finish(s_online_operation_record *task);

/* A failed logon keeps its error status. Pending or connected becomes generic failure (10). */
static __forceinline void online_task_logon_failed(s_online_operation_record *task)
{
	task->flag_bits.finished = true;
	task->flag_bits.failed = true;
	if (task->result == 0 || task->result == 1)
		task->result = 10;
}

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
		case 0:
			break;
		case 1:
			if (!task->flag_bits.running)
			{
				g_transport_and_bandwidth_globals.observer->bandwidth_control_enabled = true;
				g_transport_and_bandwidth_globals.is_estimation_enabled = true;
				bandwidth_estimate_recalculate();
				transport_reset();
				if (online_logon_finish(task))
					task->flag_bits.running = true;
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

/* Goes on with the task that changes the logged-on users, and keeps the result as a logon status. The
   change is over with 0x1513f1; every failure marks the task finished and failed. */
// @retail 0x6c360
bool online_change_logon_task_update(s_online_operation_record *task)
{
	bool result = false;
	switch (online_task_continue(task))
	{
	case (long)0x80151001:
		task->result = 4;
		break;
	case (long)0x80151003:
		task->result = 8;
		break;
	case (long)0x80151002:
		task->result = 3;
		break;
	case (long)0x80151006:
		task->result = 6;
		break;
	case (long)0x80151300:
		{
			long status = online_task_get_change_logon_status(task);
			task->result = 10;
			if (status == 2)
				task->result = status;
		}
		break;
	case 0:
	case 0x1513f0:
		task->result = 0;
		result = true;
		break;
	case 0x1513f1:
		task->flag_bits.finished = true;
		task->result = 1;
		if (online_logon_finish(task))
			result = true;
		else
		{
			task->flag_bits.failed = true;
			if (task->result == 0 || task->result == 1)
				task->result = 10;
		}
		break;
	default:
		task->result = 10;
		break;
	}
	if (!result)
	{
		task->flag_bits.finished = true;
		task->flag_bits.failed = true;
	}
	return result;
}

extern bool g_online_offering_has_unseen_downloads;
long online_friends_startup(void);
void online_file_task_finished(long result, long task_index);

// Updates each type of request and schedules automatic closure for the update after completion.
// Only the main logon task can stop the walk by returning false.
// @retail 0x6c560
bool online_task_update_by_type(s_online_operation_record *task, long task_index)
{
 bool result = true;
 if ((task->flags & 1) && !(task->flags & 4))
 {
  switch (task->type)
  {
  case 0:
   result = online_logon_task_update(task, task_index);
   break;
  case 1:
   online_change_logon_task_update(task);
   break;
  case 2:
   {
    HRESULT status = online_task_update(task);
    if (FAILED(status) && status != (HRESULT)0x80151000)
     online_friends_startup();
   }
   break;
  case 41:
  case 42:
  case 43:
  case 44:
   {
    HRESULT status = online_task_update(task);
    if (!(task->flags & 1))
     online_file_task_finished(status, task_index);
   }
   break;
  case 13:
   {
    HRESULT status = online_task_update(task);
    if ((task->flags & 4) && status == 0x153101)
     g_online_offering_has_unseen_downloads = true;
   }
   break;
  default:
   online_task_update(task);
   break;
  }
 }
 if (task->flags & 4)
 {
  if (task->flags & 8)
   task->flags = (task->flags & ~8) | 16;
  else if (task->flags & 16)
   online_task_close(task_index);
 }
 return result;
}

void presence_name_cache_update(s_presence_name_cache *cache);

/* Finds the first occupied slot at or after index. Written this way to match the original's code. */
static __forceinline long online_task_next_absolute_index(s_record_pool *data, long index)
{
 long result = NONE;
 if (index >= 0 && index < data->high_water_index)
 {
  long count = data->high_water_index;
  dword *bits = data->bitmap;
  do
  {
   if (bits[index >> 5] & (1 << (index & 0x1f)))
   {
    result = index;
    break;
   }
   index++;
  } while (index < count);
 }
 return result;
}

static __forceinline s_online_operation_record *online_task_next(s_record_pool_iterator *iterator, s_record_pool *data)
{
 long index = online_task_next_absolute_index(iterator->data, iterator->index + 1);
 s_online_operation_record *result;
 if (index != NONE)
 {
  result = (s_online_operation_record *)(data->data + data->size * index);
  iterator->index = index;
  iterator->datum_index = (result->salt << 16) | index;
 }
 else
 {
  iterator->index = data->maximum_count;
  iterator->datum_index = NONE;
  result = 0;
 }
 return result;
}

// Only pending or connected logons allow updates. If the logon task stops the walk, the remaining
// tasks are skipped but the team name cache still gets its update.
// @retail 0x6b4a0
void online_tasks_update(void)
{
 if (g_online_logon_task_index != NONE)
 {
  long status = online_task_get_logon_status(g_online_logon_task_index);
  if (status >= 0 && status <= 1)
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
   presence_name_cache_update(&g_online_presence_name_cache);
  }
 }
}
