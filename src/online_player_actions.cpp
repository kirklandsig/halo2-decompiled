// @flags /O1 /Oi /arch:SSE /Gr
/* What the online menus do with the player or friend the user has selected: friend requests, game
   invitations, joining a friend's game, messages, feedback and the clan actions, with their dialogs. */
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "window_channels.h"
#include "player_slot_online_status.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include <string.h>
#include "player_slot_online_status.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include <string.h>

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);
void window_manager_get_target_player(s_window_manager_target_player *settings);
void online_task_screen_open(long controller_index, long task_index, long callback, long value, long context);
class c_online_task_screen;
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen);
void __stdcall online_task_screen_end_clan_edit(c_online_task_screen *screen);

void online_friend_from_user(XONLINE_FRIEND *friend_, const XONLINE_USER *user);
void online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_);
void online_friends_answer_request(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
void online_friends_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_);

bool network_session_manager_session_unready(void);
bool network_session_manager_session_a_established(void);
dword network_session_manager_current_state(void);
short network_session_interface_get_value_5dd0(void);
bool session_network_is_xbox_live(void);
long session_party_free_slots(void);
long session_lobby_get_privacy(void);

typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long item);
void dialog_multiple_choice_show(long a, long b, word user_flags, multiple_choice_callback callback, long title, long count, long *string_ids);
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode);

c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type1(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type2(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type3(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type4(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_clan(s_screen_parameters *parameters);

/* the player the online screens act on, as window_manager_get_target_player copies it out:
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
	/* set when the online service should be told of a join even if the friend plays another title */
	bool join_pending;
	byte unknown75[0x78 - 5 - sizeof(XONLINE_USER)];
};
#pragma pack(pop)

/* the selection as a friend; for a user only the id and the gamertag are filled in */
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

/* Opens the screen on which the user writes a message to the selected player: type 1 friend request, 2 clan
   invitation, 3 game invitation, 4 plain message. */
// @retail 0x238e42
void online_message_open_composer(long controller_index, long type)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, 0);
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

// Opens the player feedback dialog for the specified controller.
// @retail 0x238ee3
void live_feedback_open_for_player(long controller_index)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)live_feedback_dialog_load_player);
	parameters.load(&parameters);
}

// Opens the feedback dialog of the message screen about the sender of the message.
// @retail 0x238f11
void live_feedback_open_for_message(long controller_index)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)live_feedback_dialog_load_clan);
	parameters.load(&parameters);
}

struct s_online_game_invite;
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
void online_game_invite_answer(DWORD controller_index, const s_online_game_invite *invite, long answer);

/* the parts of a received message (s_entry) that describe a game invitation */
struct s_game_invite_message_view
{
	byte unknown00[0x24];
	dword title_id;
	byte unknown28[8];
	FILETIME time;
};

/* Declines the game invitation of a message from the selected player. Without a message or a session id, the
   invitation that the friend's own record holds is declined. */
// @retail 0x23902b
void __stdcall online_message_decline_game_invite(void *message, long controller_index, unsigned __int64 session_id)
{
	s_game_invite_message_view *invite = (s_game_invite_message_view *)message;
	s_online_selection selection;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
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

/* Invites the selected player to the current game session. */
// @retail 0x2390f8
void online_player_send_game_invite(long controller_index)
{
	s_online_selection selection;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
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

/* Accepts the selected player's friend request. */
// @retail 0x23914b
void online_friend_request_accept(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 1);
}

/* Declines the selected player's friend request. */
// @retail 0x239197
void online_friend_request_decline(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 0);
}

/* Declines the selected player's friend request and blocks further ones. */
// @retail 0x2391e2
void online_friend_request_block(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, 2);
}

/* Takes back the user's friend request to the selected player by removing the player from the friends. */
// @retail 0x23922e
void online_friend_request_cancel(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_remove(controller_index, &friend_);
}

// Shows a notice when the friend to join is playing a different title.
// @retail 0x2397b9
void online_friend_show_other_title(long controller_index)
{
	dialog_ok_show(3, 0x7f, 4, 1 << controller_index, 0, 0);
}

// Shows the notice that the current session state prevents joining a friend.
// @retail 0x23982a
void online_friend_show_join_unavailable(long controller_index)
{
	dialog_ok_show(1, 0xbf, 4, 1 << controller_index, 0, 0);
}

// Continues joining the friend if the player chooses to leave the current squad.
// @retail 0x239877
bool __stdcall dialog_callback_leave_squad(long controller_index, long item)
{
	s_online_selection selection;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	switch ((short)item)
	{
	case 1:
		online_friend_join_game(&selection.friend_, controller_index, 1);
		break;
	}
	return true;
}

/* Asks whether to leave the current squad to join the friend. */
// @retail 0x239843
void online_friend_prompt_leave_squad(long controller_index)
{
	long string_ids[2];

	string_ids[0] = 0x1200068b;
	string_ids[1] = 0x1300068c;
	dialog_multiple_choice_show(3, 4, 1 << controller_index, dialog_callback_leave_squad, 0x1000068a, 2, string_ids);
}

// Joins the friend in the way the squad leader chose: with the squad, or alone after naming a new leader.
// @retail 0x2398dc
bool __stdcall dialog_callback_leader_join_choice(long controller_index, long item)
{
	s_online_selection selection;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	switch ((short)item)
	{
	case 1:
		online_friend_join_game(&selection.friend_, controller_index, 2);
		break;
	case 2:
		online_friend_join_game(&selection.friend_, controller_index, 3);
		break;
	}
	return true;
}

// Asks the squad leader how to join a friend when other machines are in the party.
// @retail 0x2398a0
void online_friend_prompt_squad_leader(long controller_index)
{
	long string_ids[3];

	string_ids[0] = 0x1200068e;
	string_ids[1] = 0x1300068f;
	string_ids[2] = 0x10000690;
	dialog_multiple_choice_show(3, 4, 1 << controller_index, dialog_callback_leader_join_choice, 0x1000068d, 3, string_ids);
}

dword online_friend_get_flags(const XONLINE_FRIEND *friend_);
bool online_friend_is_in_this_title(const XONLINE_FRIEND *friend_);
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);
bool network_session_manager_is_leader(void);
long session_party_machine_count(void);
void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
bool network_session_interface_has_user(const XUID *xuid);
void session_lobby_join_target(const void *target, long controller, bool flag);
bool session_party_request_game_end(void);
void session_lobby_leave_both(bool close);
void window_manager_online_menu_close();
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load);
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters);

/* the screen on which a squad leader names a new leader; with the flag set it then joins the friend's game */
struct s_join_screen_view
{
	byte unknown000[0x898];
	bool should_join_friend;
};

extern long g_postgame_player_count;
extern long g_postgame_team_count;

/* what joining a friend shows in place of the join */
enum e_join_prompt
{
	_join_prompt_none,
	_join_prompt_unavailable,	/* joining is not possible in the states 6 to 8 */
	_join_prompt_squad_choice,	/* the user is in another's squad and is asked whether to leave it */
	_join_prompt_session_choice	/* the user leads a squad and is asked what happens to it */
};

/* Joins the friend's game. mode tells what happens to a squad of several machines: 0 asks the user, 1 leaves
   another's squad, 2 takes the user's own squad along, 3 has the user name a new leader first, 4 leaves after
   that. During a game (state 3) the game is ended or left first, and g_window_manager.pending_join_type keeps
   the join for later. */
// @retail 0x2395dc
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode)
{
	dword flags = online_friend_get_flags(friend_);
	bool in_session = network_session_manager_is_leader();
	long players = session_party_machine_count();
	long state = network_session_manager_current_state();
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
				g_session_lobby_state.leave_was_chosen = true;
				if (in_this_title)
				{
					network_session_manager_leave_session_a(true);
					network_session_manager_leave_session_b(true);
				}
			}
			else if (mode == 3)
			{
				((s_join_screen_view *)window_manager_open_channel_3_screen((word)(1 << controller_index), (long)squad_leader_screen_load))->should_join_friend = true;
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
		online_friend_show_join_unavailable(controller_index);
		return;
	}
	if (prompt == _join_prompt_squad_choice)
	{
		online_friend_prompt_leave_squad(controller_index);
		return;
	}
	if (prompt == _join_prompt_session_choice)
	{
		online_friend_prompt_squad_leader(controller_index);
		return;
	}

	bool join_pending = ((s_online_selection *)&g_window_manager.settings)->join_pending;

	if (flags & 0xc0)
	{
		online_friends_answer_game_invite(controller_index, friend_, 0);
	}
	if (!in_this_title)
	{
		if (join_pending)
		{
			((s_online_selection *)&g_window_manager.settings)->join_pending = false;
			XOnlineFriendsJoinGame(controller_index, friend_);
		}
		online_friend_show_other_title(controller_index);
		return;
	}

	FILETIME none;
	bool invited;

	memset(&none, 0, sizeof(none));
	invited = memcmp(&friend_->gameinviteTime, &none, sizeof(none)) != 0;
	window_manager_online_menu_close();
	if (state == 3)
	{
		g_window_manager.pending_join_type = join_type;
		if (in_session && join_type == 3)
		{
			session_party_request_game_end();
		}
		else
		{
			g_session_lobby_state.leave_was_chosen = true;
			session_lobby_leave_both(true);
		}
	}
	else
	{
		if (!network_session_interface_has_user(&friend_->xuid))
		{
			g_postgame_player_count = 0;
			g_postgame_team_count = 0;
		}
		session_lobby_join_target(friend_, controller_index, invited);
	}
}

/* Joins the selected friend's game with a given mode of online_friend_join_game, even of another title. */
// @retail 0x238eb5
void __stdcall online_friend_join_with_mode(long controller_index, long mode)
{
	s_online_selection selection;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	if (selection.type == 2)
	{
		((s_online_selection *)&g_window_manager.settings)->join_pending = true;
		online_friend_join_game(&selection.friend_, controller_index, mode);
	}
}

// Starts joining the selected friend with the default squad options.
// @retail 0x238ea7
void __stdcall online_friend_join_selected(long controller_index)
{
	online_friend_join_with_mode(controller_index, 0);
}

struct s_name_request;
void __stdcall window_manager_set_target_player(s_name_request *request, long mode);
struct s_online_game_invite;
void online_game_invite_answer(DWORD controller_index, const s_online_game_invite *invite, long answer);

/* Joins the game that a message from the selected player invites to. The invitation is accepted, and the
   selection becomes a friend record with the session of the message, which the join then uses. */
// @retail 0x238f3f
void __stdcall online_message_join_invited_game(long controller_index, void *message, unsigned __int64 session_id)
{
	s_online_selection selection;
	s_game_invite_message_view *invite;

	((s_online_selection *)&g_window_manager.settings)->join_pending = false;
	window_manager_get_target_player((s_window_manager_target_player *)&selection);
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
		window_manager_set_target_player((s_name_request *)&selection, 1);
		break;
	}
	}
	invite = (s_game_invite_message_view *)message;
	if (invite && session_id)
	{
		*(unsigned __int64 *)&selection.friend_.sessionID = session_id;
		selection.friend_.dwTitleID = invite->title_id;
		selection.friend_.gameinviteTime = invite->time;
		window_manager_set_target_player((s_name_request *)&selection, 1);
	}
	online_friend_join_game(&selection.friend_, controller_index, 0);
}

/* the clan whose invitation is answered, as g_window_manager.clan_invite_sender holds it */
#pragma pack(push, 4)
struct s_clan_task_target
{
	unsigned __int64 xuid;
	long unknown8;
};
#pragma pack(pop)

long online_team_answer_recruit(XUID const *team, long controller_index, long answer);

// Accepts the selected clan invitation and opens the task screen if the request starts.
// @retail 0x239300
void __stdcall clan_invite_accept(long controller_index)
{
	if ((*(s_clan_task_target *)g_window_manager.clan_invite_sender).xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&(*(s_clan_task_target *)g_window_manager.clan_invite_sender), controller_index, 1);

		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_change, 0, 0);
		}
	}
}

// Declines the selected clan invitation and opens the task screen if the request starts.
// @retail 0x23933a
void __stdcall clan_invite_decline(long controller_index)
{
	if ((*(s_clan_task_target *)g_window_manager.clan_invite_sender).xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&(*(s_clan_task_target *)g_window_manager.clan_invite_sender), controller_index, 0);

		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
		}
	}
}

// Declines the selected clan invitation and blocks further ones from that clan.
// @retail 0x239374
void __stdcall clan_invite_block(long controller_index)
{
	if ((*(s_clan_task_target *)g_window_manager.clan_invite_sender).xuid)
	{
		long task_index = online_team_answer_recruit((XUID const *)&(*(s_clan_task_target *)g_window_manager.clan_invite_sender), controller_index, 2);

		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
		}
	}
}

/* Tells whether the user can invite others to the squad now. If not, a dialog gives the reason: no fitting
   online session, matchmaking or a match in progress (states 6 to 8), no free place, or a closed lobby. */
// @retail 0x239abe
bool online_squad_can_form(long controller_index)
{
	bool result = false;

	if (network_session_manager_session_unready() &&
		session_network_is_xbox_live() &&
		!network_session_manager_session_a_established() &&
		network_session_interface_get_value_5dd0() == NONE)
	{
		if (network_session_manager_current_state() == 6 || network_session_manager_current_state() == 7 || network_session_manager_current_state() == 8)
		{
			dialog_ok_show(3, 0x86, 4, 1 << controller_index, 0, 0);
		}
		else if (!session_party_free_slots())
		{
			dialog_ok_show(3, 0x85, 4, 1 << controller_index, 0, 0);
		}
		else if (session_lobby_get_privacy() == 2)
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

/* the user's clan, as friend_request_get and player_slot_get_identity copy it out; type is the number of
   members in it */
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
bool clan_user_is_only_leader(long index, XUID const *xuid);
bool player_slot_get_identity(long index, s_player_identity *identity);
void player_slot_get_online_user(long player, dword *out);
void online_task_screen_finish(c_online_task_screen *screen);
dword online_result_get_error_string(dword key);
void player_slot_refresh_clan(long index);
const char *window_manager_get_target_gamertag(s_window_manager_text *text);
void window_manager_get_target_clan(s_window_manager_754 *a, s_window_manager_df6 *b);
void friends_lists_get_user(XUID const *xuid, bool *on_friends_list, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *friend_record);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
void online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender);
long online_team_delete(XUID const *team, long controller_index);
long online_team_member_remove(long controller_index, XUID const *team, XUID const *member);
long online_team_member_set_rank(long controller_index, XUID const *team, XONLINE_TEAM_MEMBER const *member);

/* the user id of the selection, or null if nothing is selected */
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

/* the online task screen as its callbacks read it */
struct s_online_task_screen_view
{
	byte unknown000[0x61c];
	long task_index;
	HRESULT result;
};

/* Deletes the plain messages (flag 0x10000) that the user has received from the selected player. */
// @retail 0x239a3d
void online_messages_delete_from_selection(long controller_index)
{
	s_entry entries[0x7d];
	s_online_selection selection;
	long count = 0x7d;
	XUID const *sender;
	s_entry *entry;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	sender = online_selection_get_xuid(&selection);
	online_messages_enumerate(controller_index, entries, &count);
	for (entry = entries; count != 0; count--, entry++)
	{
		XUID const *entry_sender = NULL;

		if (entry)
			entry_sender = (XUID const *)entry;

		if ((entry->flags & 0x10000) && xuid_equal(entry_sender, sender, true))
		{
			online_message_delete(controller_index, entry->message_id, false);
		}
	}
}

/* Removes the selected friend and deletes the friend's messages, once the user has confirmed it. */
// @retail 0x2397cf
bool __stdcall dialog_callback_remove_friend(long controller_index)
{
	s_online_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_selection_get_friend(&selection, &friend_);
	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	online_friends_remove(controller_index, &friend_);
	online_messages_delete_from_selection(controller_index);
	return true;
}

// Asks the user to confirm removal of the selected friend.
// @retail 0x239277
void online_friend_prompt_removal(long controller_index)
{
	dialog_choice_show(3, 0x74, 4, 1 << controller_index, dialog_callback_remove_friend, 0, 0);
}

/* The online task screen calls this while the user leaves a clan. When that has worked, the waiting clan
   invitation is accepted; otherwise a dialog shows the error. */
// @retail 0x239968
void __stdcall clan_on_leave_complete(c_online_task_screen *screen)
{
	s_online_task_screen_view *view = (s_online_task_screen_view *)screen;
	c_ui_screen *widget = (c_ui_screen *)screen;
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
		clan_invite_accept(widget->get_controller_index());
	}
	player_slot_refresh_clan(widget->get_controller_index());
}

/* Leaves the user's clan to accept an invitation to another: removes the user from it, or deletes the clan if
   the user is its last member. */
// @retail 0x23955e
void clan_leave_for_invitation(long controller_index)
{
	XONLINE_USER user;
	s_friend_request identity;

	player_slot_get_online_user(controller_index, (dword *)&user);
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
			online_task_screen_open(controller_index, task_index, (long)clan_on_leave_complete, 0, 0);
		}
	}
}

// Rechecks clan leadership after confirmation and starts leaving if another leader is not needed.
// @retail 0x23990c
bool __stdcall dialog_callback_switch_confirmed(long controller_index)
{
	s_friend_request request;

	if (friend_request_get(&request))
	{
		bool allowed = clan_user_is_only_leader(controller_index, &request.xuid);

		if (request.type != 1 && allowed)
		{
			dialog_ok_show(1, 0x96, 4, 1 << controller_index, 0, 0);
			return true;
		}
	}
	clan_leave_for_invitation(controller_index);
	return true;
}

// Checks whether the user can leave the current clan and asks first, or accepts directly without a clan.
// @retail 0x239292
void clan_invite_begin_acceptance(long controller_index)
{
	s_friend_request request;

	if (friend_request_get(&request))
	{
		bool allowed = clan_user_is_only_leader(controller_index, &request.xuid);

		if (request.type != 1 && allowed)
		{
			dialog_ok_show(1, 0x96, 4, 1 << controller_index, 0, 0);
		}
		else
		{
			dialog_choice_show(1, 0x7a, 4, 1 << controller_index, dialog_callback_switch_confirmed, 0, 0);
		}
	}
	else
	{
		clan_invite_accept(controller_index);
	}
}

/* Gives the selected member the leader's rank (3) in the user's clan, once the user has confirmed it. */
// @retail 0x2399da
bool __stdcall dialog_callback_transfer_clan_leadership(long controller_index)
{
	/* the selected clan is copied out but not used; the clan comes from the user's own slot */
	s_window_manager_754 selected_team;
	s_friend_request team;
	XONLINE_TEAM_MEMBER member;
	long task_index;

	window_manager_get_target_clan(&selected_team, (s_window_manager_df6 *)&member);
	player_slot_get_identity(controller_index, (s_player_identity *)&team);
	member.TeamMemberProperties.dwPrivileges = 3;
	task_index = online_team_member_set_rank(controller_index, &team.xuid, &member);
	if (task_index != NONE)
	{
		online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
	}
	return true;
}

/* Sets the selected player's rank in the user's clan, 0 to 3, or removes the player if rank is NONE. The user
   needs rank 2 or more and a higher rank than the member's, and cannot give a rank above the own one. A
   player whose invitation to the clan is still open (friend flag 0x800) can be changed at any rank. Rank 3,
   the leader's, is only given after a question. */
// @retail 0x2393ae
void __stdcall clan_member_change_rank(long controller_index, long rank)
{
	s_friend_request team;
	s_window_manager_754 selected_team;
	s_online_selection selection;
	XONLINE_TEAM_MEMBER member;
	XONLINE_TEAM_MEMBER membership;
	XUID const *xuid;
	const char *name;
	bool on_friends_list;
	bool is_player;
	dword flags;
	DWORD title_id;
	bool in_session;
	bool have_member;
	bool may_change;

	if (friend_request_get(&team))
	{
		window_manager_get_target_player((s_window_manager_target_player *)&selection);
		xuid = online_selection_get_xuid(&selection);
		name = window_manager_get_target_gamertag((s_window_manager_text *)&selection);
		window_manager_get_target_clan(&selected_team, (s_window_manager_df6 *)&member);
		have_member = member.xuidTeamMember.qwUserID != 0;
		friends_lists_get_user(xuid, &on_friends_list, &is_player, &flags, &title_id, &in_session, NULL);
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
		player_slot_get_online_status(controller_index, (s_player_slot_blockb82 *)&membership);
		if (xuid && xuid->qwUserID)
		{
			long own_rank = membership.TeamMemberProperties.dwPrivileges;

			if (!may_change)
			{
				if (own_rank < 2)
				{
					dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
					return;
				}
				if (own_rank <= (long)member.TeamMemberProperties.dwPrivileges)
				{
					dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
					return;
				}
			}
			if (rank == NONE)
			{
				long task_index = online_team_member_remove(controller_index, &team.xuid, xuid);

				if (task_index != NONE)
				{
					online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
				}
			}
			else if (rank <= own_rank)
			{
				if (rank == 3)
				{
					dialog_choice_show(3, 0x75, 4, 1 << controller_index, dialog_callback_transfer_clan_leadership, 0, 0);
					return;
				}
				member.TeamMemberProperties.dwPrivileges = rank;
				long task_index = online_team_member_set_rank(controller_index, &team.xuid, &member);

				if (task_index != NONE)
				{
					online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
				}
			}
			else
			{
				dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
				return;
			}
		}
		else
		{
			dialog_ok_show(1, 0x5c, 4, 1 << controller_index, 0, 0);
		}
	}
	else
	{
		dialog_ok_show(1, 0x5c, 4, 1 << controller_index, 0, 0);
	}
}
