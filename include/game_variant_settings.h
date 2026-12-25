/* The shared UI globals for each map mode (s_user_interface_shared_globals in ui_definition.h) refer to
   the game variant settings tag. It groups settings by category, lists their possible values and supplies
   presets and defaults for each game type. */

#ifndef GAME_VARIANT_SETTINGS_H
#define GAME_VARIANT_SETTINGS_H

#include "layout_checks.h"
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
CHECK_SIZE(s_game_variant_setting_option, 0xc);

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
CHECK_SIZE(s_game_variant_setting_definition, 0x24);
CHECK_OFFSET(s_game_variant_setting_definition, option_count, 0x1c);

/* A category of settings: its id and the setting tags it lists. */
struct s_game_variant_setting_category
{
	long category_id;
	byte unknown04[4];
	long setting_count;
	s_tag_reference_8 *settings;
	byte unknown10[8];
};
CHECK_SIZE(s_game_variant_setting_category, 0x18);

/* A setting's index and the value that game_variant_set_setting stores for it. */
struct s_game_variant_default_setting
{
	long setting_index;
	long value;
};
CHECK_SIZE(s_game_variant_default_setting, 0x8);

/* These settings override the built-in defaults for one saved variant file type. */
struct s_game_engine_default_settings
{
	byte unknown00[8];
	long setting_count;
	s_game_variant_default_setting *settings;
	byte unknown10[4];
};
CHECK_SIZE(s_game_engine_default_settings, 0x14);

/* game_variant_settings_add_presets reads the presets here. To build the defaults for a game type,
   ui_game_variant_build_default indexes engines by saved file type minus one. For example, Slayer uses
   slot 0 even though its engine type is 2. */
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
CHECK_OFFSET(s_game_variant_settings, num_categories, 0x18);
CHECK_OFFSET(s_game_variant_settings, engines, 0x30);
CHECK_SIZE(s_game_variant_settings, 0xe4);

s_game_variant_settings *game_variant_settings_table(void);
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index);
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long option_value);

#endif
