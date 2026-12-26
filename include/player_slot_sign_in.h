/* Each controller keeps a profile and an optional online user for sign-in.
   The slot tracks the pending sign-in or sign-out until the online task finishes. */
#ifndef PLAYER_SLOT_SIGN_IN_H
#define PLAYER_SLOT_SIGN_IN_H

#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "globals.h"

/* Only an immediate local sign-in or sign-out reports a local change. */
typedef void (__stdcall *player_sign_in_callback)(long player, bool is_local_change);

/* What a slot waits for (s_player_slot_profile::task_type). */
enum e_player_slot_task
{
	_player_slot_task_none = 0,
	_player_slot_task_sign_in,
	_player_slot_task_sign_out
};

/* The sign-in data occupies 0x264 bytes at offset 0x208 in the slot. */
struct s_player_slot_profile
{
	s_player_slot_profile();

	void initialize(long player);
	void set_profile_index(long profile_index);
	void set_profile(long profile_index);
	void show_dialog(player_sign_in_callback callback, long dialog_id);
	void sign_in(player_sign_in_callback callback);
	void sign_in_live();
	void sign_in_failed();
	void sign_out();
	void signed_out();
	void task_succeeded();
	void show_task_text(class c_online_task_screen *screen);

	long player;
	long profile_index;
	s_player_profile_settings settings;
	XONLINE_USER user;
	dword unused258;                /* cleared and never read */
	player_sign_in_callback callback;
	long task_type;                 /* an e_player_slot_task */
};

/* Bit 4 marks a signed-in profile and bit 5 marks an online user. */
struct s_player_slot_sign_in_view
{
	dword flags0 : 4;
	dword signed_in : 1;
	dword live : 1;
	dword : 26;
	byte unknown004[0x208 - 0x4];
	s_player_slot_profile profile;
	byte unknown46c[0xc70 - 0x46c];
};

/* The session user index is NONE when the slot has no session user. */
struct s_player_slot_view_04
{
	byte unknown00[4];
	long session_user_index;
	byte unknown08[0xc70 - 8];
};

inline s_player_slot_profile *player_slot_profile_get(long player)
{
	return &((s_player_slot_sign_in_view *)g_player_slots)[player].profile;
}

/* Returns the next controller index, or NONE for any input outside 0 through 2. */
inline long next_controller_index(long index)
{
	long next = NONE;

	if (index >= 0 && index < 3)
	{
		next = index + 1;
	}
	return next;
}

/* Gamertag comparisons are case-sensitive. */
bool __fastcall gamertag_is_equal(char const *a, char const *b);

/* When the waiting screen closes with a task still pending, fail a sign-in or finish a sign-out. The
   screen passes the slot's s_player_slot_profile through data. */
void __fastcall player_slot_on_task_close(void *data);

#endif
