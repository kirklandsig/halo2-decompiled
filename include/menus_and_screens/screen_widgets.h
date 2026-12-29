/* A menu screen is a tree of widgets: the screen itself, its buttons and lists, and its labels and pictures.
   First come the enumerations, the player profile that the settings screens edit (s_profile_edit) and the request
   that opens a screen (s_screen_parameters). The records named _definition or _block describe a screen in the
   interface tags, the menus' data in a map file. A pane there is one layout of a screen's contents, and a screen
   can have several.
   The classes after them are the live widgets. Begin with c_ui_widget, the base of them all, then read c_ui_screen,
   whose build combines the definition with the controls in an s_screen_layout, and c_ui_item_list for menu lists.
   Input travels up from the focused widget. Animations run down the tree to its children.
   A choice reaches the screen's own code through handlers (c_list_item_delegate) that hang in lists (s_list_head).
   The functions at the end save the edited profile, take a screen out of its window and fill the rows of lists. */

#ifndef SCREEN_WIDGETS_H
#define SCREEN_WIDGETS_H

#include "base_definitions.h"
#include "gamepad_buttons.h"
#include "data_array.h"
#include "real_math_types.h"
#include "game_variant_validation.h"
#include "player_profile_storage.h"
#include "tag_links.h"
#include "user_interface_allocator.h"

enum
{
	k_profile_name_capacity = k_saved_profile_name_capacity,
	k_screen_layout_pane_limit = 6,
	k_ui_model_name_capacity = 32,
	k_ui_camera_axis_count = 3,
	k_text_tab_stop_limit = 8,
	/* the size of s_player_appearance in words of four bytes */
	k_ui_appearance_words = sizeof(s_player_appearance) / sizeof(dword)
};

/* The two images in a player's emblem. */
enum e_emblem_part
{
	_emblem_foreground = 0,
	_emblem_background,
	k_emblem_part_count
};

/* How a request opens its screen. The return flag selects the animations for going back, restores the focus saved
   in the request, if any, and skips the opening sound. The other two flags decide what happens to the screen
   history, the window's list of earlier screens to go back to. The return flag takes nothing from it. */
enum e_screen_open_flags
{
	k_screen_is_return_flag = 1 << 0,
	k_screen_skips_history_flag = 1 << 1, /* the screen that is replaced stays out of the history */
	k_screen_clears_history_flag = 1 << 2 /* the same, and all earlier screens leave the history too */
};

/* A channel holds the windows for one kind of screen. Lower numbers are drawn in front.
   Dialogs, submenus and menus have one window per controller and one shared window.
   Priority dialogs, the keyboard, the online menu and the background use only the shared window. */
enum e_window_channel
{
	_window_channel_priority_dialog = 0,
	_window_channel_dialog,
	_window_channel_keyboard,
	_window_channel_submenu, /* screens that are opened over a menu and close again, without a history */
	_window_channel_online_menu,
	_window_channel_menu,
	_window_channel_background,
	k_window_channel_shared_window = k_local_player_limit, /* The slots before it belong to the controllers. */
	k_windows_per_channel
};

/* s_text_block::flags and s_button_block::flags. Text without an alignment flag is centered, and left wins over
   right. Buttons use only the alignment and pulse flags. */
enum
{
	k_text_block_align_left_flag = 1 << 0,
	k_text_block_align_right_flag = 1 << 1,
	k_text_block_pulses_flag = 1 << 2,
	k_text_block_typed_out_flag = 1 << 3,	/* one character after the other */
	k_text_block_short_buffer_flag = 1 << 4	/* 32 words including the terminator */
};

/* s_button_block::navigation_block_flags. A button passes blocked directions to its parent instead of moving focus. */
enum
{
	k_button_blocks_up_and_down_flag = 1 << 0,
	k_button_blocks_left_and_right_flag = 1 << 1
};

/* The order in which the cells of a grid of widget groups are numbered. */
enum e_widget_grid_order
{
	_widget_grid_by_rows = 0,
	_widget_grid_by_columns
};

/* s_screen_definition::flags that choose one of the title sets in the interface globals (s_ui_globals_definition).
   A set holds the title's font and the places of the title and subtitle. The first flag in the order below wins,
   and without one set zero applies. The subtitle always uses the default font. */
enum
{
	k_screen_title_set_3_flag = 1 << 0,
	k_screen_title_set_2_flag = 1 << 3,
	k_screen_title_set_1_flag = 1 << 4
};

/* The room for the text of a label or a button, with the zero at the end. */
enum
{
	k_ui_text_capacity = 0x100,
	k_short_ui_text_capacity = 0x20
};

/* The kinds of widget. Focus navigation considers types 0 through 5, of which no widget has 4.
   Direct requests bypass this test. */
enum e_ui_widget_type
{
	_ui_widget_screen = 0,
	_ui_widget_list,
	_ui_widget_list_row,
	_ui_widget_button,
	_ui_widget_tab_bar = 5,
	_ui_widget_label,
	_ui_widget_model,
	_ui_widget_image,
	_ui_widget_emblem,
	_ui_widget_group
};

/* What the player did. The first four ask for a move. A button then requests focus for a sibling or passes the
   direction to its parent. A list tries to select another row or scroll its records for Up and Down.
   It passes Left and Right to its parent.
   For a move, s_widget_event::param tells which pad button or stick it came from. For a press, it is an
   e_gamepad_button. */
enum e_widget_event_type
{
	_widget_event_up = 1,
	_widget_event_left,
	_widget_event_down,
	_widget_event_right,
	_widget_event_button,
	/* Nothing in the game sends this event. It would accept the legal notice, or open the matchmaking playlists
	   from the list of squad settings. */
	_widget_event_continue
};

/* The occasions for a widget's animation. The window starts a transition when it changes screens.
   A screen at rest plays its idle animation. */
enum e_widget_animation_kind
{
	_widget_animation_open = 0,
	_widget_animation_open_on_return, /* The player goes back to this screen. */
	_widget_animation_close_on_return, /* The player backs out of this screen. */
	_widget_animation_close,
	_widget_animation_idle
};

/* The bits of s_ui_transition_state::kind_flags. Pausing stops normal keyframe advances.
   Interpolation continues and can still wrap the keyframe index. */
enum
{
	_animation_opening_bit = 0,
	_animation_closing_bit,
	_animation_idle_bit,
	_animation_paused_bit
};

/* Returns true if the animation has this bit set. Widening the flags before the shift matches the original's code. */
#define ANIMATION_FLAG(animation, bit) ((bool)(((dword)(animation).kind_flags >> (bit)) & 1))

/* How playback continues at either end of the keyframes. c_ui_widget::build_animation sets opening and closing
   animations to _animation_loop_none. */
enum e_animation_loop
{
	_animation_loop_none = 0,	/* stays there */
	_animation_loop_repeat,
	_animation_loop_back_once,	/* turns around at the last keyframe and stays at the first */
	_animation_loop_back_and_forth
};

/* c_ui_text_base::flags, the drawing flags shared by button and label text. */
enum
{
	k_text_pulses_flag = 1 << 0,
	k_text_upper_case_flag = 1 << 1,
	k_text_no_shadow_flag = 1 << 2
};

/* Selects one of the row animations in a list's skin, the tag that also supplies the scroll arrows and the labels
   and pictures of each row. */
enum e_list_row_animation
{
	_list_item_gets_focus = 0,
	_list_item_loses_focus,
	_list_item_without_focus
};

/* s_bitmap_block::flags (the first) and s_emblem_block::flags. Excluded emblems do not count in the bounds of the
   row or group around them. A range index (s_widget_item::range_index) tells which range of levels in the
   interface globals the player's level falls in. An emblem that needs one stays hidden without it. */
enum
{
	k_bitmap_is_progress_bar_flag = 1 << 2,
	k_emblem_is_excluded_from_bounds_flag = 1 << 0,
	k_emblem_needs_range_index_flag = 1 << 1
};

/* s_widget_item::flags. A group reads only the fields marked present here. */
enum
{
	k_widget_item_has_text_flag = 1 << 0,
	k_widget_item_has_appearance_flag = 1 << 1,
	k_widget_item_has_team_flag = 1 << 2,
	k_widget_item_has_text_id_flag = 1 << 3,
	k_widget_item_has_inline_text_flag = 1 << 4,
	k_widget_item_has_placeholder_flag = 1 << 5,
	k_widget_item_has_range_flag = 1 << 6,
	k_widget_item_has_default_colors_flag = 1 << 7,
	k_widget_item_has_color_icon_flag = 1 << 8,
	k_widget_item_has_color_flag = 1 << 9
};

class __single_inheritance c_ui_screen;
struct s_screen_parameters;
struct s_screen_layout;
struct short_rectangle2d;

/* The settings screens edit this copy of s_player_profile in g_window_manager.profile_edit.
   The menus use individual appearance bytes and controller bits. The file holds these in larger blocks. */
struct s_player_profile_settings
{
	dword unknown00;
	dword flags; /* Default profile and saved campaign flags in s_player_profile. */
	word name[k_profile_name_capacity];
	byte gamertag[k_saved_gamertag_capacity]; /* Last gamertag, or an empty string. */
	byte unknown058[0x5c - 0x58];
	long last_campaign_level;
	byte unknown060[0xe4 - 0x60];
	long last_playlist_index;
	byte unknown0e8[0xec - 0xe8];
	long furthest_levels[k_game_difficulty_count];
	struct
	{
		dword invert_look : 1;
		dword vibration_disabled : 1;
		dword invert_flight_controls : 1;
		dword auto_level : 1;
		dword unknown_bits : 28;
	} controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
	byte unknown103[0x118 - 0x103];
	/* The fields from here to hint_progress are the profile's s_player_appearance. Some callers copy all of it,
	   starting at the address of colors. */
	byte colors[k_appearance_color_count]; /* Palette indices. */
	byte model;
	/* Indexed by e_emblem_part. */
	byte emblems[k_emblem_part_count];
	/* s_player_appearance::emblem_flags. Its first bit changes how the emblem's shader draws the emblem. */
	bool emblem_toggle;
	byte appearance_tail[0x128 - 0x120];
	dword hint_progress[k_hint_progress_word_count];
	long voice_mask;
	long voice_output;
	byte appear_offline;
	/* e_subtitle_setting in settings_menu_rows.h. 0 uses the default, 1 turns subtitles on and 2 turns them off. */
	byte subtitles;
	byte unknown152[k_saved_profile_size - 0x152];
};
CHECK_SIZE(s_player_profile_settings, k_saved_profile_size);

/* The player profile that the settings screens are editing. Saving goes through the player slot if it still uses this
   profile, otherwise directly to the saved file unless the profile is built in. A profile_index of NONE skips
   saving. */
struct s_profile_edit
{
	long player; /* Local player slot, if any. */
	long profile_index; /* Saved file index or NONE. */
	s_player_profile_settings settings;
};

/* Creates the screen for a request and returns its address, or returns NULL. Menu screens also queue themselves
   in their window. If the window rejects the request, the returned address can point to a freed screen.
   Tabs that cannot open separately use screen_load_none. */
typedef c_ui_screen *(__stdcall *screen_load_proc)(s_screen_parameters *parameters);

/* The focus that a screen had when another one replaced it, kept in its request for the way back.
   datum names the focused record of a list directly under the screen, the first list that has one. It takes
   precedence over widget_id because scrolling can change the record's row. Restoring passes datum to the first list
   directly under the rebuilt screen. That list must exist. If it cannot find the record, focus stays put and
   widget_id is not tried. */
struct s_screen_focus
{
	long unused_focus_word; /* save_focus writes zero and nothing reads it. */
	long widget_id; /* NONE without a focused descendant. */
	long datum; /* NONE without a focused list record. */
};

/* A request to open a screen. For a queued screen, the window keeps a copy of the request and builds the contents
   on update. The menu background, online prompt and notifications load directly. */
struct s_screen_parameters
{
	/* e_screen_open_flags during normal use. An unloaded screen awaiting reload has
	   k_screen_reload_type from window_channels.h here instead. */
	union
	{
		word open_flags;
		struct
		{
			word is_return : 1;
			word skips_history : 1;
			word clears_history : 1;
		};
	};
	word user_flags; /* One bit per controller. */
	long channel; /* e_window_channel */
	long window_slot; /* Controller index or k_window_channel_shared_window. */
	dword unused0c; /* The caller clears this before initializing the request. */
	/* screen_parameters_initialize fills it with NONE, or leaves it as it is when the caller asks for a copy. */
	s_screen_focus saved_focus;
	screen_load_proc load;
};

/* A list of values in a screen's definition, such as string handles. Screens look one up by block and position,
   for example to choose a label. */
struct s_screen_value_block
{
	byte unknown00[4];
	long count;
	long *values;
};

/* Defines a pane's list: the skin for its rows, their number and their starting position in pixels. */
struct s_list_definition
{
	dword flags; /* Bit zero lets focus wrap from one end of the list to the other. */
	short skin_index;
	short item_count; /* Number of row widgets to lay out. */
	short x;
	short y;
	short animation_index; /* One-based, zero for no animation. */
	short intro_delay; /* Milliseconds. */
};

/* Widgets keep pixel bounds relative to the center of the view. Positive y points up. */
struct s_widget_bounds
{
	short top;
	short left;
	short bottom;
	short right;
};

/* Defines a label in a pane or a widget group. In a pane, string_handle selects a screen string.
   A group also uses string_handle as an e_widget_role to identify item text and placeholders.
   See widget_group_apply_item in widget_groups.cpp. */
struct s_text_block
{
	dword flags;
	short animation_index; /* One-based, zero for no animation. */
	short intro_delay; /* Milliseconds. */
	short unknown08;
	short font;
	color4f color;
	s_widget_bounds bounds;
	long string_handle;
	short layer;
	byte unknown2a[2];
};
CHECK_OFFSET(s_text_block, color, 0xc);

/* Defines a button in a pane. Buttons use the text alignment and pulse flags and always use the short buffer. */
struct s_button_block
{
	dword flags;
	short animation_index; /* One-based, zero for no animation. */
	short intro_delay; /* Milliseconds. */
	byte unknown08[2];
	short font;
	byte unknown0c[4];
	color3f color;
	s_widget_bounds bounds;
	byte unknown24[4];
	long bitmap_tag_index; /* NONE for a text-only button. */
	/* Positive offsets move the picture right and down, in pixels. */
	short bitmap_offset_x;
	short bitmap_offset_y;
	long string_handle;
	short layer;
	byte unknown36[2];
	dword navigation_block_flags;
};

struct s_bitmap_block;
struct s_model_block;
struct s_emblem_block;

/* A pane or group repeats a widget group across a grid. Positions and steps are in pixels.
   A row or column count below one acts as one. */
struct s_widget_grid_block
{
	byte unknown00[8];
	long tag_index; /* The s_widget_group_definition for every cell. NONE builds empty cells. */
	short x;
	short y;
	/* an e_widget_grid_order */
	char order;
	char count; /* Number of cells to build. */
	char rows;
	char columns;
	short y_step;
	short x_step;
};

/* A grid cell or list row builds its children from this shared group definition. A list's skin has the same layout. */
struct s_widget_group_definition
{
	/* In a skin, the scroll arrows and row animations (s_list_skin in ui_widget_base.h). Building the
	   children does not read them. */
	byte skin_placement_and_animations[0x1c];
	long text_count;
	s_text_block *texts;
	long bitmap_count;
	s_bitmap_block *bitmaps;
	long emblem_count;
	s_emblem_block *emblems;
	long widget_grid_count;
	s_widget_grid_block *widget_grids;
};

/* One layout of a screen's contents. The screen builds buttons or a list before the pane's other widgets, or both if
   its s_screen_layout leaves the counts to the pane. */
struct s_screen_pane
{
	byte unknown00[2];
	short animation_index; /* One-based, zero for no animation. */
	long button_count;
	s_button_block *buttons;
	long list_count;
	s_list_definition *lists;
	byte unknown14[0x1c - 0x14];
	long text_count;
	s_text_block *texts;
	long bitmap_count;
	s_bitmap_block *bitmaps;
	long model_count;
	s_model_block *models;
	byte unknown34[0x3c - 0x34];
	long emblem_count;
	s_emblem_block *emblems;
	long widget_grid_count;
	s_widget_grid_block *widget_grids;
};

/* A screen as the interface tag describes it: its panes, strings and shared artwork.
   A screen with dynamic panes and no container for them (s_screen_layout) starts on pane zero. If it has a list,
   the list then chooses the pane: the low 16 bits of the focused record's index are the offset from
   c_ui_screen::first_pane_index. */
struct s_screen_definition
{
	union
	{
		dword flags;
		struct
		{
			dword uses_title_set_3 : 1;
			dword has_dynamic_panes : 1;
			dword no_title : 1;
			dword uses_title_set_2 : 1;
			dword uses_title_set_1 : 1;
			dword ignores_underlying_windows : 1;
		};
	};
	short screen_id; /* See screen_ids.h and dialog_screens.h. */
	short subtitle_type; /* Selects a string from the subtitle list in the interface globals. */
	color4f subtitle_color;
	byte unknown18[0x1c - 0x18];
	long string_list_index;
	long pane_count;
	s_screen_pane *panes;
	short widget_set; /* One-based index into the shared sets, zero for none. */
	byte unknown2a[2];
	long title_string_id;
	long value_block_count;
	s_screen_value_block *value_blocks;
	/* Textures to request when the screen loads. */
	long bitmap_count;
	s_tag_reference *bitmaps;
};

/* A label or screen can load an interface string into this initially empty buffer. */
struct s_ui_string_buffer
{
	s_ui_string_buffer()
	{
		text[0] = 0;
	}

	word text[k_ui_text_capacity];
	void load(long string_handle);
};

/* What a handler learns about the press that ran it: the first two fields of the widget event. Most handlers call
   their pointer to it controller, since they read only the controller's index. */
struct s_widget_event_header
{
	long type; /* e_widget_event_type */
	long controller_index;
};

/* An input event for the widgets, the first three fields of s_controller_event. A ready window sends it to the first
   widget accepting the controller, starting at focus and working up the tree. The window consumes the event
   if focus is missing or outside the current screen, or if the current screen is opening or closing. */
struct s_widget_event
{
	long type; /* e_widget_event_type */
	long controller_index;
	long param; /* e_gamepad_button for a button press, or the source of a move. */
};

/* The state of a widget's animation: which keyframes it plays, when, and the offset and opacity that they give at
   the moment. All times are in milliseconds. */
struct s_ui_transition_state
{
	/* an e_widget_animation_kind */
	long type;
	/* the address of an array of s_widget_animation_key (window_channels.h) */
	long keyframes;
	short keyframe_count;
	short keyframe_index;
	short direction; /* One step forward (+1) or backward (-1). */
	union
	{
		short kind_flags;
		struct
		{
			word is_opening : 1;
			word is_closing : 1;
			word is_idle : 1;
			word is_paused : 1;
		} flags;
	};
	/* how long the animation waits before its first step */
	long delay;
	/* an e_animation_loop */
	long loop_mode;
	long start_time; /* When the animation was set, before its delay. */
	/* End of the initial delay, then the time of the last keyframe step. */
	long last_step_time;
	/* how long all keyframes take together */
	long cycle_time;
	/* The x and y offsets move the widget. Larger z values place it farther away. */
	point3f offset;
	real opacity; /* From 0 for invisible to 1. */
};

struct s_list_node;
struct s_list_head;

/* Take handlers out of a list without destroying them. list_node_detach finds the handler's own list
   and does nothing without one. */
void list_node_detach(s_list_node *node);
void list_remove(s_list_head *list, s_list_node *node);
void list_remove_all(s_list_head *list);

/* Adds a handler at the end of a list. The handler must be in no list, since it is not taken out of an old one. */
void list_append(s_list_head *list, s_list_node *node);

/* The links of a handler, a delegate that a widget calls. Each handler belongs to at most one list. */
struct s_list_node
{
	s_list_node()
	{
		next = 0;
		previous = 0;
		list = 0;
	}
	~s_list_node()
	{
		list_node_detach(this);
	}

	s_list_node *previous;
	s_list_node *next;
	s_list_head *list;
};

/* A widget's list of handlers. The widget owns the list head. Removing its handlers leaves them alive. */
struct s_list_head
{
	s_list_head()
	{
		first = 0;
	}
	~s_list_head()
	{
		list_remove_all(this);
	}

	s_list_node *first;
};

/* A handler for the choice of a row or a button. It calls the owner's method with the address of a pointer to the
   event and the address of an index.
   A list passes a temporary long with the focused record index or NONE. A button passes its short index
   in the first pane as a long *. */
class c_list_item_delegate : public s_list_node
{
public:
	virtual void invoke(s_widget_event_header **controller, long *item) = 0;
};

/* Labels and buttons keep their drawing style and typewriter cursor here. Each subclass supplies
   the buffer that holds the string. */
class c_ui_text_base
{
public:
	c_ui_text_base();
	virtual ~c_ui_text_base() {}

	/* set_text copies a string into the subclass's own buffer and get_characters returns its characters.
	   Here the setter does nothing and the getter returns NULL. Both slots are pure virtual in the original table. */
	virtual void set_text(word *string) {}
	virtual word *get_characters() { return 0; }

	/* Measures the string without its terminator and restarts the cursor if the text
	   appears one character at a time. */
	void update_length();

	/* Sets the string and how it is drawn. justification is an e_text_justification. */
	void setup(word *text, long font, color3f const *color, short flags, long style, long justification,
		long unused24);

	long font;
	color3f color;
	short flags; /* k_text_pulses_flag, k_text_upper_case_flag and k_text_no_shadow_flag. */
	short draw_flags; /* k_text_wraps_flag (text_layout.h), set on construction. */
	long style; /* Always NONE. */
	long justification;
	real scale; /* Multiplies the size of the characters. */
	long unused24;          /* nothing reads it */
	short tab_stops[k_text_tab_stop_limit]; /* Pixels from the left edge. */
	long tab_stop_count;
	short cursor; /* Characters revealed so far, NONE to show all. */
	short length; /* Excludes the terminator. */
	long cursor_update_time; /* Milliseconds on the window manager clock. */
};

/* Long labels own the full interface string buffer. */
class c_user_interface_text_buffer : public c_ui_text_base
{
public:
	c_user_interface_text_buffer();
	virtual void set_text(word *string);
	virtual word *get_characters();

	s_ui_string_buffer buffer;
};

/* Buttons and short labels use the 32-character buffer. Both buffer sizes keep the
   string at the same offset and share the same accessor in the original. */
class c_user_interface_text_buffer_32 : public c_ui_text_base
{
public:
	c_user_interface_text_buffer_32();
	virtual void set_text(word *string);
	virtual word *get_characters() { return buffer.text; }

	/* The short buffer also starts with an empty string. */
	struct s_text_32
	{
		s_text_32()
		{
			text[0] = 0;
		}

		word text[k_short_ui_text_capacity];
	} buffer;
};

/* The base of everything on a menu screen, from the screen itself to a single picture.
   The parent links its children in the order used for focus navigation.
   The window holds the focus and the screen assigns IDs for restoring it. */
class c_ui_widget
{
public:
	c_ui_widget(long type, word user_flags);
	virtual ~c_ui_widget();

	/* The screen assigns new IDs to this widget and its descendants. */
	virtual void initialize();

	/* Lets the children release their resources, including any list records they own. */
	virtual void dispose();

	/* Advances the animations of this widget and its descendants to the current time. */
	virtual void update_tree();

	/* Draws the widget in the window. The window passes the address of its rectangle.
	   The base implementation draws nothing. */
	virtual void render(long screen_rect_address) {}

	/* Applies the same animation to this widget and all its descendants. */
	virtual void set_subtree_animation(s_ui_transition_state *transition);

	/* Returns the delay in milliseconds before the opening animation starts. */
	virtual long get_intro_delay() { return 0; }

	/* Requests focus for widget, then for the first child that can take focus at each level.
	   The search continues even if the window rejects a request. */
	virtual void focus_first_child(c_ui_widget *widget);

	/* Request focus for the next or previous eligible sibling, wrapping at either end.
	   This widget or a sibling must have a focusable type or the search never ends. */
	virtual void focus_next_sibling();
	virtual void focus_previous_sibling();

	/* Passes input to the parent and returns true if it handles the event.
	   Without a parent, returns false. */
	virtual bool on_event(s_widget_event *event);

	/* Return the channel and window slot of the widget's screen.
	   get_screen_channel requires a screen. Without one, get_screen_window_slot
	   returns the shared window slot. */
	virtual long get_screen_channel();
	virtual long get_screen_window_slot();

	/* set_focus(true) calls on_focus even if the window rejects the request.
	   on_focus_lost runs up the old focus chain, stopping before the first widget whose subtree still has focus. */
	virtual void on_focus() {}
	virtual void on_focus_lost() {}

	/* Returns the widget's text object, or NULL for a kind of widget without one. The object holds the font, color
	   and flags, and its get_characters returns the characters. */
	virtual c_ui_text_base *widget_get_text() = 0;

	/* Returns true if is_drawable and is_visible are both set and the animation delay has elapsed. */
	virtual bool can_render();

	static void *operator new(unsigned int size)
	{
		return user_interface_memory_allocate(size);
	}

	/* Clears the child list and recursively deletes the children of each widget in it.
	   Only widgets allocated separately on the user interface heap are freed.
	   Some children, such as a screen's title, are part of their parent. */
	void delete_children();

	/* Advance the animation to the supplied time in milliseconds. A screen starts idle playback
	   after opening. Closing queues a root screen for removal. A closing child screen stops at the
	   end of its keyframes. Without keyframes, with a nonpositive cycle time or before the delay is over,
	   a screen's transition ends at once, and a closing child then starts idle playback. */
	void update(dword time);
	/* Copy the transition and start its delay now with zero offset and full opacity.
	   Direction becomes -1 if negative, +1 otherwise. */
	void set_animation(s_ui_transition_state *transition);

	/* Returns the child at the given zero-based index among children of the requested type.
	   If there are too few and recursive is true, searches each child's subtree with the
	   original index. Returns NULL if no match is found. */
	c_ui_widget *find_child(long type, short index, bool recursive);

	/* Returns the topmost parent as a screen without checking its type.
	   A detached screen returns itself and a detached control returns NULL. */
	c_ui_screen *get_screen();

	/* Returns true if this widget has a parent or is itself a screen.
	   Like get_screen, this test assumes the topmost parent is a screen. */
	bool has_screen();

	/* Returns true when this widget or one of its descendants has the window's focus. */
	bool has_focus_in_subtree();

	/* Requests focus for this widget when focus is true, or for its parent when false.
	   A request for this widget calls on_focus even if the window rejects the request.
	   When focus is false, nothing changes if focus is already outside this subtree.
	   Otherwise a widget without a parent clears the window's focus.
	   Calls on_focus_lost starting at the previously focused widget and working up the tree.
	   Stops before the first widget that still has focus in its subtree. */
	void set_focus(bool focus);

	/* Returns true if the widget's type is in the range from screen through tab bar, inclusive. */
	bool type_can_take_focus();

	/* The z offset of the current animation. */
	real get_depth();

	/* Write the widget's bounds after applying the animation offset.
	   get_bounds drops the fractional part of the offset before adding it.
	   get_real_bounds keeps the full offset. */
	void get_bounds(s_widget_bounds *result);
	void get_real_bounds(box2f *result);

	/* Move the widget to the end of this widget's children, detaching it from its old parent first. */
	void add_child(c_ui_widget *widget);

	/* Unlink a direct child and clear its ID without freeing it. */
	void remove_child(c_ui_widget *widget);

	/* Return the label, image or group at the given index, or NULL if there is none.
	   Each lookup counts only direct children of the requested type, starting at zero. */
	c_ui_widget *find_text(long index);
	c_ui_widget *find_bitmap(long index);
	c_ui_widget *find_group(short index);

	/* Shows or hides the child if it exists. */
	void set_child_visible(long type, short index, bool visible);

	/* Search this widget and its descendants in depth-first order. Return NULL on a miss. */
	c_ui_widget *find_by_id(long id);

	/* Apply the controller mask to this widget and all its descendants. */
	void set_user_flags(short flags);

	/* Search the screen channel's windows for a focused descendant and return the first or NULL.
	   This widget does not count. Requires a screen. The search starts at slot zero, so it cannot be
	   used on the priority dialog, keyboard or online menu channels, which require the shared slot. */
	c_ui_widget *find_focused_descendant();

	/* Increment and return the root screen's ID counter. Requires a root screen. */
	long new_widget_id();

	/* Returns the lowest controller index set in user_flags, or NONE if bits 0 through 3 are clear. */
	long get_controller_index();

	/* Fills in the keyframes and timing for an e_widget_animation_kind. Requires a screen.
	   index selects an animation of the interface globals. Any index outside them gives no keyframes.
	   Two cases come before it: the menu background uses the window's fade for every kind and index but NONE,
	   and elsewhere an idle list row uses its list's skin whatever the index. On return, opening reverses the
	   replacement animation and closing reverses the opening animation.
	   Without interface globals nothing is written. */
	void build_animation(s_ui_transition_state *animation, short index, long kind);

	/* Starts this kind of animation on the widget and everything in it, each with its own animation_index.
	   A row shares its own keyframes with all its children. */
	void start_animation(long kind);

	/* child_count returns the number of direct children. get_child returns the direct
	   child at a zero-based index or NULL if the index is out of range. */
	long child_count();
	c_ui_widget *get_child(long index);

	__forceinline c_ui_widget *first_sibling()
	{
		c_ui_widget *widget = this;
		while (true)
		{
			if (!widget->previous)
				return widget;
			widget = widget->previous;
		}
	}
	__forceinline c_ui_widget *last_sibling()
	{
		c_ui_widget *widget = this;
		while (true)
		{
			if (!widget->next)
				return widget;
			widget = widget->next;
		}
	}

	/* Return the next or previous sibling, wrapping between the last and first.
	   A widget with no siblings is its own neighbor in both directions. */
	__forceinline c_ui_widget *next_wrapped()
	{
		return next ? next : first_sibling();
	}
	__forceinline c_ui_widget *previous_wrapped()
	{
		return previous ? previous : last_sibling();
	}

	/* The same as start_animation. The windows call it by this name. */
	void widget_start_animation(long kind) { start_animation(kind); }

	long type; /* e_ui_widget_type */
	word user_flags; /* One bit per controller. */
	short definition_index; /* Index in the pane or group. Shared bitmaps count down from zero. */
	long unique_id; /* Screens start at zero, other widgets at NONE. Removal resets the ID to NONE. */
	c_ui_widget *parent;
	c_ui_widget *child;
	c_ui_widget *next;
	c_ui_widget *previous;
	s_widget_bounds bounds;
	color3f color;
	s_ui_transition_state animation;
	short animation_index; /* Zero-based. NONE skips indexed animations but allows skin idle playback. */
	short layer;
	bool is_heap_allocated;
	bool is_drawable;       /* Set on construction and never cleared. */
	bool is_visible;
	byte unknown6f;
};

/* A label draws a text. The derived classes supply the buffer that holds its characters. */
class c_label_widget_base : public c_ui_widget
{
public:
	c_label_widget_base(word user_flags);

	/* Creates a label with only the selected controller's bit set.
	   A controller index of NONE leaves all controller bits clear. */
	c_label_widget_base(long controller_index);

	virtual c_ui_text_base *widget_get_text() = 0;
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay();

	/* Looks up the handle in the screen's string list. NONE leaves the text unchanged. */
	void widget_text_set_from_screen(long string_handle);

	/* Write the rectangle of the cursor or the selection in a text being edited, in screen pixels at the current
	   animation depth. */
	void widget_text_project_cursor_bounds(short_rectangle2d const *window_bounds, long character_index,
		short_rectangle2d *output);
	void widget_text_project_selection_bounds(short_rectangle2d const *window_bounds, short_rectangle2d *output);

	long animation_delay_time; /* Milliseconds. */
};

/* A label with room for 255 characters. Each screen owns two of them for its title and subtitle. */
class c_long_label_widget : public c_label_widget_base
{
public:
	c_long_label_widget(word user_flags);
	c_long_label_widget(long controller_index);
	virtual c_ui_text_base *widget_get_text();

	c_user_interface_text_buffer text;
};

/* A label with room for 31 characters, for text definitions with the short buffer flag. In the original it shares its
   virtual table with c_long_label_widget. */
class c_text_widget_32 : public c_label_widget_base
{
public:
	c_text_widget_32(word user_flags);
	c_text_widget_32(long controller_index);
	virtual c_ui_text_base *widget_get_text() { return &text; }

	c_user_interface_text_buffer_32 text;
};

/* A button (_ui_widget_button) combines a 31-character label with an optional bitmap.
   Its index in the first pane identifies it to the handlers. */
class c_menu_push_button : public c_ui_widget
{
public:
	c_menu_push_button(short button_index, word user_flags);

	/* Sets the button's text color and updates the widget tree.
	   Focus on this button or a descendant selects the title color (red by default).
	   Otherwise the text uses the button color (white by default). */
	virtual void update_tree();
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay();

	/* Returns true for A, Start and unblocked directions, or the parent's result otherwise.
	   A and Start run the handlers. Up and Left request the previous focusable sibling,
	   Down and Right the next. The search wraps. Rejected requests still count as handled. */
	virtual bool on_event(s_widget_event *event);
	virtual c_ui_text_base *widget_get_text();

	/* Return frame 1 for focus in this subtree if the bitmap has a second frame, otherwise 0. */
	virtual long get_image_frame();

	/* Look up the label in the enclosing screen. Without a screen the label stays unchanged. */
	void widget_text_set_from_screen(long string_handle);

	c_user_interface_text_buffer_32 text;
	long navigation_block_flags;
	short button_index;
	s_list_head handlers;
};

/* Lets a list change the pane of its screen. The list passes the address of a pane offset, which counts from
   c_ui_screen::first_pane_index and not from the current pane.
   The original uses the same one-slot table for this delegate and the list item handlers. */
class c_screen_delegate : public s_list_node
{
public:
	c_screen_delegate(c_ui_screen *owner, void (c_ui_screen::*method)(short *pane_offset)) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(short *pane_offset)
	{
		(owner->*method)(pane_offset);
	}

	c_ui_screen *owner;
	void (c_ui_screen::*method)(short *pane_offset);
};

/* A screen owns the controls in a window or tab. Its definition supplies the title,
   subtitle and panes. Screen history stores a request to recreate the screen on return. */
class c_ui_screen : public c_ui_widget
{
public:
	c_ui_screen(long screen_id, long channel, long window_slot, word user_flags);

	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Returns true for B and Back after asking the window to go back.
	   Other events go to the parent and give the parent's result. */
	virtual bool on_event(s_widget_event *event);

	/* Returns true if the widget can draw and, under a tab bar, is the selected tab. */
	virtual bool can_render();

	/* The window calls before_load before the screen gets focus and load right after it.
	   load builds the contents from the window's request. Tabs can get NULL and set up widgets that exist
	   already. These base versions do nothing. */
	virtual void before_load() {}
	virtual void load(void *parameters) {}

	/* Preloads the definition's bitmaps and fixes the screen ID for the rest of its lifetime. */
	virtual void on_loaded();

	/* Return the screen's e_window_channel and its window slot there. */
	virtual long get_window_channel();
	virtual long get_window_slot() { return window_slot; }

	/* Let the screen draw before and after the window draws the widgets in depth order.
	   window is the c_render_window, whose address is also that of the view's rectangle. */
	virtual void before_render(void *window) {}
	virtual void after_render(void *window) {}

	/* save_focus records the ID of the focused descendant and a list record, or NONE for either missing value.
	   A saved record requires a direct child list. restore_focus tries the first such list
	   and leaves focus alone on failure. It uses the widget ID only if no record was saved. */
	virtual void save_focus(s_screen_focus *focus);
	virtual void restore_focus(s_screen_focus *focus);

	/* Returns the procedure that allocates and constructs the screen, or NULL in the base class.
	   Screen history keeps this procedure so it can rebuild the screen. */
	virtual screen_load_proc get_load_proc() { return 0; }

	/* Return true if the screen definition tells the background tint and blur to ignore the windows behind
	   this one. */
	virtual bool skips_underlying_windows();

	/* get_current_pane returns the definition of the pane on display.
	   get_first_pane returns the first pane's definition.
	   Both return NULL if the requested pane is missing. get_current_pane also returns
	   NULL before a pane is selected. */
	s_screen_pane *get_current_pane();
	s_screen_pane *get_first_pane();

	/* Returns the first pane's animation index or 0 if there is no pane.
	   The title and subtitle use this index. */
	short get_first_pane_animation_index();

	/* Returns true if the screen accepts the new ID.
	   The ID must have a definition and on_loaded must not have started. */
	bool set_screen_id(long id);

	/* Returns the entry at index in the screen definition's value block at block_index.
	   A missing definition or an index outside either array gives 0. */
	long get_definition_value(long block_index, long index);

	/* Sets up the title and subtitle, then builds panes and shared widgets if panes exist.
	   The layout supplies controls and, for multiple panes, an optional container with one child
	   screen per pane in order. Without it, the screen builds pane zero for single or dynamic panes. */
	void build(s_screen_layout *layout);

	/* Queues the screen as the next one to open. The window frees any different screen already queued.
	   If the request fits no window, the screen itself is freed and the caller's pointer is no longer valid. */
	void screen_queue_in_window(s_screen_parameters *parameters);

	/* Selects the pane at the given offset from first_pane_index and rebuilds its images,
	   emblems, groups, labels and models. Controls, tabs, title and subtitle stay in place.
	   Shared images and models disappear. */
	void select_pane(short *pane_offset);

	long screen_id;
	long channel;
	long window_slot;
	long last_widget_id; /* The ID given out last. */
	c_long_label_widget title;
	c_long_label_widget subtitle;
	/* NONE means the screen has no current pane. */
	short current_pane_index;
	bool is_loaded;
	char first_pane_index; /* Base for offsets sent by the list. */
	bool ignores_underlying_windows;
	byte unknown5f5[3];
	c_screen_delegate delegate;
};

/* A screen with a single menu list, such as the main menu. Each derived class supplies its list and load procedure. */
class c_screen_with_menu : public c_ui_screen
{
public:
	c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list);

	/* Builds the pane around the list, then assigns IDs to the widget tree. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() = 0;

	void *list; /* The derived screen's c_ui_item_list. */
};

class c_ui_item_list;

/* The controls that a screen's code supplies to c_ui_screen::build. Each entry has the buttons or the list for one
   pane. If several panes are built together, the container, such as a tab bar, holds a child screen for each.
   With a count of NONE the pane definitions supply the numbers of buttons and lists, and a pane can then get both.
   No screen in the game asks for that. */
struct s_screen_layout
{
	c_ui_widget *container;
	long count;
	struct
	{
		long button_count;
		c_ui_widget **buttons;
		c_ui_item_list *list;
		long unknown0c;
	} panes[k_screen_layout_pane_limit];
};

/* A menu list (_ui_widget_list) reuses its row widgets as the player scrolls through the records.
   A row names its record by the index in the pool, called a datum in the names below. It has the slot in the low
   16 bits, and above it a salt that normally distinguishes successive records in the same slot.
   Clearing the pool restarts the salt sequence, so a new record can have the same index as an old one.
   In ui_widget_base.h, c_widget declares the virtual functions of a postgame list in a different order.
   Its virtual table entries 0 through 7 correspond to entries 16 through 23 in the postgame list.
   Entries 8 through 23 correspond to entries 0 through 15. Some signatures differ.
   The base list ends at entry 21. The postgame list adds fill_row and handle_item at 22 and 23.
   Other lists can use entry 22 for a different method, such as c_list_widget_with_items::get_companion_entries. */
class c_ui_item_list : public c_ui_widget
{
public:
	c_ui_item_list(word user_flags);

	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Assigns IDs and fills the rows with the first records.
	   If focus is outside the list, requests focus for the first row.
	   If that row has a record, the list then notifies its focus handlers even if
	   the window rejects the request. */
	virtual void initialize();

	/* Releases the record pool only if the list owns it. */
	virtual void dispose();

	/* Updates the list and its rows. Also counts down each arrow's five bright updates, but only while there are
	   records in the arrow's direction. */
	virtual void update_tree();

	/* Draws arrows for records above or below the visible rows. An arrow dims to half
	   opacity when its counter reaches zero. Neither appears during transitions. */
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay();

	/* Up and Down try to move the selection and return true. With no window in front, A and Start return true and,
	   if a row has focus, run the list's item_handlers with the row's record index, even if it is NONE.
	   The row runs its own activation_handlers before it passes the press on to the list.
	   Other events go to the parent and give its result. */
	virtual bool on_event(s_widget_event *event);

	/* Requests focus for the first row. If that row has a record, the list notifies
	   its focus handlers even if the window rejects the request. */
	virtual void on_focus();

	/* Attach the row widgets and give them the list's controller mask. The accessors supply
	   the array and its length, which can be less than the number of records. */
	virtual void attach_items();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;

	/* Fills the row from its current record. The row supplies itself and the list's skin index. */
	virtual void bind_item_row(c_ui_widget *item, long skin_index) = 0;

	/* Returns true if item equals the focused row.
	   A row counts as focused when it or any descendant has focus.
	   A NULL item gives true when no row has focus. */
	virtual bool focus_is_on_item(c_ui_widget *item);

	/* get_list_definition returns the first list definition in the current pane, or NULL if absent.
	   get_skin_index returns that definition's skin index, or zero without a definition. */
	s_list_definition *get_list_definition();
	long get_skin_index();

	/* Gets the s_list_item_animation (ui_widget_base.h) for an e_list_row_animation from the list's skin. */
	void *get_item_animation(long index);

	/* Look for the row showing this record or the row with focus. Return NULL if absent. */
	c_ui_widget *find_item(long datum);
	c_ui_widget *get_focused_item();

	/* Returns the record index of the focused row, or NONE if no row has focus or the row is empty. */
	long get_focused_datum();

	/* Assigns datum to the focused row without moving focus and fills neighboring rows
	   from the records on either side. Does nothing without focus. With notify_screen set,
	   the screen uses the low 16 bits of any focused record index other than NONE as its pane offset. */
	void assign_items(long datum);

	/* select_datum selects by full record index and select_item by pool slot.
	   select_datum(NONE) requests focus for the first empty row, if any. select_datum requests focus
	   for a row that shows the index even if the record is gone from the pool.
	   The search for offscreen records runs only when records
	   outnumber rows, and a failed one leaves focus alone. */
	void select_datum(long datum);
	void select_item(short pool_slot);

	/* Count children other than empty rows. */
	long count_filled_items();

	/* Returns a pointer to the record in the list's pool, or NULL for NONE or a missing pool.
	   Only the low half of the index selects the slot. The lookup does not check the salt
	   that distinguishes successive records in the same slot. */
	void *get_record(long datum);

	s_record_pool *data; /* The records that the rows show. */
	/* Updates for which an arrow stays bright after a move. c_widget declares these counters as
	   unsigned words. */
	short up_arrow_flash_ticks;
	short down_arrow_flash_ticks;
	long animation_delay_time; /* Milliseconds. */
	bool can_wrap_focus; /* Focus can jump between the first and last widgets. */
	bool wraps; /* Neighboring records wrap at the ends of the pool. */
	bool notify_screen; /* assign_items also selects the pane for a focused record. */
	bool owns_record_pool; /* dispose frees the pool. */
	/* Receive the notified row's record index unless it is NONE. A blocked move also sends a notification
	   for a focused row with a record. A rejected focus request can still notify them of the first row. */
	s_list_head focus_handlers;
	s_list_head item_handlers; /* Called when A or Start chooses the focused row. */
};

/* The base of list rows and widget groups. They have no text of their own and show it through child widgets. */
class c_container_widget : public c_ui_widget
{
public:
	c_container_widget(long type, word user_flags);

	virtual c_ui_text_base *widget_get_text() { return 0; }
};

/* Defines an image in a pane or group. Ordinary images start at the size of the first bitmap. A progress bar starts
   empty and grows toward its right edge. */
struct s_bitmap_block
{
	union
	{
		dword flags;
		struct
		{
			dword excluded_from_bounds : 1;
			dword has_focus_frames : 1;
			/* Bit 2 marks a progress bar (k_bitmap_is_progress_bar_flag).
			   The remaining 29 bits have no identified use here. */
			dword is_progress_bar : 1;
			dword unknown_bits : 29;
		};
	};
	short animation_index; /* One-based, zero for no animation. */
	short intro_delay; /* Milliseconds. */
	short draw_mode; /* _blend_mode_multiply (render_pass_states.h). Any other mode blends by alpha. */
	/* Initial frame, or zero if invalid. Timed playback always counts from zero. */
	short frame_index;
	/* Top left in widget pixels. */
	short x;
	short y;
	real scroll_speed_x; /* Image widths per second. */
	real scroll_speed_y; /* Image heights per second. */
	byte unknown18[4];
	long tag_index;
	short layer;
	byte unknown22[2];
	real frames_per_second;
	short progress_right; /* Right edge of a full bar in pixels. */
	short progress_bottom; /* Bottom edge in widget coordinates. */
	long role; /* e_widget_role in a widget group. */
	byte unknown30[0x38 - 0x30];
};
CHECK_SIZE(s_bitmap_block, 0x38);
CHECK_OFFSET(s_bitmap_block, draw_mode, 8);
CHECK_OFFSET(s_bitmap_block, scroll_speed_x, 0x10);
CHECK_OFFSET(s_bitmap_block, scroll_speed_y, 0x14);
CHECK_OFFSET(s_bitmap_block, tag_index, 0x1c);
CHECK_OFFSET(s_bitmap_block, frames_per_second, 0x24);
CHECK_OFFSET(s_bitmap_block, progress_right, 0x28);
CHECK_OFFSET(s_bitmap_block, role, 0x2c);

struct s_bitmap_element;

/* An image widget tracks its own playback and scrolling, or the filled fraction of a bar. */
class c_ui_image : public c_ui_widget
{
public:
	c_ui_image(s_bitmap_block *definition);
	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Updates the image size and scroll offsets. Progress bars use fill_fraction
	   clamped to 0 through 1 for width. Other images need a bitmap tag to get a size
	   and to cycle through frames, each of which has to last at least one millisecond. */
	virtual void update_tree();
	virtual void render(long screen_rect_address);

	/* Returns the opening delay in milliseconds or 0 without a definition.
	   Images, models and emblems share this method in the original. All three
	   definitions store the opening delay at offset 6. */
	virtual long get_intro_delay();

	s_bitmap_block *definition;
	long start_time; /* UI time in milliseconds when the widget was made. Timed playback counts from here. */
	long previous_frame_time; /* UI time of the last update, zero before the first. */
	real scroll_offset_x; /* Both offsets wrap between zero and one. */
	real scroll_offset_y;
	real fill_fraction;
	/* which image of the definition's tag shows, unless the screen supplies another in bitmap */
	short frame_index;
	byte unknown8a[2];
	s_bitmap_element *bitmap;
};

/* A model view names objects and lights in the menu scenario and supplies a camera.
   The record is aligned to 2 bytes, on which the code that reads its first fields depends. */
#pragma pack(push, 2)
struct s_model_block
{
	byte unknown00[4];
	short animation_index; /* One-based, zero for no animation. */
	short intro_delay; /* Milliseconds. */
	short layer;
	byte unknown0a[2];
	long object_count;
	char (*objects)[k_ui_model_name_capacity];
	long light_count;
	char (*lights)[k_ui_model_name_capacity];
	real camera_shift[k_ui_camera_axis_count]; /* Scale the animation offsets in x, z, y order. */
	point3f camera_position;
	real field_of_view; /* Degrees, clamped to 1 through 359. */
	s_widget_bounds bounds;
	byte unknown40[0x4c - 0x40];
};
#pragma pack(pop)
CHECK_SIZE(s_model_block, 0x4c);
CHECK_OFFSET(s_model_block, object_count, 0xc);
CHECK_OFFSET(s_model_block, bounds, 0x38);

/* Shows the scene objects that its definition names. It draws them only in the window shared by all controllers. */
class c_ui_model_view : public c_ui_widget
{
public:
	c_ui_model_view(s_model_block *definition);
	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Assigns widget IDs and requests the menu preview animation for named bipeds. */
	virtual void initialize();
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay()
	{
		if (definition)
			return definition->intro_delay;
		return 0;
	}

	s_model_block *definition;
};

/* An emblem in a pane or group names its bitmap, shader and drawing bounds. */
struct s_emblem_block
{
	dword flags;
	short animation_index; /* Zero-based, unlike in the other blocks: the emblem widget takes it directly. */
	short intro_delay; /* Milliseconds. */
	short layer;
	short bitmap_index;
	byte unknown0c[4];
	long tag_index;
	byte unknown14[4];
	long shader_tag_index;
	s_widget_bounds bounds;
};
CHECK_SIZE(s_emblem_block, 0x24);
CHECK_OFFSET(s_emblem_block, flags, 0);
CHECK_OFFSET(s_emblem_block, bitmap_index, 0xa);
CHECK_OFFSET(s_emblem_block, shader_tag_index, 0x18);

/* Draws a player's emblem. It starts with a zeroed appearance, no team and range_index unset.
   emblem_widget_set_appearance copies the player's appearance and sets team, range and visibility. */
class c_emblem_widget : public c_ui_widget
{
public:
	c_emblem_widget(s_emblem_block *definition);
	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Requests the images needed to draw the emblem while the widget updates. */
	virtual void update_tree();
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay()
	{
		if (definition)
			return definition->intro_delay;
		return 0;
	}

	s_emblem_block *definition;
	dword appearance[k_ui_appearance_words]; /* A copy of s_player_appearance. */
	short team_index; /* NONE for no team. */
	short range_index;
};

/* The contents of one cell in a grid of widget groups. initialize assigns IDs to the group and its children and hides
   the group. */
class c_widget_group : public c_container_widget
{
public:
	c_widget_group(long index, s_widget_grid_block *definition);
	virtual void initialize();

	/* Build children relative to origin. Skip a missing group tag or an index outside the grid. */
	void place(short_point2d *origin);

	long index;
	s_widget_grid_block *definition;
};

/* One row of a menu list (_ui_widget_list_row). It takes 0x80 bytes. Lists that share
   c_legalese_acceptance_list's get_item_data implementation keep their rows at offset 0x88. */
class c_ui_list_entry : public c_container_widget
{
public:
	c_ui_list_entry();

	/* Asks the list to fill the row, then updates child images with focus frames.
	   Frame 0 marks the row that passes the list's focus_is_on_item, 1 marks rows before the focus and
	   2 the other rows. Without focus, all rows use frame 1. A missing frame leaves the image unchanged. */
	virtual void update_tree();

	/* Returns the row's opening delay in milliseconds.
	   The delay occupies the same offset as the screen's channel, so this accessor
	   shares its code with c_ui_screen::get_window_channel in the original. */
	virtual long get_intro_delay() { return animation_delay_time; }

	/* Returns true for A or Start on a row in a list, regardless of the list's result.
	   The row runs its own handlers before passing the press to the list.
	   Other events go to the parent and give its result. */
	virtual bool on_event(s_widget_event *event);

	/* Play the skin's animation for gaining or losing focus on the row and its children.
	   Opening and closing animations continue unchanged. On gaining focus, the row
	   then runs its focus handlers even if it is opening or closing.
	   On losing focus outside a transition, the first row gets an empty animation
	   if its last keyframe step or initial delay ended at most one millisecond ago. */
	virtual void on_focus();
	virtual void on_focus_lost();

	/* can_render returns true if the row has a record and passes the widget's drawing test.
	   has_record returns true if datum_index is not NONE. */
	virtual bool can_render();
	virtual bool has_record();

	long datum_index; /* Record in the parent list, or NONE for an empty row. */
	long animation_delay_time; /* Milliseconds. */
	/* Nothing in the game adds a handler to these two lists. Focus handlers would get no argument. Activation
	   handlers would get only the address of a pointer to the event. */
	s_list_head focus_handlers;
	s_list_head activation_handlers;
};

/* Each table entry maps an item value to a string in the screen's string list. */
struct s_list_item_text
{
	short item;
	long string_handle;
};

typedef void (c_ui_item_list::*list_item_method)(s_widget_event_header **controller, long *item);

/* Stores a list and its method. Attach the handler separately with delegate_register.
   The shared invoke method passes the controller and selected record index. */
class c_list_item_handler : public c_list_item_delegate
{
public:
	c_list_item_handler(c_ui_item_list *owner, list_item_method method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_widget_event_header **controller, long *item);

	c_ui_item_list *owner;
	list_item_method method;
};

/* The list of players on the matchmaking screen, with sixteen rows for the party or the match.
   The pane and playlist determine which players appear and how the list sorts them. */
class c_matchmaking_list : public c_ui_item_list
{
public:
	c_matchmaking_list(word user_flags);

	/* Create an empty pool with room for every player slot. update_tree allocates the records. */
	virtual void initialize();

	/* Rebuilds the roster. The last pane can sort by team, matchmaking level or both. */
	virtual void update_tree();

	/* Return the array of matchmaking rows and its count of sixteen.
	   The original shares the row accessor with c_legalese_acceptance_list and the
	   count with the other lists that have sixteen rows. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();

	/* Displays the player or slot named by the row's record. Items 0 through 15 identify
	   players of the party or match and 16 marks an unnamed player. NONE and departed players show an empty slot.
	   A row without a record stays unchanged. */
	virtual void bind_item_row(c_ui_widget *item, long unused);

	c_ui_list_entry items[k_variant_player_limit];
};

/* The pool record behind a row. The item value identifies a menu choice, or a player or result, independently of
   the record's slot in the pool. */
struct s_list_item_record
{
	short salt;
	short item;
};

/* The base of the lists whose rows need a second array beside the pool of records. get_companion_entries returns that
   array and writes its count. Profile lists return the profile cache that they own.
   Friends and clan lists return the enclosing menu's pending messages. */
class c_list_widget_with_items : public c_ui_item_list
{
public:
	__forceinline c_list_widget_with_items(word user_flags) :
		c_ui_item_list(user_flags)
	{
	}

	virtual void *get_companion_entries(long *count) = 0;
};

/* What one widget group shows, such as a player's name, colors and level.
   An item starts with no fields marked present. Text uses the first available source in order: a screen
   string ID other than NONE, inline text or the stored pointer. An empty result ends the search.
   Missing data hides the corresponding widget. Unused groups among the first sixteen hide too. */
struct s_widget_item
{
	union
	{
		dword flags;
		struct
		{
			dword has_display_text : 1;
			dword has_appearance : 1;
			dword has_team_index : 1;
			dword has_text_string_id : 1;
			dword has_inline_text : 1;
			dword has_placeholder_flag : 1;
			dword has_range_index : 1;
			dword has_default_colors_flag : 1;
			dword has_color_icon_frame : 1;
			dword has_color : 1;
			dword unknown_bits : 22;
		};
	};
	long display_text; /* Address of the display string. */
	word inline_text[k_short_ui_text_capacity]; /* Nothing in the game fills this in. */
	dword appearance[k_ui_appearance_words]; /* A copy of s_player_appearance. */
	long text_string_id;
	short team_index; /* NONE for no team. */
	bool shows_placeholder;
	bool uses_default_colors; /* With an appearance, makes its first two tints white, even on a team. */
	/* Frame of the icon for a player's level: the index of the level's range in the interface globals.
	   NONE hides the icon. */
	short range_index;
	byte unknown62[2];
	long color_icon_frame; /* One-based, zero also selects the first frame. */
	color3f color;

	s_widget_item();
};

/* Appends the handler to the widget's list. It must belong to no list yet. */
void delegate_register(s_list_head *list, c_list_item_delegate *delegate);

/* Copy the selected profile into the window manager for editing. */
void profile_edit_begin(long player, s_player_profile_settings *settings, long profile_index);

/* Save through the player slot if it still holds this profile. Otherwise write the saved file
   unless it is built in. A profile index of NONE skips saving. */
void profile_edit_save();

/* Removes the screen from its window and frees it.
   The window manager becomes inactive when no window has a current or queued screen.
   It then clears the screen from the removal queue. */
void window_manager_remove_screen(c_ui_screen *screen);

/* Sets the row's label at text_index from the first table entry matching the record's item value
   and returns true when it calls the label setter. Returns false if the row, label, record or
   table entry is missing. */
bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table,
	long text_index, long count);

/* Returns the widget as a list row without checking its type.
   The caller must supply a row widget, such as a direct child of a menu list. */
inline c_ui_list_entry *widget_as_list_row(c_ui_widget *widget)
{
	return (c_ui_list_entry *)widget;
}

/* Adds a choice to the list. The caller provides a pool of s_list_item_record with a free slot. */
__forceinline void list_item_add(c_ui_item_list *list, short item)
{
	((s_list_item_record *)list->data->data)
		[record_pool_allocate(list->data) & k_record_pool_index_mask].item = item;
}

/* Returns a new record pool on the user interface heap, or NULL if allocation fails.
   The size is in bytes per record. Call record_pool_activate before using the pool. */
s_record_pool *user_interface_data_new(const char *name, long maximum_count, long size);

#endif
