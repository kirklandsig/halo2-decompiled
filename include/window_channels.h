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
		field_c = 0;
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
	virtual void v2() {}
	/* frees the screens */
	virtual void dispose();
	virtual void update();
	/* window is the address of a c_render_window */
	virtual void render(long window);
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *request);
	/* Starts closing the current screen unless it is already closing. */
	virtual void v7();
	/* takes a screen out of the window and frees it */
	virtual void remove(c_ui_screen *screen);
	/* frees the screens but keeps a request for the current one */
	virtual void v9();
	/* loads the screen again that v9 kept a request for */
	virtual void v10();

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

/* the main menu's background, which fades with the kind of screen in front of it */
class c_menu_background_channel : public c_window_channel
{
public:
	c_menu_background_channel();

	virtual void clear();
	virtual void v2();
	virtual void dispose();
	virtual void update();
#if GAME_BUILD
	/* The original's background channel only frees its screens here. Without this override the PC version
	   would run c_window_channel::v9, which also keeps a request to load the current screen again. */
	virtual void v9() { dispose(); }
#endif
	virtual void v10();

	void *get_transition(short index, long *value, short *count, short *frames);

	/* two animation keyframes of 0x14 bytes each, from here to transition_time; the scales are 0 to 1 */
	long transition_keys;
	real start_scale;
	byte unknown40[0x10];
	real end_scale;
	byte unknown54[0xc];
	/* The background fade lasts 250 milliseconds by default. */
	long transition_time;
	/* The focused screen selects a fade state from 0 to 3. The initial state is NONE. */
	long state;
};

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
	virtual void v7();
	virtual void v9();
	/* goes back this many screens */
	virtual void v11(short count);
	/* goes back to the screen with this ID; returns how many screens back it was, or 0 if it is not there */
	virtual short v12(long screen_id);

	s_queued_request *queue;
	bool closes_when_history_empty;
	bool preserves_history;
};

/* the menu windows of channel 5 */
class c_menu_window_channel : public c_screen_history_channel
{
public:
	c_menu_window_channel();
};

/* the window of channel 0, which takes input before all others */
class c_priority_dialog_channel : public c_window_channel
{
public:
	c_priority_dialog_channel();

	virtual void update();

	/* update clears both when the first is set */
	long m38;
	long m3c;
};

/* a message the notification channel shows, filled in by online_notification_receive: its type picks the
   icon, its entry gives the sender's name */
struct s_channel_message
{
	long type;
	long id;
	s_online_message_entry entry;
	bool flags[4];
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

/* the window of channel 4: the prompt for the online menu and the notices of new messages */
class c_online_notification_channel : public c_window_channel
{
public:
	c_online_notification_channel();

	virtual void dispose();
	virtual void update();
	virtual void render(long window);

	c_ui_screen *online_prompt_screen;
	c_ui_screen *notification_screen;
	s_channel_slot slots[4];
	dword last_poll_time;
};

/* the windows of channel 1, for dialogs and waiting screens */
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
struct s_window_manager_754
{
	word data[0x6a2 / 2];
};

/* that player's membership of the clan */
struct s_window_manager_df6
{
	word data[0x92 / 2];
};

/* the player record of the user who opened the online menu */
struct s_window_manager_e94
{
	dword data[0x1c];
};

/* the main menu's music; main_menu_music.h describes these fields as s_main_menu_music */
struct s_window_manager_1248
{
	s_window_manager_1248()
	{
		m10 = NONE;
		playing = 0;
		wanted = 0;
		mc = 0;
		enabled = 0;
	}

	long playing;
	long wanted;
	long enabled;
	long mc;
	long m10;
};

/* The window manager (g_window_manager, window_manager.cpp). Channels 1, 3 and 5 have five windows each, one
   for each controller and a fifth, index 4, that all controllers share. Channels 0, 2 and 4 have only the
   shared window. window_manager_get_channel_window finds the window for a channel and an index. The windows
   are drawn in the order default, 5, 4, 3, 2, 1, 0, so that channel 0 is in front. The manager also keeps
   what the menus have selected and the profile and game variant that are being edited. */
class c_window_manager
{
public:
	c_window_manager();

	/* the index of the windows being drawn, read as a long, or NONE */
	byte render_window_index[4];
	bool active;
	/* the first draws a frame inside the screen's edges, the third numbers the widgets */
	byte debug_display_flags[0x08 - 0x05];
	/* the game variant screens leave out two engines while this is set */
	bool requires_online_play;
	byte unknown09[0xc - 0x09];
	/* the kind of join that window_manager_send_pending_join starts for the first signed in user, or 0 */
	long pending_join_type;
	/* an e_shell_mode, or NONE while no map is loaded */
	char shell_mode;
	byte unknown11[0x14 - 0x11];
	/* the near, reference and far depth of the widgets drawn, in this order */
	color3f depth_range;
	/* the manager's clock, in milliseconds; the times below and the widgets' animations use it */
	long time_milliseconds;
	/* Records the UI time of the last controller event or initial screen opening for attract mode */
	dword last_input_time;
	long opening_fade_start_time;
	c_menu_background_channel default_window;
	c_menu_window_channel windows_5[5];
	c_window_channel windows_3[5];
	c_dialog_window_channel windows_1[5];
	c_priority_dialog_channel window_0;
	byte unknown444[4];
	c_online_notification_channel window_4;
	byte unknown60c[4];
	c_window_channel window_2;
	/* the screens that the next update frees */
	c_ui_screen *screens[0x23];
	s_target_player_selection target_player;
	/* the online tasks that look up the selected player's clans (window_manager_set_target_player) */
	long team_task;
	long team_members_task;
	s_window_manager_754 team_details;
	s_window_manager_df6 team_member_details;
	byte clan_invite_sender[0xe94 - 0xe88];
	s_window_manager_e94 online_menu_user;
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
	byte message_local_time[0x10];
	byte unknown1246[0x1248 - 0x1246];
	s_window_manager_1248 main_menu_music;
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
	c_ui_widget *screen;
	real depth;

	short layer;
};

/* a reference to a tag: its group and its index */
struct s_tag_reference_8
{
	dword group_tag;
	long tag_index;
};

/* the keyframes of one part of a widget animation: the time they take together in milliseconds, how many
   there are, and their address in target */
struct s_widget_animation_keys
{
	long value;
	short frames;
	short pad;
	long target;
};

/* A widget animation. Its first part plays forward when a screen opens and backward when the user goes back
   from it. Its second part plays forward when a further screen replaces the screen and backward when the user
   returns to it. The idle keyframes play in between. */
struct s_widget_animation_definition
{
	byte unknown00[4];
	s_widget_animation_keys a;
	s_widget_animation_keys b;
	long idle_playback_time;
	short mode;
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

/* the user interface globals tag: what the screens of one shell mode share */
struct s_ui_globals_definition
{
	byte unknown00[0x48];
	short value48;
	short value4a;
	real typewriter_text_scale;
	color4f progress_bar_color;
	/* copied to the window manager's depth_range */
	color3f depth_range;
	/* laid over what is behind a screen, as strong as the screen has faded in */
	color4f tint;
	byte unknown7c[0x120 - 0x7c];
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
	byte unknown148[0x158 - 0x148];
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
CHECK_OFFSET(s_ui_globals_definition, progress_bar_color, 0x50);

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
