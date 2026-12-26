#ifndef PLAYER_COLOR_SCREEN_H
#define PLAYER_COLOR_SCREEN_H

#include "screen_widgets.h"
#include "user_interface_lists.h"

/* Moving through the list changes the profile being edited. B or Back restores the settings
   saved when the screen opened, as long as changed is still set. */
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

#endif
