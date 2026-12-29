/* Opens the keyboard on screen, with which a player types a name or a message. It edits the caller's text in
   place. */

#ifndef SCREEN_TEXT_ENTRY_H
#define SCREEN_TEXT_ENTRY_H

#include "base_definitions.h"

/* Selects the rules for the text and what Done does with it. The first four choices create a profile.
   They differ in whether the user takes the profile, edits it or signs in.
   Profile, variant and session names allow up to 16 characters. The keyboard's own clan name field allows 15.
   No caller opens the session name, a clan's description, motto or URL, or the entries with "unused" in their
   names, whose intended uses are unknown.
   The two entries of the first unused pair of names share one prompt, those of the second pair another. All four
   require at least one letter or digit. _virtual_keyboard_unused_without_prompt has no title or prompt of its own
   and allows empty text. For these five entries, Done leaves the text in the buffer and takes no further
   action on it. */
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
	_virtual_keyboard_unused_first_name_pair_a,
	_virtual_keyboard_unused_first_name_pair_b,
	_virtual_keyboard_unused_second_name_pair_a,
	_virtual_keyboard_unused_second_name_pair_b,
	_virtual_keyboard_friend_gamertag,
	_virtual_keyboard_clan_invite_gamertag,
	_virtual_keyboard_message_text,
	_virtual_keyboard_session_name,
	_virtual_keyboard_new_clan_name,
	_virtual_keyboard_clan_description,
	_virtual_keyboard_clan_motto,
	_virtual_keyboard_clan_url,
	_virtual_keyboard_unused_without_prompt
};

/* Opens the shared keyboard for one controller. type is an e_virtual_keyboard_type.
   For both calls the caller must keep the text buffer alive until the keyboard closes.
   The keyboard edits the text in place. For a clan name, description, motto or URL, it switches
   to the corresponding field in its own clan record when it builds the prompt.
   A new clan can supply NULL to use its own name field from the start.
   For both calls maximum_count includes the terminating zero. The insertion limit is 16 characters
   for profile, variant and session names and the two unused pairs of names.
   The same limit applies to a caller's buffer for a new clan name.
   Other entries have an insertion limit of 149. A smaller buffer stops insertion sooner.
   Done accepts gamertags of at most 15 characters.
   In the keyboard's own clan record the limit is 15 characters for the name
   or 149 for the description, motto or URL.
   Opening the keyboard can shorten a name. Cancel restores only as much of the original text
   as the current length limit allows. */
void __fastcall virtual_keyboard_open(long controller, long type, word *text, long maximum_count);

/* Opens the keyboard to name a game variant. type is the e_virtual_keyboard_type of a new, saved or copied
   variant. save_type is the e_saved_game_type whose names can conflict.
   A new or saved variant skips the availability check only if the entered name exactly matches
   the original before any shortening. A copy always needs an available name.
   For a copy the keyboard saves the original name and then cuts the last two characters off
   the one in the buffer if it has at least three. */
void __fastcall virtual_keyboard_open_for_variant(
	long controller, long type, long save_type, word *name, long maximum_count);

#endif
