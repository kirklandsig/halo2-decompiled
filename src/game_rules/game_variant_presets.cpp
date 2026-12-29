// @flags /O1 /Oi /Ob1 /Gr
/* Loads built-in multiplayer game variants from the presets in the game variant settings tag. */

#include "base_definitions.h"
#include "game_variant_validation.h"
#include <wchar.h>
#include "game_variant_presets.h"
#include "saved_game_variant_types.h"
#include "ui_definition.h"
#include "localized_string_tables.h"
#include "game_variant_fields.h"
#include "saved_game_catalog.h"

// Adds the presets from the game variant settings tag to the built-in file list when the main menu starts.
// Applies each preset's name and settings over the menu defaults for its game type and keeps only valid variants.
// @retail 0x149f88
void __stdcall game_variant_settings_add_presets(void *settings_tag)
{
	s_game_variant_settings *settings = (s_game_variant_settings *)settings_tag;
	for (long index = 0; index < settings->preset_count; ++index)
	{
		s_game_variant_preset *preset = &settings->presets[index];
		if (preset->defaults_index >= _variant_defaults_slayer && preset->defaults_index < k_variant_defaults_count)
		{
			s_game_variant variant;
			ui_game_variant_build_default(&variant, game_variant_get_file_type(preset->defaults_index));

			// Copy the translated name and keep only description indices the menu can display.
			word name[k_variant_localized_name_capacity];
			name[0] = 0;
			localized_text_copy(settings->preset_string_list_index, preset->name_string, name);
			wcsncpy(variant.name, (wchar_t const *)name, k_variant_name_limit);
			variant.name[k_variant_name_limit] = 0;
			long clamped_text_index = preset->text_index < 0 ? 0 :
				(preset->text_index > k_last_preset_text_index ? k_last_preset_text_index : preset->text_index);
			if (clamped_text_index == preset->text_index)
				variant.preset_text_index = preset->text_index;

			for (long setting = 0; setting < preset->setting_count; ++setting)
				game_variant_set_setting(preset->settings[setting].setting_index, &variant, preset->settings[setting].value);
			if (game_variant_validate_or_reset(&variant))
				saved_game_add_builtin_variant(&variant);
		}
	}
}
