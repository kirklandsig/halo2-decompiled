/* The list of what can be done to the player who is selected in the online Y menu. Its functions are in
   settings_and_options_screens.cpp, the screen that holds it in online_y_menu_selected_player.cpp. */

#ifndef ONLINE_Y_MENU_SELECTED_PLAYER_H
#define ONLINE_Y_MENU_SELECTED_PLAYER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* Where the player was selected. The screen and its list of actions keep it as their mode. */
enum e_selected_player_source
{
	_selected_player_any = 0,
	_selected_player_friend,
	_selected_player_clan_member,
	_selected_player_recent,
	_selected_player_postgame
};

/* The actions of the list, in the order of their texts. The list holds only those that fit the player. */
enum e_selected_player_action
{
	_player_action_show_message = 0,
	_player_action_accept_friend_request,
	_player_action_decline_friend_request,
	_player_action_send_message,
	_player_action_join_game,
	_player_action_join_game_of_other_title,
	_player_action_make_leader,
	_player_action_send_feedback,
	_player_action_invite_to_squad,
	_player_action_send_game_invite,
	_player_action_send_friend_request,
	_player_action_cancel_friend_request,
	_player_action_invite_to_clan,
	_player_action_change_clan_rank,
	_player_action_mute,
	_player_action_unmute,
	_player_action_boot,
	_player_action_remove_friend,
	_player_action_remove_from_clan,
	_player_action_cancel_clan_invite,
	k_player_action_count
};

/* The list of actions. mode is an e_selected_player_source. */
class c_y_menu_player_selected_list : public c_ui_item_list
{
public:
	c_y_menu_player_selected_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	/* the original shares the code of c_legalese_acceptance_list here */
	virtual void *get_item_data() { return items; }
	/* the original shares the code of c_profile_select_list here */
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
	long mode;
	bool has_built_actions;
};

/* Opens the message screen for the selected player. The mode is an e_selected_player_source. */
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long mode);

/* Opens the selected player screen in its default mode. */
c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters);

/* Opens the player action screen directly in friends list mode. */
c_ui_screen *__stdcall y_menu_load_friend_actions(s_screen_parameters *parameters);

/* Opens the player action screen directly in clan member mode. */
c_ui_screen *__stdcall y_menu_load_clan_actions(s_screen_parameters *parameters);

/* Opens the player action screen directly in recent players mode. */
c_ui_screen *__stdcall y_menu_load_recent_actions(s_screen_parameters *parameters);

/* Opens the player action screen directly in postgame statistics mode. */
c_ui_screen *__stdcall y_menu_load_postgame_actions(s_screen_parameters *parameters);

/* Checks for a message from the chosen friend before opening the friend action screen. */
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters);

/* Checks for a message from the chosen clan member before opening the member action screen. */
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters);

/* Checks for a message from the chosen recent player before opening the player action screen. */
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters);

/* Checks for a message from the player chosen in postgame statistics before opening player actions. */
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters);

#endif
