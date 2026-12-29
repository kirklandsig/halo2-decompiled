/* Xbox Live friends, their current games and the invitations and requests players exchange. */

#ifndef ONLINE_FRIENDS_H
#define ONLINE_FRIENDS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* An answer to a friend request (online_friends_answer_request). */
enum e_friend_request_answer
{
	_friend_request_answer_no,
	_friend_request_answer_yes,
	_friend_request_answer_block
};

/* An answer to a game invite. */
enum e_game_invite_answer
{
	_game_invite_answer_yes,
	_game_invite_answer_no,
	_game_invite_answer_never,

	k_game_invite_answer_count
};

/* The friends list uses this temporary copy of a service record to get the game flags and session. */
#pragma pack(push, 1)
struct s_online_friend
{
	XUID xuid;
	dword flags; /* e_friend_flag_bit */
	XNKID session_id;
	DWORD title_id;
	/* Neither caller reads this byte, where XONLINE_PRESENCE holds StateDataSize. */
	bool unused_flag; /* online_friend_copy clears this and leaves the rest untouched. */
	byte unknown1d[0x40 - 0x1d];
};
#pragma pack(pop)

/* What a friend is doing and for how long. online_friend_get_presence_status fills it from the friend's presence
   record (s_online_presence in online_presence.h). The player menu decodes the activity, lobby and game mode using
   online_player_status_texts.h.
   The time byte of the presence record gives the upper end of an interval, from 1 to 600 minutes, for either the
   activity or the session. The other duration stays zero. The menu reads both as signed shorts in
   y_menu_format_elapsed_time. */
struct s_friend_presence_status
{
	long state;              /* the activity, such as _friend_presence_in_menus */
	dword lobby_privacy;     /* such as _friend_lobby_open */
	dword multiplayer_mode;  /* such as _friend_plays_in_open_hopper */
	word elapsed_minutes;    /* in the activity */
	word session_minutes;
};
CHECK_SIZE(s_friend_presence_status, 0x10);
CHECK_OFFSET(s_friend_presence_status, state, 0x0);
CHECK_OFFSET(s_friend_presence_status, lobby_privacy, 0x4);
CHECK_OFFSET(s_friend_presence_status, multiplayer_mode, 0x8);
CHECK_OFFSET(s_friend_presence_status, elapsed_minutes, 0xc);
CHECK_OFFSET(s_friend_presence_status, session_minutes, 0xe);

/* Copies identity, game and session and translates the service state to friend flags. */
void online_friend_copy(const XONLINE_FRIEND *friend_record, s_online_friend *result);

/* Returns the shared friends task, restarting it if finished or failed. Returns NONE on startup failure. */
long __fastcall online_friends_startup(void);

/* Starts watching one controller's friends list and returns the task index or NONE. */
long __fastcall online_friends_enumerate(DWORD controller_index);

/* Copies the friends found so far, up to MAX_FRIENDS, and returns their count. task_index is the task that
   online_friends_enumerate returned. Returns zero until connected with results. */
short __fastcall online_friends_get_latest(long task_index, XONLINE_FRIEND *friends);

/* Removes a friend only while connected. Of the friend's state only the received request flag is sent. */
void __fastcall online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_record);

/* Answers a friend request (e_friend_request_answer) while connected. Any answer other than yes or no blocks
   further requests. */
void __fastcall online_friends_answer_request(
	DWORD controller_index, const XONLINE_FRIEND *friend_record, long answer);

/* Gets the flags of the friends list (e_friend_flag_bit) from the friend's service state and title. */
dword __fastcall online_friend_get_flags(const XONLINE_FRIEND *friend_record);

/* Turns the game's friend flags back into a friend's state. An invite to a clan counts as a received friend
   request here. */
DWORD __fastcall online_friend_flags_get_state(dword flags);

/* Takes back the invitation to the party's session that the user sent to a friend. Does nothing while disconnected.
   Without a live session that has a listing ID, the session lookup gives a null pointer that this dereferences. */
void __fastcall online_friends_cancel_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_record);

/* Answers a game invitation from an online friend (e_game_invite_answer). Does nothing without a connection or an
   invitation on record. Here _game_invite_answer_never sends XONLINE_GAMEINVITE_REMOVE as the answer. */
void __fastcall online_friends_answer_game_invite(
	DWORD controller_index, const XONLINE_FRIEND *friend_record, long answer);

/* Answers an invitation even from outside the friends list. Opens a wait screen if the task starts.
   Here _game_invite_answer_never blocks future invitations. */
void __fastcall online_game_invite_answer(
	DWORD controller_index, const XONLINE_FRIEND *invite, long answer);

/* Tells whether the friend's title is this game. Tests the title ID alone, even for an offline friend. */
bool __fastcall online_friend_is_in_this_title(const XONLINE_FRIEND *friend_record);

/* Looks up the game in the console language. name_length is the buffer capacity in wide characters.
   Leaves name empty on failure, while disconnected or if the friend is offline. */
void __fastcall online_friend_get_title_name(const XONLINE_FRIEND *friend_record, wchar_t *name, short name_length);

/* Makes a friend record with only the identifier and the gamertag of an account. */
void __fastcall online_friend_from_user(XONLINE_FRIEND *friend_record, const XONLINE_USER *user);

/* Reads the friend's activity and the time spent in it into status, which is cleared first. Returns true while
   connected, for a friend online in a game of this publisher whose record has at least four bytes and the presence
   signature. Only the four-byte format supplies privacy and multiplayer mode. */
bool __fastcall online_friend_get_presence_status(
	const XONLINE_FRIEND *friend_record, s_friend_presence_status *status);

#endif
