/* The preset game variants of the game variant settings tag (s_game_variant_settings,
   game_variant_settings.h), which game_variant_settings_add_presets adds to the built-in saved game files. */
#ifndef GAME_VARIANT_PRESETS_H
#define GAME_VARIANT_PRESETS_H

#include <stddef.h>
#include "game_variant_settings.h"

/* One preset variant: the string that names it (in the tag's preset string list), its engine (0 to 6, which
   game_variant_get_file_type turns into the game engine type), the settings it changes from that engine's
   defaults, and a number from 0 to 100 that becomes the variant's preset_text_index. */
struct s_game_variant_preset
{
	long name_string;
	long engine_index;
	long setting_count;
	s_game_variant_default_setting *settings;
	char percentage;
	byte unknown11[3];
};
typedef char assert_game_variant_preset_size[(sizeof(s_game_variant_preset) == 0x14) ? 1 : -1];
typedef char assert_game_variant_preset_percentage[(offsetof(s_game_variant_preset, percentage) == 0x10) ? 1 : -1];
typedef char assert_game_variant_settings_presets[(offsetof(s_game_variant_settings, presets) == 0x2c) ? 1 : -1];
typedef char assert_game_variant_settings_preset_strings[(offsetof(s_game_variant_settings, preset_string_list_index) == 0x24) ? 1 : -1];

/* src/game_variant_presets.cpp */
void __stdcall game_variant_settings_add_presets(void *settings_tag);

#endif
