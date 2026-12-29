/* Actions for a player chosen from friends, clan members, recent players or postgame statistics.
   Selecting a player can open a pending message instead of the action list. */

#ifndef ONLINE_Y_MENU_SELECTED_PLAYER_H
#define ONLINE_Y_MENU_SELECTED_PLAYER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* Where the player was selected. The screen and its list of actions keep it as their mode. */
enum e_selected_player_source
{
	_selected_player_any = 0, /* no particular place, the mode of y_menu_load_default_actions */
	_selected_player_friend,
	_selected_player_clan_member,
	_selected_player_recent,
	_selected_player_postgame
};

/* What the user can do with the selected player. The menu lists only the actions available for the
   player and puts feedback last when it is available. A row finds its label by looking up the action
   number in a table of texts. */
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
	_player_action_cancel_game_invite,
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

enum { k_player_action_row_count = 6 };

/* The selected player screen keeps a list of available actions and reuses its rows on scroll. */
class c_y_menu_player_selected_list : public c_ui_item_list
{
public:
	c_y_menu_player_selected_list(word user_flags);

	virtual void initialize();
	/* Build the actions once the friends list is ready and no screen is open or queued in front of
	   this one in the same window slot. Screens in front have lower channel numbers. */
	virtual void update_tree();
	/* Returns the row widgets that the list reuses as it scrolls.
	   The original shares this code with c_legalese_acceptance_list. */
	virtual void *get_item_data() { return items; }
	/* Returns the number of reusable rows. The number of available actions can differ.
	   The original shares this code with c_profile_select_list. */
	virtual long get_item_count() { return NUMBEROF(items); }
	/* Sets the row's label from the action number in its record. The list skips unavailable
	   actions, so the row number alone cannot select the text. */
	virtual void bind_item_row(c_ui_widget *item, long unused);

	/* Run the chosen action. Only feedback keeps the menu open. */
	void handle_item(s_widget_event_header **controller, long *datum_index);

	c_ui_list_entry items[k_player_action_row_count];
	c_list_item_handler handler;
	long mode; /* e_selected_player_source, shared with the screen. */
	bool has_built_actions;
};

/* Open the message screen for the selected player. The mode is an e_selected_player_source.
   Each opener returns the screen it queued, or NULL if it could not create one. */
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long mode);

/* Go directly to the action list in the indicated mode, bypassing the message check. */
c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_friend_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_clan_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_recent_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_postgame_actions(s_screen_parameters *parameters);

/* Open a message from the selected player or, if none qualifies, the player's actions. Friends ignores
   clan invitations and Clan ignores friend requests. Recent Players and postgame require a game
   invitation. Set at least one of the four controller bits in user_flags. The first selects the
   controller. */
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters);

#endif
