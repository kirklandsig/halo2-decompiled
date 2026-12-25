/* A friend of an online account as the game keeps it, and the function that makes one from the friend that
   the online service gives. */

#ifndef ONLINE_FRIENDS_H
#define ONLINE_FRIENDS_H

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
struct s_friend_presence_status;

/* Starts the online task (type 2) that the friends list needs, or starts it again if it has finished or
   failed. Returns the task or NONE. */
long __fastcall online_friends_startup(void);

/* Starts the online task (type 3) that keeps a controller's friends list; the task or NONE. */
long __fastcall online_friends_enumerate(DWORD controller_index);

/* Copies the friends that the task of online_friends_enumerate knows by now, and returns how many. */
short __fastcall online_friends_get_latest(long task_index, XONLINE_FRIEND *friends);

/* Takes a friend off the list. Of the friend's state only the flag for a received request is sent. */
void __fastcall online_friends_remove(DWORD controller_index, const XONLINE_FRIEND *friend_);

/* Answers a friend request: 0 no, 1 yes, any other value blocks the sender. */
void __fastcall online_friends_answer_request(
	DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);

dword __fastcall online_friend_get_flags(const XONLINE_FRIEND *friend_);

/* Turns the game's friend flags back into a friend's state. Flag 0x400, an invite to a clan, counts as a
   received friend request here. */
DWORD __fastcall online_friend_flags_get_state(dword flags);

/* Invites a friend to the current game session. When connected, the original dereferences a null pointer
   if there is no live session with a listing identifier. */
void __fastcall online_friends_game_invite(DWORD controller_index, XONLINE_FRIEND *friend_);

/* Answers a game invite of a friend who is online: 0 yes, 1 no, 2 removes the invite. */
void __fastcall online_friends_answer_game_invite(
	DWORD controller_index, const XONLINE_FRIEND *friend_, long answer);

/* Answers a game invite, also of someone who is no friend, through an online task (type 37) that a screen
   waits for: 0 yes, 1 no, 2 never again. */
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
