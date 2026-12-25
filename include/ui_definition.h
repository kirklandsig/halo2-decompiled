/* The tags of the user interface and how they are reached. The global tag data (g_globals_tag) names one
   shared globals tag for each game mode. That tag names the user interface globals
   (s_ui_globals_definition, window_channels.h), the screen definitions and the game variant settings. */
#ifndef UI_DEFINITION_H
#define UI_DEFINITION_H

#include "window_channels.h"
#include "game_variant_validation.h"
#include "game_variant_settings.h"
#include <stddef.h>

/* The game modes. The mode of the scenario picks the shared globals (ui_mode_definition_get), that of the
   window manager picks the handler of its events (window_manager_handle_event). */
enum e_shell_mode
{
	_shell_mode_campaign = 0,
	_shell_mode_multiplayer,
	_shell_mode_main_menu
};

/* Only the first entry supplies the three references to shared globals. */
struct s_ui_tag_references
{
	byte unknown00[0x80];
	s_tag_reference_8 main_menu_shared_globals;
	s_tag_reference_8 campaign_shared_globals;
	s_tag_reference_8 multiplayer_shared_globals;
};
typedef char assert_interface_tag_references_size[(sizeof(s_ui_tag_references) == 0x98) ? 1 : -1];
typedef char assert_interface_tag_references_main_menu[(offsetof(s_ui_tag_references, main_menu_shared_globals.tag_index) == 0x84) ? 1 : -1];
typedef char assert_interface_tag_references_campaign[(offsetof(s_ui_tag_references, campaign_shared_globals.tag_index) == 0x8c) ? 1 : -1];
typedef char assert_interface_tag_references_multiplayer[(offsetof(s_ui_tag_references, multiplayer_shared_globals.tag_index) == 0x94) ? 1 : -1];

/* The block of interface tag references in g_globals_tag can be empty. */
struct s_global_interface_tags_view
{
	byte unknown000[0x110];
	long interface_tag_count;
	s_ui_tag_references *interface_tags;
};
typedef char assert_global_interface_tags_view_size[(sizeof(s_global_interface_tags_view) == 0x118) ? 1 : -1];

/* The shell_mode field of g_scenario holds an e_shell_mode value. */
struct s_scenario_shell_mode_view
{
	byte unknown00[0x10];
	short shell_mode;
};
typedef char assert_scenario_shell_mode_view_offset[(offsetof(s_scenario_shell_mode_view, shell_mode) == 0x10) ? 1 : -1];

/* Each game mode has its own shared globals tag. */
struct s_user_interface_shared_globals
{
	/* This reference points to an s_ui_globals_definition. */
	s_tag_reference_8 ui_definition;
	/* The window manager looks up screens by ID with ui_definition_find_screen_tag. */
	long screen_count;
	s_tag_reference_8 *screens;
	/* This tag holds the s_game_variant_settings defined in game_variant_settings.h. */
	s_tag_reference_8 game_variant_settings;
	/* matchmaking_hopper_build_common reads variant names and descriptions from this list. */
	s_tag_reference_8 game_variant_strings;
};
typedef char assert_ui_mode_definition_size[(sizeof(s_user_interface_shared_globals) == 0x20) ? 1 : -1];
typedef char assert_ui_mode_definition_settings[(offsetof(s_user_interface_shared_globals, game_variant_settings.tag_index) == 0x14) ? 1 : -1];

/* window_channels.h declares ui_definition_get and ui_widget_base.h declares ui_definition_get_skin. */
s_user_interface_shared_globals *ui_mode_definition_get(void);
void ui_game_variant_build_default(s_game_variant *variant, long engine_type);

/* Gets the user interface globals tag that the shared globals name, or null. */
s_ui_globals_definition *__fastcall ui_definition_get(void);

#endif
