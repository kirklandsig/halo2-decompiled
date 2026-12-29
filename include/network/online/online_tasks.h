/* Xbox Live runs sign-in, friends, matchmaking and other requests as background tasks.
   Start with s_online_operation_record, the record for one task index. online_tasks_update
   advances the requests and online_task_poll reads their status. Most tasks can run only while
   the console is signed in. This interface also supplies wait screen text, reports user state
   and receives notifications. */

#ifndef ONLINE_TASKS_H
#define ONLINE_TASKS_H

#include <xtl.h>
#include "base_definitions.h"
#include "data_array.h"
#include "machine_address.h"

/* What a task does (s_online_operation_record::type). Nothing creates a task of the types called unused,
   though the wait screen has a title and a description for each of them. */
enum e_online_task_kind
{
	_online_task_type_logon,                      /* lasts as long as anybody is signed in */
	_online_task_type_change_users,               /* adds a user to the logon or takes one out */
	_online_task_type_friends,                    /* the friends service, shared by all controllers. Restarted on
	                                                 failure unless the service is disconnected. */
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
	_online_task_type_teams_enumerate,            /* the clans of one user. The service calls a clan a team. */
	_online_task_type_team_create,
	_online_task_type_team_delete,
	_online_task_type_unused_26,
	_online_task_type_team_recruit,
	_online_task_type_team_recruit_by_name,
	_online_task_type_team_answer_recruit,
	_online_task_type_team_member_set_rank,
	_online_task_type_team_member_remove,
	_online_task_type_team_members_enumerate,
	_online_task_type_presence,                   /* watches friends and clan members for one controller */
	_online_task_type_unused_34,
	_online_task_type_send_message,
	_online_task_type_send_game_invite,
	_online_task_type_answer_game_invite,
	_online_task_type_message_details,
	_online_task_type_message_attachment,
	_online_task_type_result_query,               /* lists the servers that take uploads of game results */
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
	_online_task_started_flag = 0x1,              /* sign-in and change-users tasks keep this bit when finished */
	_online_task_has_results_flag = 0x2,          /* For sign-in, the connection and its setup succeeded. */
	_online_task_finished_flag = 0x4,
	_online_task_closes_itself_flag = 0x8,        /* nobody waits for it. At the end it becomes the next flag. */
	_online_task_close_next_flag = 0x10,          /* the next update closes the task */
	_online_task_failed_flag = 0x20
};

/* Sign-in progress and errors reported by online_task_get_logon_status. */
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

/* online_task_continue returns this when a request has a handle but cannot advance for lack of a
   connection. Sign-in itself needs only the transport. */
#define k_online_error_not_connected 0x80151000

/* The error of a change of the signed-in users that failed for one of them.
   online_task_get_change_logon_status tells more. */
#define k_change_users_error_of_a_user 0x80151300

/* The error for a session that the service does not list (any more). */
#define k_online_error_unknown_session 0x80155100

enum
{
	k_online_task_slot_mask = 0xffff,
	k_online_task_salt_shift = 16
};

/* Status reported by online_task_poll, in order of its return codes. */
enum e_online_task_state
{
	_online_task_started,
	_online_task_has_first_results,       /* still running */
	_online_task_finished,
	_online_task_failed,
	_online_task_not_started,
	_online_task_gone                     /* there is no such task any more */
};

/* How open the network address translation of this console's connection is. */
enum e_online_nat_type
{
	_online_nat_type_unknown,       /* or not logged on */
	_online_nat_type_open,
	_online_nat_type_moderate,
	_online_nat_type_strict
};

/* The size in bytes of state_data in online_set_notification_state, which holds an s_online_presence. */
enum { k_online_notification_state_size = 4 };

/* One task in g_online_tasks. The low half of the task index selects the slot.
   The high half holds the salt, which distinguishes successive occupants of that slot.
   A free slot has salt zero. online_task_restart preserves the salt. */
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
	long type;                              /* an e_online_task_kind, or NONE */
	long controller_index;                  /* the user, NONE, or k_online_task_any_controller for friends startup */
	void *handle; /* Service request, NULL or NONE when absent. */
	long result; /* Logon and change-users tasks store e_online_logon_status here. */
};

struct s_notification_message;

extern s_record_pool *g_online_tasks;

/* The current sign-in task, or NONE. */
extern long g_online_logon_task_index;
extern bool g_online_is_development_machine;
extern bool g_online_logon_message_waiting;

/* Returns the task, or null for NONE, a free slot or a slot whose task has another salt.
   online_task_restart gives the new task the old salt, so an index still works after a restart.
   online_task_from_index calls this lookup. */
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
			short salt = ((s_online_operation_record *)datum)->salt;

			if (salt != 0 && salt == (task_index >> k_online_task_salt_shift))
			{
				result = (s_online_operation_record *)datum;
			}
		}
	}

	return result;
}

/* Returns the task or null after the same checks as online_task_try_get. The search and statistics
   calls use this version. It reads the salt twice through the task itself, where online_task_try_get
   saves it in a local: the original's code has both forms. */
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

/* Look up a known live task without checking its salt or slot number. */
static inline s_online_operation_record *online_task_get_unchecked(long task_index)
{
	return (s_online_operation_record *)g_online_tasks->data + (task_index & k_online_task_slot_mask);
}

/* Allocate the task pool, check the console address and clear the clan name cache. */
void online_tasks_initialize(void);

/* Read e_online_task_state without advancing the request. A stale index gives _online_task_gone. */
long online_task_poll(long task_index);

/* Reserve a slot or return NONE. The caller starts the request and sets its type and flags. */
inline long online_task_new(void);

/* Read the type of a known live task without checking its index. */
long online_task_get_type(long task_index);

/* Return the first matching task index or NONE. NONE as controller_index matches any user. */
long online_task_find(long type, long controller_index);

/* Return 1 for any match and 0 otherwise, even if several tasks match. */
long online_task_exists(long type, long controller_index);

/* Return the task, or NULL for NONE, a free slot or a slot whose task has another salt. The index
   stays valid across online_task_restart. */
s_online_operation_record *online_task_from_index(long task_index);

/* Finish any friends or presence cleanup, close the request and free its slot. Ignore stale indices. */
void online_task_close(long task_index);

/* Reserve a task or return NONE if signed out or the pool is full. */
long online_task_new_if_logged_on(void);

/* Close a live request and reserve its index again with the same type and controller and no flags. */
void online_task_restart(long task_index);

/* Return the wait screen title or description string ID for the task type.
   Both lookups return 0 for a missing task and NONE for a type without a string. */
long online_task_get_title(long task_index);
long online_task_get_description(long task_index);

/* Set g_online_is_development_machine from the console hardware address. */
void online_check_development_address(void);

/* Read e_online_logon_status or return the last status if the task is missing.
   Reading the status can mark the sign-in task failed. */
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

/* Close all online tasks. Close mute list readers before their startup task.
   Close sign-in last. */
void __fastcall online_tasks_dispose_all(void);

/* Close all tasks and dispose of the pool. */
void __fastcall online_tasks_dispose(void);

/* Advance the service request and return its result. A missing handle gives E_FAIL. Without
   a connection only sign-in can advance, and it needs the transport running. */
HRESULT __fastcall online_task_continue(s_online_operation_record *task);

/* Write e_online_logon_status to status and return true if the sign-in task index is set.
   If the index is NONE, write the last status and return false. */
bool __fastcall online_get_logon_status(long *status);

/* Tells whether the logon to the online service is established. */
bool __fastcall online_is_logged_on();

/* Return e_online_nat_type, or _online_nat_type_unknown while signed out. */
long __fastcall online_get_nat_type(void);

/* Send a user's state to the service for friends to see only if the logon is connected.
   Checking the connection can mark the logon task failed.
   state_data points to k_online_notification_state_size bytes, an s_online_presence. state_flags holds
   XONLINE_FRIENDSTATE_FLAG bits. A NULL session pointer sends an all-zero session ID. */
void __fastcall online_set_notification_state(
	const XNKID *session_id, DWORD user_index, BYTE *state_data, DWORD state_flags);

/* Asks the service for a notification for a controller. Fills result and returns true if there is one.
   Returns false and leaves result alone if there is none, for a guest or without a connection.
   If the message is missing from the inbox, result->entry stays zeroed and the function still returns true. */
bool __fastcall online_notification_receive(long controller, s_notification_message *result);

/* Update the online tasks and the clan name cache while sign-in is pending or connected.
   If the logon task stops the walk, skip the remaining tasks but still update the cache. */
void __fastcall online_tasks_update(void);

#endif
