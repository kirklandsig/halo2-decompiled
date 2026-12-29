/* The windows that show the menus, and the window manager that owns them. The manager sorts screens into channels
   (e_window_channel), such as menus, submenus and dialogs, and each channel has one or more windows.
   A c_channel_window holds the current screen, the screens entering and leaving, and the widget with focus.
   Start with c_window_manager to see which channels have a window for each controller as well as a shared window.
   The manager also keeps the selected online player, profile and variant edits, and menu music settings across
   screens. The messages that the online service announces are here too (s_notification_message), and so is
   s_ui_globals_definition, the animations, sounds, dialog text and drawing settings that the screens share. */

#ifndef WINDOW_CHANNELS_H
#define WINDOW_CHANNELS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_message_entries.h"
#include "ui_drawing_and_resources.h"
#include "layout_checks.h"
#include "port_differences.h"
#include <xtl.h>
#include <xonline.h>

/* unload_screens marks the request for the current screen with this type. */
enum { k_screen_reload_type = 0x7fff };
/* How many screens can wait for removal at once (c_window_manager::removed_screens). */
enum { k_removed_screen_limit = 0x23 };
/* Sets of a title font and label bounds in the interface globals. */
enum { k_screen_title_set_count = 4 };
/* The index of the font for subtitles and typed text. Titles and buttons use it too, unless the interface tags give
   them another. */
enum { k_ui_default_label_font = 1 };

/* Two values of a screen's user_flags, which has a bit for each controller. Every bit is set in the first, which as a
   short is NONE: any controller can answer and none is required. The second has a bit for each of the four controllers
   and more, so all four can answer and all four must stay connected (channel_window_is_controller_required). */
#define k_any_controller_mask 0xffff
#define k_all_controllers_mask 0xff

/* Menu tints and sprite colors pack alpha above the red, green and blue bytes. */
enum { k_ui_color_channel_bits = 8, k_ui_alpha_shift = 24 };
#define k_ui_color_channel_scale 255.f

/* The kind of message that a notification announces (s_notification_message::type). The kinds follow the order of
   e_online_message_type but start at zero. The last three are named after the service's numbers, 5 through 7,
   because their meaning is unknown. */
enum e_notification_type
{
	_notification_type_plain,
	_notification_type_friend_request,
	_notification_type_game_invite,
	_notification_type_clan_invite,
	_notification_type_service_5,
	_notification_type_service_6,
	_notification_type_service_7
};

/* What s_target_player_selection holds. */
enum e_target_player_type
{
	_target_player_user = 1,
	_target_player_friend,
	_target_player_typed_gamertag
};

/* The menu remembers how to join a friend while the current game ends. */
enum e_pending_join
{
	_pending_join_none = 0,
	_pending_join_alone,
	_pending_join_leave_squad,
	_pending_join_bring_squad
};

/* What can be drawn over the menus to check them. */
enum e_debug_display
{
	_debug_display_safe_frame = 0,	/* The frame marks the central 85% of each dimension as safe for television display. */
	_debug_display_unused_1,	/* cleared at the start and never read */
	_debug_display_widget_numbers = 2,	/* Shows definition indices on widgets that support the display. */
	k_debug_display_count
};

/* A window keeps the load parameters for the next screen or for a later reload. */
struct s_screen_request : s_screen_parameters
{
	s_screen_request()
	{
		unused0c = 0;
	}

	/* Sets the destination, controller mask and loader. When supplied, saved_focus_out receives
	   the request's existing focus. Without it the request's saved focus is cleared to NONE. */
	void build(word open_flags, s_screen_focus *saved_focus_out, short user_flags, long channel, long window_slot, long load)
	{
		screen_parameters_initialize(this, open_flags, saved_focus_out, user_flags,
			channel, window_slot, load);
	}
};

/* One window of a channel. The manager updates it once per frame and draws its screens back to front. */
class c_channel_window
{
public:
	c_channel_window();

	/* Forgets the screens, request and focus without freeing anything. */
	virtual void clear();
	/* Closes the window through its own dispose method. */
	virtual void reset();
	/* Prepares for a new map. Only the background resets its fade and loads a screen on the main menu map. */
	virtual void prepare_for_map() {}
	/* Frees the current, queued and previous screens and clears focus. */
	virtual void dispose();

	/* Opens the queued screen, closes the old one and updates the widget trees.
	   On return, the screen tries to restore its saved focus. */
	virtual void update();
	/* Draws the previous, current and queued screens. screen_rect_address is the address of the rectangle that they
	   draw into (c_render_window). During a game the screens can tint what is behind them but never blur it. */
	virtual void render(long screen_rect_address);
	/* Queues the screen for the next update and copies its request.
	   Frees a different screen already waiting to open. */
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *new_request);
	/* Starts closing the current screen unless it is already closing. The window must have one. */
	virtual void go_back();
	/* Frees the screen and clears focus if it belonged to that screen. */
	virtual void remove(c_ui_screen *screen);

	/* Saves the current screen's loader and destination without its focus, then frees all screens. */
	virtual void unload_screens();
	/* Queues the saved screen only if the request still has k_screen_reload_type. */
	virtual void reload_screen();

	/* Returns true if the focused widget accepts input from this controller. */
	bool channel_window_has_user(long controller_index);
	/* Returns true if the focused widget requires this controller to stay connected.
	   k_any_controller_mask requires no controller and k_all_controllers_mask requires all four.
	   Both masks accept input from everyone. */
	bool channel_window_is_controller_required(long controller_index);

	/* A personal slot (0 through 3) or k_window_channel_shared_window. */
	long controller_slot_index;
	c_ui_screen *current;
	c_ui_screen *next; /* Waiting for update to load it. */
	s_screen_request request;
	c_ui_screen *previous; /* Still visible during its closing animation. */
	/* The screen itself or one of its widgets, or null if nothing has focus. */
	c_ui_widget *focus;
};

/* Each key gives the widget's opacity and offset from its usual position.
   Interpolation uses only these two fields. The first word is unused in both fade keys too. */
struct s_widget_animation_key
{
	long unused_key_word;
	real opacity;
	point3f offset;
};
CHECK_SIZE(s_widget_animation_key, 0x14);

/* The shared background fades in or out according to the screen with menu focus. */
class c_menu_background_window : public c_channel_window
{
public:
	c_menu_background_window();

	/* Forgets the screens without freeing them and resets the fade state and both keyframes.
	   dispose frees the screens and resets the same state and keyframes. */
	virtual void clear();
	/* Loads the background immediately on the main menu map. */
	virtual void prepare_for_map();
	virtual void dispose();
	/* Picks the fade for the screen with focus in the shared menu and restarts it when the state changes. */
	virtual void update();
	/* Frees the background screens without saving a reload request, as in the original. The base class would keep a
	   request to load the current screen again. */
	PORT_ONLY(virtual void unload_screens() { dispose(); })
	/* Resets the fade and reloads the main menu background without a saved request. */
	virtual void reload_screen();

	/* Returns the two fade keys and writes the duration in milliseconds, direction (1) and frame count.
	   An animation index of NONE clears the outputs and returns null. */
	void *get_transition(short index, long *cycle_time, short *direction, short *frame_count);

	/* Opacity ranges from 0 to 1. Both offsets stay zero. */
	union
	{
		s_widget_animation_key transition_keys[2];
		struct
		{
			long unused_start_key_word;
			real start_opacity;
			point3f start_offset;
			long unused_end_key_word;
			real end_opacity;
			point3f end_offset;
		};
	};
	/* The background fade lasts 250 milliseconds by default. */
	long transition_time;
	/* Starts at NONE. Shared menu focus selects hidden (0), fade out (1), fade in (2) or shown (3). */
	long state;
};

CHECK_OFFSET(c_menu_background_window, transition_keys, 0x38);
CHECK_OFFSET(c_menu_background_window, start_offset, 0x40);
CHECK_OFFSET(c_menu_background_window, end_opacity, 0x50);
CHECK_OFFSET(c_menu_background_window, end_offset, 0x54);
CHECK_OFFSET(c_menu_background_window, transition_time, 0x60);

/* A menu history entry keeps the loader, saved focus and screen ID for one step back. */
struct s_history_entry
{
	s_history_entry *next; /* The screen before this one. */
	s_screen_request request;
	long screen_id;
};

/* A menu window keeps a stack of requests so the player can return to earlier screens. */
class c_screen_history_window : public c_channel_window
{
public:
	c_screen_history_window();

	/* Forgets the history, screens, request and focus without freeing anything. */
	virtual void clear();
	/* Frees the screens. Only an unload preserves the history. */
	virtual void dispose();
	/* Queues the next screen. Unless the request skips or clears history, tries to save
	   the current screen's request and focus for a return. */
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *new_request);
	/* Goes back one screen. With no history, closes only if closes_when_history_empty is set. */
	virtual void go_back();
	/* Keeps the history across a reload. */
	virtual void unload_screens();
	/* Goes back count steps, treating counts below one as one. If there are too few entries,
	   discards them all and closes the current screen only when closes_when_history_empty is set. */
	virtual void go_back_by(short count);
	/* Goes back to the nearest match and returns the step count. Returns zero if there is no match. */
	virtual short go_back_to_screen(long screen_id);

	s_history_entry *history; /* A stack with the most recent request first. Null when empty. */
	bool closes_when_history_empty; /* The constructor clears it and nothing in the game sets it. */
	/* Set by unload_screens for the next dispose only. */
	bool preserves_history;
};

/* The window of a menu. All its methods are those of the history window. The manager has one per personal slot and
   one for the shared menu. */
class c_menu_window : public c_screen_history_window
{
public:
	c_menu_window();
};

/* A shared dialog in front of every other window, such as a controller reconnect prompt. */
class c_priority_dialog_window : public c_channel_window
{
public:
	c_priority_dialog_window();

	/* Updates the dialog's screens after checking the unused state. */
	virtual void update();

	/* A nonzero state would clear both words. No writer sets the state to a nonzero value. */
	long unused_dialog_state;
	long unused_dialog_data;
};

/* A message that the online service announces to a controller (online_notification_receive).
   The service supplies the message type and ID. The inbox supplies the entry,
   which stays zeroed if the ID is missing. */
struct s_notification_message
{
	long type; /* e_notification_type */
	long id; /* Service message ID. */
	s_online_message_entry entry;
	/* online_notification_receive copies these flags even when the inbox lookup fails. */
	bool has_text;
	bool has_voice;
	bool has_service_bit_8; /* _online_message_service_bit_8_flag */
	bool has_service_high_flags; /* any of k_online_message_service_high_flags */
	byte unknown4c[4];
};

/* The messages announced to one controller. The slot keeps the newest message by send time. A missing inbox entry
   can set the pending flag without replacing the message. */
struct s_notification_slot
{
	/* The five-second deadline uses UI milliseconds. Zero means inactive. Even an expired deadline can open the
	   shared notice, which stays until all deadlines pass. */
	dword display_deadline_ms;
	byte unknown04[4];
	s_notification_message message;
	/* A notification sets this flag. The first poll with no new notification and no active timer starts the
	   five-second timer and clears the flag. */
	bool has_pending_message;
	byte unknown59[7];
};

/* The shared window of the online menu, which opens with Y in the main menu or a pause screen. It also owns two
   screens outside the usual three: the main menu's prompt for the online menu and the notice of a new message. */
class c_online_menu_window : public c_channel_window
{
public:
	c_online_menu_window();

	/* Removes the prompt and notice before disposing of the menu screens. */
	virtual void dispose();
	/* Updates the prompt on the main menu map and the notices and screens on every map.
	   While logged on, polls for messages at least a second apart in UI time.
	   Removing a notice resets last_poll_time to zero, so the next update can poll immediately. */
	virtual void update();
	/* Draws the prompt and notice over the menu. */
	virtual void render(long screen_rect_address);

	c_ui_screen *online_prompt_screen;
	c_ui_screen *notification_screen;
	s_notification_slot slots[k_local_player_limit];
	dword last_poll_time; /* UI milliseconds. */
};

/* The window of a dialog or of an online task screen. All its methods are those of c_channel_window. */
class c_dialog_window : public c_channel_window
{
public:
	c_dialog_window();
};

/* The account ID, account flags and gamertag at the start of an XONLINE_USER. The recent players list fills in
   these fields and clears the rest to select a player as a user (s_target_player_selection). */
struct s_player_name_request
{
	dword id[sizeof(XUID) / sizeof(dword)];
	char gamertag[XONLINE_GAMERTAG_SIZE];
	byte unknown1c[0x70 - 0x1c];
};
CHECK_SIZE(s_player_name_request, 0x70);

#pragma pack(push, 4)
/* The online menu keeps a user, friend or typed name as the target of the next action.
   Only the user and friend records start with an XUID. */
struct s_target_player_selection
{
	long type; /* An e_target_player_type, or zero for no selection. */
	union
	{
		XONLINE_USER user;
		XONLINE_FRIEND friend_record;
		char typed_gamertag[XONLINE_GAMERTAG_SIZE];
		s_player_name_request player;
		s_id_triplet id;
		XUID xuid;
	};
	/* Report an approved direct join to the service if the friend is playing another title. */
	bool report_direct_join;
	byte unknown75[3];
};
#pragma pack(pop)
CHECK_SIZE(s_target_player_selection, 0x78);
CHECK_OFFSET(s_target_player_selection, xuid, 4);
CHECK_OFFSET(s_target_player_selection, user.szGamertag, 0x10);
CHECK_OFFSET(s_target_player_selection, friend_record.szGamertag, 0x10);
CHECK_OFFSET(s_target_player_selection, report_direct_join, 0x74);

/* An XONLINE_TEAM as an array of words: the first clan that the service returned for the selected player. */
struct s_target_clan_words
{
	word data[sizeof(XONLINE_TEAM) / sizeof(word)];
};

/* An XONLINE_TEAM_MEMBER as an array of words: the selected player's own record in that clan. */
struct s_target_clan_member_words
{
	word data[sizeof(XONLINE_TEAM_MEMBER) / sizeof(word)];
};

/* An XONLINE_USER as an array of dwords. The online menu and the selected player's screen copy the user
   from the controller slot that opens them. */
struct s_menu_user_words
{
	dword data[sizeof(XONLINE_USER) / sizeof(dword)];
};

/* The window manager keeps the main menu loop and the screen's music preference.
   s_main_menu_music in main_menu_music.h also covers the stop tick immediately after this record
   (c_window_manager::music_stop_tick). */
struct s_window_manager_music
{
	s_window_manager_music()
	{
		sound_index = NONE;
		applied_request = 0;
		wanted = 0;
		last_change_time_ms = 0;
		enabled = 0;
	}

	long applied_request; /* Last request applied, even if starting the loop failed. */
	long wanted; /* The idle timer requests silence before the attract movie without changing enabled. */
	long enabled; /* The focused screen in the shared menu sets the music preference. */
	long last_change_time_ms; /* UI time when the last request was applied. Zero allows an immediate change. */
	long sound_index; /* Loop index, cleared to NONE as soon as a stop is requested. */
};

/* Holds all windows and what the menus remember between screens: the selected online player, and the profile and
   variant being edited. The game has one, g_window_manager.
   The shared slot draws the background, menu, online menu, submenu, keyboard, dialog and priority dialog in this
   order. Personal slots draw only the menu, submenu and dialog. Movies hide all windows. */
class c_window_manager
{
public:
	c_window_manager();

	/* Slot selected for rendering, stored as a long. NONE means no slot. */
	byte render_window_index[sizeof(long)];
	bool active; /* Opening the initial menu sets this flag. Removing a screen clears it if no window has
	   a current or queued screen. A previous screen can still be visible. */
	/* Indexed by e_debug_display. */
	byte debug_display_flags[k_debug_display_count];
	/* Bars campaign, split screen, system link and playing offline while set. The variant list then omits Juggernaut
	   and Territories. Nothing in the game sets it to true. */
	bool requires_online_play;
	byte unknown09[0xc - 0x09];
	/* An e_pending_join tells how the first signed-in player joins a friend after a map change. The request clears
	   even offline. */
	long pending_join_type;
	/* The type of the loaded map (e_map_type), or NONE between maps. */
	char map_type;
	byte unknown11[0x14 - 0x11];
	/* Red, green and blue hold the near, reference and far widget depths. */
	color3f depth_range;
	/* The UI clock drives widget animations and notification timers. */
	long time_milliseconds;
	/* UI time in milliseconds when the menus opened or the last controller event arrived. */
	dword last_input_time;
	long opening_fade_start_time; /* UI time when the map opened. */
	c_menu_background_window background_window;
	c_menu_window menu_windows[k_windows_per_channel];
	c_channel_window submenu_windows[k_windows_per_channel];
	c_dialog_window dialog_windows[k_windows_per_channel];
	c_priority_dialog_window priority_dialog_window;
	byte unknown444[4];
	c_online_menu_window online_menu_window;
	byte unknown60c[4];
	c_channel_window keyboard_window;
	/* The next update frees each queued screen. Null marks a free slot. */
	c_ui_screen *removed_screens[k_removed_screen_limit];
	s_target_player_selection target_player;
	/* The selected player's clan and member lookups. Xbox Live treats clans as teams, so these four fields named team
	   hold the clan. Each index is NONE when no task is open. */
	long team_task;
	long team_members_task;
	s_target_clan_words team_details;
	s_target_clan_member_words team_member_details;
	/* The clan whose invitation the player is answering. */
	XUID inviting_clan;
	s_menu_user_words online_menu_user;
	/* File being edited, copied or deleted, or NONE outside an edit. */
	long edited_variant_file_index;
	union
	{
		/* The settings and name editors share this copy. Saving or canceling clears it and the file index even if
		   saving fails. The save routine never overwrites built-in files. The keyboard skips saving them and keeps
		   the working copy. */
		s_game_variant edited_variant;
		byte variant_edit_buffer[k_game_variant_size];
	};
	/* The settings screens edit a working copy of the player profile here. */
	s_profile_edit profile_edit;
	/* A hopper is a matchmaking playlist. The session menus remember it and the campaign selection. */
	bool has_selected_hopper;
	byte unknown1221[3];
	/* The lobby uses this playlist only while has_selected_hopper is set. */
	long selected_hopper_index;
	/* Campaign and map IDs select a scenario. Both IDs and the difficulty start at NONE. */
	long campaign_id;
	long campaign_map_id;
	long selected_challenge_level; /* Easy through Legendary once chosen. */
	bool is_campaign_resume_requested; /* Solo campaign startup checks for a saved game. */
	byte was_campaign_chosen; /* Lets a lone online player return to Main Menu after choosing Campaign. */
	/* Last local send time successfully converted for the message label. */
	SYSTEMTIME message_local_time;
	byte unknown1246[0x1248 - 0x1246];
	s_window_manager_music main_menu_music;
	/* The system tick when the menu requested a stop. Code reads it as s_main_menu_music::stop_tick. */
	dword music_stop_tick;
	/* True if the search for downloaded maps fails or a map package fails to load or enter the catalog.
	   The main menu then shows a dialog. */
	byte content_failed;
	byte unknown1261[0x1264 - 0x1261];
	/* Last UI time in milliseconds with Main Menu or Press Start focused. Zero on map load. */
	dword last_menu_focus_time;
};

CHECK_OFFSET(c_window_manager, requires_online_play, 0x8);
CHECK_OFFSET(c_window_manager, last_input_time, 0x24);
CHECK_OFFSET(c_window_manager, profile_edit, 0x1038);
CHECK_OFFSET(c_window_manager, is_campaign_resume_requested, 0x1234);
CHECK_OFFSET(c_window_manager, was_campaign_chosen, 0x1235);
CHECK_OFFSET(c_window_manager, music_stop_tick, 0x125c);
CHECK_OFFSET(c_window_manager, content_failed, 0x1260);
CHECK_OFFSET(c_window_manager, last_menu_focus_time, 0x1264);
CHECK_SIZE(c_window_manager, 0x1268);

/* A visible widget in the list that is sorted for drawing (channel_window_draw_screen), up to 256 per screen from far
   to near. Depths within 0.001 count as equal, so lower layers come first, then higher widget types within a layer. */
struct s_screen_sort_entry
{
	c_ui_widget *widget;
	real depth;
	short layer;
};

/* A tag reference in an interface definition. NONE means no tag is assigned. */
struct s_tag_reference_8
{
	dword group_tag;
	long tag_index;
};

/* One sequence in a widget animation. */
struct s_widget_animation_keys
{
	long playback_time; /* Milliseconds for the whole sequence. */
	short keyframe_count;
	short pad;
	long keyframes; /* Address of the keyframe array. */
};

/* A new screen plays its opening sequence while the old one plays its replacing sequence.
   Going back reverses both sequences and swaps their roles. Idle plays between transitions.
   List rows use the skin's idle animation. The background and its children use fade keys unless their
   animation index is NONE. */
struct s_widget_animation_definition
{
	byte unknown00[4];
	s_widget_animation_keys opening;
	s_widget_animation_keys replacing;
	long idle_playback_time; /* Milliseconds per cycle. */
	/* Play once, back and forth or on repeat, as selected in c_ui_widget::build_animation. */
	short idle_playback;
	short pad22;
	short idle_keyframe_count;
	short pad26;
	long idle_keyframes; /* Address of the idle keyframe array. */
};

/* The interface globals hold sets of models and bitmaps that several screens can share. */
struct s_widget_set
{
	byte unknown00[8];
	long model_count;
	s_model_block *models;
	long bitmap_count;
	s_bitmap_block *bitmaps;
};

/* One dialog in a group. A zero text handle or default choice inherits the group setting. */
struct s_dialog_entry
{
	long dialog_id;
	byte flags; /* k_dialog_uses_other_screen_flag selects the alternate choice screen. */
	byte unknown05;
	char default_choice;
	byte unknown07;
	long title;
	long message;
	long first_choice;
	long second_choice;
};
CHECK_SIZE(s_dialog_entry, 0x18);

/* The interface globals group dialogs that share a string list, default text and initial focus. */
struct s_dialog_group
{
	byte unknown00[4];
	byte flags; /* k_dialog_uses_other_screen_flag selects the alternate choice screen. */
	byte unknown05;
	char default_choice; /* Zero leaves focus unspecified, 1 selects the first choice and 2 the second. */
	byte unknown07[5];
	long string_list_index; /* NONE if no list is supplied. */
	long title;
	long message;
	long first_choice;
	long second_choice;
	long dialog_count;
	s_dialog_entry *dialogs;
};
CHECK_SIZE(s_dialog_group, 0x28);

/* The interface globals tag holds the texts, sounds, animations and drawing settings that all screens share.
   Campaign, multiplayer and the main menu each select shared globals that can name this tag (ui_definition_get). */
struct s_ui_globals_definition
{
	byte unknown00[0x48];
	/* Milliseconds between characters in text that appears one character at a time. */
	short typing_delay;
	word cursor_character;
	real typewriter_text_scale;
	color4f progress_bar_color;
	/* The manager copies these depths before updating the windows. */
	color3f depth_range;
	/* The screen fade scales the opacity of this background tint. */
	color4f tint;
	byte unknown7c[0x88 - 0x7c];
	long dialog_group_count;
	s_dialog_group *dialog_groups;
	/* Indexed by e_ui_sound. */
	s_tag_reference_8 sounds[k_ui_sound_count];
	byte unknownf8[0x110 - 0xf8];
	s_tag_reference_8 cursor_bitmap;
	/* Text shared by all screens. */
	s_tag_reference_8 string_list;
	long animation_count;
	s_widget_animation_definition *animations;
	long widget_set_count;
	s_widget_set *widget_sets;
	byte unknown130[0x138 - 0x130];
	long skin_count;
	s_tag_reference_8 *skins;
	byte unknown140[0x144 - 0x140];
	/* String list for screen subtitles. */
	long subtitle_string_list_index;
	byte unknown148[4];
	/* String list for game type names. */
	long game_type_string_list_index;
	byte unknown150[0x158 - 0x150];
	/* The first range containing the player level picks its icon. Both ends are inclusive. */
	long range_count;
	struct s_user_interface_globals_range
	{
		short lower;
		short upper;
	} *ranges;
	/* Screen flags select the title font and the bounds of both labels. The subtitle uses the default font. */
	short title_fonts[k_screen_title_set_count];
	color4f title_color;
	struct
	{
		s_widget_bounds title;
		s_widget_bounds subtitle;
	} title_bounds[k_screen_title_set_count];
	/* Looping sound for the main menu. */
	s_tag_reference_8 main_menu_music;
	/* The idle timer requests silence this many milliseconds before the attract movie. Campaign startup requires
	   disabled music, a loop index of NONE and more than this many milliseconds since the stop tick.
	   That tick is zero before the first stop request. */
	long main_menu_music_silence_time;
};
CHECK_OFFSET(s_ui_globals_definition, typing_delay, 0x48);
CHECK_OFFSET(s_ui_globals_definition, cursor_character, 0x4a);
CHECK_OFFSET(s_ui_globals_definition, progress_bar_color, 0x50);
CHECK_OFFSET(s_ui_globals_definition, dialog_group_count, 0x88);
CHECK_OFFSET(s_ui_globals_definition, sounds, 0x90);
CHECK_OFFSET(s_ui_globals_definition, cursor_bitmap, 0x110);
CHECK_OFFSET(s_ui_globals_definition, string_list, 0x118);
CHECK_OFFSET(s_ui_globals_definition, animation_count, 0x120);
CHECK_OFFSET(s_ui_globals_definition, game_type_string_list_index, 0x14c);

/* The rectangle on the screen that the menus draw into. The renderer passes the address of a view's
   short_rectangle2d as a c_render_window. */
class c_render_window
{
public:
	/* Fills the whole rectangle with a packed ARGB color. */
	void window_fill_background(dword color);
};

extern c_window_manager g_window_manager;

/* Returns true if the window has a current or queued screen. A window with only a previous screen
   still closing counts as empty. */
bool channel_window_has_screen(c_channel_window *window);

/* Sends an event to the focused widget or the nearest ancestor that accepts this controller's input. Returns true if
   a widget handles it, or false if none accepts the controller or handles the event. A window that cannot accept
   input sends nothing and returns true. */
bool __fastcall channel_window_dispatch_event(c_channel_window *window, s_widget_event *event);

/* Returns true if the focus is in the current screen and that screen is neither opening nor closing. */
bool __fastcall channel_window_can_accept_input(c_channel_window *window);

/* Frees the previous screen without waiting for its closing animation. */
void __fastcall channel_window_release_previous_screen(c_channel_window *window);

/* Gives the window's focus to a screen or a widget, or clears it for null. Any screen can take the focus. Another
   widget must belong to the current or the next screen, or the call does nothing. */
void __fastcall channel_window_set_focus(c_channel_window *window, c_ui_widget *widget);

/* Starts the current screen's exit animation if present and not already closing. */
void __fastcall channel_window_close_current_screen(c_channel_window *window);

#endif
