// @flags /O1 /Oi /arch:SSE /Gr
/* The update of the screen where a player picks one of the four colors of the profile. The rest of the
   screen is in profile_and_variant_screens.cpp. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "window_channels.h"
#include "settings_and_options_screens.h"
#include "player_team_colors.h"
#include "player_model_names.h"

enum { k_last_player_color = k_player_palette_count - 1 };

// Updates the player's color preview and refreshes both model widgets.
// Unless the screen is closing, a valid focused color or NONE replaces the profile color.
// Only the model chosen in the profile is visible.
// @retail 0x2cb350
void c_player_color_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		short color = (short)list.get_focused_datum();
		long color_slot = this->color_slot_index;
		long profile_color = (char)g_window_manager.profile_edit.settings.colors[color_slot];
		long clamped_color = color < NONE ? NONE : (color > k_last_player_color ? k_last_player_color : color);
		if (clamped_color == color)
			profile_color = color;
		g_window_manager.profile_edit.settings.colors[color_slot] = (byte)profile_color;
	}

	c_ui_model_view *model = (c_ui_model_view *)find_child(_ui_widget_model, 0, false);
	if (model)
		model_widget_show_player(model, (dword const *)g_window_manager.profile_edit.settings.colors, _profile_model_first);
	model = (c_ui_model_view *)find_child(_ui_widget_model, 1, false);
	if (model)
		model_widget_show_player(model, (dword const *)g_window_manager.profile_edit.settings.colors, _profile_model_second);
	c_ui_widget::update_tree();
}
