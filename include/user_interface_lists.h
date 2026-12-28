/* This file covers the main and pause menus, campaign and multiplayer setup, profile and variant
   editors, and Xbox Live. Some screens keep their list and the settings that determine how it opens.
   The campaign loading screen waits for the selected map and starts it.
   See the conventions above c_profile_variant_menu, then c_main_menu_list for one row per choice
   or c_saved_variant_menu for choices that can outnumber the rows. */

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
	k_listed_variant_limit = 0x1065  /* Saved files and built-in variants, excluding the New Variant row. */
};

/* The campaign loading screen starts the map chosen in the menu. */
enum { _campaign_loading_chosen_map = 0 };

/* The actions screen chooses prompts and the list chooses an editor for the same file. */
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
   On activation, handler passes handle_item the button event as a controller reference and a pointer
   to a copy of the datum index, possibly NONE. user_flags selects controllers by bit.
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

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Xbox Live offers the last playlist, playlist selection, a custom game and downloads.
   The menu remembers every choice except downloads. */
class c_xbox_live_menu_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_xbox_live_menu_list(word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Both pause menus show five of six controller settings at once.
   Each selection immediately requests a profile save, which can finish in the background. */
class c_mp_controller_settings_game_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_mp_controller_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Sets the player's multiplayer handicap (0 to 3) in the slot and sends the record
   to the session before closing if the slot has a session user. */
class c_handicap_settings_edit_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_handicap_settings_edit_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The friends tab offers a request by gamertag, group messages, voice and visibility settings.
   Game invitations require an online session. */
class c_friends_options_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 6 };

	c_friends_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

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

/* Start closes the campaign pause menu while any row has focus. */
class c_pause_game_list_item : public c_ui_list_entry
{
public:
	c_pause_game_list_item();

	virtual bool handle_event(s_widget_event *event);
};

/* The campaign pause menu offers Resume, Revert, Restart Level, Settings and Quit. */
class c_pause_game_list : public c_ui_item_list
{
public:
	c_pause_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_pause_game_list_item items[k_pause_game_item_count];
	c_list_item_handler handler;
};

/* Guests get only controller settings in the multiplayer pause menu. Other players also get
   voice output and masking on System Link or with voice permission, and can choose to appear
   offline when the console is on Xbox Live. */
class c_mp_player_settings_game_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_mp_player_settings_game_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* The clan tab offers Leave to everyone. Ranks above the lowest can also invite players
   by name, send group messages and invite the clan to an Xbox Live game. */
class c_clan_options_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_clan_options_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Lists saved and built-in variants of one game type. Before loading, the screen supplies
   the game type and two flags for editing, map selection or lobby selection. */
class c_saved_variant_menu : public c_ui_item_list
{
public:
	c_saved_variant_menu(word user_flags);

	/* Fills the list, tries to save pending edits and clears the edit.
	   Lobby selection focuses the last choice if it loads and appears in the list. */
	virtual void initialize();
	/* Rebuilds the list when editing ends or the player confirms deletion after
	   a failed load requests a refresh. Deletion need not succeed. */
	virtual void update_tree();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);

	/* Edit mode opens actions for a saved variant. New Variant uses the game type defaults and a built-in
	   variant starts a copy. Both ask for a name and show a storage error on failure. Outside edit mode,
	   a choice opens map selection without changing the lobby variant or tries to set the squad's variant
	   and closes the screen. An unreadable file prompts for deletion except when copying a built-in variant. */
	void handle_item(s_controller_reference **controller, long *item);

	/* Rebuilds the pool. Edit mode adds New Variant first. */
	void fill();
	void fill_and_select_first();
	/* Rebuilds the list and keeps the focused position. A position past the end
	   selects the last entry, as does NONE because it masks to 0xffff. */
	void fill_and_keep_focus();
	/* Focuses the last choice if it loads by name and its file index appears in the list. */
	void select_last_variant();

	c_ui_list_entry items[k_visible_variant_count];
	/* Datum indices in file order, with NONE in unused slots. */
	long variants[k_listed_variant_limit];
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

/* Voice masking in the profile editor and pause menu. A choice also requests a live
   mask change for the controller if voice is available. */
class c_voice_mask_list : public c_ui_item_list
{
public:
	c_voice_mask_list(word user_flags);

	/* Focuses the row for the edited voice mask. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_voice_mask_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x18c - 0x189];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_voice_output_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x28c - 0x289];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_stick_layout_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x28c - 0x289];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x28c - 0x289];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x18c - 0x189];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_button_layout_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x28c - 0x289];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x18c - 0x189];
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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_setting_row_count];
	bool saves_on_selection;  /* Pause menus request a save on selection. */
	byte padding[0x18c - 0x189];
	c_list_item_handler handler;
};

/* Any signed-in player can enable subtitles. On always requests them, Default only
   when the map and game languages differ, and Off never does. */
class c_subtitle_setting_list : public c_ui_item_list
{
public:
	c_subtitle_setting_list(word user_flags);

	/* Focuses the row for the subtitle choice or the default for an unknown setting. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* Whether to appear offline. Only the controller's own profile gets an immediate
   save request, if it has a file index. The list resumes any prior edit of that profile. */
class c_xbox_live_appear_offline_list : public c_ui_item_list
{
public:
	c_xbox_live_appear_offline_list(word user_flags);

	/* Focuses the row for the edited profile or, without one, the controller profile. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* A palette of 18 choices for one of the profile's four colors. */
class c_choose_player_color_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 4 };

	c_choose_player_color_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	/* Profile color slot, 0 to 3. */
	long color_slot_index;
};

/* Model, color and emblem screens preview each choice as the player moves through the list.
   X changes how the foreground emblem is drawn. With restore_on_back set, B or Back restores
   the profile settings saved when the screen opened. */
class c_profile_setting_screen : public c_screen_with_menu
{
public:
	c_profile_setting_screen(long screen_id, long channel, long window_slot, word user_flags, void *list);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc() = 0;

	bool restore_on_back;
	byte padding[3];
	/* a s_player_profile_settings */
	dword settings[sizeof(s_player_profile_settings) / sizeof(dword)];
};

/* The player color screen. color_slot_index says which of the four colors it edits. */
class c_player_color_screen : public c_profile_setting_screen
{
public:
	c_player_color_screen(long channel, long window_slot, word user_flags);
	virtual void update_tree();

	/* Focuses the edited slot's color if listed. The range check always tests the
	   first profile color, which must be NONE or a palette index. */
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

	void handle_item(s_controller_reference **controller, long *item);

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

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	bool accepted;  /* Starts false. Acceptance opens the next screen directly. */
};

/* The main menu offers Campaign, Xbox Live, Split Screen, System Link and Settings.
   It remembers the choice even if a warning interrupts it. */
class c_main_menu_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 5 };

	c_main_menu_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
};

/* A focused row starts closing the multiplayer pause menu and returns true for B,
   Back or Start. Other events go to the base list entry. */
class c_mp_pause_game_list_item : public c_ui_list_entry
{
public:
	c_mp_pause_game_list_item();

	virtual bool handle_event(s_widget_event *event);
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

	void handle_item(s_controller_reference **controller, long *item);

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
	virtual bool handle_event(s_widget_event *event) { return c_ui_item_list::handle_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	/* Sets and saves the campaign difficulty and cancels any resume request.
	   The leader's console also requests a lobby change. Squad play closes this
	   screen. Solo play opens the loading screen. */
	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_game_difficulty_count];
	c_list_item_handler handler;
	/* set for the difficulty of a squad's campaign, clear for the solo campaign */
	bool is_for_squad;
	bool unused_2a1;  /* Set to false when the menu opens. */
};

/* The multiplayer map list preloads map pictures. Downloaded maps appear if the main campaign
   has no map IDs or a signed-in player's saved profile records a finished level whose recognized
   map ID equals or exceeds the highest ID in the main campaign. */
class c_custom_game_maps_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 14 };

	c_custom_game_maps_list(word user_flags);

	/* Tries to restore the previous map even after a variant choice. The screen sets
	   follows_variant_choice later in on_loaded. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	void select_last_map();

	c_ui_list_entry items[k_visible_row_count];
	/* After variant selection, choosing a map requests a return to screen 0xb4.
	   No screen here has that ID. The list stays open and the squad's map stays unchanged. */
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

	/* Focuses the remembered campaign level if listed. The first signed-in player
	   supplies the choice, or the default without a profile file. With no player
	   or a choice of NONE, use the global preference, then the default. */
	virtual void initialize();
	virtual bool handle_event(s_widget_event *event) { return c_ui_item_list::handle_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	/* Requests the map in the background. Squad play closes the list. Solo play
	   needs a save file reservation to request the map and open difficulty selection. */
	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[k_visible_row_count];
	c_list_item_handler handler;
	bool is_for_squad;
	/* Set once a save file is reserved for the campaign. Solo play needs one, squad play goes on without. */
	bool has_save_file_reservation;
	/* Map ID of the last level offered. */
	long last_map_id;
};

/* The game type menu omits Juggernaut and Territories when online play is required.
   With all three mode flags clear, it opens a submenu where the player chooses the squad's variant. */
class c_game_engine_variant_category_list : public c_ui_item_list
{
public:
	enum { k_visible_row_count = 9 };

	c_game_engine_variant_category_list(word user_flags);

	/* In squad setup, focuses the last variant's game type if available. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	void select_variant_engine();

	c_ui_list_entry items[k_visible_row_count];
	bool edit_settings;  /* Opens the list of variants of the chosen game type in edit mode. */
	bool create;  /* Creates and loads a file before asking for a name. */
	bool chooses_map_next;  /* Choosing a variant opens the map list without changing the lobby variant. */
	c_list_item_handler handler;
};

/* The variant screen passes its choice of editor, creation, map selection or squad setup to the game type list. */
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

/* The clan member screen asks for confirmation before requesting a rank change,
   twice for a transfer of leadership. */
class c_clan_member_privileges_list : public c_ui_item_list
{
public:
	c_clan_member_privileges_list(word user_flags);
	/* Clears the confirmation dialog's reference to this list. */
	virtual ~c_clan_member_privileges_list();

	/* Focuses the member's current rank if the ID is nonzero and the rank is listed. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	void select_current_privilege();

	c_ui_list_entry items[k_clan_rank_count];
	c_list_item_handler handler;
	/* Rank awaiting confirmation. */
	long privilege;
};

/* The clan rank screen selects the member's rank if the ID is nonzero and the rank is listed. */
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

	/* Returns true if the list or base widget handles the event. B requests a return
	   if the screen is present. X always counts as handled and requests a voice mail
	   replay or sounds an error if no recording is ready. */
	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_controller_reference **controller, long *item);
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
	/* Creates the level selector for solo play. The campaign loader uses this
	   three-argument constructor inline. */
	__forceinline c_level_select_screen(long channel, long window_slot, word user_flags);

	/* Updates the picture and description as the focus moves. */
	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_campaign_level_handles_list list;
};

/* Campaign loading waits for the map, a nearly full progress bar and the pause after
   the menu music. A load failure or a dialog open or queued on a dialog or submenu
   channel triggers one return request. These checks stop when the screen starts closing. */
class c_campaign_loading_screen : public c_ui_screen
{
public:
	c_campaign_loading_screen(long channel, long window_slot, word user_flags);

	/* Resets the transition. In chosen-map mode, first gives any pending map copy
	   at least background priority without waiting. */
	virtual void dispose();
	virtual void update_tree();
	/* Discards the child widgets and starts the transition with an empty bar. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Only _campaign_loading_chosen_map starts the selected map. */
	long loading_mode;
	/* Records whether the screen has already requested a return after a load failure
	   or because a dialog is open or queued. */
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
	void handle_item(s_controller_reference **controller, long *item);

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

	/* Returns true if the base screen handles the event. B and Back cancel the edit
	   before the screen handles navigation. */
	virtual bool handle_event(s_widget_event *event);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	long mode;  /* e_actions_screen_mode */
	c_actions_list list;
};

#endif
