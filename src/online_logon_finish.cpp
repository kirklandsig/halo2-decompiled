// @flags /O2 /arch:SSE /Gr
/* The last step of an Xbox Live logon, once its connection is up: checks the users and services, then starts
   everything that needs the logon. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "pending_messages.h"
#include "online_logon_finish.h"
#include "network_configuration_records.h"
#include "matchmaking_hopper.h"
#include "online_logon.h"
#include "online_presence_clear.h"
#include "bungienet_user_settings.h"
#include "pending_message_requests.h"
#include "online_friends.h"
#include "online_feedback.h"

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* the three files that a logon downloads, each starting with a request: the network configuration, the
   matchmaking playlists and the message of the day */
struct s_online_file;
struct s_matchmaking_hopper_request;
extern s_pending_message_header g_online_daily_message_request;

void online_mutelists_refresh(XONLINE_USER *users);
void voice_start_engine(void);
long player_slot_find_online_user(XONLINE_USER *users);

static inline void online_file_request_receive(s_pending_message_header *header, long controller)
{
	s_pending_message_values values;

	memset(&values, 0, sizeof(values));
	pending_message_request_receive(header, controller, values, 0);
}

/* Prepares what depends on the users of a new logon or of a change of users: mute lists, presence, voice and
   the player slots. Only a new logon also asks for the three files, the friends and new content. Keeps the
   e_online_logon_status in the task and returns whether it is connected. */
// @retail 0x6bff0
bool __stdcall online_logon_finish(s_online_operation_record *task)
{
	long result;

	if (online_logon_connected())
	{
		XONLINE_USER *users = XOnlineGetLogonUsers();

		if (users)
		{
			long status;
			long controller;

			if (task->type == _online_task_type_logon)
				status = online_get_logon_users_status();
			else
				status = online_task_get_change_logon_status(task);
			result = _online_logon_connected;
			if (status == _online_logon_users_have_message)
				g_online_logon_message_waiting = true;
			else if (status == _online_logon_users_need_management)
			{
				task->flag_bits.failed = true;
				result = status;
				task->result = status;
				goto done;
			}
			for (long i = 0; i < NUMBEROF(g_online_logon_service_table); i++)
			{
				if (SUCCEEDED(XOnlineGetServiceInfo(g_online_logon_service_table[i].service_id, NULL)))
					g_online_logon_service_table[i].connect = true;
				else
				{
					g_online_logon_service_table[i].connect = false;
					if (g_online_logon_service_table[i].is_required)
					{
						result = _online_logon_failed;
						goto done;
					}
				}
			}
			online_mutelists_refresh(users);
			online_presence_clear(users);
			voice_start_engine();
			controller = player_slot_find_online_user(users);
			bungienet_user_settings_request_all();
			if (task->type == _online_task_type_logon)
			{
				online_file_request_receive((s_pending_message_header *)&g_network_configuration_online_file, controller);
				online_file_request_receive((s_pending_message_header *)&g_matchmaking_hopper_request, controller);
				online_file_request_receive(&g_online_daily_message_request, controller);
				online_friends_startup();
				online_offering_check_new_content();
			}
		}
		else
			result = _online_logon_failed;
	}
	else
		result = _online_logon_connection_lost;
done:
	task->result = result;
	return result == _online_logon_connected;
}
