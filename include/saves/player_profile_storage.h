/* Creates, finds, loads and saves player profiles, and looks up player colors in the globals tag.
   A saved profile holds the player's controls, appearance, voice settings, campaign progress and hints.
   Guest profiles can use the same settings without a file. */

#ifndef PLAYER_PROFILE_STORAGE_H
#define PLAYER_PROFILE_STORAGE_H

#include "base_definitions.h"
#include <stddef.h>
#include "layout_checks.h"
#include "player_team_colors.h"
#include "game_loop.h"

enum
{
	k_saved_profile_size = 0x1e0,
	k_saved_profile_name_capacity = 32,
	k_saved_gamertag_capacity = 16,
	_profile_default_bit = 0,
	/* Guest and built-in profiles have this bit set in profile_flags. New saved profiles do not. */
	k_profile_default_flag = 1 << _profile_default_bit,
	/* A bit of controller_flags. */
	k_profile_invert_look_flag = 1
};

enum { k_hint_progress_word_count = 8 };

/* The contents of a saved profile file. The slot of a signed-in player keeps a copy (s_player_slot_view
   in player_slots.h). The menus edit the same bytes as s_player_profile_settings in screen_widgets.h.
   The upload copies whole blocks through s_ppr_source in packed_game_results.cpp. */
struct s_player_profile
{
	union
	{
		dword data[k_saved_profile_size / sizeof(dword)];
		struct
		{
			byte unknown00[4];
			union
			{
				dword profile_flags;
				struct
				{
					dword is_default : 1;
					dword has_saved_campaign : 1;
				};
			};
			union
			{
				wchar_t name[k_saved_profile_name_capacity];
				word name_words[k_saved_profile_name_capacity];
			};
			char gamertag[k_saved_gamertag_capacity];  /* Last gamertag, or an empty string. */
			byte unknown058[0x5c - 0x58];
			long last_campaign_level;  /* Map ID, or NONE to try the global preferences. */
			byte unknown060[0xe4 - 0x60];
			long last_playlist_index;  /* Last matchmaking choice, or NONE. */
			byte unknown0e8[0xec - 0xe8];
			/* Furthest campaign map ID at each difficulty, NONE in a new saved profile. */
			long furthest_levels[k_game_difficulty_count];
			dword controller_flags;        /* k_profile_invert_look_flag reverses vertical look. */
			byte button_layout;
			byte thumbstick_layout;
			byte look_sensitivity;  /* 1 to 10, 3 by default. */
			byte unknown103[0x118 - 0x103];
			union
			{
				s_player_appearance appearance;
				dword appearance_words[sizeof(s_player_appearance) / sizeof(dword)];
			};
			/* The first two words hold the progress bits described in player_hint_state.h. */
			dword hint_progress[k_hint_progress_word_count];
			byte voice_settings[0x150 - 0x148];  /* Voice mask followed by voice_output. */
			bool appear_offline;
			byte subtitles;           /* 0 uses the default, 1 turns subtitles on and 2 turns them off. A larger value becomes 0 on load. */
			byte unknown152[k_saved_profile_size - 0x152];
		};
	};
};
CHECK_OFFSET(s_player_profile, name, 0x8);
CHECK_OFFSET(s_player_profile, furthest_levels, 0xec);
CHECK_OFFSET(s_player_profile, controller_flags, 0xfc);
CHECK_OFFSET(s_player_profile, appearance, 0x118);
CHECK_OFFSET(s_player_profile, hint_progress, 0x128);
CHECK_OFFSET(s_player_profile, subtitles, 0x151);
CHECK_SIZE(s_player_profile, k_saved_profile_size);

struct color3f;
struct s_player_profile_settings;
struct s_saved_game_file_task;

/* Returns a color of the globals tag's table, or white when the index is out of range or no scenario is
   loaded. */
color3f __fastcall player_color_from_index(long index);

/* Resets the profile to default controls and colors with an empty name. */
void __fastcall player_profile_clear_to_defaults(s_player_profile *profile);

/* Returns true if it loads the file or supplies a guest profile for NONE.
   After a file read, it terminates the name, resets invalid subtitles to the default and clears
   an invalid appearance. A failed read returns false but still repairs the existing settings. */
bool __fastcall player_profile_load(long file_index, s_player_profile_settings *settings);

/* Writes the profile under its own name, waits for the write to finish and returns true on success.
   Returns false for NONE or a failed write. */
bool __fastcall player_profile_store(long file_index, s_player_profile *profile);

/* Returns true if it finds the named profile and any requested load succeeds.
   The search ignores case. An empty name succeeds only when settings are requested and gives
   the guest's profile without a file. If supplied, file_index receives NONE unless a file
   was found and any requested load succeeded. */
bool __fastcall player_profile_find_by_name(
	wchar_t const *name, s_player_profile_settings *settings, long *file_index);

/* Makes a profile file under a name, with the defaults and a random appearance. Returns its file index, or
   NONE on failure. The controller index is not used. */
long __stdcall player_profile_make(long controller_index, word *name);

/* Returns true if it starts writing the profile to its saved game file. It does not wait.
   Returns false for NONE or if the write cannot start. On success task tracks completion,
   and both profile and task must stay valid until then. */
bool __fastcall player_profile_store_async(
	s_player_profile *profile, long file_index, s_saved_game_file_task *task);

#endif
