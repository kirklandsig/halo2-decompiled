/* The shared UI globals for each map mode (s_user_interface_shared_globals in ui_definition.h) refer to
   the game variant settings tag. It groups settings by category, lists their possible values and supplies
   presets and defaults for each game type. */

#ifndef GAME_VARIANT_SETTINGS_H
#define GAME_VARIANT_SETTINGS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "window_channels.h"
#include "saved_game_variant_types.h"

struct s_game_variant_preset;

/* One choice in a setting tag. The menu displays name_string and stores value. */
struct s_game_variant_setting_option
{
	byte unknown00[4];
	long value;
	long name_string;
};
CHECK_SIZE(s_game_variant_setting_option, 0xc);

/* Each setting tag holds the menu text and choices for one field. game_variant_read_menu_option and
   game_variant_set_setting use setting_index to find that field. */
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

/* One category in the menu. A reference with tag index NONE is skipped during lookup. */
struct s_game_variant_setting_category
{
	long category_id;
	byte unknown04[4];
	long setting_count;
	s_tag_reference_8 *settings;
	byte unknown10[8];
};
CHECK_SIZE(s_game_variant_setting_category, 0x18);

/* One menu value that a preset or game type supplies to game_variant_set_setting. */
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
	s_game_engine_default_settings engines[
		k_saved_game_file_last_variant_type - k_saved_game_file_first_variant_type + 1];
};
CHECK_OFFSET(s_game_variant_settings, num_categories, 0x18);
CHECK_OFFSET(s_game_variant_settings, engines, 0x30);
CHECK_SIZE(s_game_variant_settings, 0xe4);

/* Returns the current menu's settings tag, or null if the shared UI globals or tag are missing. */
s_game_variant_settings *game_variant_settings_table(void);

/* Searches categories in order. Each lookup returns the first match or null. */
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index);
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);

/* Returns the first choice with this stored value or null if none matches.
   The caller must supply a setting. The value can differ from the choice's position in the list. */
s_game_variant_setting_option *game_variant_setting_find_option(
	s_game_variant_setting_definition *setting, long option_value);

#endif
