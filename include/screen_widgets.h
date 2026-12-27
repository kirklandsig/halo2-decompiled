/* Menu screens build a tree of controls, labels and pictures from panes in the interface tags.
   s_screen_definition describes a screen and its panes in the tags, c_ui_widget is the base of everything in the
   live tree, and c_ui_screen::build puts the two together with the controls in an s_screen_layout.
   Input travels up from the focused widget. Animations run down the tree to its children.
   The settings screens edit a saved profile through the s_profile_edit in the window manager. */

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
	k_ui_appearance_words = sizeof(s_player_appearance) / sizeof(dword)
};

/* The two images in a player's emblem. */
enum e_emblem_part
{
	_emblem_foreground = 0,
	_emblem_background,
	k_emblem_part_count
};

/* Opening a screen can return through the window history, skip an entry or clear the history. */
enum e_screen_open_flags
{
	k_screen_is_return_flag = 1 << 0,
	k_screen_skips_history_flag = 1 << 1, /* the screen that is replaced stays out of the history */
	k_screen_clears_history_flag = 1 << 2
};

/* Dialogs, submenus and menus have one window per controller and one shared window.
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
	k_window_channel_shared_window = k_local_player_limit,
	k_windows_per_channel
};

/* Flags for labels and buttons. Without an alignment flag, text is centered. */
enum
{
	k_text_block_align_left_flag = 1 << 0,
	k_text_block_align_right_flag = 1 << 1,
	k_text_block_pulses_flag = 1 << 2,
	k_text_block_typed_out_flag = 1 << 3,	/* one character after the other */
	k_text_block_short_buffer_flag = 1 << 4	/* 32 words including the terminator */
};

/* A button passes blocked directions to its parent instead of moving focus. */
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

/* The first flagged set supplies both rectangles and the title font. Set zero is the default.
   The subtitle always uses the default font. */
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

/* What a widget is (c_ui_widget::type). Only the types up to 5 can take the focus. */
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

/* The first four move the focus. For a button press, param is an e_gamepad_button. */
enum e_widget_event_type
{
	_widget_event_up = 1,
	_widget_event_left,
	_widget_event_down,
	_widget_event_right,
	_widget_event_button,
	/* No controller sends it. The two screens that handle it go on to their usual next step. */
	_widget_event_continue
};

/* The window starts a transition when it changes screens. A screen at rest plays its idle animation. */
enum e_widget_animation_kind
{
	_widget_animation_open = 0,
	_widget_animation_open_on_return,
	_widget_animation_close_on_return,
	_widget_animation_close,
	_widget_animation_idle
};

/* The transition flags distinguish opening, closing, idle and paused playback. */
enum
{
	_animation_opening_bit = 0,
	_animation_closing_bit,
	_animation_idle_bit,
	_animation_paused_bit
};

/* Widening the flags before the shift matches the original's code. */
#define ANIMATION_FLAG(animation, bit) ((bool)(((dword)(animation).kind_flags >> (bit)) & 1))

/* What an animation does when it reaches its last keyframe. */
enum e_animation_loop
{
	_animation_loop_none = 0,	/* stays there */
	_animation_loop_repeat,
	_animation_loop_back_once,
	_animation_loop_back_and_forth
};

/* Drawing flags shared by button and label text. */
enum
{
	k_text_pulses_flag = 1 << 0,
	k_text_upper_case_flag = 1 << 1,
	k_text_no_shadow_flag = 1 << 2
};

/* A list's skin supplies its scroll arrows and the animations for its rows.
   These indices select a row animation from the skin. */
enum e_list_item_animation
{
	_list_item_gets_focus = 0,
	_list_item_loses_focus,
	_list_item_without_focus
};

/* s_bitmap_block::flags and s_emblem_block::flags */
enum
{
	k_bitmap_is_progress_bar_flag = 1 << 2,
	k_emblem_is_excluded_from_bounds_flag = 1 << 0,
	k_emblem_needs_range_index_flag = 1 << 1
};

/* A group reads only the fields marked present in s_widget_item. */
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
		dword bits4 : 28;
	} controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
	byte unknown103[0x118 - 0x103];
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
	byte subtitles; /* e_subtitle_setting in settings_menu_rows.h. 0 uses the default, 1 turns subtitles on and 2 turns them off. */
	byte unknown152[k_saved_profile_size - 0x152];
};
CHECK_SIZE(s_player_profile_settings, k_saved_profile_size);

/* The player and profile index determine whether the changes go through the player's
   slot or directly to the saved profile. */
struct s_profile_edit
{
	long player; /* Local player slot, if any. */
	long profile_index; /* Saved file index or NONE. */
	s_player_profile_settings settings;
};

typedef c_ui_screen *(__stdcall *screen_load_proc)(s_screen_parameters *parameters);

/* Screen history stores the focus in the request's id array. On return, a saved list
   record takes precedence over the widget ID because scrolling can change its row. */
struct s_screen_focus
{
	/* The screen ignores this value when restoring focus. */
	long unknown00; /* save_focus writes zero. */
	long widget_id; /* NONE without a focused descendant. */
	long datum; /* NONE without a focused list record. */
};

/* Window channels queue these requests. The load procedure builds the screen for the selected controllers. */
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
	dword id[sizeof(s_screen_focus) / sizeof(dword)]; /* Saved focus, all NONE for a fresh screen. */
	screen_load_proc load;
};

/* Screens can look up a value by block and position, for example to choose a label. */
struct s_screen_value_block
{
	byte unknown00[4];
	long count;
	long *values;
};

/* The pane names a skin for the rows and supplies their starting position in pixels.
   Bit zero lets focus wrap from one end of the list to the other. */
struct s_list_definition
{
	dword flags;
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

/* The definition of a button. flags are those of a text (k_text_block_*). */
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
	long tag_index;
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

/* A grid cell or list row builds its children from this shared group definition. */
struct s_widget_group_definition
{
	byte unknown00[0x1c];
	long text_count;
	s_text_block *texts;
	long bitmap_count;
	s_bitmap_block *bitmaps;
	long emblem_count;
	s_emblem_block *emblems;
	long widget_grid_count;
	s_widget_grid_block *widget_grids;
};

/* A screen builds the buttons or list first, then the other widgets in this pane. */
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

/* The interface tag supplies a screen's panes, strings and shared artwork. Without a pane container,
   a dynamic screen builds its first pane and follows the focused list record. */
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
	short subtitle_type;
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

/* Activation handlers use the first two fields of the widget event. */
struct s_controller_reference
{
	long type; /* e_widget_event_type */
	long controller_index;
};

/* The window sends the first three fields of s_controller_event to the focused widget. */
struct s_widget_event
{
	long type; /* e_widget_event_type */
	long controller_index;
	long param; /* e_gamepad_button for a button press. */
};

/* Each widget tracks its own keyframes and clock. All times are in milliseconds. */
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
	long start_time;
	/* End of the initial delay, then the time of the last keyframe step. */
	long last_step_time;
	/* how long all keyframes take together */
	long cycle_time;
	/* The x and y offsets move the widget. Larger z values place it farther away. */
	point3f offset;
	real scale;
};

/* Handler destructors use these operations to unlink a single handler or clear a whole list. */
struct s_list_node;
struct s_list_head;

void list_node_detach(s_list_node *node);
void list_remove(s_list_head *list, s_list_node *node);
void list_remove_all(s_list_head *list);
void list_append(s_list_head *list, s_list_node *node);

/* Each handler belongs to at most one list. */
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

/* The widget owns the list head. Removing its handlers leaves them alive. */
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

/* A list sends its handler the input event and selected record index. A button sends its
   button index instead. The handler calls the method registered by its owner. */
class c_list_item_delegate : public s_list_node
{
public:
	virtual void invoke(s_controller_reference **controller, long *item) = 0;
};

/* Labels and buttons keep their drawing style and typewriter cursor here. Each subclass supplies
   the buffer that holds the string. */
class c_ui_text_base
{
public:
	c_ui_text_base();
	virtual ~c_ui_text_base() {}

	/* set_text stores the supplied string in the subclass's buffer.
	   widget_get_text_buffer returns the address of that buffer.
	   Both slots are pure virtual in the original table. */
	virtual void set_text(word *string) {}
	virtual word *widget_get_text_buffer() { return 0; }

	/* Measures the string without its terminator and restarts the cursor if the text
	   appears one character at a time. */
	void update_length();

	/* Sets the string and how it is drawn. justification is an e_text_justification. */
	void setup(word *text, long font, color3f const *color, short flags, long style, long justification,
		long unused24);

	long font;
	color3f color;
	short flags;
	short draw_flags;
	long style;
	long justification;
	real scale;
	long unused24;          /* nothing reads it */
	byte tab_stops[0x38 - 0x28]; /* Short pixel offsets from the left edge. */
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
	virtual word *widget_get_text_buffer();

	s_ui_string_buffer buffer;
};

/* Buttons and short labels use the 32-character buffer. Both buffer sizes keep the
   string at the same offset and share the same accessor in the original. */
class c_user_interface_text_buffer_32 : public c_ui_text_base
{
public:
	c_user_interface_text_buffer_32();
	virtual void set_text(word *string);
	virtual word *widget_get_text_buffer() { return buffer.text; }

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

/* The parent links its children in the order used for focus navigation.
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

	/* Applies the same animation to this widget and all its descendants.
	   The event pointer carries an s_ui_transition_state. */
	virtual void set_subtree_animation(s_widget_event *transition);

	/* Returns the delay in milliseconds before the opening animation starts. */
	virtual long get_intro_delay() { return 0; }

	/* Requests focus for widget, then for the first child that can take focus at each level.
	   The search continues even if the window rejects a request. */
	virtual void focus_first_child(c_ui_widget *widget);

	/* Move focus to the next or previous sibling that can take it, wrapping at either end.
	   This widget or one of its siblings must be able to take focus. Otherwise the search never ends. */
	virtual void focus_next_sibling();
	virtual void focus_previous_sibling();

	/* Passes input to the parent and returns true if it handles the event.
	   Without a parent, returns false. */
	virtual bool handle_event(s_widget_event *event);

	/* Return the channel and window slot of the widget's screen.
	   get_screen_channel requires a screen. Without one, get_screen_window_slot
	   returns the shared window slot. */
	virtual long get_screen_channel();
	virtual long get_screen_window_slot();

	/* Handle a request for focus or the loss of focus from a subtree.
	   set_focus calls on_focus on the requested widget even if the window rejects the request.
	   It calls on_focus_lost on the old widget and each ancestor whose subtree loses focus. */
	virtual void on_focus() {}
	virtual void on_focus_lost() {}
	virtual c_ui_text_base *widget_get_text_buffer() = 0;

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

	/* Advance the widget's animation to the supplied time in milliseconds.
	   A screen starts idle playback when it finishes opening.
	   Only a root screen queues itself for removal when it finishes closing. */
	void update(dword time);
	/* Copy the transition and start its delay now, with no offset and unit scale. */
	void set_animation(s_ui_transition_state *definition);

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

	/* Move the widget to the end of this child list, detaching it from its old parent first. */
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

	/* Return a focused descendant from the channel's windows or NULL. The widget itself does not count. */
	c_ui_widget *find_focused_descendant();

	/* Increment the root screen's ID counter and return the new value. */
	long new_widget_id();

	/* Returns the lowest controller index set in user_flags, or NONE if bits 0 through 3 are clear. */
	long get_controller_index();

	/* Select keyframes for an e_widget_animation_kind. Return trips play the opposite transition
	   backward. List rows use their skin for idle playback. Without interface globals nothing is written. */
	void build_animation(s_ui_transition_state *animation, short index, long type);

	/* Start this transition down the tree. A row shares its own keyframes with all its children. */
	void start_animation(long type);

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

	void widget_start_animation(long type) { start_animation(type); }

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
	short animation_index; /* Zero-based, NONE for no animation. */
	short layer;
	bool is_heap_allocated;
	bool is_drawable;       /* Set on construction and never cleared. */
	bool is_visible;
	byte unknown6f;
};

/* A label projects its text, cursor and selection into the window rectangle. */
class c_label_widget_base : public c_ui_widget
{
public:
	c_label_widget_base(word user_flags);

	/* Creates a label with only the selected controller's bit set.
	   A controller index of NONE leaves all controller bits clear. */
	c_label_widget_base(long controller_index);

	virtual c_ui_text_base *widget_get_text_buffer() = 0;
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay();

	/* Looks up the handle in the screen's string list. NONE leaves the text unchanged. */
	void widget_text_set_from_screen(long string_handle);

	/* Write the cursor or selection rectangle in screen pixels at the current animation depth. */
	void widget_text_project_cursor_bounds(short_rectangle2d const *screen, long character_index,
		short_rectangle2d *output);
	void widget_text_project_selection_bounds(short_rectangle2d const *screen, short_rectangle2d *output);

	long animation_delay_time; /* Milliseconds. */
};

/* Each screen uses two long labels for its title and subtitle. */
class c_long_label_widget : public c_label_widget_base
{
public:
	c_long_label_widget(word user_flags);
	c_long_label_widget(long controller_index);
	virtual c_ui_text_base *widget_get_text_buffer();

	c_user_interface_text_buffer text;
};

/* The 32-character label shares its virtual table with c_long_label_widget in the original. */
class c_text_widget_32 : public c_label_widget_base
{
public:
	c_text_widget_32(word user_flags);
	c_text_widget_32(long controller_index);
	virtual c_ui_text_base *widget_get_text_buffer() { return &text; }

	c_user_interface_text_buffer_32 text;
};

/* A button (_ui_widget_button) combines a 32-character label with an optional bitmap.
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

	/* Returns true for A, Start and unblocked directions, or the parent's result for other input.
	   A or Start runs the handlers. Up and Left move focus back. Down and Right move it forward.
	   Blocked directions go to the parent. */
	virtual bool handle_event(s_widget_event *event);
	virtual c_ui_text_base *widget_get_text_buffer();

	/* Return frame 1 for focus in this subtree if the bitmap has a second frame, otherwise 0. */
	virtual long get_image_frame();

	/* Look up the label in the enclosing screen. Without a screen the label stays unchanged. */
	void widget_text_set_from_screen(long string_handle);

	c_user_interface_text_buffer_32 text;
	long navigation_block_flags;
	short button_index;
	s_list_head handlers;
};

/* A list can change panes by passing a pane offset to the screen's delegate.
   The original uses the same one-slot table for this delegate and the list item handlers. */
class c_screen_delegate : public s_list_node
{
public:
	c_screen_delegate(c_ui_screen *owner, void (c_ui_screen::*method)(short *delta)) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(short *delta)
	{
		(owner->*method)(delta);
	}

	c_ui_screen *owner;
	void (c_ui_screen::*method)(short *delta);
};

/* A screen owns the controls in a window or a single tab. Its definition supplies the title,
   subtitle and panes. The window keeps a request so it can recreate the screen on return. */
class c_ui_screen : public c_ui_widget
{
public:
	c_ui_screen(long screen_id, long channel, long window_slot, word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Returns true for B and Back after asking the window to go back.
	   Other events go to the parent and give the parent's result. */
	virtual bool handle_event(s_widget_event *event);

	/* Returns true if the widget can draw and, under a tab bar, is the selected tab. */
	virtual bool can_render();

	/* before_load prepares the screen before the window gives it focus.
	   load then builds the screen's contents from the request the window passes in. */
	virtual void before_load() {}
	virtual void load(void *parameters) {}

	/* Preloads the definition's bitmaps and fixes the screen ID for the rest of its lifetime. */
	virtual void on_loaded();

	virtual long get_channel();
	virtual long get_window_slot() { return window_slot; }

	/* Let the screen draw before and after the window draws the widgets in depth order.
	   Both calls receive the address of the view rectangle in window. */
	virtual void before_render(void *window) {}
	virtual void after_render(void *window) {}

	/* save_focus records the focused widget ID and list record for screen history.
	   restore_focus tries to select the saved record in the first list among the screen's
	   direct children. The screen must have such a list if a record was saved.
	   If the record is gone, focus stays where it is. Only a request without a saved
	   record uses the widget ID. */
	virtual void save_focus(s_screen_focus *focus);
	virtual void restore_focus(s_screen_focus *focus);

	/* Returns the procedure that allocates and constructs the screen, or NULL in the base class.
	   Screen history keeps this procedure so it can rebuild the screen. */
	virtual screen_load_proc get_load_proc() { return 0; }

	/* Return true if the screen definition tells the tint pass to ignore the windows behind this one. */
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

	/* Set up the title and subtitle, then build the panes and shared widgets if the screen has a
	   definition. The layout supplies controls and an optional container for multiple panes. */
	void build(s_screen_layout *layout);

	/* Queues the screen as the next one to open, or frees it if the request fits no window. */
	void screen_queue_in_window(s_screen_parameters *parameters);

	/* Selects the pane at the given offset from first_pane_index and rebuilds its images,
	   emblems, groups, labels and models. The controls, title and subtitle stay in place.
	   The list calls this method through the screen's delegate. */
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

/* Menu screens share a single pane layout. Each supplies its own list and load procedure. */
class c_screen_with_menu : public c_ui_screen
{
public:
	c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list);

	/* Builds the pane around the list, then assigns IDs to the widget tree. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() = 0;

	void *list;
};

class c_ui_item_list;

/* A container holds the child screens when several panes are built together.
   Each entry supplies buttons or a list for one pane. A count of NONE rebuilds the controls
   using the counts in the pane definitions. A rebuild can attach both buttons and a list. */
struct s_screen_layout
{
	c_ui_widget *container;
	long count;
	struct
	{
		long button_count;
		c_ui_widget **buttons;
		c_ui_item_list *list;
		long unknownc;
	} panes[k_screen_layout_pane_limit];
};

/* A menu list (_ui_widget_list) reuses its row widgets as the player scrolls through the records.
   In ui_widget_base.h, c_widget declares the virtual functions of a postgame list in a different order.
   Its virtual table entries 0 through 7 correspond to entries 16 through 23 in the postgame list.
   Entries 8 through 23 correspond to entries 0 through 15. Some signatures differ.
   The base list ends at entry 21. The postgame list adds fill_row and handle_item at 22 and 23.
   Other lists can use entry 22 for a different method, such as c_list_widget_with_items::get_items. */
class c_ui_item_list : public c_ui_widget
{
public:
	c_ui_item_list(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Assigns IDs and fills the rows with the first records.
	   If focus is outside the list, requests focus for the first row.
	   If that row has a record, the list then notifies its focus handlers even if
	   the window rejects the request. */
	virtual void initialize();

	/* Releases the record pool only if the list owns it. */
	virtual void dispose();

	/* Count down each arrow's five bright updates only while it has records in its direction. */
	virtual void update_tree();

	/* Draws arrows for records above or below the visible rows. An arrow dims to half
	   opacity when its counter reaches zero. Neither appears during transitions. */
	virtual void render(long screen_rect_address);
	virtual long get_intro_delay();

	/* Returns true for Up and Down and for A or Start when no window is in front.
	   Up and Down change the selection. A and Start run the handlers for the focused row
	   if there is one. They count as handled even without a focused row.
	   Other events go to the parent and give its result. */
	virtual bool handle_event(s_widget_event *event);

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

	/* Gets the s_list_item_animation for an e_list_item_animation from the list's skin. */
	void *get_item_animation(long index);

	/* Look for the row showing this record or the row with focus. Return NULL if absent. */
	c_ui_widget *find_item(long datum);
	c_ui_widget *get_focused_item();

	/* Returns the record index of the focused row, or NONE if no row has focus or the row is empty. */
	long get_focused_datum();

	/* Assigns datum to the focused row without moving focus. Fills the neighboring rows
	   from the records on either side of datum. Does nothing if no row has focus.
	   A dynamic screen uses the low 16 bits of datum as its pane offset. */
	void assign_items(long datum);

	/* Select by full record index or by pool slot. Scroll to an offscreen record if needed.
	   A record that is not in the pool leaves focus alone. NONE makes select_datum choose the first
	   empty row, if there is one. */
	void select_datum(long datum);
	void select_item(short pool_slot);

	/* Count children other than empty rows. */
	long count_filled_items();

	/* Returns a pointer to the record in the list's pool, or NULL for NONE or a missing pool.
	   Only the low half of the index selects the slot. The lookup does not check the salt
	   that distinguishes successive records in the same slot. */
	void *list_widget_get_datum(long datum);

	s_record_pool *data;
	/* The navigation view in c_widget writes these counters as unsigned words. */
	short up_arrow_flash_ticks;
	short down_arrow_flash_ticks;
	long animation_delay_time; /* Milliseconds. */
	bool can_wrap_focus; /* Focus can jump between the first and last widgets. */
	bool wraps; /* Neighboring records wrap at the ends of the pool. */
	bool notify_screen; /* A selection change also selects a pane. */
	bool owns_record_pool;
	s_list_head focus_handlers;
	s_list_head item_handlers;
};

/* Rows and groups display their text through child widgets. */
class c_container_widget : public c_ui_widget
{
public:
	c_container_widget(long type, word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
};

/* A pane or group supplies one definition per image. Ordinary images start at the size of the
   first bitmap. A progress bar starts empty and grows toward its right edge. */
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
	short draw_mode;
	/* the image of the tag that shows first */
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
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Advances the bitmap and its scroll offsets, or sets the width of the progress
	   bar from fill_fraction clamped to the range 0 to 1. */
	virtual void update_tree();
	virtual void render(long screen_rect_address);

	/* Returns the opening delay in milliseconds or 0 without a definition.
	   Images, models and emblems share this method in the original. All three
	   definitions store the opening delay at offset 6. */
	virtual long get_intro_delay();

	s_bitmap_block *definition;
	long start_time; /* Milliseconds since the window manager started. */
	long previous_frame_time; /* Zero until the first update. */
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

/* A model view draws the named scene objects only in the window shared by all controllers. */
class c_ui_model_view : public c_ui_widget
{
public:
	c_ui_model_view(s_model_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Assigning the widget IDs also starts the model's animation. */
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
	short animation_index; /* The emblem widget takes this index directly. */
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

/* The emblem widget starts empty. emblem_widget_set_appearance copies in the player's appearance. */
class c_emblem_widget : public c_ui_widget
{
public:
	c_emblem_widget(s_emblem_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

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

/* Each grid cell owns a group. Initialization assigns IDs to the group and its children and hides the group. */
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

/* A row widget (_ui_widget_list_row) takes 0x80 bytes. Lists that share the same get_item_data
   implementation keep their array of rows at offset 0x88. */
class c_ui_list_entry : public c_container_widget
{
public:
	c_ui_list_entry();

	/* Asks the list to fill the row, then updates child images that have focus frames.
	   Frame 0 marks the focused row, 1 marks rows before it and 2 marks rows after it. */
	virtual void update_tree();

	/* Returns the row's opening delay in milliseconds.
	   The delay occupies the same offset as the screen's channel, so this accessor
	   shares its code with c_ui_screen::get_channel in the original. */
	virtual long get_intro_delay() { return animation_delay_time; }

	/* Returns true for A or Start on a row in a list, regardless of the list's result.
	   The row runs its own handlers before passing the press to the list.
	   Other events go to the parent and give its result. */
	virtual bool handle_event(s_widget_event *event);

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
	s_list_head focus_handlers;
	s_list_head activation_handlers;
};

/* Each table entry maps an item value to a string in the screen's string list. */
struct s_list_item_text
{
	short item;
	long string_handle;
};

typedef void (c_ui_item_list::*list_item_method)(s_controller_reference **controller, long *item);

/* Lists register a method of their own when they construct the handler. All lists
   share the same implementation of invoke. */
class c_list_item_handler : public c_list_item_delegate
{
public:
	c_list_item_handler(c_ui_item_list *owner, list_item_method method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_controller_reference **controller, long *item);

	c_ui_item_list *owner;
	list_item_method method;
};

/* Matchmaking uses sixteen rows for the party or match roster. The current pane
   determines which players the list shows and how it sorts them. */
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

	/* Displays the player or slot named by the row's record.
	   Player indices 0 through 15 identify players, 16 marks an open slot and NONE
	   leaves the slot blank. */
	virtual void bind_item_row(c_ui_widget *item, long unused);

	c_ui_list_entry items[k_variant_player_limit];
};

/* The item value identifies a menu choice independently of its slot in the record pool. */
struct s_list_item_datum
{
	short salt;
	short item;
};

/* A list that also keeps an array of records of its own, which get_items returns with its count.
   For the friends and clan lists, this array holds the user's pending messages. */
class c_list_widget_with_items : public c_ui_item_list
{
public:
	__forceinline c_list_widget_with_items(word user_flags) :
		c_ui_item_list(user_flags)
	{
	}

	virtual void *get_items(long *count) = 0;
};

/* A screen supplies one item per group, initially with no fields set. For text the group tries
   the screen string ID first, then inline text, then the stored pointer. Missing data hides the
   corresponding label, image or emblem. */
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
	byte inline_text[sizeof(dword)]; /* The inline string starts here. */
	short x;
	short y;
	byte unknown10[0x48 - 0x10];
	dword appearance[k_ui_appearance_words]; /* A copy of s_player_appearance. */
	long text_string_id;
	short team_index; /* NONE for no team. */
	bool shows_placeholder;
	bool uses_default_colors; /* Make the first two tints white. */
	short range_index; /* NONE hides the range icon. */
	byte unknown62[2];
	long color_icon_frame; /* One-based, zero also selects the first frame. */
	color3f color;

	s_widget_item();
};

/* Append the handler to the widget's list. */
void delegate_register(s_list_head *list, c_list_item_delegate *delegate);

/* Copy the selected profile into the window manager for editing. */
void profile_edit_begin(long player, s_player_profile_settings *settings, long profile_index);

/* Save through the player slot if it still holds this profile. Otherwise write the saved file
   unless it is built in. A profile index of NONE skips saving. */
void profile_edit_save();

/* Remove the screen from its window and the pending removal queue. Deactivate the window
   manager when the last window empties. */
void window_manager_remove_screen(c_ui_screen *screen);

/* Sets the row's label at text_index from the first table entry matching the record's item value
   and returns true when it calls the label setter. Returns false if the row, label, record or
   table entry is missing. */
bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table,
	long text_index, long count);

/* Returns the widget as a list row without checking its type.
   The caller must supply a row widget, such as a direct child of a menu list. */
inline c_ui_list_entry *widget_item(c_ui_widget *widget)
{
	return (c_ui_list_entry *)widget;
}

/* Add a choice to the list. The caller provides a pool of s_list_item_datum records
   with a free slot. */
__forceinline void list_item_add(c_ui_item_list *list, short item)
{
	((s_list_item_datum *)list->data->data)
		[record_pool_allocate(list->data) & k_record_pool_index_mask].item = item;
}

/* Allocates the record pool on the user interface heap. The size is in bytes per record. */
s_record_pool *user_interface_data_new(const char *name, long maximum_count, long size);

#endif
