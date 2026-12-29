/* The variant menu builds its list of built-in games from presets in the game variant settings tag. */

#ifndef GAME_VARIANT_PRESETS_H
#define GAME_VARIANT_PRESETS_H

#include "layout_checks.h"
#include "game_variant_settings.h"

enum { k_last_preset_text_index = 100 };

/* Each preset names a string in the preset string list and overrides settings in the default variant.
   game_variant_get_file_type converts defaults_index (e_variant_defaults in saved_game_variant_types.h)
   to a saved file type.
   The variant menu uses text_index to choose a description. */
struct s_game_variant_preset
{
	long name_string;
	long defaults_index;
	long setting_count;
	s_game_variant_default_setting *settings;
	char text_index;  /* Only 0 through 100 select a preset description. */
	byte unknown11[3];
};
CHECK_SIZE(s_game_variant_preset, 0x14);
CHECK_OFFSET(s_game_variant_preset, text_index, 0x10);
CHECK_OFFSET(s_game_variant_settings, presets, 0x2c);
CHECK_OFFSET(s_game_variant_settings, preset_string_list_index, 0x24);

/* settings_tag points to an s_game_variant_settings. Applies each preset to its game type defaults
   and adds it to the built-in file list under its localized name.
   Skips unknown defaults and variants that fail validation. */
void __stdcall game_variant_settings_add_presets(void *settings_tag);

#endif
