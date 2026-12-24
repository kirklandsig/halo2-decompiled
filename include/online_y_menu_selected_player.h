/* ONLINE_Y_MENU_SELECTED_PLAYER.H: the online Y menu's player
   selected list (settings_and_options_screens.cpp) and the screen that holds it
   (online_y_menu_selected_player.cpp) */

#ifndef ONLINE_Y_MENU_SELECTED_PLAYER_H
#define ONLINE_Y_MENU_SELECTED_PLAYER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* "Y-menu player selected list" (vtable 0x45bb78): what can be done to the
   player the online Y menu selected */
class c_y_menu_player_selected_list : public c_ui_item_list
{
public:
	c_y_menu_player_selected_list(word user_flags);

	virtual void v1();
	virtual void v3();
	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	/* folded with c_profile_select_list's (settings_and_options_screens.cpp) */
	virtual long get_item_count() { return 6; }
	virtual void v20(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
	long mode;
	bool has_built_actions;
};

/* opens the clan member screen on the selected player (settings_and_options_screens.cpp) */
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long value);

#endif
