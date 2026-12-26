/* Signs players in to Xbox Live and out again: the logon with up to four users at once, the services it
   asks for, and what depends on the users, such as mute lists, passcodes and the presence that friends
   see. */

#ifndef ONLINE_LOGON_H
#define ONLINE_LOGON_H

#include "base_definitions.h"
#include <xtl.h>

struct s_online_operation_record;

/* A service that the logon asks for. connect is set when the service was found. */
struct s_online_service
{
	DWORD service_id;
	long is_required;               /* the logon fails without it */
	bool connect;
};

enum
{
	k_online_service_count = 13,

	/* the services that the code asks for by themselves */
	k_online_service_20 = 0x14,
	k_online_service_result_upload = 0x4d530064    /* the servers that take the results of games */
};

extern s_online_service g_online_logon_service_table[k_online_service_count];

/* How the logon went for its users (online_get_logon_users_status, online_task_get_change_logon_status). */
enum e_online_logon_users_status
{
	_online_logon_users_fine,
	_online_logon_users_have_message,
	_online_logon_users_need_management    /* the account of one does */
};

/* Returns the e_online_logon_users_status of the current logon. */
long __fastcall online_get_logon_users_status(void);

/* The same as online_get_logon_users_status, for a task that changed the users of the logon. */
long __fastcall online_task_get_change_logon_status(s_online_operation_record *task);

/* Gets the passcode key of a controller button, or 0 for a button that no passcode can use. */
byte __fastcall online_passcode_from_button(byte button);

/* With a logon task, cancels pending transfers and disposes of all online tasks. */
void __fastcall online_logon_end(void);

/* Turns the result code of an online file task into an e_online_storage_status and reports it to the
   request that the task was for. */
void __fastcall online_file_task_finished(long result, long task_index);

/* Signs a user out: closes the tasks of the controller and takes the user out of the logon,
   or ends the logon if nobody else is left. Returns the task or NONE. */
long __stdcall online_logon_remove_user(long controller);

#endif
