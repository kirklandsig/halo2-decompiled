/* The virtual keyboard edits names and messages in place. */

#ifndef SCREEN_TEXT_ENTRY_H
#define SCREEN_TEXT_ENTRY_H

#include "base_definitions.h"

/* What the keyboard asks for. The kinds up to 11, 15 and 16 are names of at most 16 characters. The first four name
   a new profile and differ in what follows: the user gets it and edits it, signs in with it, only edits it, or only
   gets it. Nothing in the game opens kinds 8 to 11 and 20. */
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

/* Opens the shared keyboard window for one controller. The caller's buffer stays in use until the keyboard
   closes. */
void __fastcall virtual_keyboard_open(long controller, long type, word *name, long maximum_count);

/* The mode is an e_virtual_keyboard_type for a new variant, a save or a copy. The file type determines which saved names
   can conflict with the proposed name. */
void __fastcall virtual_keyboard_open_for_variant(
	long controller, long mode, long type, word *name, long maximum_count);

#endif
