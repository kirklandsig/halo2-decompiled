// @flags /O1 /Oi /arch:SSE /Gr
/* Carries out what the user chooses in the online menus for the selected player. The user can send messages
   and feedback, exchange friend requests and game invitations, join the player's game or end the friendship,
   which also deletes that player's plain messages. The user can also accept a clan invitation, which can mean
   leaving the current clan first, or decline or block it. In the user's own clan, another member can get a new
   rank or be removed.
   The menus call the party of consoles that plays together a squad. online_squad_can_invite_players tells them
   whether it can take more players.

   The menus store the selected player with window_manager_set_target_player, and the functions here read it back.
   A player from the friends or clan list comes as a friend record, with the online state, title and session.
   A player from the recent players or the game results comes as a user record, which tells only the ID and the
   gamertag. The clan of a clan invitation is in g_window_manager.inviting_clan, which the message screens set.

   For joining a friend's game, start at online_friend_join_game. For accepting a clan invitation, start at
   clan_invite_begin_acceptance. For another member's rank, start at clan_member_change_rank.
   A dialog can pause a join or a clan change and resume it once the player has made a choice. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "window_channels.h"
#include "player_slot_online_status.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include "layout_checks.h"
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

// The inbox stores the sender and time in 32-bit words. The service takes the same bytes as an
// Xbox user ID (XUID) and a FILETIME. The sender's third word holds the guest number and other flags.
CHECK_SIZE(s_message_sender_xuid, sizeof(XUID));
CHECK_SIZE(s_message_sent_time, sizeof(FILETIME));

// Only this file opens these two dialogs. The others are in e_dialog.
enum
{
	_dialog_not_a_clan_member = 0x6e,
	_dialog_joining_unavailable = 0xbf
};

// The texts and answers of the two dialogs that ask what to do with the squad before joining a friend.
// The callback receives the zero-based row. Row zero closes either dialog without joining.
enum
{
	_text_leave_squad_title = 0x1000068a,
	_text_leave_squad_stay = 0x1200068b,
	_text_leave_squad_confirm = 0x1300068c,
	_text_leader_joins_title = 0x1000068d,
	_text_leader_join_stay = 0x1200068e,
	_text_leader_join_bring_squad = 0x1300068f,
	_text_leader_join_choose_successor = 0x10000690,

	_answer_leave_squad_no = 0,
	_answer_leave_squad_yes = 1,
	k_leave_squad_answer_count = 2,

	_answer_leader_stays = 0,
	_answer_leader_joins_with_squad = 1,
	_answer_leader_joins_alone = 2,
	k_leader_join_answer_count = 3
};

// Defined in settings_and_options_screens.cpp.
typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long answer);
void dialog_multiple_choice_show(long channel, long window_slot, word user_flags, multiple_choice_callback callback,
	long title, long count, long *string_ids);

// Defined below. The callbacks of the squad dialogs come first and resume the join through it.
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_record, long controller_index, long mode);

// Gets a friend record for the selected player. A user record gives one with only the ID and the gamertag, which
// is the online name. Anything else is copied as a friend record, so the selection must hold one of the two.
// A typed gamertag or an empty selection would be misread.
static __forceinline void online_selection_get_friend(s_target_player_selection *selection, XONLINE_FRIEND *friend_record)
{
	switch (selection->type)
	{
	case _target_player_user:
		online_friend_from_user(friend_record, &selection->user);
		break;
	default:
		*friend_record = selection->friend_record;
		break;
	}
}

/* Opens the composer for a friend request, a clan or game invitation or a plain message to the selected player.
   message_kind is an e_online_message_kind, whose numbers differ from the service's e_online_message_type.
   _online_message_kind_none and unknown values open nothing. */
// @retail 0x238e42
void online_message_open_composer(long controller_index, long message_kind)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	// Screens and dialogs take a mask with a bit for each controller that can answer them.
	screen_parameters_initialize(&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu, k_window_channel_shared_window, 0);
	switch (message_kind)
	{
	case _online_message_kind_friend_request:
		parameters.load = xbox_live_message_send_screen_load_friend_request;
		break;
	case _online_message_kind_clan_invite:
		parameters.load = xbox_live_message_send_screen_load_clan_invite;
		break;
	case _online_message_kind_game_invite:
		parameters.load = xbox_live_message_send_screen_load_game_invite;
		break;
	case _online_message_kind_plain:
		parameters.load = xbox_live_message_send_screen_load_message;
		break;
	}
	if (parameters.load)
	{
		parameters.load(&parameters);
	}
}

// Opens the dialog that sends praise or a complaint about the selected player to Xbox Live.
// @retail 0x238ee3
void live_feedback_open_for_player(long controller_index)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)live_feedback_dialog_load_player);
	parameters.load(&parameters);
}

// Opens the dialog that sends Xbox Live a complaint about a message. The selected player is its sender.
// @retail 0x238f11
void live_feedback_open_for_message(long controller_index)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, 1 << controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)live_feedback_dialog_load_message);
	parameters.load(&parameters);
}

/* Declines the selected player's game invitation while connected. message is the invitation that the message screen
   shows and session_id the session it invites to.
   Given both, the reply names that session and the title and time of the message. It opens a wait screen if it
   starts.
   If either is missing, only a friend record gets a reply, and only if it shows the friend online and the
   invitation received.
   The title ID and sent time are read through s_online_message_entry, which has them at the same offsets
   as a signed number and two halves. */
// @retail 0x23902b
void __stdcall online_message_decline_game_invite(
	s_online_message_view *message, long controller_index, unsigned __int64 session_id)
{
	s_online_message_entry *invite = (s_online_message_entry *)message;
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	switch (selection.type)
	{
	case _target_player_user:
		if (invite && session_id)
		{
			XONLINE_FRIEND friend_record;

			online_friend_from_user(&friend_record, &selection.user);
			friend_record.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			friend_record.dwTitleID = invite->title_id;
			// The two halves of the time make one FILETIME. The session ID is written as one 64-bit number.
			friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time;
			*(unsigned __int64 *)&friend_record.sessionID = session_id;
			selection.friend_record = friend_record;
			selection.type = _target_player_friend;
			online_game_invite_answer(controller_index, &selection.friend_record,
				_game_invite_answer_no);
		}
		break;
	default:
		if (invite && session_id)
		{
			selection.friend_record.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
			*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
			selection.friend_record.dwTitleID = invite->title_id;
			selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time;
			online_game_invite_answer(controller_index, &selection.friend_record,
				_game_invite_answer_no);
		}
		else
		{
			online_friends_answer_game_invite(controller_index, &selection.friend_record, _game_invite_answer_no);
		}
		break;
	}
}

/* Takes back the selected player's invitation to the current game, even if the player is outside the friends list.
   While connected, online_friends_cancel_game_invite needs a live party with a listing ID, the session ID that
   an invitation carries. Without one it dereferences a null pointer. Offline it sends nothing. */
// @retail 0x2390f8
void online_player_cancel_game_invite(long controller_index)
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	switch (selection.type)
	{
	case _target_player_user:
	{
		XONLINE_FRIEND friend_record;

		online_friend_from_user(&friend_record, &selection.user);
		friend_record.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_SENTINVITE;
		selection.friend_record = friend_record;
		selection.type = _target_player_friend;
		break;
	}
	}
	online_friends_cancel_game_invite(controller_index, &selection.friend_record);
}

// Sends acceptance of the selected player's friend request while connected.
// @retail 0x23914b
void online_friend_request_accept(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;

	window_manager_get_target_player(&selection);
	online_selection_get_friend(&selection, &friend_record);
	online_friends_answer_request(controller_index, &friend_record, _friend_request_answer_yes);
}

// Sends a refusal of the selected player's friend request while connected.
// @retail 0x239197
void online_friend_request_decline(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;

	window_manager_get_target_player(&selection);
	online_selection_get_friend(&selection, &friend_record);
	online_friends_answer_request(controller_index, &friend_record, _friend_request_answer_no);
}

/* While connected, asks the service to decline the selected player's friend request and block further ones. */
// @retail 0x2391e2
void online_friend_request_block(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;

	window_manager_get_target_player(&selection);
	online_selection_get_friend(&selection, &friend_record);
	online_friends_answer_request(controller_index, &friend_record, _friend_request_answer_block);
}

// Takes back the user's friend request to the selected player. While connected, it asks the service to remove
// the player from the friends list. This function does not recheck the request, so it can remove an accepted friend
// too.
// @retail 0x23922e
void online_friend_request_cancel(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;

	window_manager_get_target_player(&selection);
	online_selection_get_friend(&selection, &friend_record);
	online_friends_remove(controller_index, &friend_record);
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

// Goes on joining the friend if the player has chosen to leave the current squad. Returns true to close the dialog
// either way.
// @retail 0x239877
bool __stdcall dialog_callback_leave_squad(long controller_index, long answer)
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	switch ((short)answer)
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
	long string_ids[k_leave_squad_answer_count];

	string_ids[_answer_leave_squad_no] = _text_leave_squad_stay;
	string_ids[_answer_leave_squad_yes] = _text_leave_squad_confirm;
	dialog_multiple_choice_show(_window_channel_submenu, k_window_channel_shared_window, 1 << controller_index,
		dialog_callback_leave_squad, _text_leave_squad_title, (long)NUMBEROF(string_ids), string_ids);
}

// Handles the squad leader's choice and returns true to close the dialog.
// The leader can stay, bring the squad or ask to choose a successor before joining alone.
// Either join choice repeats the join checks. The successor screen opens only if the record shows the friend online,
// the session state allows the attempt and this machine still leads a squad of several machines.
// @retail 0x2398dc
bool __stdcall dialog_callback_leader_join_choice(long controller_index, long answer)
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	switch ((short)answer)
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
	long string_ids[k_leader_join_answer_count];

	string_ids[_answer_leader_stays] = _text_leader_join_stay;
	string_ids[_answer_leader_joins_with_squad] = _text_leader_join_bring_squad;
	string_ids[_answer_leader_joins_alone] = _text_leader_join_choose_successor;
	dialog_multiple_choice_show(_window_channel_submenu, k_window_channel_shared_window, 1 << controller_index,
		dialog_callback_leader_join_choice, _text_leader_joins_title, (long)NUMBEROF(string_ids), string_ids);
}

/* The screen on which a squad leader chooses a successor. Its class, c_squad_leader_screen, is private to
   settings_and_options_screens.cpp. This view reaches the one flag of its list that is set from here: with
   should_join_friend the join resumes after the choice. */
struct s_squad_leader_screen_view
{
	// Four visible rows follow the list base in c_potential_squad_leader_player_list.
	byte screen_and_list_rows[sizeof(c_ui_screen) + sizeof(c_ui_item_list) + 4 * sizeof(c_ui_list_entry)];
	bool should_join_friend;
};
CHECK_OFFSET(s_squad_leader_screen_view, should_join_friend, 0x898);

/* What the player sees instead of an immediate join. A question about the squad pauses the join.
   The notice that joining is unavailable ends the attempt. */
enum e_join_prompt
{
	_join_prompt_none,
	_join_prompt_unavailable,	/* Matchmaking is under way, or a match that it found is starting or running. The party's own game does not count. */
	_join_prompt_leave_squad,	/* Another machine leads the squad. Ask whether to leave it. */
	_join_prompt_leader_choice	/* This machine leads the squad. Ask what to do with it. */
};

// Starts or resumes joining a friend's game. For a squad on several machines, mode (e_friend_join_mode)
// determines whether to ask the player, leave the squad or bring it along.
// While a game is running, a join in this title only ends or leaves that game and stores an e_pending_join.
// The next map to load then tries the join once with the first signed-in controller. If nobody is online
// by then, the join is forgotten.
// @retail 0x2395dc
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_record, long controller_index, long mode)
{
	dword flags = online_friend_get_flags(friend_record);
	bool is_leader = network_session_manager_is_leader();
	long machine_count = session_party_machine_count();
	long state = network_session_manager_current_state();
	bool in_this_title = online_friend_is_in_this_title(friend_record);
	long join_type = _pending_join_alone;
	e_join_prompt prompt = _join_prompt_none;

	// The record must mark the player online for either a direct join or an invitation.
	// An invitation from a player selected by user record sets this flag when it builds the friend record.
	if (!(flags & k_friend_is_online_flag))
	{
		dialog_ok_show(_window_channel_dialog, _dialog_join_host_not_found, k_window_channel_shared_window,
			1 << controller_index, 0, 0);
		return;
	}

	// Decide whether the squad can join now or needs a choice from the player.
	switch (state)
	{
	case _session_manager_state_none:
	case _session_manager_state_pre_game:
	case _session_manager_state_start_game:
	case _session_manager_state_in_game:
	case _session_manager_state_post_game:
	case _session_manager_state_post_match:
		if (!is_leader && mode != _friend_join_after_leader_choice)
		{
			if (machine_count > 1)
			{
				if (mode == _friend_join_leave_squad)
				{
					join_type = _pending_join_leave_squad;
					goto leave;
				}
				prompt = _join_prompt_leave_squad;
			}
		}
		else if (machine_count > 1)
		{
			if (mode == _friend_join_bring_squad)
			{
				join_type = _pending_join_bring_squad;
			}
			else if (mode == _friend_join_after_leader_choice)
			{
			leave:
				// A player who leaves the squad arrives here, and so does a leader back from the successor screen.
				// For a friend in this title, the leader leaves even if the transfer failed or the chosen player was
				// gone.
				g_session_lobby_state.leave_was_chosen = true;
				if (in_this_title)
				{
					network_session_manager_leave_party(true);
					network_session_manager_leave_match(true);
				}
			}
			else if (mode == _friend_join_choose_leader)
			{
				((s_squad_leader_screen_view *)window_manager_open_submenu_screen((word)(1 << controller_index),
					(long)squad_leader_screen_load))->should_join_friend = true;
				return;
			}
			else
			{
				prompt = _join_prompt_leader_choice;
			}
		}
		break;
	case _session_manager_state_matchmaking:
	case _session_manager_state_start_match:
	case _session_manager_state_in_match:
		prompt = _join_prompt_unavailable;
		break;
	default:
		// Another join is already under way.
		return;
	}

	// The dialog callback resumes the join if the player decides to continue.
	if (prompt == _join_prompt_unavailable)
	{
		online_friend_show_join_unavailable(controller_index);
		return;
	}
	if (prompt == _join_prompt_leave_squad)
	{
		online_friend_prompt_leave_squad(controller_index);
		return;
	}
	if (prompt == _join_prompt_leader_choice)
	{
		online_friend_prompt_squad_leader(controller_index);
		return;
	}

	// An invitation on record is accepted first, even for another title. The answer goes out only while connected.
	bool report_direct_join = g_window_manager.target_player.report_direct_join;

	if (flags & k_friend_received_game_invite_flags)
	{
		online_friends_answer_game_invite(controller_index, friend_record, _game_invite_answer_yes);
	}

	// This game cannot follow the friend into another title. It reports the join to the service only
	// if report_direct_join is set. It shows a notice either way.
	if (!in_this_title)
	{
		if (report_direct_join)
		{
			g_window_manager.target_player.report_direct_join = false;
			XOnlineFriendsJoinGame(controller_index, friend_record);
		}
		online_friend_show_other_title(controller_index);
		return;
	}

	// In this title only the invitation time counts. If it is nonzero, the lobby joins as an invited player,
	// who may enter a private session. report_direct_join plays no part.
	FILETIME no_invite_time;
	bool invited;

	memset(&no_invite_time, 0, sizeof(no_invite_time));
	invited = memcmp(&friend_record->gameinviteTime, &no_invite_time, sizeof(no_invite_time)) != 0;
	window_manager_online_menu_close();

	// During a game the join has to wait. A leader who brings the squad requests its end for everyone.
	// Any other join closes this machine's party and match sessions.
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
		// The last match's results no longer show, unless the friend is a player in this machine's live session.
		// Only the two counts are cleared.
		if (!network_session_interface_has_user(&friend_record->xuid))
		{
			g_postgame_player_count = 0;
			g_postgame_team_count = 0;
		}
		session_lobby_join_target(friend_record, controller_index, invited);
	}
}

/* Starts joining the selected friend's game without an invitation message. mode is an e_friend_join_mode.
   Does nothing unless the selection holds a friend record.
   After the checks and squad choices, online_friend_join_game tries to accept a game invitation from the friend
   if the record shows one.
   If the friend plays another title, a join that passes the checks and prompts is reported to the service and
   ends with a notice. In this title, the lobby treats a nonzero invitation time as an invitation. */
// @retail 0x238eb5
void __stdcall online_friend_join_with_mode(long controller_index, long mode)
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	if (selection.type == _target_player_friend)
	{
		g_window_manager.target_player.report_direct_join = true;
		online_friend_join_game(&selection.friend_record, controller_index, mode);
	}
}

// Starts joining the selected friend's game. If the join checks pass and the squad has other machines,
// the player is asked what to do with it.
// @retail 0x238ea7
void __stdcall online_friend_join_selected(long controller_index)
{
	online_friend_join_with_mode(controller_index, _friend_join_ask);
}

/* Starts joining the game in the selected player's invitation. message is the invitation that the message screen
   shows, or null, and session_id the session it invites to.
   A user record needs both to become a friend record. The game tries to answer this invitation here,
   before the join checks. Its flag is then cleared to avoid a second reply.
   A friend record takes over the session and the title and time of the message if both are given. Otherwise it
   stays as it is.
   After the squad questions, the join tries to accept the invitation only if the friend record shows one. */
// @retail 0x238f3f
void __stdcall online_message_join_invited_game(
	long controller_index, s_online_message_view *message, unsigned __int64 session_id)
{
	s_target_player_selection selection;
	s_online_message_entry *invite;

	g_window_manager.target_player.report_direct_join = false;
	window_manager_get_target_player(&selection);
	switch (selection.type)
	{
	case _target_player_user:
	{
		invite = (s_online_message_entry *)message;
		XONLINE_FRIEND friend_record;

		if (!invite || !session_id)
		{
			return;
		}
		online_friend_from_user(&friend_record, &selection.user);
		friend_record.dwFriendState |= XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
		selection.friend_record = friend_record;
		*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
		selection.friend_record.dwTitleID = invite->title_id;
		selection.type = _target_player_friend;
		selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time;
		// The selection is a friend record from here on. The path for a friend's message below is skipped.
		message = NULL;
		online_game_invite_answer(controller_index, &selection.friend_record,
			_game_invite_answer_yes);
		selection.friend_record.dwFriendState = XONLINE_FRIENDSTATE_FLAG_ONLINE;
		window_manager_set_target_player(&selection, _target_player_clan_forget);
		break;
	}
	}
	invite = (s_online_message_entry *)message;
	if (invite && session_id)
	{
		*(unsigned __int64 *)&selection.friend_record.sessionID = session_id;
		selection.friend_record.dwTitleID = invite->title_id;
		selection.friend_record.gameinviteTime = *(FILETIME *)&invite->sent_time;
		window_manager_set_target_player(&selection, _target_player_clan_forget);
	}
	online_friend_join_game(&selection.friend_record, controller_index, _friend_join_ask);
}

// Tries to accept the selected clan invitation and opens the task screen if the request starts.
// Without a clan ID, no invitation is selected and nothing happens.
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

// Tries to decline the selected clan invitation and opens the task screen if the request starts.
// Does nothing without a clan ID.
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

// Tries to decline the selected clan invitation and block further ones from that clan.
// Opens the task screen if the request starts. Does nothing without a clan ID.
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

// Tells whether the user can invite others to the squad and shows a dialog with the reason if not.
// The squad must be an Xbox Live party with no campaign selected, outside matchmaking and its matches,
// with a free slot and open to invited players. A slot counts as free even above a lower player limit of the game.
// @retail 0x239abe
bool online_squad_can_invite_players(long controller_index)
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

// Defined in online_teams.cpp. Requests the e_clan_rank that the member's record holds in dwPrivileges, where the
// service itself keeps privilege bits. Returns the task index or NONE.
long online_team_member_set_rank(long controller_index, XUID const *team, XONLINE_TEAM_MEMBER const *member);

/* Returns a pointer to the selected player's Xbox user ID (XUID).
   Returns NULL for a typed gamertag or no selection. */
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

	window_manager_get_target_player(&selection);
	sender = online_selection_get_xuid(&selection);
	online_messages_enumerate(controller_index, entries, &count);
	for (entry = entries; count != 0; count--, entry++)
	{
		XUID const *entry_sender = NULL;

		// The inbox stores both halves of the account ID and the flags in XUID order.
		// Guests share an account ID, so match the guest number too. entry is never null here.
		if (entry)
			entry_sender = (XUID const *)&entry->sender;

		if ((entry->flags & _online_message_plain_flag) && xuid_equal(entry_sender, sender, true))
		{
			online_message_delete(controller_index, entry->message_id, false);
		}
	}
}

/* Requests removal of the selected friend and deletion of the plain messages received from that player.
   Returns true to close the dialog. It tries to delete the messages even if removal fails. */
// @retail 0x2397cf
bool __stdcall dialog_callback_remove_friend(long controller_index)
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;

	window_manager_get_target_player(&selection);
	online_selection_get_friend(&selection, &friend_record);
	// The game reads the selection again but removes the friend from the first copy.
	window_manager_get_target_player(&selection);
	online_friends_remove(controller_index, &friend_record);
	online_messages_delete_from_selection(controller_index);
	return true;
}

// Asks the user to confirm removal of the selected friend and deletion of the plain messages from that player.
// @retail 0x239277
void online_friend_prompt_removal(long controller_index)
{
	dialog_choice_show(_window_channel_submenu, _dialog_remove_friend, k_window_channel_shared_window,
		1 << controller_index, dialog_callback_remove_friend, 0, 0);
}

/* Waits for the user to be out of the old clan and then tries to accept the invitation of the new one.
   The task screen calls this on every update. A task index of NONE skips the wait. A failed, unstarted or
   missing task shows an error instead. Refreshes the controller's clan details either way. */
// @retail 0x239968
void __stdcall online_task_screen_end_clan_leave(c_online_task_screen *screen)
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

// Tries to leave the user's clan to accept another clan's invitation. online_task_screen_end_clan_leave accepts it
// once the user is out.
// The controller slot must supply a user ID, gamertag and clan ID.
// A member count of zero or one requests deletion of the clan.
// @retail 0x23955e
void clan_leave_for_invitation(long controller_index)
{
	XONLINE_USER user;
	s_local_clan_info current_clan;

	// The slot getter takes a dword pointer and copies one XONLINE_USER.
	player_slot_get_online_user(controller_index, (dword *)&user);
	if (user.xuid.qwUserID && user.szGamertag[0] &&
		player_slot_get_clan(controller_index, &current_clan) && current_clan.xuid.qwUserID)
	{
		long task_index;

		if (current_clan.member_count > 1)
		{
			task_index = online_team_member_remove(controller_index, &current_clan.xuid, &user.xuid);
		}
		else
		{
			task_index = online_team_delete(&current_clan.xuid, controller_index);
		}
		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_leave, 0, 0);
		}
	}
}

// Tries to leave the user's clan once the user has agreed to it, and returns true to close the dialog.
// The check of clan_invite_begin_acceptance is repeated first. A leader gets a warning and stays if the roster
// exists, shows no other leader and the cached member count differs from one. Without a valid cached clan record
// the check is skipped.
// @retail 0x23990c
bool __stdcall dialog_callback_leave_clan_for_invitation(long controller_index)
{
	s_local_clan_info current_clan;

	if (local_clan_get(&current_clan))
	{
		bool is_only_leader = clan_user_is_only_leader(controller_index, &current_clan.xuid);

		if (current_clan.member_count != 1 && is_only_leader)
		{
			dialog_ok_show(_window_channel_dialog, _dialog_last_clan_leader, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
			return true;
		}
	}
	clan_leave_for_invitation(controller_index);
	return true;
}

// Begins to accept the selected clan invitation. With no cached clan, acceptance starts directly.
// Otherwise the game asks whether to leave that clan. Its only listed leader gets a warning instead if the
// cached member count differs from one. The roster used to identify that leader can be incomplete.
// @retail 0x239292
void clan_invite_begin_acceptance(long controller_index)
{
	s_local_clan_info current_clan;

	if (local_clan_get(&current_clan))
	{
		bool is_only_leader = clan_user_is_only_leader(controller_index, &current_clan.xuid);

		if (current_clan.member_count != 1 && is_only_leader)
		{
			dialog_ok_show(_window_channel_dialog, _dialog_last_clan_leader, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
		}
		else
		{
			dialog_choice_show(_window_channel_dialog, _dialog_leave_clan, k_window_channel_shared_window,
				1 << controller_index, dialog_callback_leave_clan_for_invitation, 0, 0);
		}
	}
	else
	{
		clan_invite_accept(controller_index);
	}
}

/* Requests the confirmed promotion of the selected clan member to leader and returns true to close the dialog.
   The task screen opens only if the request starts. */
// @retail 0x2399da
bool __stdcall dialog_callback_promote_clan_leader(long controller_index)
{
	// The selection stores the member as a block of words. Its clan is read but not used, since the controller
	// slot supplies the clan ID.
	s_target_clan_words selected_clan;
	s_local_clan_info current_clan;
	XONLINE_TEAM_MEMBER member;
	long task_index;

	window_manager_get_target_clan(&selected_clan, (s_target_clan_member_words *)&member);
	player_slot_get_clan(controller_index, &current_clan);
	member.TeamMemberProperties.dwPrivileges = _clan_rank_leader;
	task_index = online_team_member_set_rank(controller_index, &current_clan.xuid, &member);
	if (task_index != NONE)
	{
		online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
	}
	return true;
}

// Requests a rank change (e_clan_rank) for the selected clan member. NONE requests removal or cancels an invitation.
// The new rank cannot exceed the user's rank. Promotion to leader requires confirmation.
// The selection must hold a user or friend record, because the lookup can read the ID before the null check.
// @retail 0x2393ae
void __stdcall clan_member_change_rank(long controller_index, long rank)
{
	s_local_clan_info current_clan;
	s_target_clan_words selected_clan;
	s_target_player_selection selection;
	XONLINE_TEAM_MEMBER member;
	XONLINE_TEAM_MEMBER own_membership;
	XUID const *selected_xuid;
	const char *gamertag;
	bool on_friends_list;
	bool on_clan_members_list;
	dword friend_flags;
	DWORD title_id;
	bool has_listed_session_id;
	bool has_member_record;
	bool invitation_pending;

	if (local_clan_get(&current_clan))
	{
		window_manager_get_target_player(&selection);
		selected_xuid = online_selection_get_xuid(&selection);
		gamertag = window_manager_get_target_gamertag(&selection);
		window_manager_get_target_clan(&selected_clan, (s_target_clan_member_words *)&member);
		has_member_record = member.xuidTeamMember.qwUserID != 0;

		// An established friend with an unanswered clan invitation can seem to have none. The lookup adds the flags of
		// the clan list only if the player is no friend or a friend request is still open.
		friends_lists_get_user(selected_xuid, &on_friends_list, &on_clan_members_list, &friend_flags,
			&title_id, &has_listed_session_id, NULL);
		invitation_pending = (bool)((friend_flags >> _friend_flag_sent_clan_invite_bit) & 1);

		if (has_member_record)
		{
			// The roster entry takes precedence. Only a pending invite can substitute for a missing one.
		}
		else if (invitation_pending)
		{
			member.xuidTeamMember = *selected_xuid;
			strncpy(member.szGamertag, gamertag, sizeof(member.szGamertag));
			member.szGamertag[sizeof(member.szGamertag) - 1] = 0;
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, _dialog_not_a_clan_member, k_window_channel_shared_window,
				1 << controller_index, 0, 0);
			return;
		}

		// The slot keeps the user's own roster entry as bytes.
		player_slot_get_clan_roster_entry(controller_index, (s_player_clan_roster_entry *)&own_membership);
		if (selected_xuid && selected_xuid->qwUserID)
		{
			long own_rank = own_membership.TeamMemberProperties.dwPrivileges;

			// A pending invitation bypasses the two checks of the user's right to change ranks and of the
			// member's present rank. The limit on the new rank below still applies.
			if (!invitation_pending)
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

			// Members and pending recruits share the same removal request.
			if (rank == NONE)
			{
				long task_index = online_team_member_remove(controller_index, &current_clan.xuid, selected_xuid);

				if (task_index != NONE)
				{
					online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_edit, 0, 0);
				}
			}
			else if (rank <= own_rank)
			{
				// Giving a member leader rank needs confirmation before changing the rank.
				if (rank == _clan_rank_leader)
				{
					dialog_choice_show(_window_channel_submenu, _dialog_transfer_clan_leadership,
						k_window_channel_shared_window, 1 << controller_index,
						dialog_callback_promote_clan_leader, 0, 0);
					return;
				}
				member.TeamMemberProperties.dwPrivileges = rank;
				long task_index = online_team_member_set_rank(controller_index, &current_clan.xuid, &member);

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
