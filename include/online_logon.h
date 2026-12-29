/* Lists the Xbox Live services requested at sign-in, checks logon user status, converts passcode buttons,
   signs players out and reports online file task results. */

#ifndef ONLINE_LOGON_H
#define ONLINE_LOGON_H

#include "base_definitions.h"
#include <xtl.h>

enum
{
	k_online_service_count = 13,

	/* Two services that the game also looks up individually after sign-in. Before it asks to add or remove a user,
	   it closes its connection to service 20 if the sign-in found that service and its address is known. What the
	   service does is unknown, so it goes by its number. */
	k_online_service_20 = 0x14,
	k_online_service_result_upload = 0x4d530064    /* the servers that take the results of games */
};

/* How the logon went for its users (online_get_logon_users_status, online_task_get_change_logon_status). */
enum e_online_logon_users_status
{
	_online_logon_users_fine,
	_online_logon_users_have_message,
	_online_logon_users_need_management    /* Also copied into the task's result. There the same number is
	                                          _online_logon_account_needs_attention (e_online_logon_status). */
};

struct s_online_operation_record;

/* A service that the logon asks for. */
struct s_online_service
{
	DWORD service_id;
	long is_required;               /* the logon fails without it */
	bool is_available;              /* set by online_logon_finish if the service was found */
};

extern s_online_service g_online_logon_service_table[k_online_service_count];

/* Returns the e_online_logon_users_status of the current logon. Account management counts before waiting
   messages. Other results count as fine. */
long __fastcall online_get_logon_users_status(void);

/* Returns the same status for a task that changed the users of the logon. */
long __fastcall online_task_get_change_logon_status(s_online_operation_record *task);

/* Converts an e_gamepad_button to a passcode key. Returns 0 for a button a passcode cannot use. */
byte __fastcall online_passcode_from_button(byte button);

/* Ends the logon for all users. Cancels transfers and closes tasks if a logon exists. Always clears controller
   accounts, resets transport and marks the downloaded configuration, playlists and daily message unavailable. */
void __fastcall online_logon_end(void);

/* Converts the result of an online file task to an e_online_storage_status, closes the task and reports
   the outcome to the waiting request. */
void __fastcall online_file_task_finished(long result, long task_index);

/* Signs out this controller's user: closes the friends list and clan tasks and asks the service to go on with
   the remaining users. Returns the task index or NONE if no request starts. Removing the last user ends the
   logon. */
long __stdcall online_logon_remove_user(long controller);

#endif
