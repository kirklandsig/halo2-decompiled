/* The list of what can be done to the player who is selected in the online Y menu. Its functions are in
   settings_and_options_screens.cpp, the screen that holds it in online_y_menu_selected_player.cpp. */

#ifndef ONLINE_Y_MENU_SELECTED_PLAYER_H
#define ONLINE_Y_MENU_SELECTED_PLAYER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* The list of actions (vtable 0x45bb78). mode is the mode of its screen: 0 any player, 1 a friend, 2 a clan
   member, 3 a recent player, 4 a player of the postgame statistics. */
class c_y_menu_player_selected_list : public c_ui_item_list
{
public:
	c_y_menu_player_selected_list(word user_flags);

	virtual void v1();
	virtual void v3();
	/* the original shares the code of c_legalese_acceptance_list here */
	virtual void *get_item_data() { return items; }
	/* the original shares the code of c_profile_select_list here */
	virtual long get_item_count() { return 6; }
	virtual void v20(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
	long mode;
	bool has_built_actions;
};

/* Opens the message screen for the selected player. The value tells it which list the player came
   from, using the selection modes above. */
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long value);

#endif
