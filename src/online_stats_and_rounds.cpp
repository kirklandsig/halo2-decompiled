// @flags /O2 /Gr
/* The online tasks that read and write statistics, and those that register an online round, extend it and
   report its results. Each function that starts a task returns the task's index, or NONE. */

#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>
#include "online_stats_and_rounds.h"
#include "record_pool.h"
#include "network_session_records.h"

enum
{
	/* flags of the calls that register and report a round */
	k_round_register_flags = 0xc,          /* always passed */
	k_round_register_teams_flag = 0x10,
	k_round_report_host_flag = 0x1,        /* this machine is the host of the game */
	k_round_report_no_statistics_flag = 0x2,

	k_maximum_round_report_operations = 1000
};

/* The error of the service that lets an extension be tried again. */
#define k_online_error_extension_unavailable 0x8015b108

static inline s_online_operation_record *online_task_try_and_get(long task_index)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < data->high_water_index)
		{
			s_online_operation_record *candidate =
				(s_online_operation_record *)(data->data + data->size * absolute_index);
			if (candidate->salt != 0 && candidate->salt == (task_index >> 16))
				task = candidate;
		}
	}
	return task;
}

static __forceinline long online_task_allocate_if_logged_on();

/* A guest or an invalid user in any request prevents the entire batch from being read. */
// @retail 0x92220
long online_stats_read(word count, XONLINE_STAT_SPEC *specs)
{
	long result = NONE;
	for (long i = 0; i < count; i++)
	{
		dword flags = specs[i].xuidUser.dwUserFlags;
		if (flags == k_local_user_signature || (flags & k_user_guest_number_mask))
			goto done;
	}
	{
		long task_index = online_task_allocate_if_logged_on();
		s_online_operation_record *task = (s_online_operation_record *)datum_get_inlined(g_online_tasks, task_index);
		if (task)
		{
			if (SUCCEEDED(XOnlineStatRead(count, specs, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_stats_read;
				task->controller_index = NONE;
				result = task_index;
			}
			else
			{
				online_task_close(task_index);
				result = NONE;
			}
		}
		else
			result = task_index;
	}
done:
	return result;
}

/* The read fills the buffers referenced by specs and uses extra_buffer for additional data. */
// @retail 0x92330
bool online_stats_read_result(long task_index, XONLINE_STAT_SPEC *specs, word count, byte *extra_buffer,
	word extra_size)
{
	s_online_operation_record *task = (s_online_operation_record *)datum_get_inlined(g_online_tasks, task_index);
	bool result = false;
	if (task && online_logon_connected() && (task->flag_bits.has_results || task->flag_bits.finished))
	{
		if (SUCCEEDED(XOnlineStatReadGetResult((XONLINETASK_HANDLE)task->handle, count, specs, extra_size,
			extra_buffer)))
			result = true;
	}
	return result;
}

/* Matchmaking uses this task to save changed player settings. The caller checks the result
   with online_stats_write_succeeded before marking the settings as saved. */
// @retail 0x923c0
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count)
{
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		s_record_pool *pool = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < pool->high_water_index)
		{
			byte *records = pool->data;
			long record_size = pool->size;
			s_online_operation_record *task = (s_online_operation_record *)(records + record_size * absolute_index);
			if (task->salt != 0 && task->salt == (task_index >> 16))
			{
				HRESULT status = XOnlineStatWrite(count, specs, NULL, (PXONLINETASK_HANDLE)&task->handle);
				if (SUCCEEDED(status))
				{
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_stats_write;
					task->controller_index = NONE;
				}
				else
				{
					online_task_close(task_index);
					task_index = NONE;
				}
			}
		}
	}
	return task_index;
}

/* Only a running or finished task can supply a write result while signed in. */
// @retail 0x92450
bool online_stats_write_succeeded(long task_index)
{
	s_online_operation_record *task = online_task_try_and_get(task_index);
	bool result = false;
	if (task && online_logon_connected() &&
		(task->flags & (_online_task_has_results_flag | _online_task_finished_flag)))
	{
		HANDLE result_handle;
		PXONLINE_STAT_ATTACHMENT_REFERENCE references;
		DWORD count;
		if (SUCCEEDED(XOnlineStatWriteGetResult((XONLINETASK_HANDLE)task->handle, &result_handle, &references, &count)))
			result = true;
	}
	return result;
}

/* Registers this machine for the given number of seconds. Registration, reporting and extension
   share a task type with statistics reads. */
// @retail 0x924e0
long online_round_register(bool teams_enabled, XNKID const *session_id, ULONGLONG const *round_key, long seconds)
{
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			XONLINE_ARB_ID id;
			id.SessionID = *session_id;
			id.qwRoundID = *round_key;
			dword flags = (teams_enabled ? k_round_register_teams_flag : 0) | k_round_register_flags;
			if (SUCCEEDED(XOnlineArbitrationRegister(&id, seconds, flags, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_stats_read;
				task->controller_index = NONE;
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

/* The same as online_task_new_if_logged_on, which the original has here once more. */
static __forceinline long online_task_allocate_if_logged_on()
{
	long task_index;
	if (online_logon_connected())
	{
		task_index = record_pool_allocate(g_online_tasks);
		if (task_index != NONE)
		{
			s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data + (task_index & 0xffff);
			task->handle = 0;
			task->type = NONE;
			task->controller_index = NONE;
			task->flags = 0;
		}
	}
	else
		task_index = NONE;
	return task_index;
}

/* Reports the round on behalf of this machine. Even when the caller skips all statistics,
   the supplied operations must pass the checks for guests, invalid users and their number.
   Each operation must be a replacement, increment or condition so that it supplies a user. */
// @retail 0x925c0
long online_round_report(XNKID const *session_id, ULONGLONG const *round_key, long count,
	XONLINE_STAT_PROC const *procedures, bool is_local_host, bool skip_statistics)
{
	long task_index = NONE;
	for (long i = 0; i < count; i++)
	{
		XUID const *user = NULL;
		if (procedures[i].wProcedureID == XONLINE_STAT_PROCID_UPDATE_REPLACE ||
			procedures[i].wProcedureID == XONLINE_STAT_PROCID_UPDATE_INCREMENT)
			user = &procedures[i].Update.xuid;
		else if (procedures[i].wProcedureID == XONLINE_STAT_PROCID_CONDITIONAL)
			user = &procedures[i].Conditional.xuid;
		if (user->dwUserFlags == k_local_user_signature || (user->dwUserFlags & k_user_guest_number_mask))
			goto done;
	}
	if (count <= k_maximum_round_report_operations)
	{
		task_index = online_task_allocate_if_logged_on();
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			XONLINE_ARB_ID id;
			id.SessionID = *session_id;
			id.qwRoundID = *round_key;
			dword flags = (is_local_host ? k_round_report_host_flag : 0) | (skip_statistics ?
				k_round_report_no_statistics_flag : 0);
			if (SUCCEEDED(XOnlineArbitrationReport(&id, skip_statistics ? 0 : count, procedures, NULL, flags, NULL,
				(PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_stats_read;
				task->controller_index = NONE;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
done:
	return task_index;
}

/* Tells whether the extension of a round failed in a way after which online_round_update keeps the round and tries
   again. */
// @retail 0x92750
bool online_task_service_unavailable(long task_index)
{
	bool result = false;
	s_online_operation_record *task = online_task_try_and_get(task_index);
	if (online_task_continue(task) == k_online_error_extension_unavailable)
		result = true;
	return result;
}

/* Requests an extension in seconds. online_round_update passes the full registration time. */
// @retail 0x927b0
long online_round_extend(XNKID const *session_id, ULONGLONG const *round_key, word seconds)
{
	long task_index = online_task_new_if_logged_on();
	long result = task_index;
	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			XONLINE_ARB_ID id;
			id.SessionID = *session_id;
			id.qwRoundID = *round_key;
			if (SUCCEEDED(XOnlineArbitrationExtendRound(&id, seconds, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_stats_read;
				task->controller_index = NONE;
			}
			else
			{
				online_task_close(task_index);
				result = NONE;
			}
		}
	}
	return result;
}
