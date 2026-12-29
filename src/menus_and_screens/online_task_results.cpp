// @flags /O2 /arch:SSE /Gr
/* Reads the progress of an online file transfer and chooses the dialog for a result of the online service.
   No menu shows the progress: both calls of matchmaking_hopper_file_is_downloading pass NULL for it.
   Most of the dialogs report an error. One tells that a message for the account is waiting. */

#include "base_definitions.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>
#include "online_task_results.h"
#include "dialog_screens.h"
#include "layout_checks.h"

// A service result selects a dialog in the interface globals.
struct s_online_error_dialog
{
	dword result;
	dword dialog;                   /* the number of a dialog, e_dialog */
};
CHECK_SIZE(s_online_error_dialog, 8);

#define k_online_percent_to_fraction 0.01f

enum
{
	k_online_error_dialog_count = 40,
	_dialog_other_online_error = 0x6f,
	_dialog_change_users_error = 0x9b      /* also for result 0x80151101, whose cause is unknown */
};

/* The rows with two bare numbers are results that nothing else in the game tests, with dialogs that nothing else
   opens. Their texts are in the game's data, so what they report is unknown from the source. */
s_online_error_dialog g_online_error_dialog_table[k_online_error_dialog_count] =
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
	{ 0x80152111, (int)_dialog_no_clan_or_member },
	{ 0x80152112, 0x6d },
	{ 0x80152002, 0x8f },
	{ 0x80152003, (int)_dialog_not_shown_after_send },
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
	{ 0x80151101, _dialog_change_users_error },
	{ XONLINE_S_LOGON_USER_HAS_MESSAGE, _dialog_account_message_waiting },
	{ XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT, _dialog_account_needs_attention },
	{ 0x8015b004, 0x9e },
	{ 0x8015b005, 0x9f },
	{ 0x8015b006, 0xa0 },
	{ k_change_users_error_of_a_user, _dialog_change_users_error },
};

/* Returns true if it reads the storage transfer progress and writes it as a fraction from 0 to 1.
   If the task is gone or the progress cannot be read, it sets progress to zero and returns false. */
// @retail 0xb49a0
bool online_task_transfer_get_fraction_done(long task_index, real *progress)
{
	bool success = false;

	*progress = 0.0f;
	if (task_index != NONE)
	{
		// Keep the result check inside the slot and salt checks for the original compiler.
		s_record_pool *tasks = g_online_tasks;
		long absolute_index = task_index & k_online_task_slot_mask;
		if (absolute_index < tasks->high_water_index)
		{
			s_online_operation_record *task = (s_online_operation_record *)(tasks->data + tasks->size * absolute_index);
			if (task->salt != 0 && task->salt == (task_index >> k_online_task_salt_shift))
			{
				dword percent;
				if (XOnlineStorageGetProgress((XONLINETASK_HANDLE)task->handle, &percent, NULL, NULL) >= 0)
				{
					*progress = (real)percent * k_online_percent_to_fraction;
					success = true;
				}
			}
		}
	}

	return success;
}

/* Returns the dialog for an online service result, including the notice of a waiting account message.
   Results missing from the table share one error dialog. */
// @retail 0xb4a20
dword online_result_get_error_dialog(dword result)
{
	dword dialog = _dialog_other_online_error;

	for (dword row = 0; row < k_online_error_dialog_count; row++)
	{
		if (g_online_error_dialog_table[row].result == result)
		{
			dialog = g_online_error_dialog_table[row].dialog;
			break;
		}
	}

	return dialog;
}
