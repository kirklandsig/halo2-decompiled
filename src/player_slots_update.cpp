// @flags /O1 /Oi /arch:SSE /Gr

// The regular update of the four local player slots: it passes the controllers' input on to the menus, notes
// what is plugged in, and collects what the online service answers about the clans of the online users.

#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif

// A slot of g_player_slots. The low bits of flags tell what is there: bit 0 the controller, bits 1 and 2 a
// memory unit in its first and second socket, bit 3 a player who can talk. team is the clan of the online
// user and member their membership in it; the two tasks look these up.
struct s_slot_update_view
{
	union
	{
		dword flags;
		struct { dword field_0_0 : 5; dword is_online : 1; };
	};
	byte field_4[0x470 - 4];
	XONLINE_USER user;
	XONLINE_TEAM team;
	XONLINE_TEAM_MEMBER member;
	long team_task;
	long member_task;
	byte field_c1c[0xc70 - 0xc1c];
};
C_ASSERT(sizeof(s_slot_update_view) == 0xc70);

void window_manager_dispatch_controller_event(s_controller_event *event);
void controllers_update_menu_input(dword time);
void controller_flag_for_reconnect(long index);
bool memory_unit_get_drive_letter(long memory_unit, char *drive_letter);
bool voice_port_can_talk(long port);
void player_slot_update_friends_status(long index);
long online_task_poll(long task_index);
void online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);
void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
long online_team_members_enumerate(long controller_index, XUID const *team);
void online_task_close(long task_index);
void online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
void online_team_member_get_details(long task_index, XUID const *id, XONLINE_TEAM_MEMBER *member);
void player_slot_send_session_record(long index);
void controller_reconnect_dialog_update();

PRIVATE inline long slot_update_next(long index)
{
	long next = NONE;
	if (index >= 0 && index < 3) next = index + 1;
	return next;
}

PRIVATE inline XUID const *slot_update_id(XONLINE_USER const *user)
{
	XUID const *result = 0;
	if (user) result = &user->xuid;
	return result;
}

PRIVATE inline s_slot_update_view *slot_update_get(long index)
{
	return &((s_slot_update_view *)g_player_slots)[index];
}

PRIVATE inline bool slot_update_connected(short index)
{
	return g_input_globals.gamepads[index] != 0;
}

// Updates the menu input and the four slots. A waiting menu event goes first, one at each update; without one
// the controllers are read, unless menu input is blocked. For each slot it refreshes the flags and polls the
// clan lookup, which starts the lookup of the clan's members. A slot whose clan arrived sends its record to
// the session.
// @retail 0x18f62b
void player_slots_update()
{
	long memory_units[4][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
	if (((s_player_slots_storage *)g_player_slots)->events[0].type)
	{
		s_controller_event *event = ((s_player_slots_storage *)g_player_slots)->events;
		window_manager_dispatch_controller_event(event);
		for (long i = 0; i < 3; i++)
			event[i] = event[i + 1];
		memset(((s_player_slots_storage *)g_player_slots)->events + 3, 0, sizeof(s_controller_event));
	}
	else if (!((s_player_slots_storage *)g_player_slots)->menu_input_blocked)
		controllers_update_menu_input(g_window_manager_time_ms);
	bool *reconnect_flags = ((s_player_slots_storage *)g_player_slots)->reconnect;
	long index = 0;
	do
	{
		bool changed = false;
		s_slot_update_view *slot = slot_update_get(index);
		bool connected = slot_update_connected((short)index);
		if (!connected) controller_flag_for_reconnect(index);
		else reconnect_flags[index] = false;
		if (connected) slot->flags |= 1;
		else slot->flags &= ~1;
		if (connected)
		{
			char drive;
			if (memory_unit_get_drive_letter(memory_units[index][0], &drive)) slot->flags |= 2;
			else slot->flags &= ~2;
			if (memory_unit_get_drive_letter(memory_units[index][1], &drive)) slot->flags |= 4;
			else slot->flags &= ~4;
			if (voice_port_can_talk(index)) slot->flags |= 8;
			else slot->flags &= ~8;
		}
		else slot->flags &= ~14;
		if (TEST_FIELD_BIT(slot_update_get(index)->is_online)) player_slot_update_friends_status(index);
		if (slot->team_task != NONE)
		{
			long status = online_task_poll(slot->team_task);
			bool done = status != 0;
			if (status > 0 && status <= 2)
			{
				XUID teams[8];
				DWORD count = 8;
				online_teams_enumerate_get_results(slot->team_task, &count, teams);
				if ((long)count > 0)
				{
					online_team_get_details(slot->team_task, teams, &slot->team);
					changed = true;
					slot->member_task = online_team_members_enumerate(index, teams);
				}
			}
			if (done)
			{
				online_task_close(slot->team_task);
				slot->team_task = NONE;
			}
		}
		if (slot->member_task != NONE)
		{
			long status = online_task_poll(slot->member_task);
			bool done = status != 0 && status != 1;
			switch (status)
			{
			case 2:
			{
				XUID const *id = slot_update_id(&slot->user);
				XUID members[100];
				DWORD count = 100;
				online_team_members_enumerate_get_results(slot->member_task, &count, members);
				for (long i = 0; i < (long)count; i++)
				{
					if (xuid_equal(&members[i], id, false))
					{
						online_team_member_get_details(slot->member_task, id, &slot->member);
						break;
					}
				}
			}
				break;
			}
			if (done)
			{
				online_task_close(slot->member_task);
				slot->member_task = NONE;
			}
		}
		if (changed) player_slot_send_session_record(index);
		index = slot_update_next(index);
	} while (index != NONE);
	controller_reconnect_dialog_update();
}
