/* Signing a local player slot in and out, with a player profile and with an online user
   (player_slot_sign_in.cpp). */
#ifndef PLAYER_SLOT_SIGN_IN_H
#define PLAYER_SLOT_SIGN_IN_H

#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "globals.h"

/* Is called with the player slot and whether it has signed in. */
typedef void (__stdcall *player_sign_in_callback)(long player, bool signed_in);

/* The profile and online user a player slot signs in with (0x264 bytes, at +0x208 of the slot). */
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
	dword value258;
	player_sign_in_callback callback;
	/* the online task that is running: 1 signs in, 2 signs out */
	long task_type;
};

/* The fields of a player slot that signing in uses. */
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

/* The session user of a player slot, NONE when no player has the slot. */
struct s_player_slot_view_04
{
	byte unknown00[4];
	long session_user_index;
	byte unknown08[0xc70 - 8];
};

/* Returns the sign-in profile of a player slot. */
inline s_player_slot_profile *player_slot_profile_get(long player)
{
	return &((s_player_slot_sign_in_view *)g_player_slots)[player].profile;
}

/* Returns the controller after a controller, or NONE after the last and for NONE. */
inline long next_controller_index(long index)
{
	long next = NONE;

	if (index >= 0 && index < 3)
	{
		next = index + 1;
	}
	return next;
}

#endif
