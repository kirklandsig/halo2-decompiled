// @flags /O1 /Oi /arch:SSE /Gr

// Updates the four local player slots. Start at player_slots_update. It handles queued menu
// events or fresh controller input first. Then it checks each controller, tracks reconnect
// requests, updates what friends see and collects clan lookup results.

#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "player_slots_update.h"
#include "player_slots.h"
#include "layout_checks.h"
#include "window_manager.h"
#include "player_slot_state.h"
#include "input_gamepads.h"
#include "network_voice.h"
#include "online_tasks.h"
#include "online_teams.h"
#include "online_clan_name_cache.h"
#include "session_local_users.h"
#include "window_manager_variables.h"

// globals.h defines g_player_slots as a macro for the four slots alone. Without the macro the name means the whole
// record. This file also uses the event queue, the reconnect requests and the input block that follow the slots.
#undef g_player_slots

// The online lookups write XONLINE_TEAM and XONLINE_TEAM_MEMBER directly into the slot.
// s_player_slot_view in player_slots.h uses the menu's views of those records.
struct s_slot_update_view
{
	dword flags;
	byte session_user_through_message_flags[offsetof(s_player_slot_view, user) -
		offsetof(s_player_slot_view, session_user_index)];
	XONLINE_USER user;
	XONLINE_TEAM clan;
	XONLINE_TEAM_MEMBER clan_roster_entry;
	long clan_task;
	long clan_member_task;
	byte name_and_friends_status[sizeof(s_player_slot) - offsetof(s_player_slot_view, name)];
};
C_ASSERT(sizeof(s_slot_update_view) == sizeof(s_player_slot));

void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
void online_team_member_get_details(long task_index, XUID const *id, XONLINE_TEAM_MEMBER *member);

// Returns the next controller or NONE. A starting index of NONE also gives NONE.
PRIVATE inline long slot_update_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < k_player_slot_count - 1)
	{
		next = index + 1;
	}
	return next;
}

// Returns the Xbox Live user identifier (XUID) or NULL for a missing user.
PRIVATE inline XUID const *slot_update_id(XONLINE_USER const *user)
{
	XUID const *result = 0;

	if (user)
	{
		result = &user->xuid;
	}
	return result;
}

// Returns the controller slot with the online service's clan records.
PRIVATE inline s_slot_update_view *slot_update_get(long index)
{
	return &((s_slot_update_view *)g_player_slots.slots)[index];
}

// Returns true when the input system has an open gamepad on this port.
PRIVATE inline bool slot_update_connected(short index)
{
	return g_input_globals.gamepads[index] != 0;
}

// Processes menu input and updates devices, friends status, clan details and reconnect requests
// for the four slots. Dispatches one queued event even when menu input is blocked. Only an empty
// queue allows fresh input. The first clan returned starts a member lookup and triggers a session
// update without waiting for that lookup to finish.
// @retail 0x18f62b
void player_slots_update()
{
	/* The drive numbers that memory_unit_get_drive_letter takes, for the two sockets of each gamepad.
	   They are not masks. Drive 0 is the hard disk's save drive, U. */
	long memory_units[k_player_slot_count][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };

	/* the menus: the next event that waits, or what the players press now */
	if (g_player_slots.events[0].type)
	{
		s_controller_event *event = g_player_slots.events;

		window_manager_dispatch_controller_event(event);
		for (long i = 0; i < (long)k_controller_event_capacity - 1; i++)
		{
			event[i] = event[i + 1];
		}
		memset(g_player_slots.events + ((long)k_controller_event_capacity - 1),
			0, sizeof(s_controller_event));
	}
	else if (!g_player_slots.menu_input_blocked)
	{
		controllers_update_menu_input(g_window_manager_time_ms);
	}

	bool *reconnect_flags = g_player_slots.reconnect;
	long index = 0;

	do
	{
		bool clan_found = false;
		s_slot_update_view *slot = slot_update_get(index);
		bool connected = slot_update_connected((short)index);

		/* A missing gamepad can require a reconnect dialog and loses both memory units and voice. */
		if (!connected)
		{
			controller_flag_for_reconnect(index);
		}
		else
		{
			reconnect_flags[index] = false;
		}
		if (connected)
		{
			slot->flags |= (long)_player_slot_flag_connected;
		}
		else
		{
			slot->flags &= ~(long)_player_slot_flag_connected;
		}
		if (connected)
		{
			char drive;

			// Only mounted memory units count as present.
			if (memory_unit_get_drive_letter(memory_units[index][0], &drive))
			{
				slot->flags |= (long)_player_slot_flag_first_memory_unit;
			}
			else
			{
				slot->flags &= ~(long)_player_slot_flag_first_memory_unit;
			}
			if (memory_unit_get_drive_letter(memory_units[index][1], &drive))
			{
				slot->flags |= (long)_player_slot_flag_second_memory_unit;
			}
			else
			{
				slot->flags &= ~(long)_player_slot_flag_second_memory_unit;
			}
			// Online players also need permission to talk.
			if (voice_port_can_talk(index))
			{
				slot->flags |= (long)_player_slot_flag_can_talk;
			}
			else
			{
				slot->flags &= ~(long)_player_slot_flag_can_talk;
			}
		}
		else
		{
			slot->flags &= ~(long)(_player_slot_flag_first_memory_unit | _player_slot_flag_second_memory_unit |
				_player_slot_flag_can_talk);
		}

		/* what the friends of an online user see */
		if (TEST_FIELD_BIT(g_player_slots.slots[index].live))
		{
			player_slot_update_friends_status(index);
		}

		/* The first batch of results is enough to choose a clan and close the lookup. */
		if (slot->clan_task != NONE)
		{
			long status = online_task_poll(slot->clan_task);
			bool done = status != _online_task_started;

			if (status > _online_task_started && status <= _online_task_finished)
			{
				XUID teams[k_maximum_clans_of_a_user];
				DWORD count = (long)NUMBEROF(teams);

				online_teams_enumerate_get_results(slot->clan_task, &count, teams);
				if ((long)count > 0)
				{
					online_team_get_details(slot->clan_task, teams, &slot->clan);
					clan_found = true;
					slot->clan_member_task = online_team_members_enumerate(index, teams);
				}
			}
			if (done)
			{
				online_task_close(slot->clan_task);
				slot->clan_task = NONE;
			}
		}

		/* Wait for the complete roster before looking up this user's membership. */
		if (slot->clan_member_task != NONE)
		{
			long status = online_task_poll(slot->clan_member_task);
			bool done = status != _online_task_started && status != _online_task_has_first_results;

			switch (status)
			{
			case _online_task_finished:
			{
				XUID const *id = slot_update_id(&slot->user);
				XUID members[k_clan_maximum_members];
				DWORD count = k_clan_maximum_members;

				online_team_members_enumerate_get_results(slot->clan_member_task, &count, members);
				for (long i = 0; i < (long)count; i++)
				{
					if (xuid_equal(&members[i], id, false))
					{
						online_team_member_get_details(slot->clan_member_task, id, &slot->clan_roster_entry);
						break;
					}
				}
				break;
			}
			}
			if (done)
			{
				online_task_close(slot->clan_member_task);
				slot->clan_member_task = NONE;
			}
		}
		// The session can show the clan before the roster arrives.
		if (clan_found)
		{
			player_slot_send_session_record(index);
		}
		index = slot_update_next(index);
	}
	while (index != NONE);
	controller_reconnect_dialog_update();
}
