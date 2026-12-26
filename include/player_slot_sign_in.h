/* Each controller keeps a profile and an optional online user for sign-in.
   The slot tracks the pending sign-in or sign-out until the online task finishes. */

#ifndef PLAYER_SLOT_SIGN_IN_H
#define PLAYER_SLOT_SIGN_IN_H

#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "globals.h"

/* What a slot waits for (s_player_slot_profile::task_type). */
enum e_player_slot_task
{
	_player_slot_task_none = 0,
	_player_slot_task_sign_in,
	_player_slot_task_sign_out
};

/* True means the change finished immediately. A missing profile and all online task completions
   report false, including a successful logon. */
typedef void (__stdcall *player_sign_in_callback)(long player, bool succeeded_immediately);

/* The controller's pending choice of profile and online user. Signing in copies them to the slot. */
struct s_player_slot_profile
{
	s_player_slot_profile();

	/* Clears the pending choice and assigns this record to a controller. */
	void initialize(long player);

	/* Loads settings without signing in. NONE loads Guest, but sign_in requires a file index.
	   A failed load leaves the file index alone. */
	void set_profile_index(long profile_index);

	/* On a successful load, applies the profile locally and remembers or clears its gamertag. */
	void set_profile(long profile_index);

	/* Asks for confirmation before signing out and keeps the callback for the result. */
	void show_dialog(player_sign_in_callback callback, long dialog_id);

	/* Signs in locally or starts an online logon. A missing file index fails immediately. */
	void sign_in(player_sign_in_callback callback);

	/* Leaves the request pending while a dialog is open. Otherwise stops voice and tries to start
	   logon. If no task starts, calls sign_in_failed. */
	void sign_in_live();

	/* Restarts voice, clears the task and reports false. */
	void sign_in_failed();

	/* An open dialog blocks online sign-out. When logged on with at most one signed-in slot,
	   signs everyone out. If removing a single user returns no task, there is no callback. */
	void sign_out();

	/* Signs out the slot and its guests and restarts voice, even after cancellation. */
	void signed_out();

	/* Applies the profile and online user or signs out the slot and its guests. */
	void task_succeeded();

	/* Sets the waiting screen title and description for sign-in or sign-out. */
	void show_task_text(class c_online_task_screen *screen);

	long player;  /* Controller index assigned by initialize. */
	long profile_index;  /* Saved file index, or NONE. */
	s_player_profile_settings settings;
	XONLINE_USER user;
	dword unused258;                /* cleared and never read */
	player_sign_in_callback callback;
	long task_type;                 /* an e_player_slot_task */
};

/* The sign-in screens read these flags and the pending choice in s_player_slot_view. */
struct s_player_slot_sign_in_view
{
	dword flags0 : 4;  /* Controller, two memory units and voice. */
	dword signed_in : 1;
	dword live : 1;
	dword : 26;
	byte unknown004[0x208 - 0x4];
	s_player_slot_profile sign_in_profile;
	byte unknown46c[sizeof(s_player_slot) - 0x46c];
};

/* The network session screen checks this slot for an assigned session user. NONE means absent. */
struct s_player_slot_view_04
{
	byte slot_flags[4];
	long session_user_index;
	byte unknown08[sizeof(s_player_slot) - 8];
};

/* Returns the pending choice for a controller index from 0 through 3. */
inline s_player_slot_profile *player_slot_profile_get(long player)
{
	return &((s_player_slot_sign_in_view *)g_player_slots)[player].sign_in_profile;
}

/* Start at zero. Unlike player_slot_iterate_next, this returns NONE for NONE or the last controller. */
inline long next_controller_index(long index)
{
	long next = NONE;

	if (index >= 0 && index < (long)k_maximum_gamepads - 1)
	{
		next = index + 1;
	}
	return next;
}

/* Gamertag comparisons are case-sensitive. */
bool __fastcall gamertag_is_equal(char const *first_gamertag, char const *second_gamertag);

/* When the waiting screen closes during a change of logon users, fail a pending sign-in or finish
   a pending sign-out. profile_argument points to the controller's s_player_slot_profile. */
void __fastcall player_slot_on_task_close(void *profile_argument);

#endif
