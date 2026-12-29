// @flags /O1 /Gr
// Finds the tags that the menus are made from. Campaign, multiplayer and the main menu each have a shared globals
// tag. It names the tag of the user interface globals, which in turn names the skins of the menu lists.
// Also builds default game variants from the built-in presets and the variant settings of the shared globals.
// Start at ui_shared_globals_get.

#include "base_definitions.h"
#include "globals.h"
#include "ui_widget_base.h"
#include "ui_definition.h"
#include "saved_game_variant_types.h"
#include "game_variant_validation.h"
#include "game_variant_fields.h"

/* Gets the shared globals tag for the scenario's type, or null while no scenario is loaded or when the
   global tag data names no such tag. */
// @retail 0x1482e8
s_user_interface_shared_globals *ui_shared_globals_get(void)
{
	s_user_interface_shared_globals *result = 0;

	if (g_scenario && g_globals_tag)
	{
		s_loaded_scenario *scenario = g_scenario;
		s_global_interface_tags_view *global_tags = (s_global_interface_tags_view *)g_globals_tag;
		s_ui_tag_references *references = global_tags->interface_tag_count ? global_tags->interface_tags : 0;

		if (references)
		{
			long tag_index;
			switch (scenario->type)
			{
			case _map_type_campaign:
				tag_index = references->campaign_shared_globals.tag_index;
				break;
			case _map_type_multiplayer:
				tag_index = references->multiplayer_shared_globals.tag_index;
				break;
			case _map_type_main_menu:
				tag_index = references->main_menu_shared_globals.tag_index;
				break;
			default:
				tag_index = NONE;
				break;
			}

			if (tag_index != NONE)
			{
				result = (s_user_interface_shared_globals *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
			}
		}
	}
	return result;
}

/* Gets the user interface globals tag that the shared globals name, or null. */
// @retail 0x148350
s_ui_globals_definition *ui_definition_get(void)
{
	s_ui_globals_definition *ui_definition = 0;
	s_user_interface_shared_globals *shared_globals = ui_shared_globals_get();

	if (shared_globals && shared_globals->ui_definition.tag_index != NONE)
	{
		ui_definition =
			(s_ui_globals_definition *)g_tag_instances[shared_globals->ui_definition.tag_index & k_tag_index_mask].bytes;
	}
	return ui_definition;
}

/* Gets a menu list skin, or null if the index has no skin. The skin supplies the scroll arrows,
   item animations and the widget group used to build each row. */
// @retail 0x14837a
s_list_skin *ui_definition_get_skin(short index)
{
	s_list_skin *result = 0;
	s_ui_globals_definition *ui_definition = ui_definition_get();

	if (ui_definition && index >= 0 && index < ui_definition->skin_count)
	{
		s_tag_reference_8 *skin = &ui_definition->skins[index];
		if (skin->tag_index != NONE)
		{
			result = (s_list_skin *)g_tag_instances[skin->tag_index & k_tag_index_mask].bytes;
		}
	}
	return result;
}

// Builds the default variant for a playable saved game type by applying the map's settings to the built-in preset.
// Requires shared UI globals. The map's settings tag has one set of defaults per game type.
// These sets follow saved file type order, which differs from built-in preset order.
// If validation changes any setting, the whole variant reverts to the built-in Slayer defaults.
// @retail 0x1489b5
void ui_game_variant_build_default(s_game_variant *variant, long saved_game_type)
{
	game_variant_initialize_defaults(variant, saved_game_get_variant_index(saved_game_type));
	long settings_tag_index = ui_shared_globals_get()->game_variant_settings.tag_index;
	if (settings_tag_index != NONE)
	{
		s_game_variant_settings *settings =
			(s_game_variant_settings *)g_tag_instances[settings_tag_index & k_tag_index_mask].bytes;
		s_game_engine_default_settings *defaults =
			&settings->engines[saved_game_type - (long)k_saved_game_file_first_variant_type];
		for (long setting = 0; setting < defaults->setting_count; setting++)
			game_variant_set_setting(defaults->settings[setting].setting_index, variant,
				defaults->settings[setting].value);
	}
	game_variant_validate_or_reset(variant);
}
