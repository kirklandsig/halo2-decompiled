/* Each controller keeps a profile and an optional online user for sign-in.
   The slot can remember a sign-in or sign-out even without a running task. */

#ifndef PLAYER_SLOT_SIGN_IN_H
#define PLAYER_SLOT_SIGN_IN_H

#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "globals.h"

/* The operation recorded in s_player_slot_profile::task_type. */
enum e_player_slot_task
{
	_player_slot_task_none = 0,
	_player_slot_task_sign_in,
	_player_slot_task_sign_out
};

/* True means the change finished immediately. Sign-in reports false if the file index is NONE,
   even for Guest. All online task completions report false, including a successful logon. */
typedef void (__stdcall *player_sign_in_callback)(long controller_index, bool succeeded_immediately);

/* The controller's pending choice of profile and online user.
   Local sign-in copies the profile to the slot. Successful online sign-in also copies the user. */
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
	   An open or queued dialog leaves online sign-in pending with the callback saved. */
	void sign_in(player_sign_in_callback callback);

	/* Tries to add the user to a new or existing online logon. A busy dialog channel leaves
	   the request pending. Otherwise it stops voice and calls sign_in_failed if it gets no task. */
	void sign_in_live();

	/* Ends sign-in, tries to restart voice and reports false. The online task can stay open. */
	void sign_in_failed();

	/* Signs out locally or requests online removal. A busy dialog channel blocks removal.
	   While logged on, online sign-out signs everyone out if at most one slot is signed in,
	   counting offline players. Local and full sign-out report true.
	   Removal without a task skips the callback and can end the logon.
	   Both removal without a task and full sign-out leave task_type set to sign-out. */
	void sign_out();

	/* Signs out the slot and its guests, tries to restart voice and reports false,
	   even on early closure of the waiting screen. */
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

/* The sign-in screens use the controller flags, session user index and pending sign-in choice.
   The full view in player_slots.h also exposes the active profile. */
struct s_player_slot_sign_in_view
{
	dword connected : 1;
	dword first_memory_unit : 1;  /* A memory card is mounted in the controller's first slot. */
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
