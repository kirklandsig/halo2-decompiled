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
#include "online_task_screen.h"
#include <string.h>

#include "online_player_actions.h"
#include "screen_parameters.h"
#include "window_manager.h"
#include "friends_and_clan_lists.h"
#include "online_friends.h"
#include "party_and_match_sessions.h"
#include "network_session_manager_state.h"
#include "session_local_users.h"
#include "session_lobby.h"
#include "settings_and_options_screens.h"
#include "menu_screens.h"
#include "record_pool.h"
#include "network_session_leader_query.h"
#include "session_lobby_hosting.h"
#include "window_manager_events.h"
#include "postgame_statistics.h"
#include "online_teams.h"
#include "player_slots.h"
#include "online_task_results.h"
#include "player_slot_state.h"
#include "online_messages.h"
#include "session_states.h"
#include "online_player_status_texts.h"
#include "xbox_live_message_send_screen.h"

/* The dialogs that open only here, beside those of e_dialog. */
enum
{
	_dialog_no_clan_or_member = 0x5c,      /* the user is in no clan, or nobody is selected */
	_dialog_not_a_clan_member = 0x6e,
	_dialog_joining_unavailable = 0xbf
};

/* The texts of the two questions about the squad. An answer is told by its place in the list, from 1 on. */
enum
{
	_text_leave_squad_title = 0x1000068a,
	_text_leave_squad_yes = 0x1200068b,
	_text_leave_squad_no = 0x1300068c,
	_text_leader_joins_title = 0x1000068d,
	_text_leader_joins_with_squad = 0x1200068e,
	_text_leader_joins_alone = 0x1300068f,
	_text_leader_stays = 0x10000690,

	_answer_leave_squad_yes = 1,
	_answer_leader_joins_with_squad = 1,
	_answer_leader_joins_alone = 2
};

typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long item);
void dialog_multiple_choice_show(long channel, long window_slot, word user_flags, multiple_choice_callback callback,
	long title, long count, long *string_ids);
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode);

/* Only the id and gamertag carry over when converting a user to a friend record. */
static __forceinline void online_selection_get_friend(s_target_player_selection *selection, XONLINE_FRIEND *friend_)
{
	switch (selection->type)
	{
	case _target_player_user:
		online_friend_from_user(friend_, &selection->user);
		break;
	default:
		*friend_ = selection->friend_record;
		break;
	}
}

/* Opens the screen on which the user writes a message to the selected player. */
// @retail 0x238e42
void online_message_open_composer(long controller_index, long type)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu,
		k_window_channel_shared_window, 0);
	switch (type)
	{
	case _message_send_friend_request:
		parameters.load = xbox_live_message_send_screen_load_friend_request;
		break;
	case _message_send_clan_invite:
		parameters.load = xbox_live_message_send_screen_load_clan_invite;
		break;
	case _message_send_game_invite:
		parameters.load = xbox_live_message_send_screen_load_game_invite;
		break;
	case _message_send_message:
		parameters.load = xbox_live_message_send_screen_load_message;
		break;
	}
	if (parameters.load)
	{
		parameters.load(&parameters);
	}
}

// @retail 0x238ee3
void live_feedback_open_for_player(long controller_index)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu,
		k_window_channel_shared_window, (long)live_feedback_dialog_load_player);
	parameters.load(&parameters);
}

// Opens the feedback dialog of the message screen about the sender of the message.
// @retail 0x238f11
void live_feedback_open_for_message(long controller_index)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu,
		k_window_channel_shared_window, (long)live_feedback_dialog_load_message);
	parameters.load(&parameters);
}

/* Declines the invitation using the message and session id. If either is missing, only an online
   friend with an invitation on record can receive a reply. */
// @retail 0x23902b
void __stdcall online_message_decline_game_invite(void *message, long controller_index, unsigned __int64 session_id)
{
	s_online_message_entry *invite = (s_online_message_entry *)message;
	s_target_player_selection selection;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	switch (selection.type)
	{
	case _target_player_user:
		if (invite && session_id)
		{
			XONLINE_FRIEND friend_;

			online_friend_from_user(&friend_, &selection.user);
			friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			friend_.dwTitleID = invite->title_id;
			friend_.gameinviteTime = *(FILETIME *)&invite->sent_time_low;
			*(unsigned __int64 *)&friend_.sessionID = session_id;
			selection.friend_record = friend_;
			selection.type = _target_player_friend;
			online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_record,
				_game_invite_answer_no);
		}
		break;
	default:
		if (invite && session_id)
		{
			selection.friend_record.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
			selection.friend_record.dwTitleID = invite->title_id;
			selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time_low;
			online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_record,
				_game_invite_answer_no);
		}
		else
		{
			online_friends_answer_game_invite(controller_index, &selection.friend_record, _game_invite_answer_no);
		}
		break;
	}
}

/* The invitation uses the current session even when the selected player is outside the friends list. */
// @retail 0x2390f8
void online_player_send_game_invite(long controller_index)
{
	s_target_player_selection selection;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	switch (selection.type)
	{
	case _target_player_user:
	{
		XONLINE_FRIEND friend_;

		online_friend_from_user(&friend_, &selection.user);
		friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_SENTINVITE;
		selection.friend_record = friend_;
		selection.type = _target_player_friend;
		break;
	}
	}
	online_friends_game_invite(controller_index, &selection.friend_record);
}

// @retail 0x23914b
void online_friend_request_accept(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, _friend_request_answer_yes);
}

// @retail 0x239197
void online_friend_request_decline(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, _friend_request_answer_no);
}

/* Declines the selected player's friend request and blocks further ones. */
// @retail 0x2391e2
void online_friend_request_block(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_answer_request(controller_index, &friend_, _friend_request_answer_block);
}

/* Takes back the user's friend request to the selected player by removing the player from the friends. */
// @retail 0x23922e
void online_friend_request_cancel(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_selection_get_friend(&selection, &friend_);
	online_friends_remove(controller_index, &friend_);
}

// Shows a notice when the friend to join is playing a different title.
// @retail 0x2397b9
void online_friend_show_other_title(long controller_index)
{
	dialog_ok_show(_window_channel_submenu, _dialog_friend_plays_other_title, k_window_channel_shared_window,
		1 << controller_index, 0, 0);
}

// Shows the notice that the current session state prevents joining a friend.
// @retail 0x23982a
void online_friend_show_join_unavailable(long controller_index)
{
	dialog_ok_show(_window_channel_dialog, _dialog_joining_unavailable, k_window_channel_shared_window,
		1 << controller_index, 0, 0);
}

// Continues joining the friend if the player chooses to leave the current squad.
// @retail 0x239877
bool __stdcall dialog_callback_leave_squad(long controller_index, long item)
{
	s_target_player_selection selection;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	switch ((short)item)
	{
	case _answer_leave_squad_yes:
		online_friend_join_game(&selection.friend_record, controller_index, _friend_join_leave_squad);
		break;
	}
	return true;
}

/* Asks whether to leave the current squad to join the friend. */
// @retail 0x239843
void online_friend_prompt_leave_squad(long controller_index)
{
	long string_ids[2];

	string_ids[0] = _text_leave_squad_yes;
	string_ids[1] = _text_leave_squad_no;
	dialog_multiple_choice_show(_window_channel_submenu, k_window_channel_shared_window, 1 << controller_index,
		dialog_callback_leave_squad, _text_leave_squad_title, 2, string_ids);
}

// Joins the friend in the way the squad leader chose: with the squad, or alone after naming a new leader.
// @retail 0x2398dc
bool __stdcall dialog_callback_leader_join_choice(long controller_index, long item)
{
	s_target_player_selection selection;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	switch ((short)item)
	{
	case _answer_leader_joins_with_squad:
		online_friend_join_game(&selection.friend_record, controller_index, _friend_join_bring_squad);
		break;
	case _answer_leader_joins_alone:
		online_friend_join_game(&selection.friend_record, controller_index, _friend_join_choose_leader);
		break;
	}
	return true;
}

// Asks the squad leader how to join a friend when other machines are in the party.
// @retail 0x2398a0
void online_friend_prompt_squad_leader(long controller_index)
{
	long string_ids[3];

	string_ids[0] = _text_leader_joins_with_squad;
	string_ids[1] = _text_leader_joins_alone;
	string_ids[2] = _text_leader_stays;
	dialog_multiple_choice_show(_window_channel_submenu, k_window_channel_shared_window, 1 << controller_index,
		dialog_callback_leader_join_choice, _text_leader_joins_title, 3, string_ids);
}

/* The squad leader chooses a successor here. If should_join_friend is set, the join resumes afterward. */
struct s_join_screen_view
{
	byte unknown000[0x898];
	bool should_join_friend;
};

/* A prompt interrupts the join until the user chooses what to do with the squad or dismisses a notice. */
enum e_join_prompt
{
	_join_prompt_none,
	_join_prompt_unavailable,	/* joining is not possible during matchmaking and a match */
	_join_prompt_squad_choice,	/* the user is in another's squad and is asked whether to leave it */
	_join_prompt_session_choice	/* the user leads a squad and is asked what happens to it */
};

/* The mode matters only for squads on several machines. While a game runs, pending_join_type keeps the join until
   the game has ended: at the leader's request, to bring the squad, or because this machine leaves it. */
// @retail 0x2395dc
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode)
{
	dword flags = online_friend_get_flags(friend_);
	bool is_leader = network_session_manager_is_leader();
	long machine_count = session_party_machine_count();
	long state = network_session_manager_current_state();
	bool in_this_title = online_friend_is_in_this_title(friend_);
	long join_type = _pending_join_alone;
	e_join_prompt prompt = _join_prompt_none;

	if (!(flags & (1 << _friend_flag_online_bit)))
	{
		dialog_ok_show(_window_channel_dialog, _dialog_join_host_not_found, k_window_channel_shared_window,
			1 << controller_index, 0, 0);
		return;
	}
	/* What becomes of the squad: the mode says so, or else the user is asked. */
	switch (state)
	{
	case _session_manager_state_none:
	case _session_manager_state_pre_game:
	case _session_manager_state_start_game:
	case _session_manager_state_in_game:
	case _session_manager_state_post_game:
	case _session_manager_state_post_match:
		if (!is_leader && mode != _friend_join_after_new_leader)
		{
			if (machine_count > 1)
			{
				if (mode == _friend_join_leave_squad)
				{
					join_type = _pending_join_leave_squad;
					goto leave;
				}
				prompt = _join_prompt_squad_choice;
			}
		}
		else if (machine_count > 1)
		{
			if (mode == _friend_join_bring_squad)
			{
				join_type = _pending_join_bring_squad;
			}
			else if (mode == _friend_join_after_new_leader)
			{
			leave:
				g_session_lobby_state.leave_was_chosen = true;
				if (in_this_title)
				{
					network_session_manager_leave_party(true);
					network_session_manager_leave_match(true);
				}
			}
			else if (mode == _friend_join_choose_leader)
			{
				((s_join_screen_view *)window_manager_open_submenu_screen((word)(1 << controller_index),
					(long)squad_leader_screen_load))->should_join_friend = true;
				return;
			}
			else
			{
				prompt = _join_prompt_session_choice;
			}
		}
		break;
	case _session_manager_state_matchmaking:
	case _session_manager_state_start_match:
	case _session_manager_state_in_match:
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

	bool join_pending = ((s_target_player_selection *)&g_window_manager.target_player)->join_pending;

	/* The join goes on. It also answers an invitation of the friend. */
	if (flags & ((1 << _friend_flag_received_game_invite_in_this_title_bit) | (1 << _friend_flag_received_game_invite_bit)))
	{
		online_friends_answer_game_invite(controller_index, friend_, _game_invite_answer_yes);
	}
	/* A friend in another title can only be joined there. */
	if (!in_this_title)
	{
		if (join_pending)
		{
			((s_target_player_selection *)&g_window_manager.target_player)->join_pending = false;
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

	/* A game that runs has to end first. */
	if (state == _session_manager_state_in_game)
	{
		g_window_manager.pending_join_type = join_type;
		if (is_leader && join_type == _pending_join_bring_squad)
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

/* Marks a direct join so the online service gets a join request even if the friend is playing another
   title. In that case the game shows a notice and skips the lobby join. */
// @retail 0x238eb5
void __stdcall online_friend_join_with_mode(long controller_index, long mode)
{
	s_target_player_selection selection;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	if (selection.type == _target_player_friend)
	{
		((s_target_player_selection *)&g_window_manager.target_player)->join_pending = true;
		online_friend_join_game(&selection.friend_record, controller_index, mode);
	}
}

// Starts joining the selected friend with the default squad options.
// @retail 0x238ea7
void __stdcall online_friend_join_selected(long controller_index)
{
	online_friend_join_with_mode(controller_index, _friend_join_ask);
}

/* A user selection needs both a message and a session id to accept the invitation and become a friend
   record. An existing friend record supplies the join target if either is missing. */
// @retail 0x238f3f
void __stdcall online_message_join_invited_game(long controller_index, void *message, unsigned __int64 session_id)
{
	s_target_player_selection selection;
	s_online_message_entry *invite;

	((s_target_player_selection *)&g_window_manager.target_player)->join_pending = false;
	window_manager_get_target_player((s_target_player_selection *)&selection);
	switch (selection.type)
	{
	case _target_player_user:
	{
		invite = (s_online_message_entry *)message;
		XONLINE_FRIEND friend_;

		if (!invite || !session_id)
		{
			return;
		}
		online_friend_from_user(&friend_, &selection.user);
		friend_.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
		selection.friend_record = friend_;
		*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
		selection.friend_record.dwTitleID = invite->title_id;
		selection.type = _target_player_friend;
		selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time_low;
		message = NULL;
		online_game_invite_answer(controller_index, (s_online_game_invite *)&selection.friend_record,
			_game_invite_answer_yes);
		selection.friend_record.dwFriendState = XONLINE_FRIENDSTATE_FLAG_ONLINE;
		window_manager_set_target_player((s_target_player_selection *)&selection, _target_player_clan_forget);
		break;
	}
	}
	invite = (s_online_message_entry *)message;
	if (invite && session_id)
	{
		*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
		selection.friend_record.dwTitleID = invite->title_id;
		selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time_low;
		window_manager_set_target_player((s_target_player_selection *)&selection, _target_player_clan_forget);
	}
	online_friend_join_game(&selection.friend_record, controller_index, _friend_join_ask);
}

// Accepts the selected clan invitation and opens the task screen if the request starts.
// @retail 0x239300
void __stdcall clan_invite_accept(long controller_index)
{
	if (g_window_manager.inviting_clan.qwUserID)
	{
		long task_index = online_team_answer_recruit(&g_window_manager.inviting_clan, controller_index,
			_clan_invite_answer_yes);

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
	if (g_window_manager.inviting_clan.qwUserID)
	{
		long task_index = online_team_answer_recruit(&g_window_manager.inviting_clan, controller_index,
			_clan_invite_answer_no);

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
	if (g_window_manager.inviting_clan.qwUserID)
	{
		long task_index = online_team_answer_recruit(&g_window_manager.inviting_clan, controller_index,
			_clan_invite_answer_never);

		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
		}
	}
}

/* Tells whether the user can invite others to the squad now. If not, a dialog gives the reason: no fitting
   online session, matchmaking or a match in progress, no free place, or a closed lobby. */
// @retail 0x239abe
bool online_squad_can_form(long controller_index)
{
	bool result = false;

	if (network_session_manager_has_active_party() &&
		session_network_is_xbox_live() &&
		!network_session_manager_party_is_offline() &&
		network_session_interface_get_campaign_difficulty() == NONE)
	{
		if (network_session_manager_current_state() == _session_manager_state_matchmaking ||
			network_session_manager_current_state() == _session_manager_state_start_match ||
			network_session_manager_current_state() == _session_manager_state_in_match)
		{
			dialog_ok_show(_window_channel_submenu, _dialog_squad_is_in_match, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
		else if (!session_party_free_slots())
		{
			dialog_ok_show(_window_channel_submenu, _dialog_squad_is_full, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
		else if (session_lobby_get_privacy() == _lobby_privacy_closed)
		{
			dialog_ok_show(_window_channel_submenu, _dialog_squad_is_closed, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
		else
		{
			result = true;
		}
	}
	else
	{
		dialog_ok_show(_window_channel_submenu, _dialog_no_online_squad, k_window_channel_shared_window,
			1 << controller_index, 0, 0);
	}
	return result;
}

long online_team_member_set_rank(long controller_index, XUID const *team, XONLINE_TEAM_MEMBER const *member);

/* the user id of the selection, or null if nothing is selected */
static inline XUID const *online_selection_get_xuid(s_target_player_selection const *selection)
{
	XUID const *result = NULL;

	switch (selection->type)
	{
	case _target_player_user:
		result = &selection->user.xuid;
		break;
	case _target_player_friend:
		result = &selection->friend_record.xuid;
		break;
	}
	return result;
}

/* Deletes the plain messages that the user has received from the selected player. */
// @retail 0x239a3d
void online_messages_delete_from_selection(long controller_index)
{
	s_online_message_entry entries[k_maximum_messages];
	s_target_player_selection selection;
	long count = k_maximum_messages;
	XUID const *sender;
	s_online_message_entry *entry;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	sender = online_selection_get_xuid(&selection);
	online_messages_enumerate(controller_index, entries, &count);
	for (entry = entries; count != 0; count--, entry++)
	{
		XUID const *entry_sender = NULL;

		if (entry)
			entry_sender = (XUID const *)entry;

		if ((entry->flags & _online_message_plain_flag) && xuid_equal(entry_sender, sender, true))
		{
			online_message_delete(controller_index, entry->message_id, false);
		}
	}
}

/* After confirmation, removing the friend also deletes plain messages from that player. */
// @retail 0x2397cf
bool __stdcall dialog_callback_remove_friend(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_;

	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_selection_get_friend(&selection, &friend_);
	window_manager_get_target_player((s_target_player_selection *)&selection);
	online_friends_remove(controller_index, &friend_);
	online_messages_delete_from_selection(controller_index);
	return true;
}

// Asks the user to confirm removal of the selected friend.
// @retail 0x239277
void online_friend_prompt_removal(long controller_index)
{
	dialog_choice_show(_window_channel_submenu, _dialog_remove_friend, k_window_channel_shared_window,
		1 << controller_index, dialog_callback_remove_friend, 0, 0);
}

/* The task screen waits for the user to leave the clan before accepting the invitation. A failed task
   shows an error. If there is no task, the invitation is accepted immediately. */
// @retail 0x239968
void __stdcall clan_on_leave_complete(c_online_task_screen *screen)
{
	bool failed = false;

	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case _online_task_finished:
			break;
		case _online_task_failed:
		case _online_task_not_started:
		case _online_task_gone:
			failed = true;
			break;
		default:
			return;
		}
	}
	online_task_screen_finish(screen);
	if (failed)
	{
		dialog_ok_show(_window_channel_dialog, online_result_get_error_dialog(screen->result),
			k_window_channel_shared_window, screen->user_flags, 0, 0);
	}
	else
	{
		clan_invite_accept(screen->get_controller_index());
	}
	player_slot_refresh_clan(screen->get_controller_index());
}

/* Leaves the user's clan to accept an invitation to another: removes the user from it, or deletes the clan if
   the user is its last member. */
// @retail 0x23955e
void clan_leave_for_invitation(long controller_index)
{
	XONLINE_USER user;
	s_local_clan_info identity;

	player_slot_get_online_user(controller_index, (dword *)&user);
	if (user.xuid.qwUserID && user.szGamertag[0] &&
		player_slot_get_clan(controller_index, (s_local_clan_info *)&identity) && identity.xuid.qwUserID)
	{
		long task_index;

		if (identity.member_count > 1)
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
	s_local_clan_info request;

	if (local_clan_get(&request))
	{
		bool is_only_leader = clan_user_is_only_leader(controller_index, &request.xuid);

		if (request.member_count != 1 && is_only_leader)
		{
			dialog_ok_show(_window_channel_dialog, _dialog_last_clan_leader, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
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
	s_local_clan_info request;

	if (local_clan_get(&request))
	{
		bool is_only_leader = clan_user_is_only_leader(controller_index, &request.xuid);

		if (request.member_count != 1 && is_only_leader)
		{
			dialog_ok_show(_window_channel_dialog, _dialog_last_clan_leader, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
		else
		{
			dialog_choice_show(_window_channel_dialog, _dialog_leave_clan, k_window_channel_shared_window,
				1 << controller_index, dialog_callback_switch_confirmed, 0, 0);
		}
	}
	else
	{
		clan_invite_accept(controller_index);
	}
}

/* Gives the selected member the leader's rank in the user's clan, once the user has confirmed it. */
// @retail 0x2399da
bool __stdcall dialog_callback_transfer_clan_leadership(long controller_index)
{
	/* The member comes from the selection, but the clan id comes from the user's own slot. */
	s_target_clan_words selected_team;
	s_local_clan_info team;
	XONLINE_TEAM_MEMBER member;
	long task_index;

	window_manager_get_target_clan(&selected_team, (s_target_clan_member_words *)&member);
	player_slot_get_clan(controller_index, (s_local_clan_info *)&team);
	member.TeamMemberProperties.dwPrivileges = _clan_rank_leader;
	task_index = online_team_member_set_rank(controller_index, &team.xuid, &member);
	if (task_index != NONE)
	{
		online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
	}
	return true;
}

/* Gives the selected player another e_clan_rank, or removes the player with NONE. The user must outrank the
   player and have a rank that may do so, unless the player has yet to answer a clan invitation. The new rank
   cannot exceed the user's own, and handing over the leadership needs a confirmation. */
// @retail 0x2393ae
void __stdcall clan_member_change_rank(long controller_index, long rank)
{
	s_local_clan_info team;
	s_target_clan_words selected_team;
	s_target_player_selection selection;
	XONLINE_TEAM_MEMBER member;
	XONLINE_TEAM_MEMBER membership;
	XUID const *xuid;
	const char *name;
	bool on_friends_list;
	bool on_clan_members_list;
	dword flags;
	DWORD title_id;
	bool in_session;
	bool have_member;
	bool is_invited;

	if (local_clan_get(&team))
	{
		/* The selected player: a member of the clan, or one who has an invitation. */
		window_manager_get_target_player((s_target_player_selection *)&selection);
		xuid = online_selection_get_xuid(&selection);
		name = window_manager_get_target_gamertag((s_target_player_selection *)&selection);
		window_manager_get_target_clan(&selected_team, (s_target_clan_member_words *)&member);
		have_member = member.xuidTeamMember.qwUserID != 0;
		friends_lists_get_user(xuid, &on_friends_list, &on_clan_members_list, &flags, &title_id, &in_session, NULL);
		is_invited = (bool)((flags >> _friend_flag_sent_clan_invite_bit) & 1);
		if (have_member)
		{
		}
		else if (is_invited)
		{
			member.xuidTeamMember = *xuid;
			strncpy(member.szGamertag, name, sizeof(member.szGamertag));
			member.szGamertag[sizeof(member.szGamertag) - 1] = 0;
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, _dialog_not_a_clan_member, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
			return;
		}

		/* Whether the user's own rank allows it. */
		player_slot_get_clan_roster_entry(controller_index, (s_player_clan_roster_entry *)&membership);
		if (xuid && xuid->qwUserID)
		{
			long own_rank = membership.TeamMemberProperties.dwPrivileges;

			if (!is_invited)
			{
				if (own_rank < _clan_rank_may_change_members)
				{
					dialog_ok_show(_window_channel_dialog, _dialog_clan_rank_too_low, k_window_channel_shared_window,
						1 << controller_index, 0, 0);
					return;
				}
				if (own_rank <= (long)member.TeamMemberProperties.dwPrivileges)
				{
					dialog_ok_show(_window_channel_dialog, _dialog_clan_rank_too_low, k_window_channel_shared_window,
						1 << controller_index, 0, 0);
					return;
				}
			}

			/* Remove the player, or give the new rank. */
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
				if (rank == _clan_rank_leader)
				{
					dialog_choice_show(_window_channel_submenu, _dialog_transfer_clan_leadership,
						k_window_channel_shared_window, 1 << controller_index,
						dialog_callback_transfer_clan_leadership, 0, 0);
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
				dialog_ok_show(_window_channel_dialog, _dialog_clan_rank_too_low, k_window_channel_shared_window,
					1 << controller_index, 0, 0);
				return;
			}
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, _dialog_no_clan_or_member, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
	}
	else
	{
		dialog_ok_show(_window_channel_dialog, _dialog_no_clan_or_member, k_window_channel_shared_window,
			1 << controller_index, 0, 0);
	}
}
