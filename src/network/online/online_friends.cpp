// @flags /O2 /Gr
/* Keeps each user's friends list up to date, handles friend requests and game invitations, and tells
   the menus what each friend is playing. The menus use their own flags for the friend's state.
   Start at online_friends_startup for the shared task and online_friends_enumerate for each controller. */

#include "base_definitions.h"
#include "layout_checks.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "online_tasks.h"
#include "online_friends.h"
#include "online_presence.h"
#include "window_manager.h"
#include "friends_and_clan_lists.h"
#include "online_player_status_texts.h"

CHECK_SIZE(s_online_presence, 4);
CHECK_OFFSET(s_online_presence, encoded.time, 2);
CHECK_OFFSET(s_online_presence, encoded.state, 3);

// The numbers that turn the time byte of a friend's presence back into minutes. ENCODE_MINUTES in online_logon.cpp
// uses the same intervals for activity and session times. Subtracting the bias before multiplying gives the upper end
// of each interval.
enum
{
	k_presence_five_minute_bias = 47,
	k_presence_ten_minute_bias = 65,
	k_session_five_minute_start = k_presence_first_session_time + k_presence_five_minute_start,
	k_session_ten_minute_start = k_presence_first_session_time + k_presence_ten_minute_start,
	k_session_time_saturated = k_presence_first_session_time + k_presence_time_saturated,
	k_session_five_minute_bias = k_presence_first_session_time + k_presence_five_minute_bias,
	k_session_ten_minute_bias = k_presence_first_session_time + k_presence_ten_minute_bias
};

// Gets the index of the shared friends task or returns NONE on failure. Starts the task if it
// does not exist and restarts it if it has finished or failed. Leaves a running task alone.
// @retail 0x8cc40
long online_friends_startup(void)
{
	long task_index = online_task_find(_online_task_type_friends, k_online_task_any_controller);
	s_online_operation_record *task;

	if (task_index != NONE)
	{
		task = online_task_get_unchecked(task_index);
		if (!task)
			goto done;
		if (!(task->flags & (_online_task_finished_flag | _online_task_failed_flag)))
			goto done;
		online_task_restart(task_index);
		task = online_task_get_unchecked(task_index);
	}
	else
	{
		task_index = online_task_new_if_logged_on();
		if (task_index == NONE)
			goto done;
		task = online_task_get_unchecked(task_index);
	}

	if (task)
	{
		if (SUCCEEDED(XOnlineFriendsStartup(NULL, (PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = _online_task_started_flag;
			task->type = _online_task_type_friends;
			task->controller_index = k_online_task_any_controller;
		}
		else
		{
			online_task_close(task_index);
			task_index = NONE;
		}
	}
done:
	return task_index;
}

// Starts a task to watch the selected controller's friends list. Returns the task index or NONE.
// @retail 0x8cce0
long online_friends_enumerate(DWORD controller_index)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);
		if (task)
		{
			if (SUCCEEDED(XOnlineFriendsEnumerate(controller_index, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_friends_enumerate;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	return task_index;
}

// Copies the friends found so far by online_friends_enumerate and returns their count.
// The list can be read as soon as the first results arrive.
// @retail 0x8cd60
short online_friends_get_latest(long task_index, XONLINE_FRIEND *friends)
{
	s_online_operation_record *task = online_task_try_get(task_index);
	short count = 0;

	if (task && online_logon_connected())
	{
		if (online_task_poll(task_index) == _online_task_has_first_results ||
			online_task_poll(task_index) == _online_task_finished)
			count = (short)XOnlineFriendsGetLatest(task->controller_index, MAX_FRIENDS, friends);
	}
	return count;
}

// Takes a friend off the list. Of the friend's state only the flag for a received request is sent.
// @retail 0x8cdf0
void online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_record)
{
	XONLINE_FRIEND copy = *friend_record;

	copy.dwFriendState &= XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST;
	if (online_logon_connected())
		XOnlineFriendsRemove(controller_index, &copy);
}

// Answers a friend request while connected. Any answer other than yes or no asks the service
// to block further friend requests from the sender.
// Of the friend's state only the flag for a received request is sent.
// @retail 0x8ce40
void online_friends_answer_request(DWORD controller_index, const XONLINE_FRIEND *friend_record, long answer)
{
	XONLINE_FRIEND copy = *friend_record;
	XONLINE_REQUEST_ANSWER_TYPE type;

	copy.dwFriendState &= XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST;
	switch (answer)
	{
	case _friend_request_answer_no:
		type = XONLINE_REQUEST_NO;
		break;
	case _friend_request_answer_yes:
		type = XONLINE_REQUEST_YES;
		break;
	default:
		type = XONLINE_REQUEST_BLOCK;
		break;
	}
	if (online_logon_connected())
		XOnlineFriendsAnswerRequest(controller_index, &copy, type);
}

dword online_friend_state_get_flags(DWORD state, DWORD title_id);

// Gets the game's flags for a friend (e_friend_flag_bit).
// @retail 0x8ceb0
dword online_friend_get_flags(const XONLINE_FRIEND *friend_record)
{
	return online_friend_state_get_flags(friend_record->dwFriendState, friend_record->dwTitleID);
}

// Copies a friend's ID, game and session to result, with the friend's state as the game's flags.
// @retail 0x8cec0
void online_friend_copy(const XONLINE_FRIEND *friend_record, s_online_friend *result)
{
	result->xuid = friend_record->xuid;
	result->flags = online_friend_get_flags(friend_record);
	result->session_id = friend_record->sessionID;
	result->title_id = friend_record->dwTitleID;
	result->unused_flag = false;
}

/* Turns a friend's state into the game's friend flags (e_friend_flag_bit). An invite that this player sent counts
   until the friend refuses it. */
// @retail 0x8cf00
dword online_friend_state_get_flags(DWORD state, DWORD title_id)
{
	dword flags = 0;
	bool same_title = false;

	if (state & XONLINE_FRIENDSTATE_FLAG_ONLINE)
	{
		same_title = XOnlineTitleIdIsSameTitle(title_id) != 0;
		flags = 1 << _friend_flag_online_bit;
	}
	if (state & XONLINE_FRIENDSTATE_FLAG_JOINABLE)
		flags |= 1 << _friend_flag_joinable_bit;
	if (state & XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST)
		flags |= 1 << _friend_flag_received_friend_request_bit;
	if (state & XONLINE_FRIENDSTATE_FLAG_SENTREQUEST)
		flags |= 1 << _friend_flag_sent_friend_request_bit;
	if (state & XONLINE_FRIENDSTATE_FLAG_PLAYING)
		flags |= 1 << _friend_flag_playing_bit;
	if (state & XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE)
	{
		flags |= 1 << _friend_flag_received_game_invite_bit;
		if (same_title)
			flags |= 1 << _friend_flag_received_game_invite_in_this_title_bit;
		else
			flags &= ~(1 << _friend_flag_received_game_invite_in_this_title_bit);
	}
	if ((state & XONLINE_FRIENDSTATE_FLAG_SENTINVITE) && !(state & XONLINE_FRIENDSTATE_FLAG_INVITEREJECTED))
		flags |= 1 << _friend_flag_sent_game_invite_bit;
	if (state & XONLINE_FRIENDSTATE_FLAG_VOICE)
		flags |= 1 << _friend_flag_has_voice_bit;
	return flags;
}

/* Turns the game's friend flags back into a friend's state. An invite to a clan counts as a received friend
   request here. */
// @retail 0x8cf80
DWORD online_friend_flags_get_state(dword flags)
{
	DWORD state = 0;

	if (flags & k_friend_is_online_flag)
		state = XONLINE_FRIENDSTATE_FLAG_ONLINE;
	if (flags & (1 << _friend_flag_joinable_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_JOINABLE;
	if ((flags & (1 << _friend_flag_received_friend_request_bit)) ||
		(flags & (1 << _friend_flag_received_clan_invite_bit)))
		state |= XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST;
	if (flags & (1 << _friend_flag_sent_friend_request_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_SENTREQUEST;
	if (flags & (1 << _friend_flag_playing_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_PLAYING;
	if (flags & (1 << _friend_flag_received_game_invite_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
	if (flags & (1 << _friend_flag_sent_game_invite_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_SENTINVITE;
	if (flags & (1 << _friend_flag_has_voice_bit))
		state |= XONLINE_FRIENDSTATE_FLAG_VOICE;
	return state;
}

/* Gives the listing ID of a session, or null unless the session is live and listed. This stands apart from the next
   function, with optimization switched off, to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline s_session_id *friend_invite_get_session_id(c_network_game_session *session, long session_state)
{
	s_session_id *session_id = 0;
	if (SESSION_STATE_IS_LIVE(session_state))
	{
		bool is_listed = session->has_listing_id;
		if (is_listed)
			session_id = &session->listing_id;
	}
	return session_id;
}
#pragma optimize("", on)

/* Gives the listing ID of the party session, which a game invitation carries, or null. */
PRIVATE __forceinline s_session_id *friend_invite_get_current_session_id(void)
{
	s_session_id *session_id = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long session_state = session->state;
		if (session_state)
			session_id = friend_invite_get_session_id(session, session_state);
	}
	return session_id;
}

/* Takes back the game invitation that a friend got to the current party session. When connected, the original
   dereferences a null pointer if there is no live party session with a listing identifier. */
// @retail 0x8cfe0
void online_friends_cancel_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_record)
{
	if (online_logon_connected())
	{
		XNKID *session_id = (XNKID *)friend_invite_get_current_session_id();
		XOnlineFriendsRevokeGameInvite(controller_index, *session_id, 1, friend_record);
	}
}

// Answers a game invitation from an online friend. Here _game_invite_answer_never sends
// XONLINE_GAMEINVITE_REMOVE as the answer.
// @retail 0x8d050
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_record, long answer)
{
	XONLINE_GAMEINVITE_ANSWER_TYPE answers[k_game_invite_answer_count] =
	{
		XONLINE_GAMEINVITE_YES, XONLINE_GAMEINVITE_NO, XONLINE_GAMEINVITE_REMOVE
	};

	if (online_logon_connected() && (friend_record->dwFriendState & XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE) &&
		(friend_record->dwFriendState & XONLINE_FRIENDSTATE_FLAG_ONLINE))
		XOnlineFriendsAnswerGameInvite(controller_index, (XONLINE_FRIEND *)friend_record, answers[answer]);
}

// Answers a game invitation, even from a player outside the friends list. Here _game_invite_answer_never
// asks the service to block future invitations from the sender. Opens a wait screen if the task starts.
// If the service refuses the request, the new task stays allocated.
// @retail 0x8d0b0
void online_game_invite_answer(DWORD controller_index, const XONLINE_FRIEND *invite, long answer)
{
	XONLINE_PEER_ANSWER_TYPE answers[k_game_invite_answer_count] =
	{
		XONLINE_PEER_ANSWER_YES, XONLINE_PEER_ANSWER_NO, XONLINE_PEER_ANSWER_NEVER
	};

	if (online_logon_connected())
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			XONLINE_GAMEINVITE_ANSWER_INFO info;
			info.dwTitleID = invite->dwTitleID;
			info.GameInviteTime = invite->gameinviteTime;
			info.SessionID = invite->sessionID;
			strncpy(info.szInvitingUserGamertag, invite->szGamertag, XONLINE_GAMERTAG_SIZE);
			info.xuidInvitingUser = invite->xuid;
			if (SUCCEEDED(XOnlineGameInviteAnswer(controller_index, &info, answers[answer], NULL,
				(PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_answer_game_invite;
				task->controller_index = controller_index;
				online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_with_error, 0, 0);
			}
		}
	}
}

// Tells whether the friend's title is this game, even if the friend is offline.
// @retail 0x8d190
bool online_friend_is_in_this_title(const XONLINE_FRIEND *friend_record)
{
	return online_title_is_this_title(friend_record->dwTitleID);
}

// Gets the title of the friend's game in the console's language. The name stays blank if the friend is offline.
// @retail 0x8d1a0
void online_friend_get_title_name(const XONLINE_FRIEND *friend_record, wchar_t *name, short name_length)
{
	name[0] = 0;
	if ((online_friend_get_flags(friend_record) & k_friend_is_online_flag) && online_logon_connected())
	{
		if (FAILED(XOnlineFriendsGetTitleName(friend_record->dwTitleID, XGetLanguage(), name_length, name)))
			name[0] = 0;
	}
}

// Makes a friend record with only the identifier and the gamertag of an account.
// @retail 0x8d1f0
void online_friend_from_user(XONLINE_FRIEND *friend_record, const XONLINE_USER *user)
{
	memset(friend_record, 0, sizeof(*friend_record));
	friend_record->xuid = user->xuid;
	char *gamertag = friend_record->szGamertag;
	strncpy(gamertag, user->szGamertag, XONLINE_GAMERTAG_SIZE);
	gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
}

// Reads the friend's activity and minutes in that activity or session from the presence data.
// Returns true if connected, the friend is online in a game from the same publisher and the data has
// at least four bytes and the right signature. Otherwise returns false and leaves status clear.
// Only the four-byte format supplies lobby privacy and multiplayer mode.
// @retail 0x8d230
bool online_friend_get_presence_status(const XONLINE_FRIEND *friend_record, s_friend_presence_status *status)
{
	bool recognized = false;
	memset(status, 0, sizeof(*status));
	if ((online_friend_state_get_flags(friend_record->dwFriendState, friend_record->dwTitleID) & k_friend_is_online_flag) &&
		online_logon_connected() && XOnlineTitleIdIsSamePublisher(friend_record->dwTitleID) &&
		friend_record->StateDataSize >= (long)sizeof(s_online_presence))
	{
		const s_online_presence *presence = (const s_online_presence *)friend_record->StateData;
		long signature = k_online_presence_signature;
		if (!memcmp(presence, &signature, sizeof(word)))
		{
			// Codes 0 to 126 describe the activity, 127 onward the session. The upper end of each
			// interval gives the time, so even code 0 displays as one minute. The other duration stays zero.
			// Read by its place in the friend's record, not through presence, to match the original's code. So is
			// the state below.
			byte time = friend_record->StateData[offsetof(s_online_presence, encoded.time)];
			recognized = true;
			if (time <= k_presence_five_minute_start - 1)
				status->elapsed_minutes = (word)time + 1;
			else if (time >= k_presence_five_minute_start && time <= k_presence_ten_minute_start - 1)
				status->elapsed_minutes = ((word)time - k_presence_five_minute_bias) * k_presence_five_minute_step;
			else if (time >= k_presence_ten_minute_start && time <= k_presence_time_saturated - 1)
				status->elapsed_minutes = ((word)time - k_presence_ten_minute_bias) * k_presence_ten_minute_step;
			else if (time == k_presence_time_saturated)
				status->elapsed_minutes = k_presence_maximum_minutes;
			else if (time >= k_presence_first_session_time && time <= k_session_five_minute_start - 1)
				status->session_minutes = (word)time - (k_presence_first_session_time - 1);
			else if (time >= k_session_five_minute_start && time <= k_session_ten_minute_start - 1)
				status->session_minutes = ((word)time - k_session_five_minute_bias) * k_presence_five_minute_step;
			else if (time >= k_session_ten_minute_start && time <= k_session_time_saturated - 1)
				status->session_minutes = ((word)time - k_session_ten_minute_bias) * k_presence_ten_minute_step;
			else
				status->session_minutes = k_presence_maximum_minutes;

			// The game flag takes precedence over both unused activity bits.
			byte flags = friend_record->StateData[offsetof(s_online_presence, encoded.state)];
			if (flags & k_presence_in_game_flag)
				status->state = (flags & k_presence_multiplayer_flag) ? _friend_presence_in_multiplayer :
					_friend_presence_in_campaign;
			else if (flags & k_presence_unused_state_2_flag)
				status->state = (flags & k_presence_unused_state_3_flag) ? _friend_presence_unused_4 :
					_friend_presence_unused_2;
			else if (flags & k_presence_unused_state_3_flag)
				status->state = _friend_presence_unused_3;
			else
				status->state = _friend_presence_in_menus;

			// Only the four-byte format defines the upper bits.
			if (friend_record->StateDataSize == (long)sizeof(s_online_presence))
			{
				status->lobby_privacy = presence->lobby_privacy;
				status->multiplayer_mode = presence->multiplayer_mode;
			}
		}
	}
	return recognized;
}
