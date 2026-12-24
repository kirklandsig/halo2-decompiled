// @flags /O1 /Gr
/* Finds the user interface's tags for the kind of map that is loaded (campaign, multiplayer or main menu):
   the shared globals, the user interface globals that they name, and the skins in those. Also builds the
   default game variant of a game type from the variant settings tag. */

#include "base_definitions.h"
#include "globals.h"
#include "window_channels.h"
#include "ui_widget_base.h"
#include "ui_definition.h"

/* Gets the shared globals tag for the scenario's mode, or null while no scenario is loaded or when the
   global tag data names no such tag. */
// @retail 0x1482e8
s_user_interface_shared_globals *ui_mode_definition_get(void)
{
	s_user_interface_shared_globals *result = 0;

	if (g_scenario && g_globals_tag)
	{
		s_scenario_shell_mode_view *scenario = (s_scenario_shell_mode_view *)g_scenario;
		s_global_interface_tags_view *global_tags = (s_global_interface_tags_view *)g_globals_tag;
		s_ui_tag_references *references = global_tags->interface_tag_count ? global_tags->interface_tags : 0;

		if (references)
		{
			long tag_index;
			switch (scenario->shell_mode)
			{
			case _shell_mode_campaign:
				tag_index = references->campaign_shared_globals.tag_index;
				break;
			case _shell_mode_multiplayer:
				tag_index = references->multiplayer_shared_globals.tag_index;
				break;
			case _shell_mode_main_menu:
				tag_index = references->main_menu_shared_globals.tag_index;
				break;
			default:
				tag_index = NONE;
				break;
			}

			if (tag_index != NONE)
			{
				result = (s_user_interface_shared_globals *)g_tag_instances[tag_index & 0xffff].bytes;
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
	s_user_interface_shared_globals *shared_globals = ui_mode_definition_get();

	if (shared_globals && shared_globals->ui_definition.tag_index != NONE)
	{
		ui_definition = (s_ui_globals_definition *)g_tag_instances[shared_globals->ui_definition.tag_index & 0xffff].bytes;
	}
	return ui_definition;
}

/* Gets a skin of the menu lists, or null if there is none with this index. A skin has the bitmap and the
   places of the scroll arrows and the animations of the list's items. */
// @retail 0x14837a
s_sprite_placement *ui_definition_get_skin(short index)
{
	s_sprite_placement *result = 0;
	s_ui_globals_definition *ui_definition = ui_definition_get();

	if (ui_definition && index >= 0 && index < ui_definition->skin_count)
	{
		s_tag_reference_8 *skin = &ui_definition->skins[index];
		if (skin->tag_index != NONE)
		{
			result = (s_sprite_placement *)g_tag_instances[skin->tag_index & 0xffff].bytes;
		}
	}
	return result;
}

long saved_game_get_variant_index(long type);
bool game_variant_validate_or_reset(s_game_variant *variant);
void game_variant_set_setting(long index, void *base, long value);

/* Builds the default variant of a game type: first the built-in defaults, then the settings that the game
   variant settings tag lists for the type, then a check of the result. engine_type is the type of the
   variant's saved game file, which counts from 1. The shared globals must be loaded. */
// @retail 0x1489b5
void ui_game_variant_build_default(s_game_variant *variant, long engine_type)
{
	game_variant_initialize_defaults(variant, saved_game_get_variant_index(engine_type));
	long settings_tag_index = ui_mode_definition_get()->game_variant_settings.tag_index;
	if (settings_tag_index != NONE)
	{
		s_game_variant_settings *settings = (s_game_variant_settings *)g_tag_instances[settings_tag_index & 0xffff].bytes;
		s_game_engine_default_settings *defaults = &settings->engines[engine_type - 1];
		for (long i = 0; i < defaults->setting_count; i++)
			game_variant_set_setting(defaults->settings[i].setting_index, variant, defaults->settings[i].value);
	}
	game_variant_validate_or_reset(variant);
}
