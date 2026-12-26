/* Signs local players in and out of Xbox Live, checks required services and handles online file results. */

#ifndef ONLINE_LOGON_H
#define ONLINE_LOGON_H

#include "base_definitions.h"
#include <xtl.h>

enum
{
	k_online_service_count = 13,

	/* Two services that the game also looks up individually after sign-in. */
	k_online_service_20 = 0x14,
	k_online_service_result_upload = 0x4d530064    /* the servers that take the results of games */
};

/* How the logon went for its users (online_get_logon_users_status, online_task_get_change_logon_status). */
enum e_online_logon_users_status
{
	_online_logon_users_fine,
	_online_logon_users_have_message,
	_online_logon_users_need_management    /* Stored directly as _online_logon_account_needs_attention. */
};

struct s_online_operation_record;

/* A service that the logon asks for. connect is set when the service was found. */
struct s_online_service
{
	DWORD service_id;
	long is_required;               /* the logon fails without it */
	bool connect;
};

extern s_online_service g_online_logon_service_table[k_online_service_count];

/* Reports account management before waiting messages. Other results count as fine. */
long __fastcall online_get_logon_users_status(void);

/* The same as online_get_logon_users_status, for a task that changed the users of the logon. */
long __fastcall online_task_get_change_logon_status(s_online_operation_record *task);

/* Converts an e_gamepad_button to a passcode key. Returns 0 for a button a passcode cannot use. */
byte __fastcall online_passcode_from_button(byte button);

/* Cancels transfers and closes tasks if a logon exists. Always clears controller accounts, resets
   transport and marks the downloaded configuration, playlists and daily message unavailable. */
void __fastcall online_logon_end(void);

/* Turns the result code of an online file task into an e_online_storage_status and reports it to the
   request that the task was for. */
void __fastcall online_file_task_finished(long result, long task_index);

/* Closes this controller's friends list and clan tasks and requests a change to the remaining users.
   Returns the task index or NONE if no request starts. Removing the last user ends the logon. */
long __stdcall online_logon_remove_user(long controller);

#endif
