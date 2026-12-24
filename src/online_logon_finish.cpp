// @flags /O2 /arch:SSE /Gr
/* ONLINE_LOGON_FINISH.CPP: finishing an Xbox Live logon once its connection is
   up (lane D) */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "pending_messages.h"

/* the services the logon asks for (online_logon.cpp) */
struct s_online_service
{
	DWORD service_id;
	long unknown04;
	bool connect;
};

#define k_online_service_count 13
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

extern s_online_service g_online_logon_service_table[k_online_service_count];
extern bool g_online_logon_message_waiting;

/* the online files a logon requests, each starting with a request header:
   the network configuration, the hoppers and the message of the day */
struct s_online_file;
struct s_game_variant_globals;
extern s_online_file g_network_configuration_online_file;
extern s_game_variant_globals g_matchmaking_hopper_request;
extern s_pending_message_header g_online_daily_message_request;

long online_get_logon_users_status(void);
long online_task_get_change_logon_status(s_online_operation_record *task);
void online_mutelists_refresh(XONLINE_USER *users);
void online_presence_clear(XONLINE_USER *users);
void voice_start_engine(void);
long player_slot_find_online_user(XONLINE_USER *users);
void bungienet_user_settings_request_all(void);
bool pending_message_request_receive(s_pending_message_header *header, long value10, s_pending_message_values values, long value06);
long online_friends_startup(void);
long online_offering_check_new_content(void);

/* asks for an online file for a controller, with no values */
static inline void online_file_request_receive(s_pending_message_header *header, long controller)
{
	s_pending_message_values values;

	memset(&values, 0, sizeof(values));
	pending_message_request_receive(header, controller, values, 0);
}

/* finishes a logon task once its connection is up; mapped in docs/online_logon_finish.md */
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

			if (task->type == 0)
				status = online_get_logon_users_status();
			else
				status = online_task_get_change_logon_status(task);
			result = 1;
			if (status == 1)
				g_online_logon_message_waiting = true;
			else if (status == 2)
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
					if (g_online_logon_service_table[i].unknown04)
					{
						result = 10;
						goto done;
					}
				}
			}
			online_mutelists_refresh(users);
			online_presence_clear(users);
			voice_start_engine();
			controller = player_slot_find_online_user(users);
			bungienet_user_settings_request_all();
			if (task->type == 0)
			{
				online_file_request_receive((s_pending_message_header *)&g_network_configuration_online_file, controller);
				online_file_request_receive((s_pending_message_header *)&g_matchmaking_hopper_request, controller);
				online_file_request_receive(&g_online_daily_message_request, controller);
				online_friends_startup();
				online_offering_check_new_content();
			}
		}
		else
			result = 10;
	}
	else
		result = 5;
done:
	task->result = result;
	return result == 1;
}
