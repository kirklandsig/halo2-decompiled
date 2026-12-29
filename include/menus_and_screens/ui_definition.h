/* The current map chooses the interface tags for the main menu, campaign or multiplayer.
   Each set names the screens, shared settings and default game variants. */

#ifndef UI_DEFINITION_H
#define UI_DEFINITION_H

#include "window_channels.h"
#include "game_variant_validation.h"
#include "game_variant_settings.h"
#include "layout_checks.h"
#include "map_types.h"

enum { k_interface_asset_count = 16 };

/* The tags of the HUD and the menus. Code reads only the first entry of the block. */
struct s_ui_tag_references
{
	/* interface_globals_tag_at looks these up by the _interface_tag_ numbers. */
	s_tag_reference_8 interface_assets[k_interface_asset_count];
	s_tag_reference_8 main_menu_shared_globals;
	s_tag_reference_8 campaign_shared_globals;
	s_tag_reference_8 multiplayer_shared_globals;
};
CHECK_SIZE(s_ui_tag_references, 0x98);
CHECK_OFFSET(s_ui_tag_references, main_menu_shared_globals.tag_index, 0x84);
CHECK_OFFSET(s_ui_tag_references, campaign_shared_globals.tag_index, 0x8c);
CHECK_OFFSET(s_ui_tag_references, multiplayer_shared_globals.tag_index, 0x94);

/* The block of interface tag references in g_globals_tag can be empty. */
struct s_global_interface_tags_view
{
	byte unknown000[0x110];
	long interface_tag_count;
	s_ui_tag_references *interface_tags;
};
CHECK_SIZE(s_global_interface_tags_view, 0x118);

/* The campaign, multiplayer and the main menu each have a shared globals tag of their own. The type of the loaded
   scenario picks it. */
struct s_user_interface_shared_globals
{
	/* This reference points to an s_ui_globals_definition. */
	s_tag_reference_8 ui_definition;
	/* The window manager looks up screens by ID with ui_definition_find_screen_tag. */
	long screen_count;
	s_tag_reference_8 *screens;
	/* This tag holds the s_game_variant_settings defined in game_variant_settings.h. */
	s_tag_reference_8 game_variant_settings;
	/* matchmaking_hopper_build_common reads the names and descriptions of matchmaking playlists
	   (called hoppers) from this list. */
	s_tag_reference_8 game_variant_strings;
};
CHECK_SIZE(s_user_interface_shared_globals, 0x20);
CHECK_OFFSET(s_user_interface_shared_globals, game_variant_settings.tag_index, 0x14);

/* Returns the shared globals for the type of the loaded scenario. The result is NULL if no scenario is loaded or its
   type has no such tag. */
s_user_interface_shared_globals *ui_shared_globals_get(void);

/* Builds the default variant for a saved game type from its preset and the map's overrides. Requires shared UI
   globals and a playable e_saved_game_type. If validation changes any setting, the whole variant reverts to
   the Slayer defaults. */
void ui_game_variant_build_default(s_game_variant *variant, long saved_game_type);

/* Gets the user interface globals tag that the shared globals name, or null. */
s_ui_globals_definition *__fastcall ui_definition_get(void);

#endif
