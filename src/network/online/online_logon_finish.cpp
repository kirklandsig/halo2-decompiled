// @flags /O2 /arch:SSE /Gr
/* Finishes an Xbox Live sign-in or a change of signed-in users. Checks the connection, users and
   required services. Only a new sign-in starts the shared downloads, friends service and check
   for new content. */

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
#include "online_content.h"

extern s_pending_request g_online_daily_message_request;

void online_mutelists_refresh(XONLINE_USER *users);
void voice_start_engine(void);
long player_slot_find_online_user(XONLINE_USER *users);

/* Requests a download of a file that belongs to the game itself, so the owner stays empty.
   Zero retry flags allow both quick retries and later retries.
   The request can skip the download if it already has nondefault data. A busy request refuses it. */
static inline void online_file_request_receive(s_pending_request *request, long controller)
{
	s_online_file_owner owner;

	memset(&owner, 0, sizeof(owner));
	pending_message_request_receive(request, controller, owner, 0);
}

/* Checks a new sign-in or a change of users and returns true if the console is connected, the user list
   is available, no account needs management and all required services are available.
   Stores the e_online_logon_status in the task. A connected console can still fail these checks.
   On success, refreshes the mute lists and clears the presence of signed-in users who are not guests.
   Friends see them as offline until the game reports a state of its own. Starts voice and requests user
   settings. Only a new sign-in also requests the three shared files, starts the friends service and
   checks for new content. */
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

			// A user who needs account management stops the whole sign-in.
			// The user status _online_logon_users_need_management has the same value as
			// the task result _online_logon_account_needs_attention.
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

			// Optional services can stay offline.
			for (long i = 0; i < NUMBEROF(g_online_logon_service_table); i++)
			{
				if (SUCCEEDED(XOnlineGetServiceInfo(g_online_logon_service_table[i].service_id, NULL)))
					g_online_logon_service_table[i].is_available = true;
				else
				{
					g_online_logon_service_table[i].is_available = false;
					if (g_online_logon_service_table[i].is_required)
					{
						result = _online_logon_failed;
						goto done;
					}
				}
			}

			// Refresh user state and start voice even when only the signed-in players changed.
			online_mutelists_refresh(users);
			online_presence_clear(users);
			voice_start_engine();
			// The three shared files use the first signed-in controller whose user is not a guest.
			// The settings request checks each signed-in user separately.
			controller = player_slot_find_online_user(users);
			bungienet_user_settings_request_all();

			// Start the shared downloads, friends service and new-content check once per connection.
			if (task->type == _online_task_type_logon)
			{
				online_file_request_receive(&g_network_configuration_online_file, controller);
				online_file_request_receive(&g_matchmaking_hopper_request, controller);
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
