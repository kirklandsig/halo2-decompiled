/* The windows that show the user interface's screens, the window manager that holds them all, and the tag
   with the interface's shared settings. Each window is an object of a channel class. A channel holds the
   current screen, the next one, the previous one while it closes, and the widget with the focus. */

#ifndef WINDOW_CHANNELS_H
#define WINDOW_CHANNELS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_message_entries.h"
#include "ui_drawing_and_resources.h"
#include "layout_checks.h"
#include <xtl.h>
#include <xonline.h>

/* What a screen is loaded with, as the channels keep it. This type marks a request kept to load the current
   screen again. */
enum { k_screen_reload_type = 0x7fff };

struct s_screen_request : s_screen_parameters
{
	s_screen_request()
	{
		unused0c = 0;
	}

	/* A non-null id receives the request's saved focus.
	   A null id clears the saved focus to NONE. */
	void build(word type, dword *id, short user_flags, long channel, long window_slot, long load)
	{
		screen_parameters_initialize((s_screen_parameters *)this, type, id, user_flags, channel, window_slot, load);
	}
};

class c_window_channel
{
public:
	c_window_channel();

	/* forgets the screens without freeing them */
	virtual void clear();
	virtual void reset();
	/* prepares the window for a new map */
	virtual void prepare_for_map() {}
	/* frees the screens */
	virtual void dispose();
	virtual void update();
	/* window is the address of a c_render_window */
	virtual void render(long window);
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *request);
	/* Starts closing the current screen unless it is already closing. */
	virtual void go_back();
	/* takes a screen out of the window and frees it */
	virtual void remove(c_ui_screen *screen);
	/* frees the screens but keeps a request for the current one */
	virtual void unload_screens();
	/* loads the screen again that unload_screens kept a request for */
	virtual void reload_screen();

	/* whether the focused widget takes a user's input; the second does not count widgets for all users */
	bool window_channel_has_user(long user_index);
	bool window_channel_is_controller_required(long controller);

	/* 0 to 3 for a controller's window, 4 for the one that all controllers share */
	long controller_slot_index;
	c_ui_screen *current;
	c_ui_screen *next;
	s_screen_request request;
	c_ui_screen *previous;
	/* the focused widget, which may be a screen or a widget in one */
	c_ui_screen *focus;
};

/* whether a window has a current or a next screen (window_manager.cpp) */
bool window_channel_has_screen(c_window_channel *window);

/* a keyframe of a widget animation: the opacity (scale) and the offset from the widget's own place */
struct s_widget_animation_key
{
	long unknown00;
	real scale;
	point3f offset;
};
CHECK_SIZE(s_widget_animation_key, 0x14);

/* the main menu's background, which fades with the kind of screen in front of it */
class c_menu_background_channel : public c_window_channel
{
public:
	c_menu_background_channel();

	virtual void clear();
	virtual void prepare_for_map();
	virtual void dispose();
	virtual void update();
#if GAME_BUILD
	/* The original's background channel only frees its screens here. Without this override the PC version
	   would run c_window_channel::unload_screens, which also keeps a request to load the current screen again. */
	virtual void unload_screens() { dispose(); }
#endif
	virtual void reload_screen();

	void *get_transition(short index, long *cycle_time, short *direction, short *frame_count);

	// The background changes only the opacity of the two widget keyframes.
	union
	{
		s_widget_animation_key transition_keys[2];
		struct
		{
			long unknown38;
			real start_scale;
			byte unknown40[0x10];
			real end_scale;
			byte unknown54[0xc];
		};
	};
	/* The background fade lasts 250 milliseconds by default. */
	long transition_time;
	/* The focused screen selects a fade state from 0 to 3. The initial state is NONE. */
	long state;
};

CHECK_OFFSET(c_menu_background_channel, transition_keys, 0x38);
CHECK_OFFSET(c_menu_background_channel, end_scale, 0x50);
CHECK_OFFSET(c_menu_background_channel, transition_time, 0x60);

/* Each history entry keeps the reload request and stores the screen ID. */
struct s_queued_request
{
	s_queued_request *next;
	s_screen_request request;
	long screen_id;
};

/* a channel that remembers its earlier screens, the last one first, so that the user can go back to them */
class c_screen_history_channel : public c_window_channel
{
public:
	c_screen_history_channel();

	virtual void clear();
	virtual void dispose();
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *request);
	virtual void go_back();
	virtual void unload_screens();
	/* goes back this many screens */
	virtual void go_back_by(short count);
	/* goes back to the screen with this ID; returns how many screens back it was, or 0 if it is not there */
	virtual short go_back_to_screen(long screen_id);

	s_queued_request *queue;
	bool closes_when_history_empty;
	bool preserves_history;
};

/* the windows of the menus */
class c_menu_window_channel : public c_screen_history_channel
{
public:
	c_menu_window_channel();
};

/* the window in front, which takes input before all others */
class c_priority_dialog_channel : public c_window_channel
{
public:
	c_priority_dialog_channel();

	virtual void update();

	/* update clears both when the first is set, but nothing sets it */
	long unknown38;
	long unknown3c;
};

/* The kinds of message a player is told of: the types of the service (e_online_message_type) in its order. */
enum e_channel_message_type
{
	_channel_message_plain,
	_channel_message_friend_request,
	_channel_message_game_invite,
	_channel_message_clan_invite,
	_channel_message_type_5,
	_channel_message_type_6,
	_channel_message_type_7
};

/* a message the notification channel shows, filled in by online_notification_receive: its type picks the
   icon, its entry gives the sender's name */
struct s_channel_message
{
	long type;                      /* an e_channel_message_type */
	long id;
	s_online_message_entry entry;
	/* Nothing reads these four. */
	bool has_text;
	bool has_voice;
	bool has_service_bit_8;         /* _online_message_service_bit_8_flag */
	bool has_service_high_flags;    /* any of k_online_message_service_high_flags */
	byte unknown4c[4];
};

/* one controller's latest message */
struct s_channel_slot
{
	/* The five-second display ends when the window manager's clock passes this time.
	   Zero means the timer is inactive. */
	dword time;
	byte unknown04[4];
	s_channel_message message;
	/* An incoming message sets this flag. Starting the display timer clears it. */
	bool has_pending_message;
	byte unknown59[7];
};

/* the window of the online menu: the prompt for the online menu and the notices of new messages */
class c_online_notification_channel : public c_window_channel
{
public:
	c_online_notification_channel();

	virtual void dispose();
	virtual void update();
	virtual void render(long window);

	c_ui_screen *online_prompt_screen;
	c_ui_screen *notification_screen;
	s_channel_slot slots[4];  /* for each controller */
	dword last_poll_time;
};

/* the windows for dialogs and waiting screens */
class c_dialog_window_channel : public c_window_channel
{
public:
	c_dialog_window_channel();
};

/* The recent players list copies the identity and gamertag at the start of a user record. */
struct s_player_name_request
{
	dword id[3];
	char gamertag[16];
	byte unknown1c[0x70 - 0x1c];
};
CHECK_SIZE(s_player_name_request, 0x70);

/* What s_target_player_selection holds. */
enum e_target_player_type
{
	_target_player_user = 1,
	_target_player_friend,
	_target_player_typed_gamertag
};

/* The player that the online menu works on. Both online records start with the same ID. */
#pragma pack(push, 4)
struct s_target_player_selection
{
	long type;
	union
	{
		XONLINE_USER user;
		XONLINE_FRIEND friend_record;
		char typed_gamertag[16];
		s_player_name_request player;
		s_id_triplet id;
		XUID xuid;
	};
	/* A pending join can be reported even when the friend is playing a different title. */
	bool join_pending;
	byte unknown75[3];
};
#pragma pack(pop)
CHECK_SIZE(s_target_player_selection, 0x78);
CHECK_OFFSET(s_target_player_selection, xuid, 4);
CHECK_OFFSET(s_target_player_selection, user.szGamertag, 0x10);
CHECK_OFFSET(s_target_player_selection, friend_record.szGamertag, 0x10);
CHECK_OFFSET(s_target_player_selection, join_pending, 0x74);

/* the clan of that player */
struct s_target_clan_words
{
	word data[0x6a2 / 2];
};

/* that player's membership of the clan */
struct s_target_clan_member_words
{
	word data[0x92 / 2];
};

/* the player record of the user who opened the online menu */
struct s_menu_user_words
{
	dword data[0x1c];
};

/* How a user follows a friend into a game, kept while the user's own game ends (online_friend_join_game). */
enum e_pending_join
{
	_pending_join_none = 0,
	_pending_join_alone,
	_pending_join_leave_squad,
	_pending_join_bring_squad
};

/* the main menu's music; main_menu_music.h describes these fields as s_main_menu_music */
struct s_window_manager_music
{
	s_window_manager_music()
	{
		sound_index = NONE;
		playing = 0;
		wanted = 0;
		time = 0;
		enabled = 0;
	}

	long playing;
	long wanted;
	long enabled;
	long time;
	long sound_index;
};

/* What can be drawn over the menus to check them. */
enum e_debug_display
{
	_debug_display_safe_frame = 0,	/* a frame around the part that every television shows */
	_debug_display_unused_1,	/* cleared at the start and never read */
	_debug_display_widget_numbers = 2,	/* each widget's number in its definition */
	k_debug_display_count
};

enum { k_removed_screen_limit = 0x23 };

/* The window manager (g_window_manager, window_manager.cpp). The menus, the submenus and the dialogs have
   five windows each, one for each controller and a fifth, k_window_channel_shared_window, that all controllers share.
   The other channels have only the shared window. window_manager_get_channel_window finds the window for a channel and
   an index. The windows are drawn in this order: the background, the menus, the online menu, the submenus, the keyboard,
   the dialogs and the priority dialog in front. The manager also keeps what the menus have selected and the profile and
   game variant that are being edited. */
class c_window_manager
{
public:
	c_window_manager();

	/* the index of the windows being drawn, read as a long, or NONE */
	byte render_window_index[4];
	bool active;
	/* an e_debug_display gives the index */
	byte debug_display_flags[k_debug_display_count];
	/* the game variant screens leave out two engines while this is set */
	bool requires_online_play;
	byte unknown09[0xc - 0x09];
	/* an e_pending_join, which window_manager_send_pending_join starts for the first signed in user */
	long pending_join_type;
	/* the e_map_type of the loaded scenario, or NONE while no map is loaded */
	char shell_mode;
	byte unknown11[0x14 - 0x11];
	/* the near, reference and far depth of the widgets drawn, in this order */
	color3f depth_range;
	/* the manager's clock, in milliseconds; the times below and the widgets' animations use it */
	long time_milliseconds;
	/* Records the UI time of the last controller event or initial screen opening for attract mode */
	dword last_input_time;
	long opening_fade_start_time;
	c_menu_background_channel background_window;
	c_menu_window_channel menu_windows[k_windows_per_channel];
	c_window_channel submenu_windows[k_windows_per_channel];
	c_dialog_window_channel dialog_windows[k_windows_per_channel];
	c_priority_dialog_channel priority_dialog_window;
	byte unknown444[4];
	c_online_notification_channel online_menu_window;
	byte unknown60c[4];
	c_window_channel keyboard_window;
	/* the screens that the next update frees */
	c_ui_screen *removed_screens[k_removed_screen_limit];
	s_target_player_selection target_player;
	/* the online tasks that look up the selected player's clans (window_manager_set_target_player) */
	long team_task;
	long team_members_task;
	s_target_clan_words team_details;
	s_target_clan_member_words team_member_details;
	/* the clan whose invitation the user answers (clan_invite_accept) */
	XUID inviting_clan;
	s_menu_user_words online_menu_user;
	/* Identifies the saved variant file being edited, copied or deleted */
	long edited_variant_file_index;
	union
	{
		/* Holds the working copy of the game variant while its settings or name are edited */
		s_game_variant edited_variant;
		byte variant_edit_buffer[0x130];
	};
	/* The settings screens edit a working copy of the player profile here. */
	s_profile_edit profile_edit;
	/* The session menus keep their hopper and campaign selections in the window manager. */
	bool has_selected_hopper;
	byte unknown1221[3];
	/* The lobby uses this hopper for matchmaking. */
	long selected_hopper_index;
	/* Identifies the campaign used with the map ID to look up the selected scenario */
	long campaign_id;
	/* Stores the map ID used to display and start the selected campaign level */
	long campaign_map_id;
	/* Stores the difficulty selected for the next campaign map */
	long selected_challenge_level;
	bool is_campaign_resume_requested;
	byte was_campaign_chosen;
	/* when the message that the message screen shows was sent */
	SYSTEMTIME message_local_time;
	byte unknown1246[0x1248 - 0x1246];
	s_window_manager_music main_menu_music;
	byte music_and_content_status[0x1264 - 0x125c];
	/* when the main menu last had the focus */
	dword last_menu_focus_time;
};

CHECK_OFFSET(c_window_manager, last_input_time, 0x24);
CHECK_OFFSET(c_window_manager, last_menu_focus_time, 0x1264);
CHECK_SIZE(c_window_manager, 0x1268);

extern c_window_manager g_window_manager;

/* Some fields of the window manager are also used under global names, such as g_window_manager_time_ms. In
   the PC version globals.h maps those names to the fields, so that there is one copy of each. The matching
   build keeps them as separate globals, because the original's code needs it so. */
#if GAME_BUILD
/* globals.h finds the fields by their addresses in the original; this checks them against the class */
#include "globals.h"
CHECK_LAYOUT(offsetof(c_window_manager, requires_online_play) == 0x54d5a0 - 0x54d598 && offsetof(c_window_manager, shell_mode) == 0x54d5a8 - 0x54d598 &&
	offsetof(c_window_manager, depth_range) == 0x54d5ac - 0x54d598 && offsetof(c_window_manager, time_milliseconds) == 0x54d5b8 - 0x54d598 &&
	offsetof(c_window_manager, profile_edit) == 0x54e5d0 - 0x54d598 && offsetof(c_window_manager, is_campaign_resume_requested) == 0x54e7cc - 0x54d598 &&
	offsetof(c_window_manager, was_campaign_chosen) == 0x54e7cd - 0x54d598 && offsetof(c_window_manager, music_and_content_status) == 0x54e7f4 - 0x54d598);
#endif


/* a widget to draw, with what it is sorted by */
struct s_screen_sort_entry
{
	c_ui_widget *widget;
	real depth;
	short layer;
};

/* a reference to a tag: its group and its index */
struct s_tag_reference_8
{
	dword group_tag;
	long tag_index;
};

/* One part of a widget animation. playback_time is the time that all its keyframes take, in milliseconds, and keyframes
   the address of the array. */
struct s_widget_animation_keys
{
	long playback_time;
	short keyframe_count;
	short pad;
	long keyframes;
};

/* A widget animation. Its first part plays forward when a screen opens and backward when the user goes back
   from it. Its second part plays forward when a further screen replaces the screen and backward when the user
   returns to it. The idle keyframes play in between. */
struct s_widget_animation_definition
{
	byte unknown00[4];
	s_widget_animation_keys opening;
	s_widget_animation_keys replacing;
	long idle_playback_time;
	/* how the idle keyframes repeat (ui_widgets.cpp) */
	short idle_playback;
	short pad22;
	short idle_keyframe_count;
	short pad26;
	long idle_keyframes;
};

/* the models and bitmaps that every screen of a set shows */
struct s_widget_set
{
	byte unknown00[8];
	long model_count;
	s_model_block *models;
	long bitmap_count;
	s_bitmap_block *bitmaps;
};

/* A dialog. A zero text handle or default choice takes the setting of its group. */
struct s_dialog_entry
{
	long dialog_id;
	byte flags;
	byte unknown05;
	char default_choice;
	byte unknown07;
	long title;
	long message;
	long first_choice;
	long second_choice;
};
CHECK_SIZE(s_dialog_entry, 0x18);

/* Dialogs that share a string list and default texts. */
struct s_dialog_group
{
	byte unknown00[4];
	byte flags;
	byte unknown05;
	char default_choice;
	byte unknown07[5];
	long string_list_index;
	long title;
	long message;
	long first_choice;
	long second_choice;
	long dialog_count;
	s_dialog_entry *dialogs;
};
CHECK_SIZE(s_dialog_group, 0x28);

/* the user interface globals tag: what the screens of one shell mode share */
struct s_ui_globals_definition
{
	byte unknown00[0x48];
	/* a text that is typed out: the delay for each character in milliseconds, and the character that shows as the
	   cursor */
	short typing_delay;
	word cursor_character;
	real typewriter_text_scale;
	color4f progress_bar_color;
	/* copied to the window manager's depth_range */
	color3f depth_range;
	/* laid over what is behind a screen, as strong as the screen has faded in */
	color4f tint;
	byte unknown7c[0x88 - 0x7c];
	long dialog_group_count;
	s_dialog_group *dialog_groups;
	/* by e_ui_sound */
	s_tag_reference_8 sounds[k_ui_sound_count];
	byte unknownf8[0x110 - 0xf8];
	s_tag_reference_8 cursor_bitmap;
	/* the string list with the texts of the interface that belong to no one screen */
	s_tag_reference_8 string_list;
	long animation_count;
	s_widget_animation_definition *animations;
	long widget_set_count;
	s_widget_set *widget_sets;
	byte unknown130[0x138 - 0x130];
	long skin_count;
	s_tag_reference_8 *skins;
	byte unknown140[0x144 - 0x140];
	/* the string list with the screens' subtitles */
	long subtitle_string_list_index;
	byte unknown148[4];
	/* the string list with the names of the game types */
	long game_type_string_list_index;
	byte unknown150[0x158 - 0x150];
	/* the ranges of player levels; a range's index picks its icon */
	long range_count;
	struct s_user_interface_globals_range
	{
		short lower;
		short upper;
	} *ranges;
	/* Screen flags select one of four fonts and the corresponding title and subtitle bounds. */
	short title_fonts[4];
	color4f title_color;
	struct
	{
		s_widget_bounds title;
		s_widget_bounds subtitle;
	} title_bounds[4];
	/* a looping sound (main_menu_music.cpp) */
	s_tag_reference_8 main_menu_music;
	/* how long the music stays silent before the menu moves on, in milliseconds */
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

/* the screen rectangle that the screens are drawn in; only its address is passed down */
class c_render_window
{
public:
	void window_fill_background(dword color);
};

/* Passes an event to the focused widget or its nearest ancestor that takes the user's input, and tells
   whether it was handled. While the window cannot accept input, every event counts as handled. */
bool __fastcall window_channel_dispatch_event(c_window_channel *channel, s_widget_event *event);

/* Checks that the focus is in the current screen and that this screen is neither opening nor closing. */
bool __fastcall window_channel_can_accept_input(c_window_channel *channel);

/* Frees the previous screen without waiting for its closing animation. */
void __fastcall window_channel_release_previous_screen(c_window_channel *channel);

/* Clears the focus or gives it to a screen or a widget. A widget that is neither in the current nor in the
   next screen is ignored. */
void __fastcall window_channel_set_focus(c_window_channel *channel, c_ui_screen *screen);

/* Starts the exit animation on the current screen unless it is already closing. */
void __fastcall window_channel_close_current_screen(c_window_channel *channel);

#endif
