/* The lists of choices in the game's menus: the main and pause menus, campaign and multiplayer setup,
   the profile and variant editors, and Xbox Live. A variant is a named set of multiplayer rules.
   Some of the screens that show these lists are here too, with the settings that decide how they open.
   The campaign loading screen has no list. It waits for the selected map and starts it.
   The conventions above c_profile_variant_menu hold for every list. After them, c_main_menu_list shows the
   simple case of one row per choice, and c_saved_variant_menu one whose choices can outnumber the rows. */

#ifndef USER_INTERFACE_LISTS_H
#define USER_INTERFACE_LISTS_H

#include "base_definitions.h"
#include "screen_widgets.h"
#include "game_loop.h"
#include "gamepad_preferences.h"
#include "network_voice_state.h"
#include "online_player_status_texts.h"
#include "pause_game.h"
#include "settings_menu_rows.h"

enum
{
	k_visible_variant_count = 15,
	/* The saved files that a device's list can hold (k_saved_game_location_count, 0x1000) and the built-in ones
	   (k_saved_game_builtin_file_count, 101), both in saved_game_storage.h. The New Variant row is extra. */
	k_listed_variant_limit = 0x1065
};

/* c_campaign_loading_screen::loading_mode. The only mode starts the campaign map that the window manager holds,
   chosen from the level list or read from a saved game. */
enum { _campaign_loading_chosen_map = 0 };

/* The kind of saved file that the actions screen offers to edit, rename or delete. The screen picks its title
   and prompt by it, and the list picks the editor. */
enum e_actions_screen_mode
{
	_actions_screen_profile = 0,
	_actions_screen_game_variant = 1
};

/* Each list owns one pool record per choice and reuses rows as the player scrolls.
   get_item_data returns the row widgets. get_item_count counts rows, which can differ from choices.
   bind_item_row sets text and pictures. The row's datum index identifies a record or is NONE.
   A choice number can differ from its pool index. The skin supplies arrows and row animations.
   All lists ignore the skin index passed as the second argument to bind_item_row.
   When A or Start reaches the list and no window blocks activation, handler calls handle_item for the
   focused row, if any. It passes the button event as a controller reference and a pointer to a copy of
   the row's datum index, possibly NONE.
   user_flags has one bit for each controller that may use the list.
   The original shares identical methods between lists (user_interface_list_methods.cpp). */

/* The Settings menu. It opens the profile selector or starts the variant editor, which asks for the game type. */
class c_profile_variant_menu : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 3 };

	c_profile_variant_menu(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	/* Always false. Only the first two row widgets are used. */
	bool has_third_row;
};

/* Who can join the squad. Invite Only appears when the console is connected to Xbox Live. */
class c_squad_privacy_setting_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 3 };

	c_squad_privacy_setting_list(word user_flags);

	/* Focuses the squad's current privacy setting if the list includes it. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The Xbox Live menu offers the last playlist, the choice of a playlist, a custom game and downloads.
   A playlist is a set of games for matchmaking. The menu remembers every choice except downloads. */
class c_xbox_live_menu_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_xbox_live_menu_list(word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The controller settings of both pause menus. Five of the six show at once, and each opens a list of its own.
   A choice there immediately requests a profile save, which can finish in the background. */
class c_mp_controller_settings_game_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_mp_controller_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The player's multiplayer handicap, from 0 for none to 3. Each step takes a quarter off the player's full
   shield and off the damage the player deals to others. A choice goes into the controller's player slot, and on to the
   session if the slot has a user there. Then the list requests a return to the previous screen. */
class c_handicap_settings_edit_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_handicap_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The variant editor shares player, vehicle and weapon settings across game types.
   Score, teams and game rules need a page for the current game type. */
class c_variant_editing_options_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 6 };

	c_variant_editing_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The profile editor offers controller and multiplayer settings, voice output, voice masking,
   online visibility and subtitles. */
class c_player_profile_edit_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 6 };

	c_player_profile_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* What the friends tab of the Y menu (online_y_menu.h) offers: a friend request by gamertag, group messages,
   and voice and visibility settings. Game invitations require an Xbox Live session. Both group actions skip
   open friend requests. Game invitations also skip offline friends and squad members. */
class c_friends_options_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 6 };

	c_friends_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];

	/* The Y menu tab lends the list its name and recipient buffers and the roster to read. */
	word *name;  /* Gamertag entered on the keyboard. */
	void *recipient_buffer;  /* Account IDs for a group message or invitation. */
	long recipient_capacity;  /* Number of account IDs the buffer holds. */
	s_record_pool *source;

	c_list_item_handler handler;
};

/* The friends tab opens this screen over the Y menu. */
class c_friends_options_screen : public c_screen_with_menu
{
public:
	c_friends_options_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_friends_options_list list;
};

/* A row of the campaign pause menu. With the focus on any row, Start closes the menu. */
class c_pause_game_list_item : public c_ui_list_entry
{
public:
	c_pause_game_list_item();

	virtual bool on_event(s_widget_event *event);
};

/* The campaign pause menu offers Resume, Revert, Restart Level, Settings and Quit. */
class c_pause_game_list : public c_ui_item_list
{
public:
	c_pause_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_pause_game_list_item items[k_pause_game_item_count];
	c_list_item_handler handler;
};

/* The player's own settings in the multiplayer pause menu. Everyone gets the controller settings, and guests
   get no others. Other players also get voice output and masking on System Link or with voice permission,
   and can choose to appear offline when the console is on Xbox Live. */
class c_mp_player_settings_game_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_mp_player_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* What the clan tab of the Y menu offers. Everyone gets Leave. Unless the member count is one, the menu
   blocks a leader from leaving if the clan list exists and shows no other leader of that clan.
   Ranks above the lowest can also invite a player by name, send the clan a message
   and, in an Xbox Live session, invite the clan to the game. A player without an entry in the clan's roster
   gets only Leave. */
class c_clan_options_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_clan_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];

	/* The Y menu tab lends the list its name and recipient buffers and the roster to read. */
	word *name;  /* Gamertag entered on the keyboard. */
	void *recipient_buffer;  /* Account IDs for a group message or invitation. */
	long recipient_capacity;  /* Number of account IDs the buffer holds. */
	s_record_pool *source;

	c_list_item_handler handler;
};

/* The clan tab opens this screen over the Y menu. */
class c_clan_options_screen : public c_screen_with_menu
{
public:
	c_clan_options_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_clan_options_list list;
};

/* Lists teams allowed by the game rules, with a NONE entry if playing without a team is allowed.
   Only a change sends a new player record to the session. */
class c_mp_change_teams_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_mp_change_teams_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Lists the saved and built-in variants of one game type. Before loading, the screen supplies the game type
   and two flags. is_edit_mode opens the variants for editing and opens_map_selection goes on to the maps.
   With both clear, a choice requests a change to the lobby's variant. */
class c_saved_variant_menu : public c_ui_item_list
{
public:
	c_saved_variant_menu(word user_flags);

	/* Fills the list and ends any edit, after trying to save it unless the variant is built in.
	   Lobby selection then focuses the last choice as select_last_variant does. */
	virtual void initialize();
	/* Rebuilds the list when an edit ends, or when the player confirms the deletion of a file
	   that failed to load. The deletion need not succeed. */
	virtual void update_tree();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	/* Acts on the chosen variant. Edit mode opens actions for a saved one. New Variant starts from the game
	   type's defaults and a built-in variant from a copy. Both ask for a name and show a storage error on
	   failure. Outside edit mode, a choice opens map selection without changing the lobby's variant, or tries
	   to set that variant and closes the screen. An unreadable file prompts for deletion except when copying
	   a built-in variant. */
	void handle_item(s_widget_event_header **controller, long *item);

	/* Rebuilds the pool from the files on disk and the built-in variants. Edit mode adds New Variant first. */
	void fill();
	void fill_and_select_first();
	/* Rebuilds the list and keeps the focused position. A position past the end
	   selects the last entry, as does NONE because it masks to 0xffff. */
	void fill_and_keep_focus();
	/* Focuses the last choice if it loads by name and its file index appears in the list. */
	void select_last_variant();

	c_ui_list_entry items[k_visible_variant_count];
	/* The datum index of each listed variant in file order, then NONE. fill sets them and nothing reads them. */
	long variant_datum_indices[k_listed_variant_limit];
	/* e_saved_game_type of the variants on this screen. */
	long game_type;
	long unused49a0;	/* set to NONE and never read */
	long previous_edit_file_index;  /* NONE if no file was being edited at the last update. */
	/* Edit mode opens actions for a saved variant even when opens_map_selection is set. */
	bool is_edit_mode;
	bool opens_map_selection;
	/* Set when a failed load prompts for deletion. Confirmation resets g_saved_variant_delete_index to NONE. */
	bool refreshes_after_deletion;
	c_list_item_handler handler;
};

/* Voice masking, a disguise for the player's voice, in the profile editor and pause menu. If voice is available,
   a choice also asks the voice engine to change the controller's voice at once. */
class c_voice_mask_list : public c_ui_item_list
{
public:
	c_voice_mask_list(word user_flags);

	/* Focuses the row for the edited voice mask. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_voice_mask_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* Where other players' voices play. Automatic can send radio chat to the headset while nearby voices
   come from their positions on the speakers. The other choices force speakers, force the headset or turn voice off.
   The list takes its name from the pool label "voice through tv list". */
class c_voice_through_tv_list : public c_ui_item_list
{
public:
	c_voice_through_tv_list(word user_flags);

	/* Focuses the row for the edited voice output. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_voice_output_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* The profile's stick layout. An unrecognized choice falls back to the default layout. */
class c_thumbstick_settings_edit_list : public c_ui_item_list
{
public:
	c_thumbstick_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_stick_layout_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* The profile's look sensitivity runs from 1 to 10. Four rows show at once. */
class c_look_sensitivity_settings_edit_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_look_sensitivity_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* Whether to invert the look controls. The original shares this virtual table with the auto level list. */
class c_invert_look_settings_edit_list : public c_ui_item_list
{
public:
	c_invert_look_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* The profile's button layout. An unrecognized choice falls back to the default layout. */
class c_button_settings_edit_list : public c_ui_item_list
{
public:
	c_button_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_button_layout_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* Whether the view levels itself. */
class c_auto_level_settings_edit_list : public c_ui_item_list
{
public:
	c_auto_level_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* Whether the controller vibrates. The profile stores the choice as a disable flag. */
class c_vibration_settings_edit_list : public c_ui_item_list
{
public:
	c_vibration_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[3];
	c_list_item_handler handler;
};

/* Whether the profile asks for subtitles in cutscenes. On always does, Default only when the map and game
   languages differ, and Off never. Any signed-in player's request enables subtitles. The text must be ready
   before it appears. */
class c_subtitle_setting_list : public c_ui_item_list
{
public:
	c_subtitle_setting_list(word user_flags);

	/* Focuses the row for the subtitle choice or the default for an unknown setting. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_subtitle_setting_count];
	c_list_item_handler handler;
};

/* The player chooses one of two models for the profile. */
class c_choose_model_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 2 };

	c_choose_model_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Whether the player appears offline to others. A choice for the controller's own profile immediately requests
   a save if the profile has a file index, and any edit of that profile goes on. A choice for another profile
   waits for the end of its edit. */
class c_xbox_live_appear_offline_list : public c_ui_item_list
{
public:
	c_xbox_live_appear_offline_list(word user_flags);

	/* Focuses the row for the edited profile or, without one, the controller profile. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visibility_row_count];
	c_list_item_handler handler;
};

/* The profile editor shows each controller setting beside its current value. */
class c_controller_settings_edit_list : public c_ui_item_list
{
public:
	c_controller_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_controller_setting_count];
	c_list_item_handler handler;
};

/* Multiplayer appearance in the profile editor, with a model, four colors and two emblem parts. */
class c_multiplayer_settings_edit_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 7 };

	c_multiplayer_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The palette of 18 colors (k_player_palette_count) for one of the profile's four color slots. */
class c_choose_player_color_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_choose_player_color_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	/* Profile color slot, 0 to 3. */
	long color_slot_index;
};

/* What the screens for the player's model, colors and emblem share. Each previews a choice in the edited profile
   as the player moves through the list. With restore_on_back set, B or Back restores the settings saved
   when the screen opened. On the screen for the emblem's foreground, X changes how the emblem is drawn. */
class c_profile_setting_screen : public c_screen_with_menu
{
public:
	c_profile_setting_screen(long screen_id, long channel, long window_slot, word user_flags, void *list);

	virtual bool on_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc() = 0;

	bool restore_on_back;
	byte padding[3];
	/* The s_player_profile_settings that B or Back restores, copied as words. */
	dword settings[sizeof(s_player_profile_settings) / sizeof(dword)];
};

/* The player color screen. color_slot_index says which of the four colors it edits. */
class c_player_color_screen : public c_profile_setting_screen
{
public:
	c_player_color_screen(long channel, long window_slot, word user_flags);
	virtual void update_tree();

	/* Focuses the edited slot's color if listed. The original checks the range of the first color
	   for every slot, so focus moves only if that one is NONE or a palette index. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_choose_player_color_list list;
	long color_slot_index;
};

/* The available images for the foreground or background of the profile's emblem. */
class c_choose_emblem_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_choose_emblem_list(word user_flags, long emblem_part);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	long emblem_part;  /* an e_emblem_part */
};

/* The two answers to the legal notice. Declining opens the console's dashboard. Accepting continues to the
   initial screen. */
class c_legalese_acceptance_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 2 };

	c_legalese_acceptance_list(word user_flags);

	virtual void *get_item_data();
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	bool unused_acceptance_flag;  /* Set to false and never read. Accepting opens the next screen directly. */
};

/* The main menu offers Campaign, Xbox Live, Split Screen, System Link and Settings.
   It remembers the choice even if a warning takes the place of the screen. */
class c_main_menu_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_main_menu_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* A row of the multiplayer pause menu. With the focus on it, B, Back or Start starts closing the menu and
   counts as handled. Other events go to the base list entry, which gives the result. */
class c_mp_pause_game_list_item : public c_ui_list_entry
{
public:
	c_mp_pause_game_list_item();

	virtual bool on_event(s_widget_event *event);
};

/* The multiplayer pause menu always offers Quit, Settings and Handicap. Custom game rules
   can add Change Teams. Players on the leader's console also get Squad Privacy in network
   games and End Game outside matchmaking. */
class c_mp_pause_game_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_mp_pause_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_mp_pause_game_list_item items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The campaign difficulty menu remembers separate choices for solo and squad play. */
class c_difficulty_list : public c_ui_item_list
{
public:
	c_difficulty_list(word user_flags);

	/* Focuses the last difficulty for this mode. */
	virtual void initialize();
	virtual bool on_event(s_widget_event *event) { return c_ui_item_list::on_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	/* Sets and saves the campaign difficulty and cancels any resume request.
	   The leader's console also requests a lobby change. Squad play closes this
	   screen. Solo play opens the loading screen. */
	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_game_difficulty_count];
	c_list_item_handler handler;
	/* Set for the difficulty of a squad's campaign, clear for the solo campaign. */
	bool is_for_squad;
	bool unused_2a1;  /* Set to false and never read. */
};

/* The multiplayer maps to choose from. The constructor preloads their pictures. Downloaded maps appear once a
   signed-in player's saved profile has finished the last level of the main campaign. The test compares map IDs,
   so a finished level with a greater ID counts too, and a campaign without levels always passes. */
class c_custom_game_maps_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 14 };

	c_custom_game_maps_list(word user_flags);

	/* Focuses the last map chosen, if listed. This happens after a variant choice too, because
	   the screen sets follows_variant_choice only later, in on_loaded. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);
	void select_last_map();

	c_ui_list_entry items[k_visible_row_count];
	/* Set when the list follows a variant choice. Choosing a map then requests a return to
	   _screen_after_variant_map_choice, an ID that no screen has. The list stays open and
	   the squad's map stays unchanged. */
	bool follows_variant_choice;
	c_list_item_handler handler;
};

/* The campaign menu lists levels through the one after the furthest level any signed-in player
   has finished. Squad play starts at the first cooperative level and always offers at least that level
   if it exists. */
class c_campaign_level_handles_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 15 };

	c_campaign_level_handles_list(word user_flags, bool is_for_squad);

	/* Focuses the remembered campaign level if listed. The first signed-in player supplies it, or the
	   default level stands in for a player without a profile file. With no player or a level of NONE,
	   it comes from the global preferences or, if they have none either, is the default. */
	virtual void initialize();
	virtual bool on_event(s_widget_event *event) { return c_ui_item_list::on_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	/* Selects the level and requests its map in the background. Squad play then closes the list. Solo play
	   opens difficulty selection, but does none of this without a save file reservation.
	   A failed reservation shows a dialog in either mode. */
	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	bool is_for_squad;
	/* Set once a save file is reserved for the campaign. Solo play needs one, squad play goes on without. */
	bool has_save_file_reservation;
	/* Map ID of the last level offered. */
	long last_map_id;
};

/* The menu of game types. A choice leads to the variants of that type, or creates one. The flags edit_settings,
   create and chooses_map_next select what happens. With all three clear, a submenu lets the player choose the
   squad's variant. The menu omits Juggernaut and Territories when online play is required. */
class c_game_engine_variant_category_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 9 };

	c_game_engine_variant_category_list(word user_flags);

	/* In squad setup, focuses the game type of the last variant chosen if that variant
	   is found and its type is listed. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);
	void select_variant_engine();

	c_ui_list_entry items[k_visible_row_count];
	bool edit_settings;  /* Opens the list of variants of the chosen game type in edit mode. */
	bool create;  /* Creates and loads a file, then asks for a name. A failure shows a storage error. */
	bool chooses_map_next;  /* Choosing a variant opens the map list without changing the lobby variant. */
	c_list_item_handler handler;
};

/* The screen with the menu of game types. Its three flags tell the list whether a choice leads to editing,
   creation or map selection. With all three clear it leads to squad setup. */
class c_variant_game_engine_type_screen : public c_screen_with_menu
{
public:
	c_variant_game_engine_type_screen(long channel, long window_slot, word user_flags, long screen_id,
		bool edit_settings, bool create, bool chooses_map_next);

	/* Copies the three mode flags to the list. */
	virtual void before_load();
	virtual screen_load_proc get_load_proc();

	c_game_engine_variant_category_list list;
	bool edit_settings;
	bool create;
	bool chooses_map_next;
};

/* The ranks that a clan member can get. The list asks for confirmation before it requests the change,
   and a transfer of leadership takes a second one. */
class c_clan_member_privileges_list : public c_ui_item_list
{
public:
	c_clan_member_privileges_list(word user_flags);
	/* Clears the confirmation dialog's reference to this list. */
	virtual ~c_clan_member_privileges_list();

	/* Focuses the member's current rank if a member is known (a nonzero ID) and the rank is listed. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);
	void select_current_privilege();

	c_ui_list_entry items[k_clan_rank_count];
	c_list_item_handler handler;
	/* Rank awaiting confirmation. */
	long privilege;
};

/* The screen with the list of ranks for the clan member selected in the Y menu. */
class c_clan_member_privileges_screen : public c_screen_with_menu
{
public:
	c_clan_member_privileges_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_clan_member_privileges_list list;
};

/* The message screen offers actions that fit the current invitation, request or message. */
class c_xbox_live_message_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 14 };

	c_xbox_live_message_list(word user_flags);
	/* Clears the confirmation dialog's reference to this list. */
	~c_xbox_live_message_list();

	/* Handles the message buttons and returns true if the list or its base widget handles the event.
	   B asks the screen, if there is one, to go back. X always counts as handled and requests the
	   voice mail again, or plays an error sound if no recording is ready. */
	virtual bool on_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);
	/* Rebuilds the actions and focuses the first. NULL clears the list. */
	void set_message(struct s_online_message_view *message);

	c_ui_list_entry items[k_visible_row_count];
	/* Points into the display screen's array of received messages. Initially NULL. */
	struct s_online_message_view *message;
	c_list_item_handler handler;
};

/* The campaign level selector shows the picture and description of the focused level. */
class c_level_select_screen : public c_screen_with_menu
{
public:
	c_level_select_screen(long channel, long window_slot, word user_flags, bool is_for_squad);
	/* Creates the level selector for solo play. level_select_screen_load_campaign expands it inline. */
	__forceinline c_level_select_screen(long channel, long window_slot, word user_flags);

	/* Updates the picture and description as the focus moves. */
	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_campaign_level_handles_list list;
};

/* The campaign loading screen waits for the map, a nearly full progress bar and the pause after
   the menu music, then starts the map. A load failure or a dialog open or queued on a dialog or submenu
   channel triggers one return request. These checks stop when the screen starts closing. */
class c_campaign_loading_screen : public c_ui_screen
{
public:
	c_campaign_loading_screen(long channel, long window_slot, word user_flags);

	/* Resets the transition. In chosen-map mode, first asks again for a map copy still queued or underway.
	   This neither waits nor raises the copy's priority. */
	virtual void dispose();
	virtual void update_tree();
	/* Discards the child widgets and starts the transition with an empty bar. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Only _campaign_loading_chosen_map starts the selected map. */
	long loading_mode;
	/* Set once the screen has asked to go back, after a load failure or because of a dialog. */
	bool has_requested_return;
};

/* The actions menu offers Edit, Rename and Delete for a saved profile or game variant. */
class c_actions_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 3 };

	c_actions_list(word user_flags);

	virtual void *get_item_data();
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	/* Starts editing or renaming the profile or variant, or asks for confirmation before deletion.
	   The menu closes even if *item is NONE or the action fails. */
	void handle_item(s_widget_event_header **controller, long *item);

	long mode;  /* e_actions_screen_mode */
	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The actions screen owns the action list and sets the file type's title and prompt
   if it finds the prompt label. */
class c_actions_screen : public c_screen_with_menu
{
public:
	c_actions_screen(long channel, long window_slot, word user_flags);

	/* Cancels the edit on B or Back, then passes every event to the base screen for navigation
	   and returns true if that handles it. */
	virtual bool on_event(s_widget_event *event);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	long mode;  /* e_actions_screen_mode */
	c_actions_list list;
};

#endif
