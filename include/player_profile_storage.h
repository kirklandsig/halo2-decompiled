/* A player profile as it is stored in its saved game file: name, controls, appearance and subtitles. */

#ifndef PLAYER_PROFILE_STORAGE_H
#define PLAYER_PROFILE_STORAGE_H

#include "base_definitions.h"
#include <stddef.h>
#include "layout_checks.h"

/* The appearance of a player (0x10 bytes), which player_appearance_is_valid checks. */
struct s_player_profile_appearance
{
	char colors[4];          /* indices for player_color_from_index, -1 to 17 */
	char model;
	byte emblem_foreground;  /* 0 to 63 */
	byte emblem_background;  /* 0 to 31 */
	byte emblem_flags;
	byte unknown08[0x10 - 0x8];
};
CHECK_SIZE(s_player_profile_appearance, 0x10);

enum { k_hint_progress_word_count = 8 };

/* A player profile (0x1e0 bytes). */
struct s_player_profile
{
	union
	{
		dword data[0x78];
		struct
		{
			byte unknown00[4];
			union
			{
				dword flags;
				struct { dword is_default : 1; dword has_saved_campaign : 1; };
			};
			union { wchar_t name[32]; word name_words[32]; };
			char short_name[16];
			byte unknown058[0x5c - 0x58];
			long last_campaign_level;
			byte unknown060[0xe4 - 0x60];
			long last_playlist_index;
			byte unknown0e8[0xec - 0xe8];
			long furthest_levels[4]; /* for each difficulty the campaign map reached, NONE without one */
			dword type_flags;        /* bit 0 inverts the look; default type 1 sets it */
			byte button_layout;
			byte thumbstick_layout;
			byte look_sensitivity;           /* 3 by default */
			byte unknown103[0x118 - 0x103];
			union { s_player_profile_appearance appearance; dword appearance_words[4]; };
			dword hint_progress[k_hint_progress_word_count];
			byte unknown148[0x150 - 0x148];
			bool appear_offline;
			byte subtitles;           /* 0 to 2; a larger value read from a file becomes 0 */
			byte unknown152[0x1e0 - 0x152];
		};
	};
};
CHECK_OFFSET(s_player_profile, name, 0x8);
CHECK_OFFSET(s_player_profile, furthest_levels, 0xec);
CHECK_OFFSET(s_player_profile, type_flags, 0xfc);
CHECK_OFFSET(s_player_profile, appearance, 0x118);
CHECK_OFFSET(s_player_profile, hint_progress, 0x128);
CHECK_OFFSET(s_player_profile, subtitles, 0x151);
CHECK_SIZE(s_player_profile, 0x1e0);

struct color3f;
struct s_player_profile_settings;
struct s_saved_game_file_task;

/* Returns a color of the globals tag's table, or white when the index is out of range or no scenario is
   loaded. */
color3f __fastcall player_color_from_index(long index);

void __fastcall player_profile_clear_to_defaults(s_player_profile *profile);

/* Gets the profile saved in a file, or the guest's profile for NONE. */
bool __fastcall player_profile_load(long file_index, s_player_profile_settings *settings);

/* Writes a profile to its saved game file, under the name in the profile, and waits until that is done. */
bool __fastcall player_profile_store(long file_index, s_player_profile *profile);

/* Finds the profile file with a name, ignoring case, and loads it if the caller wants the settings. An
   empty name succeeds only when settings are requested and gives the guest's profile without a file. */
bool __fastcall player_profile_find_by_name(
	wchar_t const *name, s_player_profile_settings *settings, long *file_index);

/* Makes a profile file under a name, with the defaults and a random appearance. Returns its file index, or
   NONE on failure. The controller index is not used. */
long __stdcall player_profile_make(long controller_index, word *name);

/* Starts writing a profile to its saved game file. The task tells when the write is done. */
bool __fastcall player_profile_store_async(
	s_player_profile *profile, long file_index, s_saved_game_file_task *task);

#endif
