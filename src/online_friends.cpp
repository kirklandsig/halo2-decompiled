// @flags /O2 /Gr
/* The friends of an online account: the tasks that keep the friends list up to date, friend requests and game
   invites, and what a friend is doing. A friend's state comes as the online service's flags; the game has
   flags of its own for it (online_friend_state_get_flags). */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "online_tasks.h"
#include "online_friends.h"
#include "online_presence.h"
#include "window_manager.h"
#include "friends_and_clan_lists.h"
#include "online_player_status_texts.h"

// Starts the online task that the friends list needs, or starts it again if it has finished or
// failed. Returns the task or NONE.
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

// Starts the online task that keeps a controller's friends list; the task or NONE.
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

// Copies the friends that the task of online_friends_enumerate knows by now, and returns how many.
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
void online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_)
{
	XONLINE_FRIEND copy = *friend_;

	copy.dwFriendState &= XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST;
	if (online_logon_connected())
		XOnlineFriendsRemove(controller_index, &copy);
}

// Answers a friend request with an e_friend_request_answer.
// @retail 0x8ce40
void online_friends_answer_request(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer)
{
	XONLINE_FRIEND copy = *friend_;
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

// @retail 0x8ceb0
dword online_friend_get_flags(const XONLINE_FRIEND *friend_)
{
	return online_friend_state_get_flags(friend_->dwFriendState, friend_->dwTitleID);
}

// @retail 0x8cec0
void online_friend_copy(const XONLINE_FRIEND *friend_, s_online_friend *result)
{
	result->xuid = friend_->xuid;
	result->flags = online_friend_get_flags(friend_);
	result->session_id = friend_->sessionID;
	result->title_id = friend_->dwTitleID;
	result->unknown1c = false;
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

	if (flags & (1 << _friend_flag_online_bit))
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

/* the current game session while it is live, or null */
static inline c_network_game_session *online_session_get_live(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long state = session->state;
		if (state && SESSION_STATE_IS_LIVE(state))
			result = session;
	}
	return result;
}

static inline s_session_id *online_session_get_listing_id_of(c_network_game_session *session)
{
	s_session_id *result = 0;
	if (session->has_listing_id)
		result = &session->listing_id;
	return result;
}

static inline s_session_id *online_session_get_listing_id(void)
{
	s_session_id *result = 0;
	c_network_game_session *session = online_session_get_live();
	if (session)
		result = online_session_get_listing_id_of(session);
	return result;
}

/* The identifier under which the current session is listed online, or null when it is not. Split in two, with
   optimization switched off for the first part, to match the original's code. */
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

/* Invites a friend to the current game session. When connected, the original dereferences a null pointer
   if there is no live session with a listing identifier. */
// @retail 0x8cfe0
void online_friends_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_)
{
	if (online_logon_connected())
	{
		XNKID *session_id = (XNKID *)friend_invite_get_current_session_id();
		XOnlineFriendsGameInvite(controller_index, *session_id, 1, friend_);
	}
}

// Answers a game invite of a friend who is online with an e_game_invite_answer. The last one only removes the
// invite.
// @retail 0x8d050
void online_friends_answer_game_invite(DWORD controller_index, const XONLINE_FRIEND *friend_, long answer)
{
	XONLINE_GAMEINVITE_ANSWER_TYPE answers[k_game_invite_answer_count] = { XONLINE_GAMEINVITE_YES,
		XONLINE_GAMEINVITE_NO, XONLINE_GAMEINVITE_REMOVE };

	if (online_logon_connected() && (friend_->dwFriendState & XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE) &&
		(friend_->dwFriendState & XONLINE_FRIENDSTATE_FLAG_ONLINE))
		XOnlineFriendsAnswerGameInvite(controller_index, (XONLINE_FRIEND *)friend_, answers[answer]);
}

/* a game invite as the game keeps it */
#pragma pack(push, 1)
struct s_online_game_invite
{
	XUID xuid;
	char gamertag[XONLINE_GAMERTAG_SIZE];
	dword unknown1c;
	FILETIME time;
	XNKID session_id;
	DWORD title_id;
};
#pragma pack(pop)

/* the screens that wait for an online task */
class c_online_task_screen;

/* Answers a game invite, also of someone who is no friend, through an online task that a screen waits for. The
   answer is an e_game_invite_answer, of which the last one means never again. */
// @retail 0x8d0b0
void online_game_invite_answer(DWORD controller_index, const s_online_game_invite *invite, long answer)
{
	XONLINE_PEER_ANSWER_TYPE answers[k_game_invite_answer_count] = { XONLINE_PEER_ANSWER_YES, XONLINE_PEER_ANSWER_NO,
		XONLINE_PEER_ANSWER_NEVER };

	if (online_logon_connected())
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			XONLINE_GAMEINVITE_ANSWER_INFO info;
			info.dwTitleID = invite->title_id;
			info.GameInviteTime = invite->time;
			info.SessionID = invite->session_id;
			strncpy(info.szInvitingUserGamertag, invite->gamertag, XONLINE_GAMERTAG_SIZE);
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

// @retail 0x8d190
bool online_friend_is_in_this_title(const XONLINE_FRIEND *friend_)
{
	return online_title_is_this_title(friend_->dwTitleID);
}

// Gets the name of the game a friend is in, in the console's language; empty when the friend is not online.
// @retail 0x8d1a0
void online_friend_get_title_name(const XONLINE_FRIEND *friend_, wchar_t *name, short name_length)
{
	name[0] = 0;
	if ((online_friend_get_flags(friend_) & (1 << _friend_flag_online_bit)) && online_logon_connected())
	{
		if (FAILED(XOnlineFriendsGetTitleName(friend_->dwTitleID, XGetLanguage(), name_length, name)))
			name[0] = 0;
	}
}

// Makes a friend record with only the identifier and the gamertag of an account.
// @retail 0x8d1f0
void online_friend_from_user(XONLINE_FRIEND *friend_, const XONLINE_USER *user)
{
	memset(friend_, 0, sizeof(*friend_));
	friend_->xuid = user->xuid;
	char *gamertag = friend_->szGamertag;
	strncpy(gamertag, user->szGamertag, XONLINE_GAMERTAG_SIZE);
	gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
}

// Reads the presence (s_online_presence) of an online friend in this title while connected. A longer record with
// the same signature still tells the time and the state, but no lobby privacy and multiplayer mode.
// @retail 0x8d230
bool online_friend_get_presence_status(const XONLINE_FRIEND *friend_, s_friend_presence_status *status)
{
	bool result = false;
	memset(status, 0, sizeof(*status));
	if ((online_friend_state_get_flags(friend_->dwFriendState, friend_->dwTitleID) & (1 << _friend_flag_online_bit)) &&
		online_logon_connected() && XOnlineTitleIdIsSameTitle(friend_->dwTitleID) &&
		friend_->StateDataSize >= (long)sizeof(s_online_presence))
	{
		const byte *data = friend_->StateData;
		long signature = k_online_presence_signature;
		if (!memcmp(data, &signature, sizeof(word)))
		{
			// The reverse of ENCODE_MINUTES in online_logon.cpp: codes from k_presence_first_session_time on are
			// the minutes of the session. Each code gives the end of its interval of one minute up to an hour,
			// of five up to three hours and of ten up to ten hours.
			byte time = friend_->StateData[2];
			result = true;
			if (time <= 59)
				status->elapsed_minutes = (word)time + 1;
			else if (time >= 60 && time <= 83)
				status->elapsed_minutes = ((word)time - 47) * 5;
			else if (time >= 84 && time <= 125)
				status->elapsed_minutes = ((word)time - 65) * 10;
			else if (time == 126)
				status->elapsed_minutes = 600;
			else if (time >= 127 && time <= 186)
				status->session_minutes = (word)time - 126;
			else if (time >= 187 && time <= 210)
				status->session_minutes = ((word)time - 174) * 5;
			else if (time >= 211 && time <= 252)
				status->session_minutes = ((word)time - 192) * 10;
			else
				status->session_minutes = 600;
			byte flags = friend_->StateData[3];
			if (flags & k_presence_in_game_flag)
				status->state = (flags & k_presence_multiplayer_flag) ? _friend_presence_in_multiplayer :
					_friend_presence_in_campaign;
			else if (flags & k_presence_unused_state_2_flag)
				status->state = (flags & k_presence_unused_state_3_flag) ? _friend_presence_unused_4 : _friend_presence_unused_2;
			else if (flags & k_presence_unused_state_3_flag)
				status->state = _friend_presence_unused_3;
			else
				status->state = _friend_presence_in_menus;
			if (friend_->StateDataSize == (long)sizeof(s_online_presence))
			{
				status->lobby_privacy = (*(const dword *)data >> 28) & 3;
				status->multiplayer_mode = *(const dword *)data >> 30;
			}
		}
	}
	return result;
}
