/* WINDOW_CHANNELS.H: the window manager's screen channels (the vtables at
   0x45997c, 0x4599a8, 0x4599dc, 0x459a08 and 0x459a34). The window manager
   at 0x54d598 (constructed by 0x147645) holds them: see window_manager.cpp. */

#ifndef WINDOW_CHANNELS_H
#define WINDOW_CHANNELS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_message_entries.h"
#include <stddef.h>

/* a screen request as the channels keep and build them: the parameters,
   with field_c cleared on construction */
struct s_screen_request : s_screen_parameters
{
	s_screen_request()
	{
		field_c = 0;
	}

	/* fills this request in place: screen_parameters_initialize on the request itself */
	void build(word type, dword *id, short user_flags, long a, long b, long load)
	{
		screen_parameters_initialize((s_message *)this, type, id, user_flags, a, b, load);
	}
};

class c_window_channel
{
public:
	c_window_channel();

	virtual void clear();
	virtual void reset();
	virtual void v2() {}
	virtual void dispose();
	virtual void update();
	virtual void render(long window);
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *request);
	virtual void v7();
	virtual void remove(c_ui_screen *screen);
	virtual void v9();
	virtual void v10();

	/* whether the focused screen takes a user's (or controller's) input */
	bool window_channel_has_user(long user_index);
	bool window_channel_is_controller_required(long controller);

	long controller_slot_index;
	c_ui_screen *current;
	c_ui_screen *next;
	s_screen_request request;
	c_ui_screen *previous;
	c_ui_screen *focus;
};

/* whether a window has a screen or one coming (unknown_1473b6.cpp) */
bool window_channel_has_screen(c_window_channel *window);

/* the channel with a transition state (0x45997c) */
class c_menu_background_channel : public c_window_channel
{
public:
	c_menu_background_channel();

	virtual void clear();
	virtual void v2();
	virtual void dispose();
	virtual void update();
#if GAME_BUILD
	/* 0x234dc7: this channel only calls its slot 3 here. Without the slot the whole game would run the base's own
	   (0x2352d3), which also plays the closing screen's sound. verified at 0x4599a0 */
	virtual void v9() { dispose(); }
#endif
	virtual void v10();

	void *get_transition(short index, long *value, short *count, short *frames);

	long transition_keys;
	real start_scale;
	byte unknown40[0x10];
	real end_scale;
	byte unknown54[0xc];
	long transition_time;
	long state;
};

/* a queued request (0x28 bytes, from the user interface allocator) */
struct s_queued_request
{
	s_queued_request *next;
	s_screen_request request;
	long window;
};

/* the channel with a queue of requests (0x4599a8) */
class c_screen_history_channel : public c_window_channel
{
public:
	c_screen_history_channel();

	virtual void clear();
	virtual void dispose();
	virtual void set_next(c_ui_screen *screen, s_screen_parameters *request);
	virtual void v7();
	virtual void v9();
	virtual void v11(short count);
	virtual short v12(long window);

	s_queued_request *queue;
	bool closes_when_history_empty;
	bool preserves_history;
};

/* a channel derived from the queued one without overrides (its vtable is
   identical to 0x4599a8): the window manager's five at 0x54d62c */
class c_menu_window_channel : public c_screen_history_channel
{
public:
	c_menu_window_channel();
};

/* 0x459a08 */
class c_priority_dialog_channel : public c_window_channel
{
public:
	c_priority_dialog_channel();

	virtual void update();

	long m38;
	long m3c;
};

/* a message the notification channel shows (0x50 bytes; 0x6d080 reads one):
   its type picks the bitmap, its entry gives the sender's name */
struct s_channel_message
{
	long type;
	long id;
	s_entry entry;
	bool flags[4];
	byte unknown4c[4];
};

struct s_channel_slot
{
	dword time;
	byte unknown04[4];
	s_channel_message message;
	bool shown;
	byte unknown59[7];
};

/* 0x459a34 */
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

/* a channel with the base's vtable (0x4599dc, folded with the base's): the
   window manager's five windows of channel 1 */
class c_dialog_window_channel : public c_window_channel
{
public:
	c_dialog_window_channel();
};

/* the screen settings copied out by window_manager_get_target_player (0x78 bytes) */
struct s_window_manager_target_player
{
	dword data[0x1e];
};

struct s_window_manager_754
{
	word data[0x6a2 / 2];
};

struct s_window_manager_df6
{
	word data[0x92 / 2];
};

struct s_window_manager_e94
{
	dword data[0x1c];
};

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

/* the window manager (0x54d598, constructed by 0x147645; window_manager.cpp):
   the windows of each channel, three per-controller arrays of five (the
   fifth, index 4, is shared by all controllers) and three single windows
   that only take index 4. window_manager_get_channel_window maps a channel and an index to one
   of them. The profile being edited (g_profile_edit_state, at +0x1038) is defined on its
   own, as are 0x54d5a0 (value08) and 0x54e7cc (m1234), and
   the other files read them by those names; 0x1476c7 clears them through these
   members, since retail keeps those stores in order with the stores to the
   rest of the object. */
class c_window_manager
{
public:
	c_window_manager();

	byte render_window_index[4];
	bool active;
	byte debug_display_flags[0x08 - 0x05];
	/* the game variant screens leave out two engines while this is set */
	bool requires_online_play;
	byte unknown09[0xc - 0x09];
	/* the kind of join to start for the first signed in user (set by 0x2395dc,
	   sent by 0x14a08f) */
	long pending_join_type;
	/* the e_shell_mode whose event handler 0x14954a runs */
	char shell_mode;
	byte unknown11[0x14 - 0x11];
	color3f depth_range;
	long m20;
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
	c_ui_screen *screens[0x23];
	s_window_manager_target_player settings;
	/* the online tasks that look up the selected player's clans (0x148893) */
	long team_task;
	long team_members_task;
	s_window_manager_754 team_details;
	s_window_manager_df6 team_member_details;
	byte clan_invite_sender[0xe94 - 0xe88];
	s_window_manager_e94 online_menu_user;
	long edited_variant_file_index;
	union
	{
		s_game_variant edited_variant;
		byte variant_edit_buffer[0x130];
	};
	/* the profile being edited (g_profile_edit_state) */
	s_profile_edit profile_edit;
	bool has_selected_variant;
	byte unknown1221[3];
	long selected_variant_index;
	long campaign_id;
	long campaign_map_id;
	long selected_challenge_level;
	/* g_campaign_resume_requested */
	bool is_campaign_resume_requested;
	byte was_campaign_chosen;
	byte message_local_time[0x10];
	byte unknown1246[0x1248 - 0x1246];
	s_window_manager_1248 main_menu_music;
	byte music_and_content_status[0x1264 - 0x125c];
	/* window manager time when the main menu was last focused */
	dword last_menu_focus_time;
};

typedef char assert_window_manager_input_time[(offsetof(c_window_manager, last_input_time) == 0x24) ? 1 : -1];
typedef char assert_window_manager_menu_time[(offsetof(c_window_manager, last_menu_focus_time) == 0x1264) ? 1 : -1];
typedef char assert_window_manager_size[(sizeof(c_window_manager) == 0x1268) ? 1 : -1];

extern c_window_manager g_window_manager;
#define g_window_manager_last_input_time (g_window_manager.last_input_time)

/* The nine words below are fields of the window manager at 0x54d598 in retail. In the game build they are these
   fields, so readers and writers share them; the check build keeps them as separate globals, named for their retail
   addresses: folding them in moves its data and costs matches. */
#if GAME_BUILD
/* globals.h names the fields by their addresses, for the whole game alone; here each address is held to its field */
#include "globals.h"
typedef char assert_window_manager_fields[
	offsetof(c_window_manager, requires_online_play) == 0x54d5a0 - 0x54d598 && offsetof(c_window_manager, shell_mode) == 0x54d5a8 - 0x54d598 &&
	offsetof(c_window_manager, depth_range) == 0x54d5ac - 0x54d598 && offsetof(c_window_manager, m20) == 0x54d5b8 - 0x54d598 &&
	offsetof(c_window_manager, profile_edit) == 0x54e5d0 - 0x54d598 && offsetof(c_window_manager, is_campaign_resume_requested) == 0x54e7cc - 0x54d598 &&
	offsetof(c_window_manager, was_campaign_chosen) == 0x54e7cd - 0x54d598 && offsetof(c_window_manager, music_and_content_status) == 0x54e7f4 - 0x54d598 ? 1 : -1];
#endif
#define g_main_menu_last_focus_time (g_window_manager.last_menu_focus_time)

/* the session menu values at 0x54e7b8..0x54e7c8 are these window manager
   fields: stores to them may alias other stores, as retail orders them
   (0x2c4ea0) */
#define g_game_variant_edit_file_index (g_window_manager.edited_variant_file_index)
#define g_game_variant_edit_buffer (g_window_manager.edited_variant)
#define g_window_manager_has_variant (g_window_manager.has_selected_variant)
#define g_window_manager_variant_index (g_window_manager.selected_variant_index)
#define g_window_manager_campaign_id (g_window_manager.campaign_id)
#define g_window_manager_campaign_map_id (g_window_manager.campaign_map_id)
#define g_window_manager_campaign_difficulty (g_window_manager.selected_challenge_level)

struct s_screen_sort_entry
{
	c_ui_widget *screen;
	real depth;

	short layer;
};

/* the user interface globals (0x148350): the screen tint */
struct s_tag_reference_8
{
	dword group_tag;
	long tag_index;
};

/* a widget animation of the user interface globals (0x2c bytes): the
   keyframes of each animation type */
struct s_widget_animation_keys
{
	long value;
	short frames;
	short pad;
	long target;
};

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

/* the widgets every screen of a set shows (0x18 bytes) */
struct s_widget_set
{
	byte unknown00[8];
	long model_count;
	s_model_block *models;
	long bitmap_count;
	s_bitmap_block *bitmaps;
};

struct s_ui_globals_definition
{
	byte unknown00[0x48];
	short value48;
	short value4a;
	real typewriter_text_scale;
	byte unknown50[0x60 - 0x50];
	color3f depth_range;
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
	/* the subtitles' unicode string list (0x1496f6) */
	long subtitle_string_list_index;
	byte unknown148[0x158 - 0x148];
	long range_count;
	struct s_user_interface_globals_range
	{
		short lower;
		short upper;
	} *ranges;
	/* the screens' titles: four sizes (picked by the definition's flags) */
	short title_fonts[4];
	color4f title_color;
	struct
	{
		s_widget_bounds title;
		s_widget_bounds subtitle;
	} title_bounds[4];
	/* the main menu's music, a looping sound (main_menu_music.cpp) */
	s_tag_reference_8 main_menu_music;
	/* how long the music stays silent before the menu moves on
	   (milliseconds) */
	long main_menu_music_silence_time;
};

/* the user interface globals tag (ui_definition.cpp) */
s_ui_globals_definition *ui_definition_get(void);

/* the render window passed down to the screens */
class c_render_window
{
public:
	void window_fill_background(dword color);
};

#endif
