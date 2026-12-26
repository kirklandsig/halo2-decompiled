// @flags /O2 /arch:SSE /Gr
/* What the interface shows of an online task: the progress of a transfer, and the dialog for the result the task
   failed with. */

#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>
#include "online_task_results.h"
#include "dialog_screens.h"
#include "layout_checks.h"

/* The dialog that tells of a failure. The results and dialogs that have a name elsewhere have it here too. */
struct s_online_error_dialog
{
	dword result;
	dword dialog;                   /* the number of a dialog, e_dialog */
};
CHECK_SIZE(s_online_error_dialog, 8);

enum
{
	k_online_error_dialog_count = 40,
	_dialog_other_online_error = 0x6f
};

s_online_error_dialog g_online_error_string_table[k_online_error_dialog_count] =
{
	{ 0x80152100, 0x5e },
	{ 0x80152101, 0x5f },
	{ 0x80152102, 0x60 },
	{ 0x80152103, 0x61 },
	{ 0x80152104, 0x62 },
	{ 0x80152105, 0x63 },
	{ 0x80152106, 0x64 },
	{ 0x80152108, 0x65 },
	{ 0x80152109, 0x66 },
	{ 0x8015210a, 0x67 },
	{ 0x8015210b, 0x68 },
	{ 0x8015210c, _dialog_clan_rank_too_low },
	{ 0x8015210d, 0x69 },
	{ 0x8015210e, 0x6a },
	{ 0x8015210f, 0x6b },
	{ 0x80152110, 0x6c },
	{ 0x80152111, 0x5c },
	{ 0x80152112, 0x6d },
	{ 0x80152002, 0x8f },
	{ 0x80152003, 0x90 },
	{ 0x80152004, 0x91 },
	{ 0x80152006, 0x92 },
	{ 0x80152007, 0x93 },
	{ 0x80152008, 0x94 },
	{ 0x80152009, 0xb6 },
	{ 0x8015200a, 0x95 },
	{ k_online_error_not_connected, _dialog_connection_unavailable },
	{ XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE, _dialog_connection_unavailable },
	{ XONLINE_E_LOGON_UPDATE_REQUIRED, _dialog_online_update_required },
	{ XONLINE_E_LOGON_SERVERS_TOO_BUSY, _dialog_online_servers_busy },
	{ XONLINE_E_LOGON_CONNECTION_LOST, _dialog_online_connection_lost },
	{ XONLINE_E_LOGON_KICKED_BY_DUPLICATE_LOGON, _dialog_signed_in_elsewhere },
	{ XONLINE_E_LOGON_INVALID_USER, _dialog_invalid_online_account },
	{ 0x80151101, 0x9b },
	{ 0x001512f0, 0x28 },
	{ XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT, _dialog_account_needs_attention },
	{ 0x8015b004, 0x9e },
	{ 0x8015b005, 0x9f },
	{ 0x8015b006, 0xa0 },
	{ 0x80151300, 0x9b },
};

/* Reports storage transfer progress from 0 to 1. If the task is gone or the progress cannot be read,
   it sets progress to zero and returns false. */
// @retail 0xb49a0
bool online_task_transfer_get_fraction_done(long task_index, real *progress)
{
	bool success = false;

	*progress = 0.0f;
	if (task_index != NONE)
	{
		s_record_pool *tasks = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < tasks->high_water_index)
		{
			s_online_operation_record *task = (s_online_operation_record *)(tasks->data + tasks->size * absolute_index);
			if (task->salt != 0 && task->salt == (task_index >> 16))
			{
				dword hundredths;
				if (XOnlineStorageGetProgress((XONLINETASK_HANDLE)task->handle, &hundredths, NULL, NULL) >= 0)
				{
					*progress = (real)hundredths * 0.01f;
					success = true;
				}
			}
		}
	}

	return success;
}

/* Results missing from the table share one dialog. */
// @retail 0xb4a20
dword online_result_get_error_dialog(dword result)
{
	dword dialog = _dialog_other_online_error;

	for (dword i = 0; i < k_online_error_dialog_count; i++)
	{
		if (g_online_error_string_table[i].result == result)
		{
			dialog = g_online_error_string_table[i].dialog;
			break;
		}
	}

	return dialog;
}
