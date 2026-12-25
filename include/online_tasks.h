/* The online tasks: each stands for one request to the online service that runs in the background, and is
   known by its task index. Also the state of the logon, on which nearly all other tasks depend. */

#ifndef ONLINE_TASKS_H
#define ONLINE_TASKS_H

#include <xtl.h>
#include "base_definitions.h"
#include "data_array.h"

/* What online_task_get_logon_status tells about signing in to the online service. */
enum e_online_logon_status
{
	_online_logon_in_progress = 0,
	_online_logon_connected,
	_online_logon_account_needs_attention,
	_online_logon_update_required,
	_online_logon_service_unreachable,
	_online_logon_connection_lost,
	_online_logon_invalid_user,
	_online_logon_signed_in_elsewhere,
	_online_logon_servers_busy,
	_online_logon_failed = 10
};

/* a machine's network address */
struct s_online_address
{
	byte bytes[6];
};

/* Bits 0, 1, 2 and 5 mark a started task, available results (connected for logon), completion and failure.
   On completion, bit 3 becomes bit 4 so the next update closes the task.
   Logon tasks store their status in result for online_task_get_logon_status. */
/* two of the kinds in s_online_operation_record::type, and a mask for its flags */
enum
{
	_online_task_first_sign_in = 0,
	_online_task_change_users = 1,
	k_online_task_is_finished_flag = 1 << 2
};

struct s_online_operation_record
{
	short salt;
	union
	{
		word flags;
		struct
		{
			word started : 1;
			word running : 1;
			word finished : 1;
			word unknown3 : 2;
			word failed : 1;
		} flag_bits;
	};
	long type;
	long controller_index;
	void *handle;
	long result;
};

extern s_record_pool *g_online_tasks;

/* Returns null for a missing task or a reused slot. online_task_from_index calls this lookup. */
static inline s_online_operation_record *online_task_try_get(long task_index)
{
	s_online_operation_record *result = 0;

	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long index = task_index & 0xffff;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = *(short *)datum;

			if (salt != 0 && salt == (task_index >> 16))
			{
				result = (s_online_operation_record *)datum;
			}
		}
	}

	return result;
}

/* gets a task by its index without testing that it is still the same task */
static inline s_online_operation_record *online_task_get_unchecked(long task_index)
{
	return (s_online_operation_record *)g_online_tasks->data + (task_index & 0xffff);
}

void online_tasks_initialize(void);
/* what online_task_poll returns */
enum e_online_task_status
{
	_online_task_started = 0,
	_online_task_has_first_results,
	_online_task_finished,
	_online_task_failed,
	_online_task_not_started,
	_online_task_gone
};

long online_task_poll(long task_index);
inline long online_task_new(void);
long online_task_get_type(long task_index);
long online_task_find(long type, long controller_index);
long online_task_exists(long type, long controller_index);
s_online_operation_record *online_task_from_index(long task_index);
void online_task_close(long task_index);
long online_task_new_if_logged_on(void);
void online_task_restart(long task_index);
long online_task_get_title(long task_index);
long online_task_get_description(long task_index);
void online_check_development_address(void);

/* the task of the logon to the online service, or NONE */
extern long g_online_logon_task_index;
long online_task_get_logon_status(long task_index);

static inline bool online_logon_connected(void)
{
	bool connected = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case 1:
			connected = true;
			break;
		}
	}
	return connected;
}

struct s_channel_message;

/* Closes tasks in passes. Presence (33), friends (2), changing users (1) and logon (0) can close when at
   most 4, 3, 2 and 1 tasks remain, respectively. Mute list startup (11) waits until all mute list tasks
   (12) are gone. */
void __fastcall online_tasks_dispose_all(void);

void __fastcall online_tasks_dispose(void);
HRESULT __fastcall online_task_continue(s_online_operation_record *task);

/* Gets the status of the logon; false if there is no logon task, and then it is the last status. */
bool __fastcall online_get_logon_status(long *status);

/* Tells whether the logon to the online service is established. */
bool __fastcall online_is_logged_on();

/* Gets how open the network address translation is: 1 open, 2 moderate, 3 strict, 0 unknown or not logged
   on. */
long __fastcall online_get_nat_type(void);

/* Reports four bytes of user state. A null session pointer sends an all-zero session ID. */
void __fastcall online_set_notification_state(
	const XNKID *session_id, DWORD user_index, BYTE *state_data, DWORD state_flags);

/* Checks for a notification for a connected, non-guest user. A notification returns true even if its
   message is missing from the list, in which case the message entry stays zeroed. */
bool __fastcall online_notification_receive(long controller, s_channel_message *result);

/* Only pending or connected logons allow updates. If the logon task stops the walk, the remaining tasks
   are skipped but the team name cache still gets its update. */
void __fastcall online_tasks_update(void);

extern bool g_online_is_development_machine;
extern bool g_online_logon_message_waiting;

#endif
