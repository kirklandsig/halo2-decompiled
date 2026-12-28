// @flags /O1 /Gr
// The variant menus look up categories by id, settings by index and options by value.
// The current UI mode (campaign, multiplayer or main menu) supplies the categories, each of which
// refers to individual setting tags.

#include "base_definitions.h"
#include "tag_links.h"
#include "globals.h"
#include "ui_definition.h"
#include "game_variant_settings.h"

// Returns the current menu's settings table, or NULL if the UI mode has none.
// @retail 0x236a7f
s_game_variant_settings *game_variant_settings_table(void)
{
	s_game_variant_settings *result = NULL;
	s_user_interface_shared_globals *shared_globals = ui_mode_definition_get();

	if (shared_globals && shared_globals->game_variant_settings.tag_index != NONE)
		result = (s_game_variant_settings *)
			g_tag_instances[shared_globals->game_variant_settings.tag_index & k_tag_index_mask].bytes;
	return result;
}

/* Searches categories in order and returns the first tag with this setting index, or NULL if none match. */
// @retail 0x2369b3
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index)
{
	s_game_variant_setting_definition *result = NULL;
	s_game_variant_settings *settings = game_variant_settings_table();

	if (settings)
	{
		for (long category_index = 0; category_index < settings->num_categories && !result; category_index++)
		{
			s_game_variant_setting_category *category = &settings->categories[category_index];
			for (long reference_index = 0; reference_index < category->setting_count && !result; reference_index++)
			{
				s_tag_reference_8 *reference = &category->settings[reference_index];

				if (reference->tag_index != NONE)
				{
					s_game_variant_setting_definition *setting = (s_game_variant_setting_definition *)
						g_tag_instances[reference->tag_index & k_tag_index_mask].bytes;
					if (setting->setting_index == setting_index)
						result = setting;
				}
			}
		}
	}
	return result;
}

// Returns the first category with this ID, or NULL if absent.
// @retail 0x236a3a
s_game_variant_setting_category *game_variant_settings_find_category(long category_id)
{
	s_game_variant_setting_category *result = NULL;
	s_game_variant_settings *settings = game_variant_settings_table();

	if (settings)
	{
		for (long category_index = 0; category_index < settings->num_categories && !result; category_index++)
		{
			s_game_variant_setting_category *category = &settings->categories[category_index];

			if (category->category_id == category_id)
				result = category;
		}
	}
	return result;
}

// Returns the first option with this stored value, or NULL if absent.
// @retail 0x236aa9
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long option_value)
{
	s_game_variant_setting_option *result = NULL;

	for (long option_index = 0; option_index < setting->option_count && !result; option_index++)
	{
		s_game_variant_setting_option *option = &setting->options[option_index];

		if (option->value == option_value)
			result = option;
	}
	return result;
}
