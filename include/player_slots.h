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
#include "online_presence.h"
#include "player_slot_sign_in.h"
#include "layout_checks.h"
#include "player_profile_storage.h"
#include "local_clan_info.h"
#include "saved_game_storage.h"

#define k_player_slot_count 4

/* The bits of s_player_slot_view::flags. player_slots_update checks both memory unit bits for connected pads. */
enum e_player_slot_flags
{
	_player_slot_flag_connected = 0x1,          /* a gamepad is plugged in */
	_player_slot_flag_first_memory_unit = 0x2,  /* the gamepad has a memory unit in its first socket */
	_player_slot_flag_second_memory_unit = 0x4,
	_player_slot_flag_can_talk = 0x8,
	/* The slot holds a profile. */
	_player_slot_flag_signed_in = 0x10,
	/* The slot has a user of the online service. */
	_player_slot_flag_live = 0x20,
	/* The profile changed during play. Saving at the end of the game leaves this flag set. */
	_player_slot_flag_profile_unsaved = 0x40
};

/* Whom player_slot_find_signed_in looks for. */
enum e_signed_in_player
{
	_signed_in_player_any = 0,
	_signed_in_player_not_guest
};

/* The first two values of s_player_slot_view::bungienet_user_level. A level is unknown until the request for the
   user's settings ends. Guests and users without a stored setting get the default. */
enum
{
	k_unknown_access_level = 0,
	k_default_access_level = 1
};

/* One controller's slot in g_player_slots. The constructor initializes only sign_in_profile.
   player_slots_initialize clears the slots and signs them out.
   Three other records describe the same bytes. s_player_slot in globals.h supplies the storage and
   exposes the controller flags without the full profile. s_player_slot_sign_in_view in
   player_slot_sign_in.h skips to the pending sign-in choice for the sign-in screens.
   s_slot_update_view in player_slots_update.cpp holds the service's own records for the clan lookup. */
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
	long unknown14;  /* Sign-out stores NONE here. The game never reads it. */
	s_player_profile profile;
	union
	{
		/* NONE means the profile has no file index. */
		long profile_index;
		struct
		{
			dword : k_saved_game_index_builtin_bit;
			/* Bit 21 marks a built-in profile held in memory when the index is valid. */
			dword is_builtin_profile : 1;
		};
	};
	long team;  /* NONE leaves the team unassigned in the session. */
	long handicap;  /* 0 to 3. Each step takes a quarter off the shield limit and damage dealt to others. */
	long bungienet_user_level;  /* Online access level. k_unknown_access_level without an online user. */
	s_player_slot_profile sign_in_profile;
	bool betrayal_limit_reached;
	/* The user has messages that arrived since the online menu was last opened. */
	bool has_new_messages;
	byte unknown46e[0x470 - 0x46e];
	XONLINE_USER user;
	s_local_clan_info clan;
	/* This record holds the user's membership details for the clan above. */
	s_player_clan_roster_entry clan_roster_entry;
	/* The first task looks up the clan and the second looks up its members. Each is NONE when idle. */
	long clan_task;
	long clan_member_task;
	/* Online players use their gamertag, numbered for guests. Offline players use their profile name. */
	word name[k_profile_name_capacity];
	/* What the friends of the online user get to see (player_slot_update_friends_status): the four bytes of an
	   s_online_presence, the XONLINE_FRIENDSTATE flags and the session. friends_status_changed is set until they
	   are sent. */
	s_online_presence presence;
	dword friends_status_flags;
	bool has_session;
	bool friends_status_changed;
	byte session_id[sizeof(XNKID)];  /* Valid while has_session is set. */
	byte unknownc6e[sizeof(s_player_slot) - 0xc6e];
};
CHECK_SIZE(s_player_slot_view, sizeof(s_player_slot));
CHECK_OFFSET(s_player_slot_view, unknown14, 0x14);
CHECK_OFFSET(s_player_slot_view, profile, 0x18);
CHECK_OFFSET(s_player_slot_view, profile_index, 0x1f8);
CHECK_OFFSET(s_player_slot_view, team, 0x1fc);
CHECK_OFFSET(s_player_slot_view, handicap, 0x200);
CHECK_OFFSET(s_player_slot_view, sign_in_profile, 0x208);
CHECK_OFFSET(s_player_slot_view, has_new_messages, 0x46d);
CHECK_OFFSET(s_player_slot_view, user, 0x470);
CHECK_OFFSET(s_player_slot_view, clan, 0x4e0);
CHECK_OFFSET(s_player_slot_view, clan_roster_entry, 0xb82);
CHECK_OFFSET(s_player_slot_view, clan_task, 0xc14);
CHECK_OFFSET(s_player_slot_view, name, 0xc1c);
CHECK_OFFSET(s_player_slot_view, presence, 0xc5c);
CHECK_OFFSET(s_player_slot_view, session_id, 0xc66);

/* Gives the slot after index for a walk over all four. NONE starts the walk at slot zero.
   The last slot ends it with NONE. */
long player_slot_iterate_next(long index);

/* Counts every slot with a signed-in profile, including offline players and guests. */
short __fastcall player_slot_count_active(void);

/* Counts the signed-in slots, including offline players, except those whose stored online user is a guest. */
short __fastcall player_slot_count_signed_in_non_guests(void);

/* Returns the index of the first signed-in slot, or NONE. The mode is an e_signed_in_player and
   tells whether guests count. */
long __fastcall player_slot_find_signed_in(long mode);

/* Copies the profile and file index. A slot index of NONE or a signed-out slot yields zeros and NONE. */
void __fastcall player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* Tells whether a signed-in slot uses the saved profile. Built-in profiles held in memory never count
   as in use. */
bool __fastcall player_slot_profile_in_use(long profile_index);

/* Gets the slot's team, or NONE if it is unassigned. A signed-out slot gives its stored team. */
long __fastcall player_slot_get_team(long index);

/* Tells whether the slot's clan lookup or member lookup is still under way. */
bool __fastcall player_slot_live_tasks_pending(long index);

/* Returns true and copies the clan record if the clan ID is nonzero.
   A zero clan ID clears the output and returns false. */
bool __fastcall player_slot_get_clan(long index, s_local_clan_info *clan);

#endif
