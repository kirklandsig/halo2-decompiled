/* A friend of an online account as the game keeps it, and the function that makes one from the friend that
   the online service gives. */

#ifndef ONLINE_FRIENDS_H
#define ONLINE_FRIENDS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* flags are the friend flags explained at online_friend_state_get_flags. online_friend_copy does not fill
   unknown1d. */
#pragma pack(push, 1)
struct s_online_friend
{
	XUID xuid;
	dword flags;
	XNKID session_id;
	DWORD title_id;
	bool unknown1c;
	byte unknown1d[0x40 - 0x1d];
};
#pragma pack(pop)

void online_friend_copy(const XONLINE_FRIEND *friend_, s_online_friend *result);

struct s_online_game_invite;
/* What a friend does in this game. state is one of the six states that online_presence_build packs: 1 is the
   menus, 5 the campaign and 6 a multiplayer game. Of the two times only one is set, the other is 0. */
struct s_friend_presence_status
{
	long state;
	dword lobby_privacy;
	dword multiplayer_mode;
	word elapsed_minutes;
	word session_minutes;
};
CHECK_SIZE(s_friend_presence_status, 0x10);
CHECK_OFFSET(s_friend_presence_status, state, 0x0);
CHECK_OFFSET(s_friend_presence_status, lobby_privacy, 0x4);
CHECK_OFFSET(s_friend_presence_status, multiplayer_mode, 0x8);
CHECK_OFFSET(s_friend_presence_status, elapsed_minutes, 0xc);
CHECK_OFFSET(s_friend_presence_status, session_minutes, 0xe);

/* Starts the online task (type 2) that the friends list needs, or starts it again if it has finished or
   failed. Returns the task or NONE. */
long __fastcall online_friends_startup(void);

/* Starts the online task (type 3) that keeps a controller's friends list; the task or NONE. */
long __fastcall online_friends_enumerate(DWORD controller_index);

/* Copies the friends that the task of online_friends_enumerate knows by now, and returns how many. */
short __fastcall online_friends_get_latest(long task_index, XONLINE_FRIEND *friends);

/* Takes a friend off the list. Of the friend's state only the flag for a received request is sent. */
void __fastcall online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_);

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

void __fastcall online_friends_answer_request(
	DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);

dword __fastcall online_friend_get_flags(const XONLINE_FRIEND *friend_);

/* Turns the game's friend flags back into a friend's state. An invite to a clan counts as a received friend
   request here. */
DWORD __fastcall online_friend_flags_get_state(dword flags);

/* Invites a friend to the current game session. When connected, the original dereferences a null pointer
   if there is no live session with a listing identifier. */
void __fastcall online_friends_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_);

/* Answers a game invite of a friend who is online with an e_game_invite_answer. The last one only removes the
   invite. */
void __fastcall online_friends_answer_game_invite(
	DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);

/* Answers a game invite, also of someone who is no friend, through an online task that a screen waits for. The
   answer is an e_game_invite_answer, of which the last one means never again. */
void __fastcall online_game_invite_answer(
	DWORD controller_index, const s_online_game_invite *invite, long answer);

bool __fastcall online_friend_is_in_this_title(const XONLINE_FRIEND *friend_);

/* Gets the name of the game a friend is in, in the console's language; empty when the friend is not
   online. */
void __fastcall online_friend_get_title_name(const XONLINE_FRIEND *friend_, wchar_t *name, short name_length);

/* Makes a friend record with only the identifier and the gamertag of an account. */
void __fastcall online_friend_from_user(XONLINE_FRIEND *friend_, const XONLINE_USER *user);

/* Reads presence for an online friend in this title while connected. At least four bytes starting with
   0xfcf1 are required. Only an exact four-byte record supplies lobby privacy and multiplayer mode. */
bool __fastcall online_friend_get_presence_status(
	const XONLINE_FRIEND *friend_, s_friend_presence_status *status);

#endif
