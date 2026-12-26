/* The lists of the menus: the main menu, the pause menus, the settings of player profiles and game variants,
   the campaign's levels and the online options. Some of the screens that hold these lists are here too. */

#ifndef USER_INTERFACE_LISTS_H
#define USER_INTERFACE_LISTS_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* Every list keeps its entries in a data pool and shows them in its item widgets (items), one for each row that is in
   view. get_item_count is the number of these widgets, so a list can have more or fewer entries than that. A list can
   override initialize to focus the current setting or the last choice when it opens. update_tree runs at each update,
   bind_item_row fills in one widget, and handle_item acts on the chosen entry.
   In the comments the name in quotes is the one that a list gives to its data pool, and the address is the
   place of the virtual table in the original. The original has one copy of the methods that are equal in
   several lists (user_interface_list_methods.cpp). */

/* "settings list" (vtable 0x45b060; settings_and_options_screens.cpp): the way to the player profiles and to
   the game variants */
class c_profile_variant_menu : public c_ui_item_list
{
public:
	c_profile_variant_menu(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[3];
	c_list_item_handler handler;
	/* never set: the list has no third entry */
	bool has_third_row;
};

/* "squad privacy setting list" (vtable 0x45ba38; settings_and_options_screens.cpp): who may join the squad.
   The entry with the number 1 is only there while a user is logged on to the online service. */
class c_squad_privacy_setting_list : public c_ui_item_list
{
public:
	c_squad_privacy_setting_list(word user_flags);

	/* focuses the squad's privacy setting */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[3];
	c_list_item_handler handler;
};

/* "xbox live menu list" (vtable 0x458b48; menu_screens.cpp): a game on the playlist played last, the choice
   of a playlist, a custom game, and downloads */
class c_xbox_live_menu_list : public c_ui_item_list
{
public:
	c_xbox_live_menu_list(word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
};

/* "mp controller settings game list" (vtable 0x45b778; settings_and_options_screens.cpp): the controller
   settings that a player can change during a multiplayer game */
class c_mp_controller_settings_game_list : public c_ui_item_list
{
public:
	c_mp_controller_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[5];
	c_list_item_handler handler;
};

/* "handicap settings edit list" (vtable 0x45b8d8; settings_and_options_screens.cpp): the handicap of the
   controller's player, 0 to 3 */
class c_handicap_settings_edit_list : public c_ui_item_list
{
public:
	c_handicap_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
};

/* "variant editing options list" (vtable 0x45bdb8; settings_and_options_screens.cpp): the categories of
   settings of the game variant being edited */
class c_variant_editing_options_list : public c_ui_item_list
{
public:
	c_variant_editing_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
};

/* "player profile edit list" (vtable 0x45bea0; settings_and_options_screens.cpp): the parts of a player
   profile that can be edited */
class c_player_profile_edit_list : public c_ui_item_list
{
public:
	c_player_profile_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
};

/* "friends options list" (vtable 0x45b370; settings_and_options_screens.cpp): what the friends tab of the
   online Y menu offers, such as to send a request to a gamertag that the user types */
class c_friends_options_list : public c_ui_item_list
{
public:
	c_friends_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	/* The online Y menu's tab fills these in (online_y_menu_screen.cpp): the tab's buffer for a typed name,
	   the list's entries with their number, and the data pool they come from. */
	word *name;
	void *entries;
	long entry_count;
	s_record_pool *source;
	c_list_item_handler handler;
};

/* the friends options screen (vtable 0x458de8; menu_screens.cpp) */
class c_friends_options_screen : public c_screen_with_menu
{
public:
	c_friends_options_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_friends_options_list list;
};

/* an item of the pause menu's list (vtable 0x459070): a press of start closes the menu */
class c_pause_game_list_item : public c_ui_list_entry
{
public:
	c_pause_game_list_item();

	virtual bool handle_event(s_widget_event *event);
};

/* "pause game list" (vtable 0x459018; menu_screens.cpp): resume, revert, restart the level, settings and
   quit. handle_item is in pause_game.cpp. */
class c_pause_game_list : public c_ui_item_list
{
public:
	c_pause_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_pause_game_list_item items[5];
	c_list_item_handler handler;
};

/* "mp player settings game list" (vtable 0x45b9c0; settings_and_options_screens.cpp): the profile settings
   that a player can change during a multiplayer game. A guest only gets the first one. */
class c_mp_player_settings_game_list : public c_ui_item_list
{
public:
	c_mp_player_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
};

/* "clan options list" (vtable 0x45b1b0; settings_and_options_screens.cpp): what the clan tab of the online Y
   menu offers. What the user does not have the rank for is left out. */
class c_clan_options_list : public c_ui_item_list
{
public:
	c_clan_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	/* filled in by the online Y menu's tab, as in the friends options list */
	word *name;
	void *entries;
	long entry_count;
	s_record_pool *source;
	c_list_item_handler handler;
};

/* the clan options screen (vtable 0x458d08; menu_screens.cpp) */
class c_clan_options_screen : public c_screen_with_menu
{
public:
	c_clan_options_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_clan_options_list list;
};

/* "mp change teams list" (vtable 0x45b950; settings_and_options_screens.cpp): the teams that a player can
   move to during a multiplayer game */
class c_mp_change_teams_list : public c_ui_item_list
{
public:
	c_mp_change_teams_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[5];
	c_list_item_handler handler;
};

enum
{
	k_visible_variant_count = 15,
	/* every saved file and every built-in variant */
	k_listed_variant_limit = 0x1065
};

/* "custom game profile list" (vtable 0x45d768; variant_selection_screens.cpp): the variants of one game type,
   saved and built in */
class c_saved_variant_menu : public c_ui_item_list
{
public:
	c_saved_variant_menu(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	/* builds the entries again from the variants of the game type */
	void fill();
	void fill_and_select_first();
	void fill_and_keep_focus();
	void select_last_variant();

	c_ui_list_entry items[k_visible_variant_count];
	/* the datum index of each variant's entry, NONE where there is no variant */
	long variants[k_listed_variant_limit];
	/* an e_saved_game_type, 1 to 9 */
	long game_type;
	long unused49a0;	/* set to NONE and never read */
	long previous_edit_file_index;
	/* Edit mode offers actions for a saved variant and makes a copy of a built-in one.
	   Outside edit mode, a choice opens the map list if opens_map_selection is set.
	   Otherwise it sets the squad's variant. */
	bool is_edit_mode;
	bool opens_map_selection;
	/* If loading fails on selection, update_tree refreshes the list when the deletion prompt clears. */
	bool refreshes_after_deletion;
	c_list_item_handler handler;
};

/* "voice mask list" (vtable 0x45cbd0; profile_and_variant_screens.cpp): whether the voice is masked */
class c_voice_mask_list : public c_ui_item_list
{
public:
	c_voice_mask_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	/* The pause menu sets saves_on_selection so each choice saves the profile. */
	bool saves_on_selection;
	byte unknown189[0x18c - 0x189];
	c_list_item_handler handler;
};

/* "voice through tv list" (vtable 0x45cc38; profile_and_variant_screens.cpp): where the voices of other
   players are heard. Option 0 uses the headset if available and the speakers otherwise.
   Option 1 uses speakers, 2 uses only the headset and 3 turns voices off. */
class c_voice_through_tv_list : public c_ui_item_list
{
public:
	c_voice_through_tv_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	bool saves_on_selection;
	byte unknown289[0x28c - 0x289];
	c_list_item_handler handler;
};

/* "thumbstick settings edit list" (vtable 0x45cca8; profile_and_variant_screens.cpp): the thumbstick layout,
   0 to 3 */
class c_thumbstick_settings_edit_list : public c_ui_item_list
{
public:
	c_thumbstick_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	bool saves_on_selection;
	byte unknown289[0x28c - 0x289];
	c_list_item_handler handler;
};

/* "look sensitivity settings edit list" (vtable 0x45cd20; profile_and_variant_screens.cpp): the look
   sensitivity, from 1 to 10 */
class c_look_sensitivity_settings_edit_list : public c_ui_item_list
{
public:
	c_look_sensitivity_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	bool saves_on_selection;
	byte unknown289[0x28c - 0x289];
	c_list_item_handler handler;
};

/* "invert look settings edit list" (vtable 0x45ce38; profile_and_variant_screens.cpp): whether the look is
   inverted. This list has the same virtual table as the auto level list. */
class c_invert_look_settings_edit_list : public c_ui_item_list
{
public:
	c_invert_look_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	bool saves_on_selection;
	byte unknown189[0x18c - 0x189];
	c_list_item_handler handler;
};

/* "button settings edit list" (vtable 0x45cdc0; profile_and_variant_screens.cpp): the button layout,
   0 to 3 */
class c_button_settings_edit_list : public c_ui_item_list
{
public:
	c_button_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	bool saves_on_selection;
	byte unknown289[0x28c - 0x289];
	c_list_item_handler handler;
};

/* "auto level settings edit list" (vtable 0x45ce38; profile_and_variant_screens.cpp): whether the view levels
   itself */
class c_auto_level_settings_edit_list : public c_ui_item_list
{
public:
	c_auto_level_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	bool saves_on_selection;
	byte unknown189[0x18c - 0x189];
	c_list_item_handler handler;
};

/* "vibration settings edit list" (vtable 0x45ceb0; profile_and_variant_screens.cpp): whether the controller
   vibrates */
class c_vibration_settings_edit_list : public c_ui_item_list
{
public:
	c_vibration_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	bool saves_on_selection;
	byte unknown189[0x18c - 0x189];
	c_list_item_handler handler;
};

/* "subtitle setting list" (vtable 0x45d4f0; profile_and_variant_screens.cpp): subtitles only where the
   language of the map is not the game's (0), always (1) or never (2) */
class c_subtitle_setting_list : public c_ui_item_list
{
public:
	c_subtitle_setting_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[3];
	c_list_item_handler handler;
};

/* "choose model list" (vtable 0x45d8c8; profile_and_variant_screens.cpp): the model of the player */
class c_choose_model_list : public c_ui_item_list
{
public:
	c_choose_model_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	c_list_item_handler handler;
};

/* "xbox live appear offline list" (vtable 0x45cb58; profile_and_variant_screens.cpp): whether the user
   appears offline to others */
class c_xbox_live_appear_offline_list : public c_ui_item_list
{
public:
	c_xbox_live_appear_offline_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	c_list_item_handler handler;
};

/* "controller settings edit list" (vtable 0x45d240; profile_and_variant_screens.cpp): the controller settings
   of the profile being edited */
class c_controller_settings_edit_list : public c_ui_item_list
{
public:
	c_controller_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[6];
	c_list_item_handler handler;
};

/* "multiplayer settings edit list" (vtable 0x45d478; profile_and_variant_screens.cpp): the model, the four
   colors and the emblem of the profile being edited */
class c_multiplayer_settings_edit_list : public c_ui_item_list
{
public:
	c_multiplayer_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[7];
	c_list_item_handler handler;
};

/* "choose player color list" (vtable 0x45d850; profile_and_variant_screens.cpp): the 18 colors, for one of
   the four colors of a profile */
class c_choose_player_color_list : public c_ui_item_list
{
public:
	c_choose_player_color_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
	/* which of the profile's four colors is chosen, 0 to 3 */
	long color_slot_index;
};

/* "choose emblem list" (vtable 0x45d7e0; profile_and_variant_screens.cpp): the images for one of the two
   parts of a profile's emblem. mode 0 is the foreground, 1 the background. */
class c_choose_emblem_list : public c_ui_item_list
{
public:
	c_choose_emblem_list(word user_flags, long mode);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
	long mode;
};

/* "legalese acceptance list" (vtable 0x458988; main_menu.cpp): to decline or accept the legal notice */
class c_legalese_acceptance_list : public c_ui_item_list
{
public:
	c_legalese_acceptance_list(word user_flags);

	virtual void *get_item_data();
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	c_list_item_handler handler;
	bool accepted;
};

/* "main menu list" (vtable 0x458a70; main_menu.cpp): the five choices of the main menu */
class c_main_menu_list : public c_ui_item_list
{
public:
	c_main_menu_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[5];
	c_list_item_handler handler;
};

/* an item of the multiplayer pause menu's list (vtable 0x4592f0): B, back or start closes the menu */
class c_mp_pause_game_list_item : public c_ui_list_entry
{
public:
	c_mp_pause_game_list_item();

	virtual bool handle_event(s_widget_event *event);
};

/* "mp pause game list" (vtable 0x459298; mp_pause_game.cpp): the pause menu of a multiplayer game. Some
   choices are only there for the leader of the session, or if the rules allow them. */
class c_mp_pause_game_list : public c_ui_item_list
{
public:
	c_mp_pause_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_mp_pause_game_list_item items[5];
	c_list_item_handler handler;
};

/* "difficulty list" (vtable 0x45d688; profile_and_variant_screens.cpp): the campaign's four difficulties */
class c_difficulty_list : public c_ui_item_list
{
public:
	c_difficulty_list(word user_flags);

	virtual void initialize();
	virtual bool handle_event(s_widget_event *event) { return c_ui_item_list::handle_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
	/* set for the difficulty of a squad's campaign, clear for the solo campaign */
	bool is_for_squad;
	bool unknown_2a1;
};

/* "custom game maps" (vtable 0x45d618; profile_and_variant_screens.cpp): the multiplayer maps. Downloaded
   maps are only there once a signed in player has reached the last level of the campaign. */
class c_custom_game_maps_list : public c_ui_item_list
{
public:
	c_custom_game_maps_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void select_last_map();

	c_ui_list_entry items[14];
	/* set where the list opened after the choice of a variant: picking a map leaves the squad's map as it is */
	bool follows_variant_choice;
	c_list_item_handler handler;
};

/* "campaign level handles" (vtable 0x45ca68; profile_and_variant_screens.cpp): the campaign's levels, up to
   the one after the furthest that a signed in player has reached. is_for_squad is set for the levels of a
   squad, which start at map 0x69. */
class c_campaign_level_handles_list : public c_ui_item_list
{
public:
	c_campaign_level_handles_list(word user_flags, bool is_for_squad);

	/* Focuses the last level chosen if it appears in the list. */
	virtual void initialize();
	virtual bool handle_event(s_widget_event *event) { return c_ui_item_list::handle_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[15];
	c_list_item_handler handler;
	bool is_for_squad;
	/* Reserving a save file unlocks solo level selection. Squad play skips this requirement. */
	bool unlocked;
	/* the map of the last level in the list */
	long last_map_id;
};

/* "game engine variant category list" (vtable 0x45cad8; profile_and_variant_screens.cpp): the game types. A
   choice makes a new variant of the type (create) or opens the list of its variants: to edit them
   (edit_settings), to choose one and then a map (chooses_map_next), or, with no flag set, to choose the variant
   of the squad. */
class c_game_engine_variant_category_list : public c_ui_item_list
{
public:
	c_game_engine_variant_category_list(word user_flags);

	/* with no flag set, focuses the game type of the variant that was chosen last */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void select_variant_engine();

	c_ui_list_entry items[9];
	bool edit_settings;
	bool create;
	bool chooses_map_next;
	c_list_item_handler handler;
};

/* The game type screen (vtable 0x45aff0, settings_and_options_screens.cpp) copies its flags
   to the list in before_load. */
class c_variant_game_engine_type_screen : public c_screen_with_menu
{
public:
	c_variant_game_engine_type_screen(long channel, long window_slot, word user_flags, long screen_id,
		bool edit_settings, bool create, bool chooses_map_next);

	virtual void before_load();
	virtual screen_load_proc get_load_proc();

	c_game_engine_variant_category_list list;
	bool edit_settings;
	bool create;
	bool chooses_map_next;
};

/* "clan member privileges" (vtable 0x45bab0; profile_and_variant_screens.cpp): the rank to give to a clan
   member, 0 to 3, which the user confirms in a dialog */
class c_clan_member_privileges_list : public c_ui_item_list
{
public:
	c_clan_member_privileges_list(word user_flags);
	virtual ~c_clan_member_privileges_list();

	/* focuses the member's present rank */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void select_current_privilege();

	c_ui_list_entry items[4];
	c_list_item_handler handler;
	/* the rank that the dialog asks about */
	long privilege;
};

/* the clan member privileges screen (vtable 0x45bb08; settings_and_options_screens.cpp) */
class c_clan_member_privileges_screen : public c_screen_with_menu
{
public:
	c_clan_member_privileges_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_clan_member_privileges_list list;
};

/* "xbox live message list" (vtable 0x45cf40; profile_and_variant_screens.cpp): what can be done with an
   online message, such as to accept, decline, answer or delete it */
class c_xbox_live_message_list : public c_ui_item_list
{
public:
	c_xbox_live_message_list(word user_flags);
	~c_xbox_live_message_list();

	/* B (button 1) makes the screen go back, and X (2) plays the voice mail again */
	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	/* sets the message and lists what can be done with it */
	void set_message(struct s_online_message_view *message);

	c_ui_list_entry items[14];
	/* the message the screen shows */
	struct s_online_message_view *message;
	c_list_item_handler handler;
};

/* The screen that picks a level of the campaign (vtable 0x45ae38; settings_and_options_screens.cpp).
   is_for_squad selects the level list of a squad. */
class c_level_select_screen : public c_screen_with_menu
{
public:
	c_level_select_screen(long channel, long window_slot, word user_flags, bool is_for_squad);
	__forceinline c_level_select_screen(long channel, long window_slot, word user_flags);

	/* shows the focused level's picture and description */
	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_campaign_level_handles_list list;
};

/* c_campaign_loading_screen::loading_mode */
enum { _campaign_loading_chosen_map = 0 };

/* The campaign loading screen (settings_and_options_screens.cpp) starts the level once the map
   is open, the menu music's silence interval has elapsed and the loading bar is full. */
class c_campaign_loading_screen : public c_ui_screen
{
public:
	c_campaign_loading_screen(long channel, long window_slot, word user_flags);

	virtual void dispose();
	virtual void update_tree();
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* the screen only copies and starts the map in the first mode, and nothing sets another */
	long loading_mode;
	/* A load failure or an open dialog requests a return only once. */
	bool has_requested_return;
};

/* What the actions menu works on. The screen uses the mode for its prompts and the list uses it to select the
   editor. */
enum e_actions_screen_mode
{
	_actions_screen_profile = 0,
	_actions_screen_game_variant = 1
};

/* What can be done with a saved profile or variant: edit, rename or delete it (settings_and_options_screens.cpp). */
class c_actions_list : public c_ui_item_list
{
public:
	c_actions_list(word user_flags);

	virtual void *get_item_data();
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	long mode;
	c_ui_list_entry items[3];
	c_list_item_handler handler;
};

class c_actions_screen : public c_screen_with_menu
{
public:
	c_actions_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	long mode;
	c_actions_list list;
};

#endif
