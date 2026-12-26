/* The online tasks: each stands for one request to the online service that runs in the background, and is
   known by its task index. Also the state of the logon, on which nearly all other tasks depend. */

#ifndef ONLINE_TASKS_H
#define ONLINE_TASKS_H

#include <xtl.h>
#include "base_definitions.h"
#include "data_array.h"

/* a machine's network address */
struct s_online_address
{
	byte bytes[6];
};

/* What a task does (s_online_operation_record::type). Nothing creates a task of the types called unused,
   though the wait screen has a title and a description for each of them. */
enum e_online_task_type
{
	_online_task_type_logon,                      /* lasts as long as anybody is signed in */
	_online_task_type_change_users,               /* adds a user to the logon or takes one out */
	_online_task_type_friends,                    /* runs beside the logon and is started again if it fails */
	_online_task_type_friends_enumerate,          /* the friends of one user */
	_online_task_type_friend_request,
	_online_task_type_friend_request_by_name,
	_online_task_type_match_search,
	_online_task_type_match_session_create,
	_online_task_type_match_session_delete,
	_online_task_type_match_session_find,
	_online_task_type_match_session_update,
	_online_task_type_mutelist_startup,           /* has to outlast the tasks that read the mute lists */
	_online_task_type_mutelist_get,
	_online_task_type_check_new_content,
	_online_task_type_unused_14,
	_online_task_type_unused_15,
	_online_task_type_unused_16,
	_online_task_type_unused_17,
	_online_task_type_stats_read,                 /* also registers, extends and reports an online round */
	_online_task_type_stats_write,
	_online_task_type_unused_20,
	_online_task_type_unused_21,
	_online_task_type_feedback,
	_online_task_type_teams_enumerate,            /* the teams of one user */
	_online_task_type_team_create,
	_online_task_type_team_delete,
	_online_task_type_unused_26,
	_online_task_type_team_recruit,
	_online_task_type_team_recruit_by_name,
	_online_task_type_team_answer_recruit,
	_online_task_type_team_member_set_rank,
	_online_task_type_team_member_remove,
	_online_task_type_team_members_enumerate,
	_online_task_type_presence,                   /* one for all users, while they are signed in */
	_online_task_type_unused_34,
	_online_task_type_send_message,
	_online_task_type_send_game_invite,
	_online_task_type_answer_game_invite,
	_online_task_type_message_details,
	_online_task_type_message_attachment,
	_online_task_type_result_query,
	_online_task_type_storage_upload_from_memory,
	_online_task_type_storage_download_to_memory,
	_online_task_type_unused_43,                  /* would end like the other tasks of the storage */
	_online_task_type_storage_file,               /* a download to a file or an upload from one */
	_online_task_type_unused_45
};

/* With this controller, online_task_find and online_task_exists take the task of any controller, as with
   NONE. */
enum { k_online_task_any_controller = 0xff };

enum e_online_task_flag
{
	_online_task_started_flag = 0x1,              /* cleared at the end */
	_online_task_has_results_flag = 0x2,          /* the logon: it is established */
	_online_task_finished_flag = 0x4,
	_online_task_closes_itself_flag = 0x8,        /* nobody waits for it. At the end it becomes the next flag. */
	_online_task_close_next_flag = 0x10,          /* the next update closes the task */
	_online_task_failed_flag = 0x20
};

/* How the logon to the online service is (online_task_get_logon_status). */
enum e_online_logon_status
{
	_online_logon_in_progress,
	_online_logon_connected,
	_online_logon_account_needs_attention,
	_online_logon_update_required,
	_online_logon_service_unreachable,
	_online_logon_connection_lost,
	_online_logon_invalid_user,
	_online_logon_signed_in_elsewhere,
	_online_logon_servers_busy,
	_online_logon_unused_9,                /* nothing gives it */
	_online_logon_failed                   /* for any other reason, and before the first logon */
};

/* What online_task_continue returns while there is no connection to the service. */
#define k_online_error_not_connected 0x80151000

/* The error for a session that the service does not list (any more). */
#define k_online_error_unknown_session 0x80155100

/* A task of the service. Logon tasks keep their e_online_logon_status in result. */
struct s_online_operation_record
{
	short salt;
	union
	{
		word flags;                     /* e_online_task_flag */
		struct
		{
			word started : 1;
			word has_results : 1;
			word finished : 1;
			word closes_itself : 1;
			word close_next : 1;
			word failed : 1;
		} flag_bits;
	};
	long type;                              /* an e_online_task_type, or NONE */
	long controller_index;                  /* the user it is for, or NONE */
	void *handle;
	long result;
};

extern s_record_pool *g_online_tasks;

enum
{
	k_online_task_slot_mask = 0xffff,
	k_online_task_salt_shift = 16
};

/* Returns null for a missing task or a reused slot. online_task_from_index calls this lookup. */
static inline s_online_operation_record *online_task_try_get(long task_index)
{
	s_online_operation_record *result = 0;

	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long index = task_index & k_online_task_slot_mask;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = *(short *)datum;

			if (salt != 0 && salt == (task_index >> k_online_task_salt_shift))
			{
				result = (s_online_operation_record *)datum;
			}
		}
	}

	return result;
}

/* The search and statistics calls read the salt through the task itself. Keep both reads here
   for the original compiler. online_task_try_get above saves the salt in a local instead. */
static inline s_online_operation_record *online_task_try_and_get(long task_index)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE)
	{
		s_record_pool *tasks = g_online_tasks;
		long absolute_index = task_index & k_online_task_slot_mask;
		if (absolute_index < tasks->high_water_index)
		{
			s_online_operation_record *candidate =
				(s_online_operation_record *)(tasks->data + tasks->size * absolute_index);
			if (candidate->salt != 0 && candidate->salt == (task_index >> k_online_task_salt_shift))
				task = candidate;
		}
	}
	return task;
}

/* gets a task by its index without testing that it is still the same task */
static inline s_online_operation_record *online_task_get_unchecked(long task_index)
{
	return (s_online_operation_record *)g_online_tasks->data + (task_index & k_online_task_slot_mask);
}

/* How far a task is (online_task_poll). */
enum e_online_task_status
{
	_online_task_started,
	_online_task_has_first_results,       /* still running */
	_online_task_finished,
	_online_task_failed,
	_online_task_not_started,
	_online_task_gone                     /* there is no such task any more */
};

void online_tasks_initialize(void);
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
		case _online_logon_connected:
			connected = true;
			break;
		}
	}
	return connected;
}

struct s_channel_message;

/* Closes all tasks, and those last on which the others depend: the logon is the last of all, and the startup
   of the mute lists waits until nothing reads them any more. */
void __fastcall online_tasks_dispose_all(void);

void __fastcall online_tasks_dispose(void);
HRESULT __fastcall online_task_continue(s_online_operation_record *task);

/* Gets the e_online_logon_status; false if there is no logon task, and then it is the last status. */
bool __fastcall online_get_logon_status(long *status);

/* Tells whether the logon to the online service is established. */
bool __fastcall online_is_logged_on();

/* How open the network address translation of this console's connection is. */
enum e_online_nat_type
{
	_online_nat_type_unknown,       /* or not logged on */
	_online_nat_type_open,
	_online_nat_type_moderate,
	_online_nat_type_strict
};

long __fastcall online_get_nat_type(void);

/* The size of the user state that comes with a notification state. */
enum { k_online_notification_state_size = 4 };

/* Reports k_online_notification_state_size bytes of user state. A null session pointer sends an all-zero
   session ID. */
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
