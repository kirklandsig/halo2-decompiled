/* Each of the four controllers has a 0xc70-byte slot in g_player_slots. It holds the signed-in
   profile, the network session user and any online account and clan details. */

#ifndef PLAYER_SLOTS_H
#define PLAYER_SLOTS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "player_slot_online_status.h"
#include "player_slot_sign_in.h"

#define k_player_slot_count 4

/* Iteration starts at slot 0 after NONE and returns NONE after the last slot. */
long player_slot_iterate_next(long index);

/* The slot stores the 0x1e0 bytes of s_player_profile_settings as raw words for copying and comparison. */
struct s_player_profile
{
	dword data[0x78];
};
typedef char assert_player_profile_size[(sizeof(s_player_profile) == 0x1e0) ? 1 : -1];

/* The clan record occupies 0x6a2 bytes at offset 0x4e0. A zero xuid means no clan. */
#pragma pack(push, 2)
struct s_player_identity
{
	unsigned __int64 xuid;
	byte data[0x6a2 - 8];
};
#pragma pack(pop)
typedef char assert_player_identity_size[(sizeof(s_player_identity) == 0x6a2) ? 1 : -1];

/* These masks select bits in s_player_slot_view::flags at offset zero. */
enum e_player_slot_flags
{
	/* The slot holds a profile. */
	_player_slot_flag_signed_in = 0x10,
	/* The profile changed during a game and has yet to be saved. */
	_player_slot_flag_profile_unsaved = 0x40
};

struct s_player_slot_view
{
	s_player_slot_view();

	union
	{
		dword flags;
		struct
		{
			dword : 4;
			dword signed_in : 1;
			dword live : 1;
			dword profile_unsaved : 1;
		};
	};
	/* The index is NONE until the slot adds a network session user. */
	long session_user_index;
	/* The session user can switch from a local ID to an online ID. */
	XUID xuid;
	byte unknown14[4];
	s_player_profile profile;
	union
	{
		/* NONE means the profile has no file index. */
		long profile_index;
		struct
		{
			dword : 21;
			/* Bit 21 marks a built-in profile held in memory when the index is valid. */
			dword profile_index_flag : 1;
		};
	};
	long team;
	byte unknown200[0x208 - 0x200];
	s_player_slot_profile sign_in_profile;
	byte unknown46c[0x470 - 0x46c];
	XONLINE_USER user;
	s_player_identity identity;
	/* This record holds the user's membership details for the clan above. */
	s_player_slot_blockb82 online_status;
	/* The first task looks up the clan and the second looks up its members. Each is NONE when idle. */
	long live_task;
	long live_task2;
	byte unknownc1c[0xc70 - 0xc1c];
};
typedef char assert_player_slot_view_size[(sizeof(s_player_slot_view) == 0xc70) ? 1 : -1];
typedef char assert_player_slot_view_profile[(offsetof(s_player_slot_view, profile) == 0x18) ? 1 : -1];
typedef char assert_player_slot_view_profile_index[(offsetof(s_player_slot_view, profile_index) == 0x1f8) ? 1 : -1];
typedef char assert_player_slot_view_team[(offsetof(s_player_slot_view, team) == 0x1fc) ? 1 : -1];
typedef char assert_player_slot_view_sign_in_profile[(offsetof(s_player_slot_view, sign_in_profile) == 0x208) ? 1 : -1];
typedef char assert_player_slot_view_user[(offsetof(s_player_slot_view, user) == 0x470) ? 1 : -1];
typedef char assert_player_slot_view_identity[(offsetof(s_player_slot_view, identity) == 0x4e0) ? 1 : -1];
typedef char assert_player_slot_view_online_status[(offsetof(s_player_slot_view, online_status) == 0xb82) ? 1 : -1];
typedef char assert_player_slot_view_live_task[(offsetof(s_player_slot_view, live_task) == 0xc14) ? 1 : -1];

/* Counts every slot with a signed-in profile, including offline players and guests. */
short __fastcall player_slot_count_active(void);

short __fastcall player_slot_count_signed_in_non_guests(void);

/* Returns the first signed-in slot or NONE. Only mode 1 skips guests. */
long __fastcall player_slot_find_signed_in(long mode);

/* Copies the profile and file index. A slot index of NONE or a signed-out slot yields zeros and NONE. */
void __fastcall player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* Only signed-in slots count. Built-in profiles held in memory never count as in use. */
bool __fastcall player_slot_profile_in_use(long profile_index);

long __fastcall player_slot_get_team(long index);

/* Either a clan lookup or a member lookup keeps the slot busy. */
bool __fastcall player_slot_live_tasks_pending(long index);

/* Copies the clan record. A zero clan ID clears the output and returns false. */
bool __fastcall player_slot_get_identity(long index, s_player_identity *identity);

#endif
