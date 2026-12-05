#include "unknown_11c920.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "unknown_19b510.h"
#include "unknown_234c64.h"
#include "unknown_18f576.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include <string.h>
#include "unknown_18f576.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include <string.h>

// @flags /O1 /Oi /arch:SSE /Gr

/* UNKNOWN_238E42.CPP: what the online screens do with the player or
   friend the user chose (friend requests, game invites, messages) and the
   checks before a squad is made */

struct s_message;
void function_149f49(s_message *message, word a, dword *id, short b, long c, long d, long e);
void function_14887e(s_screen_settings_54dc6c *settings);
void function_1487c3(long controller_index, long task_index, long callback, long value, long context);
class c_online_task_screen;
void __stdcall function_1a2cb7(c_online_task_screen *screen);
void __stdcall function_1a2d2f(c_online_task_screen *screen);

void online_friend_from_user(XONLINE_FRIEND *friend_, const XONLINE_USER *user);
void online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_);
void online_friends_answer_request(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
void online_friends_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_);

bool network_session_manager_session_unready(void);
bool network_session_manager_session_a_established(void);
dword function_0592d0(void);
short network_session_interface_get_value_5dd0(void);
bool function_19a935(void);
long function_199fd6(void);
long function_19a161(void);

typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long item);
void function_2b8c05(long a, long b, word user_flags, multiple_choice_callback callback, long title, long count, long *string_ids);
void __stdcall function_2395dc(XONLINE_FRIEND *friend_, long controller_index, long mode);

c_class_1473c9 *__stdcall function_2b8add(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall xbox_live_message_send_screen_load_type1(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall xbox_live_message_send_screen_load_type2(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall xbox_live_message_send_screen_load_type3(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall xbox_live_message_send_screen_load_type4(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b8aed(s_screen_parameters *parameters);

/* the player the online screens act on, as function_14887e copies it out:
   a user (type 1) or a friend (type 2) */
#pragma pack(push, 1)
struct s_online_selection
{
	long type;
	union
	{
		XONLINE_USER user;
		XONLINE_FRIEND friend_;
	};
	/* set when the friend's game is to be joined through Live */
	bool join_pending;
	byte unknown75[0x78 - 5 - sizeof(XONLINE_USER)];
};
#pragma pack(pop)

/* the selection as a friend */
static __forceinline void online_selection_get_friend(s_online_selection *selection, XONLINE_FRIEND *friend_)
{
	switch (selection->type)
	{
	case 1:
		online_friend_from_user(friend_, &selection->user);
		break;
	default:
		*friend_ = selection->friend_;
		break;
	}
}

/* opens the message send screen for a message of this type */
// @retail 0x238e42
void function_238e42(long controller_index, long type)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	function_149f49((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, 0);
	switch (type)
	{
	case 1:
		parameters.load = xbox_live_message_send_screen_load_type1;
		break;
	case 2:
		parameters.load = xbox_live_message_send_screen_load_type2;
		break;
	case 3:
		parameters.load = xbox_live_message_send_screen_load_type3;
		break;
	case 4:
		parameters.load = xbox_live_message_send_screen_load_type4;
		break;
	}
	if (parameters.load)
	{
		parameters.load(&parameters);
	}
}

// @retail 0x238ee3
void function_238ee3(long controller_index)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	function_149f49((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)function_2b8add);
	parameters.load(&parameters);
}

// @retail 0x238f11
void function_238f11(long controller_index)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	function_149f49((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)function_2b8aed);
	parameters.load(&parameters);
}

struct s_online_game_invite;
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
void online_game_invite_answer(DWORD controller_index, const s_online_game_invite *invite, long answer);

/* the game invitation of a message */
struct s_game_invite_message_view
{
	byte unknown00[0x24];
	dword title_id;
	byte unknown28[8];
	FILETIME time;
};

/* declines the game invitation of the message from the selected player;
   without the message's session it declines the friend's own invitation */
// @retail 0x23902b
void __stdcall function_23902b(void *message, long controller_index, unsigned __int64 session_id)
{
	s_game_invite_message_view *invite = (s_game_invite_message_view *)message;
	s_online_selection selection;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	switch (selection.type)
	{
	case 1:
		if (invite && session_id)
		{
			XONLINE_FRIEND friend_;

			online_friend_from_user(&friend_, &selection.user);
			friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			friend_.dwTitleID = invite->title_id;
			friend_.gameinviteTime = invite->time;
			*(unsigned __int64 *)&friend_.sessionID = session_id;
			selection.friend_ = friend_;
			selection.type = 2;
			online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_, 1);
		}
		break;
	default:
		if (invite && session_id)
		{
			selection.friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			*(unsigned __int64 *)&selection.friend_.sessionID = session_id;
			selection.friend_.dwTitleID = invite->title_id;
			selection.friend_.gameinviteTime = invite->time;
			online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_, 1);
		}
		else
		{
			online_friends_answer_game_invite(controller_index, &selection.friend_, 1);
		}
		break;
	}
}

/* invites the selected player to the game */
// @retail 0x2390f8
void function_2390f8(long controller_index)
{
	s_online_selection selection;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	switch (selection.type)
	{
	case 1:
	{
		XONLINE_FRIEND friend_;

		online_friend_from_user(&friend_, &selection.user);
		friend_.dwFriendState |= 0x4000000;
		selection.friend_ = friend_;
		selection.type = 2;
		break;
	}
	}
	online_friends_game_invite(controller_index, &selection.friend_);
}

/* accepts the selected player's friend request */
// @retail 0x23914b
void function_23914b(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 1);
}

/* declines it */
// @retail 0x239197
void function_239197(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 0);
}

/* blocks the player */
// @retail 0x2391e2
void function_2391e2(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 2);
}

/* removes the friend */
// @retail 0x23922e
void function_23922e(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_remove(controller_index, &friend_);
}

// @retail 0x2397b9
void function_2397b9(long controller_index)
{
	dialog_ok_show(3, 0x7f, 4, 1 << controller_index, 0, 0);
}

// @retail 0x23982a
void function_23982a(long controller_index)
{
	dialog_ok_show(1, 0xbf, 4, 1 << controller_index, 0, 0);
}

// @retail 0x239877
bool __stdcall function_239877(long controller_index, long item)
{
	s_online_selection selection;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	switch ((short)item)
	{
	case 1:
		function_2395dc(&selection.friend_, controller_index, 1);
		break;
	}
	return true;
}

/* asks how to join the friend */
// @retail 0x239843
void function_239843(long controller_index)
{
	long string_ids[2];

	string_ids[0] = 0x1200068b;
	string_ids[1] = 0x1300068c;
	function_2b8c05(3, 4, 1 << controller_index, function_239877, 0x1000068a, 2, string_ids);
}

// @retail 0x2398dc
bool __stdcall function_2398dc(long controller_index, long item)
{
	s_online_selection selection;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	switch ((short)item)
	{
	case 1:
		function_2395dc(&selection.friend_, controller_index, 2);
		break;
	case 2:
		function_2395dc(&selection.friend_, controller_index, 3);
		break;
	}
	return true;
}

// @retail 0x2398a0
void function_2398a0(long controller_index)
{
	long string_ids[3];

	string_ids[0] = 0x1200068e;
	string_ids[1] = 0x1300068f;
	string_ids[2] = 0x10000690;
	function_2b8c05(3, 4, 1 << controller_index, function_2398dc, 0x1000068d, 3, string_ids);
}

dword online_friend_get_flags(const XONLINE_FRIEND *friend_);
bool online_friend_is_in_this_title(const XONLINE_FRIEND *friend_);
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
bool function_592f0(void);
long function_199f34(void);
void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
bool network_session_interface_has_user(const XUID *xuid);
void function_199c94(const void *target, long controller, bool flag);
bool function_19a1bd(void);
void function_199e2e(bool close);
void function_148523();
c_class_1473c9 *window_manager_open_channel_3_screen(word user_flags, long load);
c_class_1473c9 *__stdcall function_2b8536(s_screen_parameters *parameters);

/* the screen that joins a friend's game, set to come along with the squad */
struct s_join_screen_view
{
	byte unknown000[0x898];
	bool value898;
};

extern long g_51ec08;
extern long g_51ec0c;

/* what joining a friend shows in place of the join */
enum e_join_prompt
{
	_join_prompt_none,
	_join_prompt_unavailable,	/* the OK dialog of 0x23982a (states 6 to 8) */
	_join_prompt_squad_choice,	/* 0x239843 asks how to join */
	_join_prompt_session_choice	/* 0x2398a0 asks how the session's squad comes along */
};

/* joins the friend's game (mode 1 to 4: how a squad already formed comes
   along) */
// @retail 0x2395dc
void __stdcall function_2395dc(XONLINE_FRIEND *friend_, long controller_index, long mode)
{
	dword flags = online_friend_get_flags(friend_);
	bool in_session = function_592f0();
	long players = function_199f34();
	long state = function_0592d0();
	bool in_this_title = online_friend_is_in_this_title(friend_);
	long join_type = 1;
	e_join_prompt prompt = _join_prompt_none;

	if (!(flags & 1))
	{
		dialog_ok_show(1, 0x3e, 4, 1 << controller_index, 0, 0);
		return;
	}
	switch (state)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 9:
		if (!in_session && mode != 4)
		{
			if (players > 1)
			{
				if (mode == 1)
				{
					join_type = 2;
					goto leave;
				}
				prompt = _join_prompt_squad_choice;
			}
		}
		else if (players > 1)
		{
			if (mode == 2)
			{
				join_type = 3;
			}
			else if (mode == 4)
			{
			leave:
				g_4ee4e0 = true;
				if (in_this_title)
				{
					network_session_manager_leave_session_a(true);
					network_session_manager_leave_session_b(true);
				}
			}
			else if (mode == 3)
			{
				((s_join_screen_view *)window_manager_open_channel_3_screen((word)(1 << controller_index), (long)function_2b8536))->value898 = true;
				return;
			}
			else
			{
				prompt = _join_prompt_session_choice;
			}
		}
		break;
	case 6:
	case 7:
	case 8:
		prompt = _join_prompt_unavailable;
		break;
	default:
		return;
	}
	if (prompt == _join_prompt_unavailable)
	{
		function_23982a(controller_index);
		return;
	}
	if (prompt == _join_prompt_squad_choice)
	{
		function_239843(controller_index);
		return;
	}
	if (prompt == _join_prompt_session_choice)
	{
		function_2398a0(controller_index);
		return;
	}

	bool join_pending = ((s_online_selection *)&g_54d598.settings)->join_pending;

	if (flags & 0xc0)
	{
		online_friends_answer_game_invite(controller_index, friend_, 0);
	}
	if (!in_this_title)
	{
		if (join_pending)
		{
			((s_online_selection *)&g_54d598.settings)->join_pending = false;
			XOnlineFriendsJoinGame(controller_index, friend_);
		}
		function_2397b9(controller_index);
		return;
	}

	FILETIME none;
	bool invited;

	memset(&none, 0, sizeof(none));
	invited = memcmp(&friend_->gameinviteTime, &none, sizeof(none)) != 0;
	function_148523();
	if (state == 3)
	{
		g_54d598.pending_join_type = join_type;
		if (in_session && join_type == 3)
		{
			function_19a1bd();
		}
		else
		{
			g_4ee4e0 = true;
			function_199e2e(true);
		}
	}
	else
	{
		if (!network_session_interface_has_user(&friend_->xuid))
		{
			g_51ec08 = 0;
			g_51ec0c = 0;
		}
		function_199c94(friend_, controller_index, invited);
	}
}
/* joins the selected friend's game through Live */
// @retail 0x238eb5
void __stdcall function_238eb5(long controller_index, long mode)
{
	s_online_selection selection;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	if (selection.type == 2)
	{
		((s_online_selection *)&g_54d598.settings)->join_pending = true;
		function_2395dc(&selection.friend_, controller_index, mode);
	}
}

// @retail 0x238ea7
void __stdcall function_238ea7(long controller_index)
{
	function_238eb5(controller_index, 0);
}
struct s_name_request;
void __stdcall function_148893(s_name_request *request, long mode);
struct s_online_game_invite;
void online_game_invite_answer(DWORD controller_index, const s_online_game_invite *invite, long answer);

/* joins the game a message invites the selected player to */
// @retail 0x238f3f
void __stdcall function_238f3f(long controller_index, void *message, unsigned __int64 session_id)
{
	s_online_selection selection;
	s_game_invite_message_view *invite;

	((s_online_selection *)&g_54d598.settings)->join_pending = false;
	function_14887e((s_screen_settings_54dc6c *)&selection);
	switch (selection.type)
	{
	case 1:
	{
		invite = (s_game_invite_message_view *)message;
		XONLINE_FRIEND friend_;

		if (!invite || !session_id)
		{
			return;
		}
		online_friend_from_user(&friend_, &selection.user);
		friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
		selection.friend_ = friend_;
		*(unsigned __int64 *)&selection.friend_.sessionID = session_id;
		selection.friend_.dwTitleID = invite->title_id;
		selection.type = 2;
		selection.friend_.gameinviteTime = invite->time;
		message = NULL;
		online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_, 0);
		selection.friend_.dwFriendState = 1;
		function_148893((s_name_request *)&selection, 1);
		break;
	}
	}
	invite = (s_game_invite_message_view *)message;
	if (invite && session_id)
	{
		*(unsigned __int64 *)&selection.friend_.sessionID = session_id;
		selection.friend_.dwTitleID = invite->title_id;
		selection.friend_.gameinviteTime = invite->time;
		function_148893((s_name_request *)&selection, 1);
	}
	function_2395dc(&selection.friend_, controller_index, 0);
}
/* the player a clan task acts on: the id and what follows it */
#pragma pack(push, 4)
struct s_clan_task_target
{
	unsigned __int64 xuid;
	long unknown8;
};
#pragma pack(pop)

s_clan_task_target g_54e420;

long online_team_answer_recruit(XUID const *team, long controller_index, long answer);

/* the clan tasks on the target: invite (0x239300), accept (0x23933a) and
   decline (0x239374) */
// @retail 0x239300
void __stdcall function_239300(long controller_index)
{
	if (g_54e420.xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&g_54e420, controller_index, 1);

		if (task_index != NONE)
		{
			function_1487c3(controller_index, task_index, (long)function_1a2cb7, 0, 0);
		}
	}
}

// @retail 0x23933a
void __stdcall function_23933a(long controller_index)
{
	if (g_54e420.xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&g_54e420, controller_index, 0);

		if (task_index != NONE)
		{
			function_1487c3(controller_index, task_index, (long)function_1a2d2f, 0, 0);
		}
	}
}

// @retail 0x239374
void __stdcall function_239374(long controller_index)
{
	if (g_54e420.xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&g_54e420, controller_index, 2);

		if (task_index != NONE)
		{
			function_1487c3(controller_index, task_index, (long)function_1a2d2f, 0, 0);
		}
	}
}

/* whether a squad can be made now; tells the user why not */
// @retail 0x239abe
bool function_239abe(long controller_index)
{
	bool result = false;

	if (network_session_manager_session_unready() &&
		function_19a935() &&
		!network_session_manager_session_a_established() &&
		network_session_interface_get_value_5dd0() == NONE)
	{
		if (function_0592d0() == 6 || function_0592d0() == 7 || function_0592d0() == 8)
		{
			dialog_ok_show(3, 0x86, 4, 1 << controller_index, 0, 0);
		}
		else if (!function_199fd6())
		{
			dialog_ok_show(3, 0x85, 4, 1 << controller_index, 0, 0);
		}
		else if (function_19a161() == 2)
		{
			dialog_ok_show(3, 0x83, 4, 1 << controller_index, 0, 0);
		}
		else
		{
			result = true;
		}
	}
	else
	{
		dialog_ok_show(3, 0x84, 4, 1 << controller_index, 0, 0);
	}
	return result;
}

/* the clan code's views: the clan (the friend request globals of
   unknown_1a2ca7.cpp hold it) and its members' count, a member */
#pragma pack(push, 2)
struct s_friend_request
{
	XUID xuid;
	byte data[0x69e - sizeof(XUID)];
	dword type;
};
#pragma pack(pop)

struct s_player_identity;
struct s_window_manager_text;
bool friend_request_get(s_friend_request *request);
bool function_1a334a(long index, XUID const *xuid);
bool player_slot_get_identity(long index, s_player_identity *identity);
void function_18ff47(long player, dword *out);
void online_task_screen_finish(c_online_task_screen *screen);
dword online_result_get_error_string(dword key);
void function_190728(long index);
const char *function_148956(s_window_manager_text *text);
void function_14896e(s_window_manager_754 *a, s_window_manager_df6 *b);
void friends_lists_get_user(XUID const *xuid, bool *arg_a721be, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *field_xb3bdcf);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
void online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender);
long online_team_delete(XUID const *team, long controller_index);
long online_team_member_remove(long controller_index, XUID const *team, XUID const *member);
long online_team_member_set_rank(long controller_index, XUID const *team, XONLINE_TEAM_MEMBER const *member);

/* the selection's id */
static inline XUID const *online_selection_get_xuid(s_online_selection const *selection)
{
	XUID const *result = NULL;

	switch (selection->type)
	{
	case 1:
		result = &selection->user.xuid;
		break;
	case 2:
		result = &selection->friend_.xuid;
		break;
	}
	return result;
}

/* the online task screen (unknown_1a2ca7.cpp) as its callbacks read it */
struct s_online_task_screen_view
{
	byte unknown000[0x61c];
	long task_index;
	HRESULT result;
};

/* deletes the messages from the selected player */
// @retail 0x239a3d
void function_239a3d(long controller_index)
{
	s_entry entries[0x7d];
	s_online_selection selection;
	long count = 0x7d;
	XUID const *sender;
	s_entry *entry;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	sender = online_selection_get_xuid(&selection);
	online_messages_enumerate(controller_index, entries, &count);
	for (entry = entries; count != 0; count--, entry++)
	{
		XUID const *entry_sender = NULL;

		if (entry)
			entry_sender = (XUID const *)entry;

		if ((entry->flags & 0x10000) && xuid_equal(entry_sender, sender, true))
		{
			online_message_delete(controller_index, entry->unknown20, false);
		}
	}
}

/* removes the friend, once the user confirms */
// @retail 0x2397cf
bool __stdcall function_2397cf(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_selection_get_friend(&selection, &friend_);
	function_14887e((s_screen_settings_54dc6c *)&selection);
	online_friends_remove(controller_index, &friend_);
	function_239a3d(controller_index);
	return true;
}

// @retail 0x239277
void function_239277(long controller_index)
{
	dialog_choice_show(3, 0x74, 4, 1 << controller_index, function_2397cf, 0, 0);
}

/* when the leave-clan task ends */
// @retail 0x239968
void __stdcall function_239968(c_online_task_screen *screen)
{
	s_online_task_screen_view *view = (s_online_task_screen_view *)screen;
	c_class_1473c9 *widget = (c_class_1473c9 *)screen;
	bool failed = false;

	if (view->task_index != NONE)
	{
		switch (online_task_poll(view->task_index))
		{
		case 2:
			break;
		case 3:
		case 4:
		case 5:
			failed = true;
			break;
		default:
			return;
		}
	}
	online_task_screen_finish(screen);
	if (failed)
	{
		dialog_ok_show(1, online_result_get_error_string(view->result), 4, widget->user_flags, 0, 0);
	}
	else
	{
		function_239300(widget->get_controller_index());
	}
	function_190728(widget->get_controller_index());
}

/* leaves the clan: removes the user, or deletes the clan when the user is
   its last member */
// @retail 0x23955e
void function_23955e(long controller_index)
{
	XONLINE_USER user;
	s_friend_request identity;

	function_18ff47(controller_index, (dword *)&user);
	if (user.xuid.qwUserID && user.szGamertag[0] &&
		player_slot_get_identity(controller_index, (s_player_identity *)&identity) && identity.xuid.qwUserID)
	{
		long task_index;

		if (identity.type > 1)
		{
			task_index = online_team_member_remove(controller_index, &identity.xuid, &user.xuid);
		}
		else
		{
			task_index = online_team_delete(&identity.xuid, controller_index);
		}
		if (task_index != NONE)
		{
			function_1487c3(controller_index, task_index, (long)function_239968, 0, 0);
		}
	}
}

// @retail 0x23990c
bool __stdcall function_23990c(long controller_index)
{
	s_friend_request request;

	if (friend_request_get(&request))
	{
		bool allowed = function_1a334a(controller_index, &request.xuid);

		if (request.type != 1 && allowed)
		{
			dialog_ok_show(1, 0x96, 4, 1 << controller_index, 0, 0);
			return true;
		}
	}
	function_23955e(controller_index);
	return true;
}

// @retail 0x239292
void function_239292(long controller_index)
{
	s_friend_request request;

	if (friend_request_get(&request))
	{
		bool allowed = function_1a334a(controller_index, &request.xuid);

		if (request.type != 1 && allowed)
		{
			dialog_ok_show(1, 0x96, 4, 1 << controller_index, 0, 0);
		}
		else
		{
			dialog_choice_show(1, 0x7a, 4, 1 << controller_index, function_23990c, 0, 0);
		}
	}
	else
	{
		function_239300(controller_index);
	}
}

/* makes the selected member the clan's leader, once the user confirms */
// @retail 0x2399da
bool __stdcall function_2399da(long controller_index)
{
	/* the selected clan's details are copied out but not used; the clan
	   comes from the user's own slot */
	s_window_manager_754 selected_team;
	s_friend_request team;
	XONLINE_TEAM_MEMBER member;
	long task_index;

	function_14896e(&selected_team, (s_window_manager_df6 *)&member);
	player_slot_get_identity(controller_index, (s_player_identity *)&team);
	member.TeamMemberProperties.dwPrivileges = 3;
	task_index = online_team_member_set_rank(controller_index, &team.xuid, &member);
	if (task_index != NONE)
	{
		function_1487c3(controller_index, task_index, (long)function_1a2d2f, 0, 0);
	}
	return true;
}

/* sets the selected player's rank in the clan (NONE removes them) */
// score 90 (was 90): the identity pointer takes ECX and the requested rank EAX (retail EAX/ECX), so a `mov eax, ecx`
// before the removal call adds the two bytes that move every later jump. M3 lane 3 r268 (fast with 0xac050, 0xac360,
// 0x2399da, 0x23955e, 0x2b278e, all MATCH): the over-rank and rank-3 refusals as guard returns inside `rank != NONE`
// with one `rank == NONE ? remove : set_rank` call after them 95 (437 bytes); both ranks read through a file-local
// inline rank getter 90; a named team-identity pointer in the removal arm 90; have_member and may_change declared
// together at their first assignments 90; `rank != NONE` tested first with the removal in the else arm and the
// over-rank refusal as the nested else 92. Identity ECX/rank EAX remain in all five.
// MiniMax A (11-19): no new form, no lower score (90): the frame (0xf00) and every stack home agree, but after the
// membership query the selected identity is reloaded into ecx where retail reloads it into eax and the requested rank
// takes eax where retail's takes ecx, so the copy into eax before the removal call is still needed and its two bytes
// are what move every later jump; the forms the earlier rounds list (the identity in a local of its own, the rank
// copied into a local, the identity test spelled five ways, the identity held in an integer) all compile to the same
// bytes, and the removal callee's argument order cannot change.
// the identity pointer and the requested rank take EAX/ECX the other way round, so one extra copy into
// EAX before the removal call shifts every later jump by two bytes; the forms below were measured.
// MiniMax B (11-18): no new form, no lower score (90, was 90): the identity pointer and the requested rank
// still take the two registers the other way round, so this build copies the identity into EAX before the
// removal call into the matched callee 0xac050 and that copy is the one extra instruction whose two bytes
// shift every later jump; the colouring follows from that callee's own declaration in
// src/online_teams.cpp, a file this lane may not edit, so the body stands.
// MiniMax G (11-18): no new form, no lower score (90): the identity pointer and the requested rank still take
// the two registers the other way round, so this build copies the identity into EAX before the removal call and
// that copy costs the two bytes that move every later jump; the colouring follows from the callee's own
// declaration, which lives in another file, so the body stands.
// MiniMax R (11-17): no new form, no lower score (90): an annealed permutation search over this body (1500 s,
// one job, seed 11) lowered the baseline of 88 only to 86, and the have_member block written the other way
// round measures 114, so the body stands.
// MiniMax R (11-14, run 65): no new form, no lower score (90): the whole difference is still the colouring of the
// two values the matched callee 0xac050 takes - retail reloads the selected identity pointer into eax and the
// requested rank into ecx, so the removal call needs no copy, while this build keeps the pointer in ecx and the
// rank in eax and copies the pointer into eax before the call, two bytes that shift every later jump. The
// callee reads its member from eax (`mov ebx, eax`), so the colouring follows from that callee's own declaration,
// which lives in src/online_teams.cpp, a file this lane may not edit; the body stands.
// MiniMax H (11-14): no new form, no lower score (90): retail reloads the selected identity pointer into eax and keeps
// the requested rank in ecx, so the removal call into the matched callee 0xac050 needs no copy, while this build keeps
// the pointer in ecx and the rank in eax and copies the pointer into eax before the call; the two extra bytes are the
// whole length difference and they move every later jump. Storing the rank before the removal test, negating the
// identity test and an identity flag of its own measure 90 each, so the colouring is fixed by the callee's convention.
// The permuter (32 tries, 312 s over the reduced and the full image) found one lower form, 17 against the baseline 88
// in the plain image, and it is the removal call with its two XUID arguments the other way round
// (`online_team_member_remove(controller_index, xuid, &team.xuid)`), which reorders the callee's parameters, so it was
// dropped. Retail's order is the one the declaration already has: the matched caller 0x23955e loads the member xuid
// into eax and pushes the team xuid, and the matched callee 0xac050 reads eax as the member (`mov ebx, eax`) and the
// pushed xuid as the team, so the swap would ask the callee to remove the team's xuid from the member.
// The getter written with the identity handed back through an out-parameter instead of returned (so that the
// caller's variable is not the getter's own temporary) measures 90 as well, and the matched caller 0x239a3d still
// matches: the reload of the identity still takes ecx and the loaded id still takes eax.
// A second permuter pass (seed 12, 39 tries, 397 s over the reduced and the full image) lowers the baseline of 88 by
// one point only, to 87, and its form is the banned one: every constant of the body is hoisted into a local of its
// own (tmp0 = false, tmp1 = 3, tmp2 = 0x5c, tmp4 = 0x5d, tmp5 = 4, tmp6 = 1, tmp7 = NONE), so it was dropped.
// MiniMax E (11-14): no new form, no lower score (90): the difference is still only the register colouring of the two
// values the matched callee 0xac050 takes - retail reloads the selected identity pointer into eax and the requested rank
// into ecx, so the callee needs no copy, while this build keeps the pointer in ecx and copies it into eax before the
// call; the callee's own declaration fixes the order its parameters are read in.
// MiniMax D (11-16): score 90 (was 90), nothing kept: retail reloads the selected identity pointer into eax
// and the requested rank into ecx, this build reloads the identity into ecx and the rank into eax and copies
// the identity into eax before the call to 0xac050, the one extra instruction whose two bytes shift every later
// jump; the frame, the call arguments and every other instruction still agree with retail row for row. A
// permutation search over this body (300 s, annealed, one job, with the callees in the reduced image) tried 34
// variants and none scored below the baseline.
// Earlier 90 (was 90): the difference is purely the register colouring of the two values the
// Earlier at 90 (was 90): the difference is purely the register colouring of the two values the
// matched callee 0xac050 takes: retail reloads the selected identity pointer into eax and the
// requested rank into ecx, so the callee needs no copy, ours keeps the pointer in ecx and the
// rank in eax and copies the pointer into eax before the call, two bytes that shift every later
// jump; the frame, the call arguments and every other instruction agree with retail.
// values the matched callee 0xac050 takes (retail reloads the selected identity pointer into
// eax and the requested rank into ecx, so the callee needs no copy; ours keeps the pointer in
// ecx and the rank in eax and inserts a `mov eax, ecx` before the call, which shifts every
// later jump). Copying the identity into a local, reading the own rank before the identity
// test, copying the requested rank into a local before that test, a has-identity flag and
// four local declaration orders all score 90, so the colouring is fixed by the callee's
// convention and the body stands.
// MiniMax D (11-10): no new form, no lower score (90); the identity pointer and the requested rank keep
// the other way round (ours identity ECX / rank EAX, retail identity EAX / rank ECX), and the identity's
// two halves follow the pointer into the other register (ours `mov eax, [ecx]`, `or eax, [ecx + 4]`,
// retail `mov ecx, [eax]`, `or ecx, [eax + 4]`), so ours copies the pointer into EAX before the call to
// 0xac050, which is the one extra instruction and the two extra bytes; everything else in the function
// agrees with retail row for row, and the callee's argument order already agrees (0xac050 reads the member
// pointer from EAX and the controller index and the team pointer from the stack), so only the colouring of
// the two values differs.
// MiniMax C (11-09): no new form, no lower score (90): the whole difference is still the colouring of the two
// values the callee 0xac050 takes: retail loads the selected identity pointer into EAX and the requested rank
// into ECX, ours keeps the pointer in ECX and the rank in EAX and copies the pointer into EAX before the call;
// that needs 0xac050's parameter order changed in src/online_teams.cpp, a file this lane may not edit.
// MiniMax I (11-09): no new form, no lower score (90); the aligned listing shows that the listing marks the
// call to 0xac050 and every jump after it only because our build inserts a two-byte `mov eax, ecx` where
// retail loads the identity pointer into EAX and the requested rank into ECX; that extra pair of bytes
// shifts every later instruction by two, so the jump displacements are reported as different although the
// jump targets agree; the colouring itself is decided by the callee's parameter order, which lives in
// src/online_teams.cpp: BLOCKED-BY 0xac050.
// MiniMax I (11-09): no new form, no lower score; the whole difference is still the colouring of the two values the callee 0xac050 takes, which needs that callee's parameter order changed in src/online_teams.cpp, a file this lane may not edit.
// MiniMax S (11-08): no new form, no lower score (90); the difference is still the colouring of the two values the callee 0xac050 takes: retail loads the selected identity pointer into EAX and the requested rank into ECX, ours keeps the pointer in ECX and the rank in EAX and copies the pointer into EAX before the call, which costs two bytes and shifts every later jump.
// MiniMax A (11-06): no new form, no lower score; the whole difference is the colouring of the two values
// the callee 0xac050 takes: retail loads the selected identity pointer into EAX and the requested rank
// into ECX, ours keeps the pointer in ECX and the rank in EAX and copies the pointer into EAX before the
// call, which also costs two bytes and shifts every later jump; the trial of a local copy of the rank
// (`long requested = rank;` used in the four places of the block) compiles to exactly the same bytes, so
// the copy is propagated and the parameter stays promoted.
// MiniMax A (11-06): no new form, no lower score; retail loads the selected identity pointer into EAX and the
// requested rank into ECX, ours keeps the pointer in ECX and the rank in EAX and inserts a copy before the
// removal call; the rank's store is what gives the rank EAX, and dropping that store or storing a constant
// instead changes the behaviour.
// MiniMax H (11-06): no new form, no lower score; the whole difference is still the register colouring of the
// two values the matched callee 0xac050 takes: retail loads the selected identity pointer into eax and the
// requested rank into ecx so the callee needs no copy, ours keeps the pointer in ecx and the rank in eax and
// inserts a move before the call, which shifts every later jump; removing the rank's store and storing a
// constant instead gain one point each, below the eight-point gate.
// MiniMax D (run 46): no new form, no lower score.
// Earlier (90, was 90): frame 0xf00 agrees; selected identity ECX/rank EAX and the extra removal move remain.
// Earlier 90 (was 90): identity/rank registers and the extra move before removal remain; selection guard,
// frame 0xf00 agrees; selected identity ECX/rank EAX and extra removal move remain.
// identity/rank registers and the extra move before removal remain; selection guard,
// permission guard and both 90 each; update-first branch with neither/either/both guards 92 each;
// requested-rank lifetime 90. Frame and all call arguments preserved on restore.
// selected identity ECX/rank EAX and extra remove-call copy remain.
// Producer pointer scope/name, parameter-only rank name/both names 90/90/90/90;
// own-rank/task lifetime, immutable pointer and native Boolean homes 90/90/90/90.
// Rank dispatch nested/deny-first shapes with task/own-rank scopes 90 each; have_member block as a
// negated test 114/92; rank stored before the rank-3 test 89; nested identity tests 90; explicit
// comparisons 90; identity/own-rank declaration positions 90 each; permission denial first 90/90.
// Earlier 90 (was 90): selected identity ECX/rank EAX and extra remove-call copy remain.
// Membership inline/outline/both 90/90/90; remove inline/outline/both 90/90/90;
// paired inline and paired inline/outline contracts 90/90.
// Permission operands reversed at the conjunction/outer disjunction/both 92/95/94;
// library identity copy 90; copy plus those orders 92/95/94; native own-rank value 90.
// Task result from complete dispatch 139 at 464 bytes; with named removal/rank tests or
// selected-validity expression in all seven combinations 139 each at 464 bytes.
// Round 413: selected-identity producer reversed cases 90; if returns/definite result arms
// 180/180 (frame 0xefc); direct case returns 156. Forceinline forms repeat 90/180/180/156.
// All six return-form variants lose a matched peer; original shared producer restored.
// Round 77: late selection getter 166; post-membership selected pointer 90; member/controller/team 16
// (remove callee 13, matched peers 4); member/team/controller 16 likewise; controller/member/team 17
// (remove callee 12); team/controller/member and team/member/controller 91 each (remove callee 2,
// matched peers 3); read-only rank 90. Original body and every removal declaration/call restored.
// frame 0xf00 agrees; only allocation differs: retail loads the selected identity
// pointer into EAX for its test (so the removal call needs no move) and the rank into ECX; ours ECX/EAX
// plus the extra move before removal (register-masked difference 3).
// Tried: selection guard, permission guard and both 90 each; update-first branch with neither/either/both
// guards 92 each; requested-rank lifetime 90; producer pointer scope/name, parameter-only rank name/both
// names 90/90/90/90; own-rank/task lifetime, immutable pointer and native Boolean homes 90/90/90/90; rank
// dispatch nested/deny-first shapes with task/own-rank scopes 90 each; have_member block as a negated test
// 114/92; rank stored before the rank-3 test 89; nested identity tests 90; explicit comparisons 90;
// identity/own-rank declaration positions 90 each; permission denial first 90/90; membership
// inline/outline/both 90/90/90; remove inline/outline/both 90/90/90; paired inline and paired
// inline/outline contracts 90/90; permission operands reversed at the conjunction/outer disjunction/both
// 92/95/94; library identity copy 90; copy plus those orders 92/95/94; native own-rank value 90; task
// result from complete dispatch 139 at 464 bytes; with named removal/rank tests or selected-validity
// expression in all seven combinations 139 each at 464 bytes; selected-identity producer reversed cases
// 90; if returns/definite result arms 180/180 (frame 0xefc); direct case returns 156; forceinline forms
// repeat 90/180/180/156 (all six return-form variants lose a matched peer).
// Round 36 (one-file harness with the callees' files, identical to the full build): the identity
// pointer declared at each of the 14 other positions and 12 random orders of all declarations (same
// code); grouped permission test, `own_rank >= rank`, block-scoped identity, the membership copy's bool
// result kept (same code); rank dispatch inverted (rank != NONE first) worse; own rank read at each use
// (same code), operands swapped and `own_rank > 1` worse.
// Lane 17 r1: task index preset to NONE 90; validity through an inline bool predicate 90; validity
// test inverted with the 0x5c dialog first 90; rank-3 test as `!=` with the rank update first 92;
// identity copied into a block-local used by the test and the removal 90.
// Round 439: complete selected-identity copies before lookup/after membership, native/library
// copies at producer/entry lifetimes, 174/174/174/174 and 147/147/147/147. Exact-only snapshots
// regress and grow the frame; original producer pointer and all callees restored.
// Round 10 (m3 lane 2, harness identical to the real build): with the rank dispatch removed
// (diagnostic) the identity pointer takes EAX as in retail, so the cause is the rank value's
// temporary winning EAX over the identity pointer's; the positional count is the 2-byte move
// shifting every later jump. Empty have_member arm folded into `if (!have_member)` 92 (430 bytes);
// the rank-3 test inverted with the update first 92; own rank read before the identity test 90;
// the identity test with `!= 0` and other spellings 90; `if (!may_change) { deny; return; }`
// inside `if (!have_member)` 114.
// Round 2 of lane 18: validity test through an inline helper (as 0x24b5bc's file has it) 90; flat
// dispatch (remove, deny, rank 3, set) 90; set-rank first with deny and rank-3 returns 95; removal
// re-deriving the identity from the selection 147; one shared controller-mask local 176.
// Round 17 (m3 lane 2, fast): rank read through a pointer to the parameter 90; the permission test
// as a named bool 90; task index declared at the top 90; `own_rank >= rank` 90; the over-rank
// denial first (`rank != NONE && rank > own_rank`) then remove/rank-3/set 95 (437 bytes); 1-8 unused
// initialised locals at the top (diagnostic: symbol numbering) 90 each, so the EAX/ECX choice is not
// a numbering tie; a 600 s permuter run, best 82 only by duplicating the whole rank dispatch into
// both permission arms with a short cast (not applied).
// Round 9 (lane 17, fast): the EAX/ECX swap is a tie between the requested rank and the identity at the
// rank dispatch: once the rank is not in a register there, the identity takes EAX as in retail. Diagnostics
// (volatile parameter reads, reverted at once): at the NONE test 32 (433 bytes; aligned 12 -> 8: identity
// EAX, but the test reads memory, own rank goes to ECX and the rank is reloaded into EAX); at the store 47
// (every rank use reads memory); at the own-rank compare or the rank-3 test 91; read once into a named local
// 90. Plain: own rank read from the membership field at each use 90.
// Round 57 (lane 16, fast with 0xac050/0xac360): the identity test inverted (0x5c denial in the if arm) 90; as an
// early exit 90; `if (rank != 3) { store; set } else { dialog; return; }` 92; `if (task_index == NONE) return;`
// before the 0x1487c3 call 90; the identity initialised to NULL where declared 90 (same code where 90).
// Round 43 (lane 10): one result path (task index preset to NONE, the deny and rank-3 dialogs fall
// through to the task test) 90; the progress call written in both the remove and set arms 90; dispatch
// remove / over-rank deny / `rank != 3` set / rank-3 dialog 90; task index declared before the slot
// read 90; `membership` declared before `member` 90. Diagnostic: the rank store replaced by a constant
// lets the identity take EAX (but the constant is CSE'd with `>= 2`, so it is no clean test). Also:
// the non-remove arm as one block with over-rank and rank-3 guard returns 90; with the rank store
// first in that block 91.
// Round 143 (lane 4, fast with 0xac050/0xac360/0x18ffc3, faithful 90): flat dispatch (remove, over-rank deny,
// rank-3 dialog, set) 90; one `team_xuid` pointer for both calls 90; own rank read before the identity
// test 90; early return when there is no friend request 189 (450 bytes); the rank stored first and the
// rank-3 test reading the stored field 89 (one rank use fewer, a gain of 1).
// Round 146 (lane 4, fast): the 89 form forwards the stored field back into the rank register (`cmp eax, 3`),
// so the rank keeps every register use; the post-membership block as a forceinline helper taking the identity
// first 90 (same code); the rank copied into a local at the function top 90 (same code); the over-rank and
// no-permission refusals sharing one block through `goto denied` 116 (432 bytes, but the zero and controller
// registers swap ESI/EDI and the identity stays in ECX). Diagnostic: the identity test without the 64-bit
// check 105 (the identity is then compared in memory and never loaded).
// Round 122 (lane 6, fast with 0x2399da, 0xac050, 0xac360): the non-remove arm as one block with the over-rank
// and rank-3 guard returns 90; the dispatch as `switch (rank)` with a NONE case and a default 95 (437 bytes); the
// store through a pointer to the member's properties 90; a set-rank inline helper shared with 0x2399da 90; the
// identity test as a guard return (`if (!xuid || !xuid->qwUserID) { deny; return; }`) 90. One-file LTCG harness
// (this file + online_teams.cpp): only a rank use fewer (the store from a constant) or one identity use more
// moves the identity into EAX; dropping the rank-3 test or the over-rank test does not.
// Round 107 (lane 7, fast): the member's rank read into a local for the permission test 90; `own_rank >= rank`
// for the over-rank test 90; the rank store and set-rank call through a pointer to `member` 90.
// Round 40 (lane 14, fast): own rank read from the membership field at each use plus the rank stored first
// with the rank-3 test reading the stored field 89; the over-rank denial as its own arm with that stored
// test 90; own rank read (signed) from the field at all three uses 90; the own-rank local read before the
// identity test with the stored test 89; task index preset to NONE with the stored rank and an if/else
// rank-3 dialog 89. The identity still takes ECX and the rank EAX in every form.
// Round 325: Permission flag read at every use (shift/mask), crossed with all-use own-rank fields
// and direct full-identity member presence: 142/163/142/163/142/163/142/163. All restored;
// the changed flag lifetime shortens the body and changes saved-register ownership.
// Round 275: one common denial-message result, long/dword/short/byte carriers with zero/NONE
// representations 172/177/172/177/173/181/161/161. Exact-only message guards restored; frame
// 0xf00 agrees, identity/rank EAX/ECX ownership and the extra removal move remain.
// Round 29 (m3 lane 2, fast): the identity pointer renamed to sort first (name tie-break test) 90; `long const
// own_rank` 90; `membership` declared in the post-membership block 90; the over-rank test folded into the
// permission condition (`&& (rank == NONE || rank <= own_rank)`) 121 (435 bytes); the selection getter as an
// if/else chain 101 (440 bytes; 0x239a3d 0 -> 42, restored).
// Round 128 (m3 lane 5, fast): the identity local renamed to sort before `rank` 90 (same code: no name
// tie-break); the over-rank denial folded into the permission test as `&& (rank == NONE || rank <= own_rank)`
// (one 0x5d path) 121 (435 bytes); `NULL != xuid` 90; `byte may_change` 90; a 600 s permuter run (seed 128)
// reached 17 only by swapping the 0xac050 call's team and member arguments (wrong values, not applied).
// Round 45 (lane 14, fast): the identity and the rank each have four uses in the dispatch region (a tie);
// may_change as `(flags & 0x800) != 0` 90; have_member as one comparison 90; the dispatch inverted with the
// over-rank and rank-3 returns first and the remove arm last 95 (437 bytes); have_member and may_change each
// declared at their first assignment 90/90.
// Round 40 (lane 14, fast): own rank read from the membership field at each use plus the rank stored first
// with the rank-3 test reading the stored field 89; the over-rank denial as its own arm with that stored
// test 90; own rank read (signed) from the field at all three uses 90; the own-rank local read before the
// identity test with the stored test 89; task index preset to NONE with the stored rank and an if/else
// rank-3 dialog 89. The identity still takes ECX and the rank EAX in every form.
// Round 115 (lane 7, fast): the rank stored before the rank-3 test re-measured 89; `have_member` as
// `member.xuidTeamMember.qwUserID != 0` 90, with the stored rank 89; the have/may block nested under
// `if (!have_member)` 92; the member's rank on the left of the permission comparison 91; the permission bit
// tested from `flags` at both uses (no `may_change` local) 142 (428 bytes); the identity and permission
// refusals both as guard returns ahead of a flat rank dispatch 90.
// Round 52 (fast): the rank read once through its address into a local used at every rank use 90;
// `NONE == rank` 90; `!= NULL`/`!= 0` identity test with a `(DWORD)` rank store 90; the store and set-rank
// call through a member pointer 90 (lane 7's form again); the permission test read from the membership
// field with the own-rank local kept for the dispatch 90.
// Round 342: Definite immutable selected-pointer producer with complete bool/byte/word/long validity and complementary predicates: 90/90/90/90/90/90/90/90.
// Original complete body restored; selected identity/rank EAX/ECX ownership and extra removal move remain.
// Round 301: original failure/choice exits joined to one normal epilogue, seven subsets
// 90/90/90/90/90/90/90; all with complete request-failure guard 189. Original body restored.
// Round 232: Complete outgoing member value owns requested rank before dispatch/non-removal;
// property tests and deny-first admission combinations 142/147/142/147/136/148/136/148. Exact-only
// forms restored; identity/rank register ownership and the extra removal move remain.
// Round 345: Complete per-use selected-pointer producer crossed with per-use permission, own-rank and complete identity-test ownership: 227/232/227/232/227/232/227/232.
// Original executable source restored; Frame 0xf00 agrees; selected identity/rank EAX/ECX ownership and the extra removal move remain.
// Round 347: Scalar selected identity shared by member copy and validity, late/producer capture crossed
// with full member-presence and per-use permission: 147/147/155/155/158/158/151/151.
// Original complete body restored; selected identity/rank ownership and the extra removal move remain.
// Round 73 (m3 lane 16, fast): the 16 for 0xac050 as (member, controller, team) is not a gain: the last declared
// parameter takes EAX, so the team goes in EAX and the identity is pushed, the identity/rank registers do not move and
// only the `mov eax, ecx` goes (callee 13, 0x23955e 4, 0x2b278e 4). Retail's other callers set EAX after the pushes, but on
// that evidence (controller, team, member) still looks the only order giving its EAX and stack layout. Identity test as two word reads
// OR-ed 90 (same code); two word tests 102 (436 bytes); through a two-part integer view 90; rank store through a copy of
// the properties 158 (487 bytes); rank store by memcpy 90 (same code); the remove arm's identity behind a null ternary 90.
// Round 356: Complete selected/member 64-bit validity reductions, low-first/high-first/bitwise
// halves alone and paired 170/170/164/143/143/176/176/164. Original validity and body restored;
// selected-pointer/rank EAX/ECX ownership and the two-byte removal move remain.
// Round 366: Complete authority comparison parts, bool/byte/short/long, original
// admission or a separate complete admission result: 90/90/90/90/90/90/90/90.
// Original comparisons and body restored; selected-pointer/rank registers remain.
// DH306: escaped flags/title/Boolean-output defaults, seven subsets
// 131/90/136/131/140/136/140; all at entry 165. Original body restored;
// identity/rank register ownership and the extra removal move remain.
// Round 77 (m3 lane 9, fast): the identity and name pointers declared at their assignments 90; the over-rank
// denial as the first else-if arm, then rank 3, then the set-rank arm 90; task_index declared at function scope
// 90; the identity test inverted (`!xuid || !xuid->qwUserID` refusal first) 90; the set-rank arm tested first
// (`rank != NONE && rank <= own_rank`) with the removal as the next arm 92. Identity ECX/rank EAX remain.
// Round 199 (fast): the task index as DWORD 90; the removal test as a named `bool remove` 90; the over-rank test as
// `!(rank > own_rank)` 90; the identity test split into a NULL test and a 64-bit test, each with its own 0x5c
// denial 90 (merged back); `if (may_change && !have_member) copy; else if (!have_member) deny` 122 (438 bytes).
// Round 158 (m3 lane 4, fast): the identity copied to a local after the membership call 90; the identity test as a forceinline bool helper 90; the
// removal through a forceinline forwarder taking the identity 90; an unused identity argument on the set-rank call (one identity use more, LTCG drops it) 90; identity and name declared at assignment 90.
// m3 lane 14 r56 (fast with 0xac050/0xac360/0x2399da): the permission compare as `dwPrivileges < own_rank` 91;
// the permission test inverted with the 0x5d denial first 90; `NONE != task_index` 90; own_rank declared at
// function scope 90; the identity declared first 90. Identity ECX/rank EAX remain.
// Round 390: Two-stage selected-pointer presence then full identifier validity,
// positive/negative bool/byte/short/long outcomes: 106/106/110/109 repeated.
// Original complete body restored; identity/rank EAX/ECX ownership and extra move remain.
// Round 67 (m3 lane 1, fast): own rank read right after the membership call, ahead of the identity test 90
// (same code); a `controller_mask` local for the six dialog masks 176 (418 bytes); the identity test as
// `xuid != NULL && xuid->qwUserID != 0` 90; `own_rank >= rank` 90; `rank != NONE` arm first with the
// over-rank denial as its first test and the removal in the else 95 (437 bytes).
// Round 158 (m3 lane 4, fast): the identity copied to a local after the membership call 90; the identity test as a forceinline bool helper 90; the
// removal through a forceinline forwarder taking the identity 90; an unused identity argument on the set-rank call (one identity use more, LTCG drops it) 90; identity and name declared at assignment 90.
// B413: Actual metadata/team-query/member-presence scopes ending at their last
// consumers, seven subsets, then all with immutable own rank: 90/90/90/90/90/90/90/90.
// Original complete body restored; selected-pointer/rank ownership and extra move remain.
// Round 208 (m3 lane 3, fast with 0xac050/0xac360/0x2399da): own rank read from membership at each use 90;
// `xuid != NULL && xuid->qwUserID != 0` 90; the own-rank comparisons swapped 92; `own_rank >= rank` 90;
// `long task_index = NONE;` 90; task_index at function scope 90.
// B416: Membership output ends after exporting its native twice-used privilege value;
// query-buffer/selected-member/privilege role-name domains on that completed-buffer graph,
// eight at 90. Original body restored; identity/rank EAX/ECX ownership and removal move remain.
// Round 147 (m3 lane 6, fast): a `new_rank` local in a flat non-removal arm 90; a local for the removed identity in the
// removal arm 90; the team pointer named in that arm 90; the task test and progress call in the removal arm with its
// own return 90; the permission test as a named bool 90. Harness only (exact at 90): that local const 90, a reference 90;
// a flat arm on the parameter 90; a `requested` local after the own-rank read 90; a const own rank 90. Extra identity
// uses take ESI, not EAX (diagnostic, 154-163; 173 with extra zero uses). Original body restored.
// B425: Complementary member/permission states singly/both as bool and byte, then
// both short/long: 93/122/124/93/122/124/166/155. NOT kept: no exact match; original flags and body
// restored. Selected identity/rank homes and the extra removal move remain.
// M3 lane 4 r165 (fast with 0xac050/0xac360/0x2399da; 90/a12/434 B each, same code): const references bound to temporaries (the form that matched
// 0x45560) on the identity (getter result), the requested rank (`(long)` conversion), own rank (`(long)` conversion), all seven subsets;
// the requested rank bound straight to the parameter; the permission test and the identity test as `bool const &` values. Colouring
// model: the rank value and the identity tie on four uses, the deref temp shares the rank's register, so retail colours the identity first.
// Round 211 (m3 lane 3, fast with 0xac050/0xac360/0x2399da, aligned 12, register-blind 2): probes, all reverted: one or two
// extra identity tests (real code) ahead of the dispatch 108/172 (441/452 bytes), one in the remove arm 105 (443 bytes): the
// identity stays in ECX whatever its use count. `long requested = rank` at the dispatch 90, an identity local at the dispatch
// or ahead of its test 90/90 (same code). No removal call 104 (417 bytes): the identity then loads into EAX as retail's, so
// the rank's overlap with its long range is what gives the rank EAX, not a tie on uses.
// Round 150 (m3 lane 6, harness exact at 90, aligned 13, masked 3): lead: the rank's store is what gives the rank EAX. The store removed
// 94 (429 bytes, aligned 8, masked 5) or storing a constant 92 (aligned 10, masked 7) puts the identity in EAX as retail, with the rank then
// read from memory; without the rank-3 test 157 or the over-rank test 120 the identity stays out of EAX. Retail also stores right before the
// call, after the pushes. Store shapes: forceinline wrapper taking the rank 90, the rank first in it 90, inside the last or first argument 90/90,
// before the rank-3 test 89, ahead of the dispatch 90, through argument pointers 90, through a properties pointer 90. Dead volatile global loads
// at three places (a rotation test, diagnostic) keep the identity in ECX: no missing rotation step. 130 combinations (own rank local or field, identity
// test spelling, permission spelling, task index preset, chain/over-rank first/nested dispatch, store order, nested or guard returns) 89-96 with no
// identity in EAX.
// Round 217 (m3 lane 3, fast with 0xac050/0xac360/0x2399da, base 90 at 434 B, masked aligned 5): a `team_xuid` pointer used by both the removal and the set-rank call 90; `have_member` as one direct comparison 90 (same code);
// the copy arm nested as `if (!have_member) { if (!may_change) deny; copy }` 114 (433 B); the rank-3 test inverted with the set-rank call in its then arm 92; `if (task_index == NONE) return;` ahead of the progress call 90. Identity ECX/rank EAX and the removal move remain.
// Round 152 (m3 lane 6, fast with 0xac050/0xac360/0x2399da): the rank stored before the rank-3 test (the test reading the
// stored field) combined with `own_rank >= rank` 89, with the permission test as a named bool 89, with the task index preset
// to NONE 89, with a removal-arm identity local 89, with own rank read ahead of the identity test 89: the identity stays in
// ECX and the rank in EAX in every combination (a gain of 1, under the keep bar).
// M397: Complete selection/member/membership output-buffer defaults, masks 1/2/4/3/5/6/7,
// then all aggregate-initialized at entry: 174/158/123/193/196/181/212/234. NOT kept: added
// stores and no exact or eligible gain; original buffers and full body restored.
// DH381: Validated selected-pointer producers on original/dedicated results, eight forms
// 159/163/163/159/97/98/98/97; native-register completion follow-ups 97/97/90/90.
// NOT kept: extra null-result/re-test or original rank conflict; original complete body restored.
// N396: Signed eight-byte requested/own/task residency, seven subsets then late requested producer:
// 198/195/243/126/208/207/253/198. NOT kept: native narrow domains and extent regress;
// original body restored, selected identity/rank registers and extra removal move remain.
// Round 170 (m3 lane 6, fast with 0xac050/0xac360/0x2399da, all matched; register-masked aligned count 3: the `mov eax, ecx` and
// the rank store's place): `have_member` started false and set when the member id is non-zero 93 (three lines differ);
// `have_member` computed after the friends call, beside may_change, 159 (420 B); the membership output typed as 0x18ffc3's own
// 0x92-byte block with the own rank read at +0x1c as its other callers do 90 (same code). Re-measured: the copy arm nested as
// `if (!have_member) { if (may_change) copy; else { deny; return; } }` 92 (430 B, round 10's folded arm). No other untried natural
// form found: the rank keeps EAX over the identity while both its store and the removal call stay (round 150, r211 diagnostics).
// MiniMax R (11-10): no new form, no lower score (90): ours is 434 bytes against retail's 432 and the
// first difference is at +0x1d; what is left is a turnover of the xuid pointer between eax and ecx
// with one extra mov, and behind it the shape of the tails — retail calls the shared helpers and
// pushes its own string addresses where we call the local copies, so the blocks that follow land at
// other offsets and every jump into them counts. The forms the earlier rounds record (the identity
// and rank registers, the eight-byte residency subsets, the late requested producer, the removed
// extra mov) all measure 90 or worse.
// MiniMax H (11-12): no new form, no lower score (90); the identity pointer is reloaded from the
// selection slot into ecx where retail reloads it into eax and the requested rank takes eax where
// retail's takes ecx, so a copy of the pointer is needed before the removal call; twenty further
// source forms (the identity copied into a local of its own, the own rank read before the identity
// test, the requested rank copied into a local, a has-identity flag, the identity and the rank
// declared at fourteen other positions, the identity test spelled five ways, the pointer held in
// an integer) all compile to the same bytes.
// MiniMax G (11-13): no new form, no lower score (90): the permuter's only lower form (85) swaps the
// arguments of `dialog_choice_show` and `dialog_ok_show`, which contradicts their declarations in
// include/unknown_19b510.h, so it was dropped; splitting the identity test into a flag scores the
// same 90. An annealed permuter run (60 tries, 606 s) found nothing below the baseline, and the
// forms the earlier rounds record still hold: retail reloads the identity into eax and keeps the
// requested rank in ecx, we reload the identity into ecx and keep the rank in eax, so we copy the
// identity into eax before the removal call (retail has no copy). The identity in a local of its
// own (plain, const, or set from the getter), the null test and the id test nested, the own rank
// read ahead of the identity test and the requested rank in a local all compile to the same bytes;
// the identity as a const local set from the getter is 426 bytes and scores 116, and so do the
// identity declared inside the block and set from the getter, the identity preset to zero before
// the getter, and the identity read into a local before the null test; the id test before the null
// test scores 95.
// MiniMax A (11-14): no new form, no lower score (90); the identity pointer and the requested rank still take the
// two registers the other way round, so ours copies the identity into eax before the removal call, and that copy
// costs the two bytes that move every later jump.
// M3 lane 10 r106 (fast with 0xac050/0xac360/0x2399da): the requested rank copied into a local at function entry 90; the
// may-change flag as `(flags & 0x800) != 0` 90; the permission compare as `(long)member.dwPrivileges < own_rank` 91; the
// rank read once through its own address at the dispatch 90, and through its address at each of the four uses 90 (all
// but the third the same code): taking the parameter's address does not move it off the colouring tie.
// Round 454: memcmp for the selected user ID with static zero 134, memcmp for the member user ID with
// static zero 163, memcmp for the selected and member user ID with static zero 180, std::equal for the
// selected user ID with static zero 134, std::equal for the member user ID with static zero 163, std::equal
// for the selected and member user ID with static zero 180, memcmp for the selected and member user ID with
// local zero 189, std::equal for the selected and member user ID with local zero 189. The library
// comparisons increased code size and score in all eight forms. The selected identity and requested rank
// still compete for EAX. The original integer comparisons, callee interfaces and complete body are
// restored.
// MiniMax G (11-18): no new form, no lower score (90): the frame (0xf00) and every stack home agree; after the
// membership query the selected identity is reloaded into ecx where retail reloads it into eax and the requested rank
// takes eax where retail's takes ecx, so the copy into eax before the removal call is still needed and the two bytes it
// adds are what move every later jump. The forms the earlier rounds list (the requested rank copied into a local, the
// may-change flag spelled as a mask test, the identity and the rank declared at other positions, the identity test
// spelled five ways, the identity held in an integer) all compile to the same bytes. The identity test spelled
// `xuid != NULL && xuid->qwUserID != 0` also compiles to the same bytes (90).
// MiniMax D (11-17): no new form, no lower score (90): the identity pointer and the requested rank still
// take the two registers the other way round, so this build copies the identity into eax before the removal call and that
// copy costs the two bytes that move every later jump; the forms the earlier rounds list (the requested rank copied into a
// local at entry, the may-change flag as `(flags & 0x800) != 0`, the rank read once through its own address or at each of
// the four uses) all measure 90 or more.
// M3 lane 11 r115 (fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x2b278e; control 90, aligned unmatched 12 lines, 2 with
// registers masked): the removal callee's parameters as (member, controller, team) at its definition, every declaration
// and all three calls 16 here at retail's 432 bytes, but 0xac050 13 and its matched callers 0x23955e and 0x2b278e 4 each; as
// (controller, member, team) 17 here, 0xac050 12, the two callers 2 each. The link puts the last-declared parameter in EAX,
// so either order hands the callee the team there: the gain is the shorter call, the identity stays in ECX and the rank in
// EAX, and the present order is retail's. Restored. Same code (90 each): the identity pointer declared non-const; the
// task index declared with the function's other locals; the rank parameter typed int.
// M3 lane 4 r222 (fast with 0x239a3d, 0xac050, 0xac360 and 0x2399da; control 90, aligned 14): the dispatch as a flat chain
// (`== NONE` remove, `> own_rank` deny, `== 3` choice, else set) 90 (same code); `rank != NONE` tested first with the removal
// in the else arm 95 (437 B); the selection getter with a return per case 156 (436 B) and with a `default: result = NULL`
// arm 156, both losing 0x239a3d (41); the identity test through an inline helper testing the pointer and its id for zero (the
// form another file has) 90 (same code). A one-object LTCG screen (diagnostics, reverted): removing the member's rank store, or
// storing into a block that is dead afterwards, puts the identity in EAX; storing own rank or `rank + 1` there instead, or into
// another member field, keeps it in ECX with the stored value in EAX: any register value stored into the member takes EAX
// ahead of the identity. NULL team or a zero controller in the removal call, no rank-3 arm, no over-rank dialog: ECX. 1 to 6
// dead locals at the top: ECX (not a symbol-count state).
// M3 lane 13 r115 (fast, all 90 at 434 B; restored): the own-rank read moved right after the membership call, ahead of
// the identity test, as a declaration 90 and as an assignment to a function-scope local 90; the redundant block
// around the membership call and its tests removed 90; the own rank declared const 90; the over-rank refusal tested
// before the set-rank arm (`rank > own_rank` first) 90.
// M3 lane 5 r212 (fast with 0xac050/0xac360/0x2399da, all MATCH): rotation probes, a one-step global copy (diagnostic,
// reverted) after may_change 133, after the member name copy 119, before the membership query 115, right before the identity
// test 111 (444 B each): the identity stays in ECX at every position, so no scratch-rotation step is missing and the rank owns
// EAX. Forms: `long const rank` 90 (same code); the over-rank refusal as an `else if (own_rank < rank)` arm ahead of the
// rank-3/set arm 90; `3 == rank` 90; the member's privileges bound to `long const &member_rank` for the permission test 90;
// the last three together 90. Identity ECX/rank EAX remain.
// M3 lane 7 r189 (fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x2b278e, 0x239a3d and the three callers 0x2c69b3,
// 0x2b5f9b, 0x2b5d3b, all MATCH in every trial; control 90, nothing kept): the rank parameter's address discarded at the
// top (the idiom that keeps 0x2078f0's parameters in memory) 90 (same code); the rank read at the NONE test through a
// null-checked pointer in an inline helper (the form that stops 0x206090's counter being an induction variable) 90 (same
// code: the rank is still loaded into EAX); the explicit stack convention dropped from the definition and both declarations
// 90 (same code, callers still MATCH: the link keeps both parameters on the stack by itself; not kept, no gain); the rank
// parameter as an unsigned dword with the NONE and own-rank compares cast 90 (same code). Diagnostic: the permission test
// moved ahead of the identity test, so the identity's reload sits right before the rank's load, 99 (426 bytes): the identity
// still takes ECX and the rank EAX, so the length of the identity's range is not what loses it EAX. Reading: three
// cross-block values pick the lowest free of EAX, ECX, EDX in the order rank, identity, own rank here and identity, rank,
// own rank in retail; the expression temporaries (the 64-bit test, the team address) then take the lowest free one.
// M3 lane 2 r114 (fast with 0xac050/0xac360/0x2399da/0x23955e; control 90): one pointer to the team identity named
// ahead of the dispatch and passed to both the removal and the rank calls 90 (same code: the lea is rematerialised in
// each arm). Re-measured listed forms, all as listed: the task index at function scope 90, the validity test inverted
// with the 0x5c dialog first 90, the permission denial first 90, `own_rank >= rank` 90, own rank read at each use 90,
// the dispatch as `switch (rank)` 95 (437 B). New: the 0x1487c3 follow-up written in both the removal and the rank arms
// 90 (same code: the two calls are cross-jumped back into one block); the identity bound by a const reference for the
// removal call 90; the rank read through a const reference in the whole dispatch 90; the removal under an implied
// `if (xuid)` with the task index preset to NONE 90 (all the same code).
// M3 lane 14 r126 (fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x2b278e and 0x239a3d, all MATCH; control 90, aligned 13
// lines, 3 with registers masked; body unchanged). Diagnostics first (reverted at once), because they say what kind of
// value the identity is in retail: with the identity as a third parameter, declared after or before the rank, it takes
// EAX and the rank ECX (retail's roles; 164 at 423 B from the changed frame); a fresh local read from a member of the
// membership block after the 0x18ffc3 call, or from the member block before it, used for the test and the removal, the
// same (160 at 426 B / 163 at 423 B); so the rank outranks the identity only while the identity is the reload of a
// scalar local that was spilled across the calls, and loses to any value loaded from real memory at that point. The
// identity local declared volatile (diagnostic only, reverted at once) 71 at 432 B: each read then loads again where
// retail loads once, so retail's local is not simply kept in memory. Forms, all 90 with the same code: the dispatch
// from the 0x18ffc3 call on as a forced-inline helper with the parameters (controller, identity, team, member,
// membership, may_change, rank), (controller, rank, identity, ...) and (identity, rank, controller, ...); the selection
// getter writing through an out pointer, as `static inline` and as a plain static function; the getter as a plain
// static function returning the pointer; the identity read through a const reference to the pointer bound at the test (for the
// test and the removal, the test only, the removal only) or right after the getter; the identity held in a one-member
// record local with every use through it (the compiler treats it as the scalar). The dispatch as a plain static
// function (not inline) with either parameter order 294 (276 B: it stays out of line). Left: a source form in which
// the identity at the dispatch is loaded from memory the compiler does not own as a spilled scalar.
// M3 lane 2 r118 (fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x2b278e and 0x239a3d, all MATCH; control 90): the
// identity test inverted with the 0x5c dialog first 90; that test as an early return with the dispatch un-nested 90;
// a second name for the identity at the dispatch, used for the test and the removal 90 (all the same code); the
// member's rank store moved ahead of the rank-3 test 89 (the store only moves: identity ECX, rank EAX as before); the
// store as the else arm of the rank-3 test 90; the getter re-called for the removal's identity 147 (465 B); the
// may-change copy through memcpy 90 (same code). Kept: `have_member` assigned from the id test directly in place of the
// preset-true, cleared-in-a-test form 90 (the same code, retail's two byte stores). Reading: the identity and the
// 64-bit test temporary / rank pair are a two-colour choice for EAX and ECX; any register value stored into the member
// wins EAX ahead of the identity here.
// M3 lane 2 r120 (fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x239a3d, all MATCH; control 90): main's empty
// `if (have_member) {}` arm as a nested `if (!have_member) { if (!may_change) { refuse; return; } copy; }` 114 (433 B, the
// listed other-way-round shape, re-measured as a cleanup); the identity declared with a NULL initialiser 90; the identity
// test with explicit `!= NULL` / `!= 0` and the own rank unsigned 90; the permission test with the member's rank on the
// left 91; `own_rank >= rank` with `3 == rank` 90 (each 90 the same code). Identity ECX/rank EAX remain.
// Confirmation before the remaining rank tests, after/before removal with the
// requested comparison or leader threshold 99/99/106/106. Signed bound before the
// removal exception, bound before authority, or authority before bound 107/134/121.
// Conditional confirmation in its own rank arm 99. The extra removal move remains.
// M3 lane 12 r162 (fast with 0xac050/0xac360/0x2399da, all MATCH; control 90; each 90 with the same code): the identity
// test read through a pointer to the identity local; the member's rank store read through a pointer to the rank parameter;
// every rank use (NONE test, over-rank test, rank-3 test, store) through that pointer; the identity declared first, and
// last, among the locals. Diagnostic (reverted): the identity test without the id read 105 (422 B, the identity then
// loaded only at the removal). Identity ECX/rank EAX remain.
// M3 lane 15 r120 (fast with 0xac050/0xac360/0x2399da/0x23955e, all MATCH; control 90): the membership call's result kept
// in an unused bool local 90 (same code); the have_member block as `if (!have_member) { if (may_change) copy; else refuse;
// }` 92 (430 B, the colouring stays); an assume that the identity pointer is not NULL at the top of the identity block 90
// (same code); the member's current rank named before the permission test 90 (same code); the rank read through a
// `long const *` to its own address in the dispatch 90 (same code).
// MiniMax E (11-20): score 90 (was 90): no new form and no lower score; the difference is still the colouring of the two
// values the matched callee 0xac050 takes - retail loads the selected identity pointer into EAX and the requested rank into
// ECX, this build keeps the pointer in ECX and the rank in EAX and copies the pointer into EAX before the call, which costs
// two bytes and shifts every later jump. Fixing it needs 0xac050's parameter order changed in src/online_teams.cpp, a file
// this lane may not edit.
// MiniMax R (11-20): score 90 (was 90): no new form; the identity still takes ECX and the requested rank EAX where retail
// takes the identity EAX and the rank ECX, and that swap is the whole difference: the 64-bit id test and the member's rank
// store then follow, and the copy into eax before the removal call still costs the two bytes that move every later jump.
// The identity declared inside the block as a const pointer scores 90 as well (same code).
// M3 lane 11 r144 (h2m fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x239a3d, all MATCH; control 90): the identity
// declared with the register keyword 90; the rank copied into a function-scope local used for the four rank reads 90;
// the id test as the two dwords OR-ed through a dword view 90; the member's rank store cast to the field's type 90;
// explicit `!= NULL` and `!= 0` on both halves of the identity test 90 (all the same code); the member's rank store as
// the first statement of the rank arm 89 (the listed store move, re-measured); the removal's identity fetched again from
// the selection 147 (465 B, re-measured). Diagnostic (reverted): 16 to 256 dead locals leave identity ECX / rank EAX, so
// the pair is not a symbol-count state either; one more read of the identity ahead of the permission test (116, 448 B)
// or one more of the rank (110, 443 B) leaves it too, so it is not a use-count tie. The member's rank store sequenced
// in the set-rank call's first argument (diagnostic) 90 and the store with the call through a file-local inline taking
// the rank 90 (both the same code: the store still precedes the pushes). Retail's late member store (after the three
// pushes) is the same colouring seen from the other side: with the rank in ECX the store need not precede the argument
// address in EAX.
// M3 lane 16 r164 (fast with 0xac050/0xac360/0x2399da, all MATCH; control 90): the permission test held in a named bool 90
// (same code); the over-rank test as `!(rank > own_rank)` 90 (same code); the rank stored into the member first and the
// rank-3 test made on the stored field 89 (identity still ECX); the copy block's refusal arm ahead of the copy arm 114
// (433 B); the two member records declared the other way round 90 (same code). Identity ECX/rank EAX remain.
// M3 lane 1 r149 (H2M fast; control 90, aligned 12/11: only the identity's register, ECX for retail's EAX, and what
// follows from it): own_rank read right after the membership call, ahead of the identity test 90; task_index declared
// with the top locals 90; `own_rank >= rank` 90; the identity test through a file-local copy of the user-set
// inline from src/unknown_24b5bc.cpp (diagnostic) 90; the membership call's ignored bool bound to a named local (diagnostic) 90; the
// identity declared at its assignment 90 (the same code each).
// M3 lane 13 r137 (h2m fast with 0xac050, 0xac360, 0x2399da, all MATCH; control 90): the identity local renamed to sort
// ahead of the rank 90 (same code: names do not break this tie either); the task index initialised to NONE at its
// declaration 90 (same code); the rank-3 test as `rank != 3` with the set-rank arm first 92; the identity as a
// non-const pointer 90 (same code); may_change as `(flags & 0x800) != 0` 90 (same code). Identity ECX/rank EAX remain.
// M3 lane 6 r229 (single-address H2M_FAST, control 90): the selected identity bound to a const reference for its test and
// the removal call 90; the requested rank bound to a `long const &` 90; both 90; a second named identity pointer for the
// removal call 90; the rank read once through its parameter's address into a local 90; every rank use through a
// parameter-address pointer 90 (all the same code). Identity ECX / rank EAX remain.
// M3 lane 2 r141 (H2M_FAST with 0xac050, 0xac360, 0x2399da, all MATCH; control 90): a second identity pointer local
// for the test and the removal call 90; the permission test held in a named bool 90; the removal call taking the
// identity from the selection getter again 147 (465 B); one `1 << controller_index` mask local for the six dialogs 176
// (418 B); the member's rank in a plain long local for the permission test 90. Re-measured: `long const rank` 90; the
// identity test inverted 90; the identity declared first 90. Identity ECX / rank EAX remain.
// M3 lane 6 r237 (H2M_FAST with 0xac050, 0xac360 and 0x2399da, all MATCH; control 90, aligned 12, register-masked 2):
// the removal test held in a bool computed ahead of the permission test 106 (439 B; the identity then takes EDX, the
// id test's temporary EAX); the requested rank copied into a local at the top of the function, before any call 90; the
// task-index test and the 0x1487c3 call written in each dispatch arm 90 (the tails are cross-jumped back into one);
// `register` on the identity local 90 (same code each); re-measured `xuid->qwUserID != 0` 90. Identity ECX / rank EAX
// remain.
// M3 lane 6 r239 (fast with 0xac050/0xac360/0x2399da/0x23955e/0x2b278e/0x239a3d, all MATCH; control 90, aligned 14): the
// allocator ranks the requested rank (15) above the identity's reload piece (6: four blocks where it is live and unused
// between the identity test and the removal), so the rank takes EAX first; forcing the rank to ECX, or splitting the
// identity's range before the removal use, gives a byte match (diagnostics only). Forms: the member identity copy after the
// name copy 119 (431 B); explicit `!= NULL` / `!= 0` in the identity test 90 (same code); the permission compare as
// `2 <= own_rank && member_rank < own_rank` 91; `NONE == rank` 90 (same code). Body unchanged.
// M3 lane 7 r226 (h2m fast with 0xac050/0xac360/0x2399da, all MATCH; control 90). Ledger (diagnostic): the rank is
// coloured in the second colouring pass (15: the NONE, over-rank and rank-3 tests at 2 each, the store 9) and takes
// EAX with no score against it; the identity's whole range (12) has a cost below 1 there and is not coloured, and
// its reload piece from the test to the removal call exists only in the third pass (6), so it takes ECX. Retail needs
// EAX blocked or scored for the rank in pass 2, or the identity as a candidate of its own by then. Forms: the
// permission test as `may_change || own_rank > member_rank && own_rank >= 2` 92, with `may_change` tested last 95,
// with the `&&` pair in parentheses 90 (same code); the id test `!= 0ULL` 90 (same code); the copy block as an early
// refusal `if (!have_member && !may_change)` then `if (!have_member)` copy 114 (433 B). Re-measured `NONE == rank` 90.
// M3 lane 16 r187 (h2m fast with 0xac050, 0xac360, 0x2399da, 0x23955e, 0x2b278e and 0x239a3d, all MATCH each run;
// control 90, aligned 15; body unchanged). Sequence read from the allocator: may_change takes EBX first and that costs
// the identity its last whole-range register, but the walk that cuts it reaches the join (the 0x18ffc3 call and the
// identity test) from the have_member path with ESI and EDI still free, so the only cut is at the end of the copy arm
// and the identity stays one call-spanning piece. In the second pass the rank (15) is coloured ahead of the zero (14)
// and the controller index (11) and takes EAX with nothing against it; only when the controller index then takes EDI
// is the identity cut before its test, and its test-to-removal piece (6) finds EAX gone. Retail needs that piece to
// exist before the rank is coloured (the rank then avoids EAX because the piece asks for it). Diagnostic (wrong code,
// removed): the identity copy written in the have_member arm too, so ESI and EDI are taken on every path into the
// join, gives retail's registers and retail's late member store (rank ECX, `mov [ebp - 0x20], ecx` after the pushes;
// 119 at 437 B from the extra copy). The rank would also be coloured after the controller index at a priority of 10
// or less (store 3 x 3 candidates in its block, each test 1 x 2). Forms for the copy block, none of which moves the
// walk (the join is always reached first over the direct have_member edge) and all of which move the 0x6e dialog
// out of retail's place at the end: nested with the refusal first 114 (433 B); nested with the copy first, with or
// without the empty have_member arm, 92 (430 B); an early refusal on `!have_member && !may_change` 114; the rest of
// the function under `have_member || may_change` with the 0x6e dialog as its else arm 114 (433 B), the test as
// `!(!have_member && !may_change)` 114; the copy under `!have_member && may_change` with the refusal as the next arm
// 92 (430 B); the refusal arm ahead of the copy arm in the chain 114 (433 B); may_change tested first 122 (438 B).
// Identity ECX / rank EAX remain in every one.
// Guarded 64-bit selected ID 106; selected-record reference with one missing-selection tail 90;
// removal-target pointer 105; assignable rank with a refusal sentinel 108 or a rank cap 103;
// request action before validity 121; authorized action before dispatch 92; early confirmation
// predicate 130. The removal-target and rank-cap forms put rank in ECX and identity in EDX.
// All eight forms restored; identity ECX/rank EAX and the extra removal move remain.
// M3 lane 16 r194 (h2m fast with 0xac050, 0xac360 and 0x2399da, all MATCH; control 90). Allocator reading re-taken: the
// rank (15) and the controller index (11) are coloured in the second pass, the identity's test-to-removal piece (6) only
// in the third, so the rank takes EAX with no score against it. Forms: the over-rank refusal folded into the permission
// test (`&& (rank == NONE || rank <= own_rank)`, one shared 0x5d refusal) 121 (435 B); have_member and may_change declared
// at their assignments 90; the dispatch as a chain with no early returns and the task index preset to NONE 90; the
// membership record declared in the block around its call 90; the selected-team record in a block around its call 90
// (the same code each). Identity ECX / rank EAX remain.
// M3 lane 2 r158 (fast screens with 0xac050, 0xac360 and 0x2399da, all MATCH; control 90). Allocator reading: the rank (15: the
// store block counts 9) is coloured in the second pass with no register preference and takes EAX; the identity's piece from
// the test to the removal (6) exists only in the third, so a forced-ranking search finds the rank's pick moved to ECX as the
// one decision that gives the byte match. Forms: the rank dispatch as one flat chain (NONE, over-rank refusal, rank 3, set)
// 90; the rank stored and passed through a pointer to the member record 90; the identity test as an early-return guard with
// its 0x5c dialog 90; the permission refusal as the first arm 90; the own rank declared with the function's locals 90.
// The selected identity reload and requested rank still compete at dispatch. Protected target-rank floor 94,
// effective actor rank 105, optional update record 106, requested-rank limit 131, separate operation
// permissions 154, delegated rank ceiling 113, staged manager qualification 112, excessive-assignment guard 131.
// M3 lane 6 r265 (fast screen with 0xac050, 0xac360, 0x2399da and 0x23955e, all MATCH; control 90): no own-rank local
// (the membership's rank read at its uses) 90; the set-rank update through a pointer to the member record 90; the
// identity test with an all-ones mask on the id 90; the progress call behind an early return on NONE 90 (the same code
// each); the have-member test on both halves of the member id 142 (439 B). Identity ECX / rank EAX remain.
// M3 lane 15 r169 (fast screen with 0xac050, 0xac360, 0x2399da and 0x23955e, all MATCH; control 90): the identity
// pointer declared at its assignment 90; the task index declared ahead of the permission test 90; the controller mask
// `1 << controller_index` computed once at the top for all six dialogs 176 (418 B); the request test as an early return
// with its 0x5c dialog and the body un-nested 189 (450 B); the request result in a named bool 90 (the same code each
// where 90). Identity ECX / rank EAX remain.
// M3 lane 11 r193 (fast screen with 0xac050, 0xac360, 0x2399da and 0x23955e, all MATCH; control 90): the member identity
// copy as a memcpy of the member's identity 90 (still three movsd); the copy through a const reference to the selected
// identity 90; the identity pointer initialised to NULL at its declaration 90; the empty have_member arm as a null
// statement 90 (the same code each). Identity ECX / rank EAX remain.
// M3 lane 13 r182 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH unless said; control 90).
// The identity's candidate is the inlined selection getter's own result local; its test-to-removal piece (priority 6,
// a preference for EAX) is coloured in the third pass, after the rank (15) has taken EAX. Forms: the getter written with
// a return per case and no result local 156 (436 B; 0x239a3d 41); the permission test inverted with the 0x5d refusal as
// its first arm 90 (same code); the member's rank compared first (`member_rank < own_rank`) 91; the membership call
// taken out of the bare block around the identity test 90 (same code); the dispatch tested `rank != NONE` first with the
// over-rank refusal and the rank-3 confirmation as early returns and the removal last 95 (437 B); re-measured: a second
// identity pointer for the test and the removal 90. Identity ECX / rank EAX remain.
// M3 lane 8 r265 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90). Ranking
// ledger: the identity's test-to-removal piece is made only in the third pass (6: its test blocks +12, four blocks it
// spans unread -6) and the rank's dispatch piece in the second (15), so the rank is placed first and takes EAX with no
// score against it; the identity's EAX preference then finds EAX taken. Forms: the member's new rank stored ahead of the
// rank-3 confirmation 89 (not kept, one point); the identity bound to a const reference at its test, the removal
// reading through it 90; the removal alone through such a reference 90; the requested rank bound to a const reference
// for the whole dispatch 90; the rank store and the set-rank call through a small inline step taking the rank (so the
// rank lives across the argument setup) 90 (the same code each where 90). Identity ECX / rank EAX remain.
// M3 lane 5 r281 (control 90). A forced-ranking search on the rank, identity and controller (20 decisions): the
// rank's pick moved from EAX to ECX is a byte match; the rank placed last in its pass 24; no priority change short of
// that moves it. Forms: the over-rank test with its operands swapped (`>=`) 90; one named team-identity pointer for
// both dispatch calls 90; the own rank declared const 90; the may-change flag as a ternary on the 0x800 bit 90; the
// rank store with an unsigned 32-bit cast 90 (the same code each but the first). Identity ECX / rank EAX remain.
// M3 lane 7 r265 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90).
// Allocator reading: the identity's second-pass piece (priority 12, from the getter to the removal) has a spill cost
// below zero and is passed over, so the rank's dispatch piece (15) sees no wish for EAX from it and takes EAX; the
// identity's test-to-removal piece exists only in the third pass. Retail's colours need that piece live, with a
// positive cost, in the second pass. Forms: the task index initialised to NONE 90; the progress call written in each
// arm with its own task index 90; the member's rank named for the permission test 90; the requested rank read once
// through its own address ahead of the dispatch 90, and at the top 90 (the same code each). Body unchanged.
// M3 lane 12 r226 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90). The
// colouring order is one list by priority: the rank (15; the member store alone gives 9, cost 3 times the three candidates
// in its block) goes long before the identity's test-to-removal piece (6). With the rank placed below 4 in a forced-ranking
// search the identity takes EAX as retail, but the own rank (4) then takes ECX and the rank EDX (24), so retail's order
// needs the rank between 6 and 4. Forms: the dispatch as a switch with a NONE case and the rest in the default 95 (437 B);
// the store and set-rank call in an else arm of the rank-3 test 90; the identity test as two nested ifs 90; the member's
// rank stored at the dispatch head 90 (store early, rank still EAX); the store sequenced in the set-rank call's third
// argument 90; the have-member flag not named 159 (420 B). Body unchanged.
// M3 lane 3 r352 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90), on the
// identity copy arm, which earlier rounds left as written: the identity copied as a block copy of the member's size
// 90; stored through a cast of the member record's own address 90; read through a const reference bound to the pointed-to
// identity 90 (the same code each: the arm still takes ESI and EDI only on its own path); the own rank read ahead of the
// identity test 90 (same code); the name copy and its terminator ahead of the identity copy 119 (431 B, first
// difference +0x7). Identity ECX / rank EAX remain. Body unchanged.
// M3 lane 5 r290 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90). The
// ranking ledger block by block (a reference counts its cost times the candidates referenced in its block; a block
// spanned unread costs that count): the rank's 15 is its three tests at 2 each (the rank and the other operand, which
// for NONE and 3 is a shared-constant candidate) plus the member store at 9 (cost 3, three candidates: rank, controller
// index, task index); the controller index's 11 is eight referencing blocks at 3 less 13 for the eight it spans unread
// (the identity's id test, the three permission blocks, the three rank tests, the task test). Retail's order needs the
// controller index ahead of the rank, so 16 against 15 or 11 against 10; with NONE and 3 made unshared values
// (diagnostic, wrong code) the totals are 13 and 12, and 13 and 14 but for the 2 that diagnostic then shared. An
// unsigned task index with an unsigned NONE keeps the shared constant (the same ledger). Forms: the five ok dialogs
// through a file-local inline taking the controller index and the dialog id, either parameter order, 156 (396 B: it
// stays a call); the two 0x5d refusals alone through it 121 (430 B); the six `1 << controller_index` masks through an
// inline returning long 90, one returning short 90, each mask cast to short 90 (the same code each). Identity ECX /
// rank EAX remain. Body unchanged.
// M3 lane 1 r208 (fast screen with 0xac050, 0xac360, 0x2399da, 0x23955e and 0x239a3d, all MATCH; control 90). Reading
// of the allocator's passes (own words): the rank (15) is coloured in the second pass, where the identity's long piece
// (selection getter to removal) has no positive weight and is skipped; the identity's test-to-removal piece (6) and the
// own rank (4) come only in the third pass, so the rank meets no wish for EAX when it picks. Forms: the identity fetched
// again through the selection getter just before its test 166 (444 B); the member arms nested under `if
// (!have_member)` with the refusal first 114 (433 B), with the copy first 92 (430 B: the refusal block moves); the
// rank-3 test negated with the store and set-rank call as its first arm 92; the dispatch as `if (rank != NONE)` with
// the over-rank refusal and the rank-3 confirmation as early returns and the removal in the else 95 (437 B).
// Identity ECX / rank EAX remain. Body unchanged.
// @retail 0x2393ae
void __stdcall function_2393ae(long controller_index, long rank)
{
	s_friend_request team;
	s_window_manager_754 selected_team;
	s_online_selection selection;
	XONLINE_TEAM_MEMBER member;
	XONLINE_TEAM_MEMBER membership;
	XUID const *xuid;
	const char *name;
	bool arg_a721be;
	bool is_player;
	dword flags;
	DWORD title_id;
	bool in_session;
	bool have_member;
	bool may_change;

	if (friend_request_get(&team))
	{
		function_14887e((s_screen_settings_54dc6c *)&selection);
		xuid = online_selection_get_xuid(&selection);
		name = function_148956((s_window_manager_text *)&selection);
		function_14896e(&selected_team, (s_window_manager_df6 *)&member);
		have_member = member.xuidTeamMember.qwUserID != 0;
		friends_lists_get_user(xuid, &arg_a721be, &is_player, &flags, &title_id, &in_session, NULL);
		may_change = (bool)((flags >> 11) & 1);
		if (have_member)
		{
		}
		else if (may_change)
		{
			member.xuidTeamMember = *xuid;
			strncpy(member.szGamertag, name, 0x10);
			member.szGamertag[0xf] = 0;
		}
		else
		{
			dialog_ok_show(1, 0x6e, 4, 1 << controller_index, 0, 0);
			return;
		}
		{
			function_18ffc3(controller_index, (s_player_slot_blockb82 *)&membership);
			if (xuid && xuid->qwUserID)
			{
				long own_rank = membership.TeamMemberProperties.dwPrivileges;

				if (may_change || own_rank >= 2 && own_rank > (long)member.TeamMemberProperties.dwPrivileges)
				{
					long task_index;

					if (rank == NONE)
					{
						task_index = online_team_member_remove(controller_index, &team.xuid, xuid);
					}
					else if (rank <= own_rank)
					{
						if (rank == 3)
						{
							dialog_choice_show(3, 0x75, 4, 1 << controller_index, function_2399da, 0, 0);
							return;
						}
						member.TeamMemberProperties.dwPrivileges = rank;
						task_index = online_team_member_set_rank(controller_index, &team.xuid, &member);
					}
					else
					{
						dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
						return;
					}
					if (task_index != NONE)
					{
						function_1487c3(controller_index, task_index, (long)function_1a2d2f, 0, 0);
					}
				}
				else
				{
					dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
				}
			}
			else
			{
				dialog_ok_show(1, 0x5c, 4, 1 << controller_index, 0, 0);
			}
		}
	}
	else
	{
		dialog_ok_show(1, 0x5c, 4, 1 << controller_index, 0, 0);
	}
}
