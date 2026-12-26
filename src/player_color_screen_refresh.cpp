// @flags /O1 /Oi /arch:SSE /Gr
/* The update of the screen where a player picks one of the four colors of the profile. The rest of the
   screen is in profile_and_variant_screens.cpp. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "settings_and_options_screens.h"
#include "record_pool.h"

enum { k_last_player_color = 17 };

/* A screen that edits the profile settings. It keeps a copy of them to restore. */
class c_profile_setting_screen : public c_screen_with_menu
{
public:
	c_profile_setting_screen(long screen_id, long channel, long window_slot, word user_flags, void *list);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc() = 0;

	bool changed;
	byte unknown615[3];
	/* a s_player_profile_settings */
	dword settings[sizeof(s_player_profile_settings) / sizeof(dword)];
};

/* The player color screen. index says which of the four colors it edits. */
class c_player_color_screen : public c_profile_setting_screen
{
public:
	c_player_color_screen(long channel, long window_slot, word user_flags);
	virtual void update_tree();

	/* The first profile color must be in range before the list selects the color being edited. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_choose_player_color_list list;
	long index;
};

// Puts the focused color into the edited profile, unless the screen is closing, and shows the profile's
// colors on the two player models. A value that is no color leaves it as it was.
// @retail 0x2cb350
void c_player_color_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		short color = (short)list.get_focused_datum();
		long index = this->index;
		long previous_color = (char)g_window_manager.profile_edit.settings.colors[index];
		long valid_color = color < -1 ? -1 : (color > k_last_player_color ? k_last_player_color : color);
		if (valid_color == color)
			previous_color = color;
		g_window_manager.profile_edit.settings.colors[index] = (byte)previous_color;
	}
	c_ui_model_view *model = (c_ui_model_view *)find_child(_ui_widget_model, 0, false);
	if (model)
		model_widget_show_player(model, (dword const *)g_window_manager.profile_edit.settings.colors, 0);
	model = (c_ui_model_view *)find_child(_ui_widget_model, 1, false);
	if (model)
		model_widget_show_player(model, (dword const *)g_window_manager.profile_edit.settings.colors, 1);
	c_ui_widget::update_tree();
}
