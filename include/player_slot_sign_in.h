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

/* True means the change finished immediately. Sign-in reports false if the file index is NONE,
   even for Guest. All online task completions report false, including a successful logon. */
typedef void (__stdcall *player_sign_in_callback)(long controller_index, bool succeeded_immediately);

/* The controller's pending choice of profile and online user. Signing in copies them to the slot. */
struct s_player_slot_profile
{
	s_player_slot_profile();

	/* Clears the pending choice and assigns this record to a controller. */
	void initialize(long controller_index);

	/* Loads settings without signing in. NONE loads Guest, but sign_in requires a file index.
	   A failed load leaves the file index alone. */
	void set_profile_index(long profile_index);

	/* Signs the slot in locally with a saved profile or with Guest for NONE.
	   For a non-default profile with a file index, it remembers the online user's gamertag
	   or clears it if there is no user ID. A failed load leaves the active profile unchanged
	   but can repair the name, subtitles and appearance in the pending settings. */
	void set_profile(long profile_index);

	/* Asks for confirmation before signing out and keeps the callback for the result. */
	void show_dialog(player_sign_in_callback callback, long dialog_id);

	/* Signs in locally or requests online sign-in. A missing file index fails immediately.
	   An open dialog leaves the online request pending. */
	void sign_in(player_sign_in_callback callback);

	/* Tries to start the online logon. While a dialog is open nothing starts and the request stays pending.
	   Otherwise it stops voice and asks to add the user. If that request returns no task,
	   it calls sign_in_failed. */
	void sign_in_live();

	/* Restarts voice, clears the task and reports false. */
	void sign_in_failed();

	/* Signs the slot out locally or requests removal of its online user. An open dialog blocks
	   online sign-out. When logged on with at most one signed-in slot, the online path signs
	   everyone out. Local sign-out and signing everyone out pass true to the callback if one is set.
	   If removing a single user returns no task, there is no callback. */
	void sign_out();

	/* Signs out the slot and its guests, restarts voice and passes false to the callback, even after
	   cancellation. */
	void signed_out();

	/* Completes the pending task: applies the profile and online user, or signs out the slot and
	   its guests. */
	void task_succeeded();

	/* Sets the waiting screen title and description for sign-in or sign-out. */
	void show_task_text(class c_online_task_screen *screen);

	long controller_index;  /* Controller index assigned by initialize. */
	long profile_index;  /* Saved file index, or NONE. */
	s_player_profile_settings settings;
	XONLINE_USER user;
	dword unused258;                /* cleared and never read */
	player_sign_in_callback callback;
	long task_type;                 /* an e_player_slot_task */
};

/* The sign-in screens use only the flags, session user and pending choice of s_player_slot_view.
   The full view in player_slots.h embeds s_player_slot_profile. */
struct s_player_slot_sign_in_view
{
	dword connected : 1;
	dword first_memory_unit : 1;  /* A memory card is present in the controller's first slot. */
	dword second_memory_unit : 1;
	dword can_talk : 1;
	dword signed_in : 1;
	dword live : 1;
	dword : 26;
	long session_user_index;  /* NONE until a session user is assigned. */
	byte skipped_session_and_profile_data[0x208 - 0x8];
	s_player_slot_profile sign_in_profile;
	// Presence describes the player's activity to friends.
	byte skipped_online_and_presence_data[sizeof(s_player_slot) - 0x46c];
};

CHECK_SIZE(s_player_slot_sign_in_view, sizeof(s_player_slot));
CHECK_OFFSET(s_player_slot_sign_in_view, sign_in_profile, 0x208);

/* Returns the pending choice for a controller index from 0 through 3. */
inline s_player_slot_profile *player_slot_profile_get(long controller_index)
{
	return &((s_player_slot_sign_in_view *)g_player_slots)[controller_index].sign_in_profile;
}

/* Gives the controller after index for a walk that starts at zero. Unlike player_slot_iterate_next,
   this returns NONE for NONE as well as for the last controller. */
inline long next_controller_index(long index)
{
	long next = NONE;

	if (index >= 0 && index < (long)k_maximum_gamepads - 1)
	{
		next = index + 1;
	}
	return next;
}

/* Tells whether two gamertags are the same, including upper and lower case. */
bool __fastcall gamertag_is_equal(char const *first_gamertag, char const *second_gamertag);

/* Fails a pending sign-in or finishes a pending sign-out when the waiting screen closes during a change
   of logon users. profile_argument points to the controller's s_player_slot_profile. */
void __fastcall player_slot_on_task_close(void *profile_argument);

#endif
