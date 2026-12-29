/* Signs a controller's slot in and out. Each controller has one slot (player_slots.h).
   s_player_slot_profile is the part of it that keeps a profile and an optional online user for sign-in.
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

/* Called when a sign-in or a sign-out ends. succeeded_immediately is true only for a change that finished at once.
   Sign-in reports false if the file index is NONE, even for Guest. All online task completions report false,
   including a successful logon. */
typedef void (__stdcall *player_sign_in_callback)(long controller_index, bool succeeded_immediately);

/* The controller's pending choice of profile and online user.
   Local sign-in copies the profile to the slot. Successful online sign-in also copies the user. */
struct s_player_slot_profile
{
	s_player_slot_profile();

	/* Clears the pending choice and assigns this record to a controller. */
	void initialize(long controller_index);

	/* Loads a saved profile's settings for a later sign_in and leaves the slot as it is. NONE loads Guest, but
	   sign_in requires a file index. A failed load leaves the file index alone. */
	void load_profile(long profile_index);

	/* Loads a saved profile, or Guest for NONE, and puts it into the slot at once, without logging on. That
	   signs in a slot that was signed out. An online slot stays online.
	   For a non-default profile with a file index, it remembers the online user's gamertag
	   or clears it if there is no user ID. A failed load leaves the active profile unchanged
	   but can repair the name, subtitles and appearance in the pending settings. */
	void apply_profile(long profile_index);

	/* Asks the player in the dialog dialog_id (dialog_screens.h) whether to sign out, and keeps the callback for
	   the result. Only a yes signs the slot out. */
	void confirm_sign_out(player_sign_in_callback callback, long dialog_id);

	/* Signs in locally or requests online sign-in. A missing file index fails immediately.
	   If the dialog channel has an open or queued screen, online sign-in does not start.
	   Nothing tries again later.
	   The callback stays saved. */
	void sign_in(player_sign_in_callback callback);

	/* Tries to add the user to a new or existing online logon. If the dialog channel is busy, it does
	   nothing and nothing tries again later. Otherwise it stops voice and calls sign_in_failed if it
	   gets no task. */
	void sign_in_live();

	/* Ends sign-in, tries to restart voice and reports false. The online task can stay open. */
	void sign_in_failed();

	/* Signs out locally or requests online removal. A busy dialog channel blocks removal.
	   While logged on, online sign-out signs everyone out if at most one slot is signed in,
	   counting offline players. Local and full sign-out report true.
	   Removal without a task skips the callback and can end the logon.
	   Both removal without a task and full sign-out leave task_type set to sign-out. */
	void sign_out();

	/* Finishes an online sign-out. Signs out the slot and its guests, tries to restart voice and
	   reports false. A sign-out normally ends here and not in task_succeeded, because the removed user
	   is absent from the logon results. This also runs if the waiting screen closes early while
	   logged on with a change-users task for this controller. */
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
	dword live : 1;  /* The slot is online. Clearing this bit leaves the stored online user in place. */
	dword : 26;
	long session_user_index;  /* NONE until a session user is assigned. */
	byte skipped_session_and_profile_data[0x208 - 0x8];
	s_player_slot_profile sign_in_profile;
	// Presence describes the player's activity to friends.
	byte skipped_online_and_presence_data[sizeof(s_player_slot) - 0x208 - sizeof(s_player_slot_profile)];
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

/* Tells whether two gamertags are exactly the same. A difference in upper or lower case makes them different. */
bool __fastcall gamertag_is_equal(char const *first_gamertag, char const *second_gamertag);

/* Fails a pending sign-in or finishes a pending sign-out when the waiting screen closes during a change
   of logon users. profile_argument points to the controller's s_player_slot_profile. */
void __fastcall player_slot_on_task_close(void *profile_argument);

#endif
