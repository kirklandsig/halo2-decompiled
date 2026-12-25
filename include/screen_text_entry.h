/* The virtual keyboard edits names and messages in place. */

#ifndef SCREEN_TEXT_ENTRY_H
#define SCREEN_TEXT_ENTRY_H

#include "base_definitions.h"

/* What the keyboard asks for. The kinds up to 11, 15 and 16 are names of at most 16 characters. */
enum e_virtual_keyboard_type
{
	_virtual_keyboard_profile_name = 4,
	_virtual_keyboard_new_variant_name = 5,
	_virtual_keyboard_saved_variant_name = 6,
	_virtual_keyboard_copied_variant_name = 7,
	_virtual_keyboard_last_short_name = 11,
	_virtual_keyboard_friend_gamertag = 12,
	_virtual_keyboard_clan_invite_gamertag = 13,
	_virtual_keyboard_message_text = 14,
	_virtual_keyboard_new_clan_name = 16
};

/* Opens the shared keyboard window for one controller. The caller's buffer stays in use until the keyboard
   closes. */
void __fastcall virtual_keyboard_open(long controller, long type, word *name, long maximum_count);

/* The mode is an e_virtual_keyboard_type for a new variant, a save or a copy. The file type determines which saved names
   can conflict with the proposed name. */
void __fastcall virtual_keyboard_open_for_variant(
	long controller, long mode, long type, word *name, long maximum_count);

#endif
