// @flags /O2 /Gr
/* Starts online tasks to read and write statistics and to register, extend and report rounds.
   A round is a game whose results the service arbitrates. Each machine registers for it and sends
   its own report. Each function that starts a task returns the task's index, or NONE.
   Start at online_stats_read and online_stats_write for statistics, or online_round_register for a round. */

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
	k_round_register_flags = 0xc,          /* always passed, and nothing tells what the two bits mean */
	k_round_register_teams_flag = 0x10,
	k_round_report_host_flag = 0x1,        /* this machine is the host of the game */
	k_round_report_no_statistics_flag = 0x2,

	k_maximum_round_report_operations = 1000
};

/* The error of the service that lets an extension be tried again. */
#define k_online_error_extension_unavailable 0x8015b108

// Reserves an online task while signed in, or returns NONE. The forward declaration keeps
// the allocation inline in the statistics read below.
static __forceinline long online_task_allocate_if_logged_on();

// Starts a batch read of online statistics. Rejects the entire batch if any request names a guest
// or a player without an online account.
// @retail 0x92220
long online_stats_read(word count, XONLINE_STAT_SPEC *specs)
{
	long result = NONE;
	for (long spec_index = 0; spec_index < count; spec_index++)
	{
		dword flags = specs[spec_index].xuidUser.dwUserFlags;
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

/* Collects the results of online_stats_read and returns true if the service supplies them.
   The task must have results or be finished, and the console must still be connected.
   The results go into the buffers that specs points to, and extra_buffer takes additional data. */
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

/* Starts a task that writes statistics. Matchmaking uses it to save changed player settings and
   checks the result with online_stats_write_succeeded before marking the settings as saved. */
// @retail 0x923c0
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count)
{
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		// Keep the pool lookup here so the compiler loads the record base before the stride.
		s_record_pool *pool = g_online_tasks;
		long absolute_index = task_index & k_online_task_slot_mask;
		if (absolute_index < pool->high_water_index)
		{
			byte *records = pool->data;
			long record_size = pool->size;
			s_online_operation_record *task = (s_online_operation_record *)(records + record_size * absolute_index);
			if (task->salt != 0 && task->salt == (task_index >> k_online_task_salt_shift))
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

// Tells whether the statistics write succeeded. Checks the result only while signed in and once
// the task has results or has finished.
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

/* Registers this machine for a round for the given number of seconds. Registration, reporting and extension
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

/* Reserves and clears an online task while connected. Returns its index, or NONE when signed out or
   when no task is free. The original has online_task_new_if_logged_on here once more. The allocation
   and the lookup stand together so that both are inlined where this is called. */
static __forceinline long online_task_allocate_if_logged_on()
{
	long task_index;
	if (online_logon_connected())
	{
		task_index = record_pool_allocate(g_online_tasks);
		if (task_index != NONE)
		{
			s_online_operation_record *task = (s_online_operation_record *)g_online_tasks->data +
				(task_index & k_online_task_slot_mask);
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
   the supplied operations must pass the checks for guests, local accounts and the operation count.
   Each operation must be a replacement, increment or condition so that it supplies a user. */
// @retail 0x925c0
long online_round_report(XNKID const *session_id, ULONGLONG const *round_key, long count,
	XONLINE_STAT_PROC const *procedures, bool is_local_host, bool skip_statistics)
{
	long task_index = NONE;
	for (long operation = 0; operation < count; operation++)
	{
		XUID const *user = NULL;
		if (procedures[operation].wProcedureID == XONLINE_STAT_PROCID_UPDATE_REPLACE ||
			procedures[operation].wProcedureID == XONLINE_STAT_PROCID_UPDATE_INCREMENT)
			user = &procedures[operation].Update.xuid;
		else if (procedures[operation].wProcedureID == XONLINE_STAT_PROCID_CONDITIONAL)
			user = &procedures[operation].Conditional.xuid;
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
			dword flags = (is_local_host ? k_round_report_host_flag : 0) |
				(skip_statistics ? k_round_report_no_statistics_flag : 0);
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

/* Advances the task and returns true only if the service says the round extension is unavailable.
   For this error, online_round_update keeps the round registered and tries again later. */
// @retail 0x92750
bool online_round_extension_unavailable(long task_index)
{
	bool result = false;
	s_online_operation_record *task = online_task_try_and_get(task_index);
	if (online_task_continue(task) == k_online_error_extension_unavailable)
		result = true;
	return result;
}

/* Starts a task that asks the service to extend a round's registration. online_round_update passes the
   full registration time as seconds. */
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
