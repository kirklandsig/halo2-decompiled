/* The virtual keyboard edits names and messages in place. */

#ifndef SCREEN_TEXT_ENTRY_H
#define SCREEN_TEXT_ENTRY_H

#include "base_definitions.h"

/* The first four choices create a profile. They differ in whether the user takes the profile,
   edits it or signs in. Profile, variant and session names allow up to 16 characters.
   The keyboard's own clan name field allows 15. No caller opens kinds 8 through 11 or 20. */
enum e_virtual_keyboard_type
{
	_virtual_keyboard_new_profile = 0,
	_virtual_keyboard_new_profile_to_sign_in,
	_virtual_keyboard_new_profile_to_edit,
	_virtual_keyboard_new_profile_without_editing,
	_virtual_keyboard_profile_name,
	_virtual_keyboard_new_variant_name,
	_virtual_keyboard_saved_variant_name,
	_virtual_keyboard_copied_variant_name,
	_virtual_keyboard_kind_8,
	_virtual_keyboard_kind_9,
	_virtual_keyboard_kind_10,
	_virtual_keyboard_last_short_name,
	_virtual_keyboard_friend_gamertag,
	_virtual_keyboard_clan_invite_gamertag,
	_virtual_keyboard_message_text,
	_virtual_keyboard_session_name,
	_virtual_keyboard_new_clan_name,
	_virtual_keyboard_clan_description,
	_virtual_keyboard_clan_motto,
	_virtual_keyboard_clan_url,
	_virtual_keyboard_kind_20
};

/* Open the shared keyboard for one controller. Keep name alive until the keyboard closes.
   For both calls maximum_count includes the terminating zero. Insertion stops at 16 characters
   for short names and 149 otherwise, or sooner for a smaller buffer. A new clan can supply NULL
   to use the keyboard's own name buffer, whose count of 16 includes the terminating zero. */
void __fastcall virtual_keyboard_open(long controller, long type, word *name, long maximum_count);

/* mode selects a new, saved or copied variant. type selects the files to check for name conflicts.
   A new or saved variant can keep its original name. A copy always needs an available name.
   For a copy, trim the last two characters from names of at least three characters before editing. */
void __fastcall virtual_keyboard_open_for_variant(
	long controller, long mode, long type, word *name, long maximum_count);

#endif
