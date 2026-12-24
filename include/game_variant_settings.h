/* The game variant settings tag, which the shared globals of each game mode name
   (s_user_interface_shared_globals, ui_definition.h). It holds the settings a game variant has, grouped in
   categories, each with the values it can take; the preset variants; and the default settings of each game
   engine type. */

#ifndef GAME_VARIANT_SETTINGS_H
#define GAME_VARIANT_SETTINGS_H

#include <stddef.h>
#include "base_definitions.h"
#include "window_channels.h"

struct s_game_variant_preset;

/* A value that a setting can take, and the string that names it. */
struct s_game_variant_setting_option
{
	byte unknown00[4];
	long value;
	long name_string;
};
typedef char assert_game_variant_setting_option_size[(sizeof(s_game_variant_setting_option) == 0xc) ? 1 : -1];

/* A setting, which is a tag of its own: the index of the variant field it edits (for
   game_variant_read_menu_option and game_variant_set_setting), its strings and its values. Only the part of
   the tag that the code reads is described. */
struct s_game_variant_setting_definition
{
	long setting_index;
	byte unknown04[8];
	/* the string list that holds its strings, and their handles */
	long string_list_index;
	long name_string;
	long title_text;
	long description_string;
	long option_count;
	s_game_variant_setting_option *options;
};
typedef char assert_game_variant_setting_definition_size[(sizeof(s_game_variant_setting_definition) == 0x24) ? 1 : -1];
typedef char assert_game_variant_setting_definition_options[(offsetof(s_game_variant_setting_definition, option_count) == 0x1c) ? 1 : -1];

/* A category of settings: its id and the setting tags it lists. */
struct s_game_variant_setting_category
{
	long category_id;
	byte unknown04[4];
	long setting_count;
	s_tag_reference_8 *settings;
	byte unknown10[8];
};
typedef char assert_game_variant_setting_category_size[(sizeof(s_game_variant_setting_category) == 0x18) ? 1 : -1];

/* A setting's index and the value that game_variant_set_setting stores for it. */
struct s_game_variant_default_setting
{
	long setting_index;
	long value;
};
typedef char assert_game_variant_default_setting_size[(sizeof(s_game_variant_default_setting) == 0x8) ? 1 : -1];

/* The settings in which one game engine type's default variant differs from the built-in defaults. */
struct s_game_engine_default_settings
{
	byte unknown00[8];
	long setting_count;
	s_game_variant_default_setting *settings;
	byte unknown10[4];
};
typedef char assert_game_engine_default_settings_size[(sizeof(s_game_engine_default_settings) == 0x14) ? 1 : -1];

/* The part of the game variant settings tag that the code reads: the categories of settings, the preset
   variants (read by game_variant_settings_add_presets) and the default settings of each game engine type.
   Engine types run from 1 to 9, so engines is indexed by the type minus one. */
struct s_game_variant_settings
{
	byte unknown00[0x18];
	long num_categories;
	s_game_variant_setting_category *categories;
	byte unknown20[4];
	long preset_string_list_index;
	long preset_count;
	s_game_variant_preset *presets;
	s_game_engine_default_settings engines[9];
};
typedef char assert_game_variant_settings_categories[(offsetof(s_game_variant_settings, num_categories) == 0x18) ? 1 : -1];
typedef char assert_game_variant_settings_engines[(offsetof(s_game_variant_settings, engines) == 0x30) ? 1 : -1];
typedef char assert_game_variant_settings_size[(sizeof(s_game_variant_settings) == 0xe4) ? 1 : -1];

/* game_variant_settings.cpp */
s_game_variant_settings *game_variant_settings_table(void);
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index);
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long value);

#endif
