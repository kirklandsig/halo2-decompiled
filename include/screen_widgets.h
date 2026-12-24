/* A menu screen builds a tree of widgets from its pane definitions. Unhandled input
   travels up from the focused widget, and animations reach down to its children.
   The numbered methods follow the virtual table slots. A base widget has 17 slots,
   a screen has 28 and a menu list starts with 22. */

#ifndef SCREEN_WIDGETS_H
#define SCREEN_WIDGETS_H

#include "base_definitions.h"
#include "data_array.h"
#include "real_math_types.h"
#include "game_variant_validation.h"
#include "tag_links.h"

class __single_inheritance c_ui_screen;
struct s_screen_parameters;
struct s_screen_layout;
struct short_rectangle2d;

/* The settings screens edit a 0x1e0-byte copy of the player's settings in g_window_manager.profile_edit. */
struct s_player_profile_settings
{
	dword flags;
	dword flags4;
	word name[0x20];
	byte gamertag[0xfc - 0x48];
	struct
	{
		dword invert_look : 1;
		dword vibration : 1;
		dword bit2 : 1;
		dword auto_level : 1;
		dword bits4 : 28;
	} controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
	byte unknown103[0x118 - 0x103];
	byte colors[4];
	byte model;
	byte emblems[2];
	bool flag;
	byte unknown120[0x148 - 0x120];
	long voice_mask;
	long voice_through_tv;
	byte appear_offline;
	byte subtitles;
	byte unknown152[0x1e0 - 0x152];
};

/* The player and profile index determine whether the changes go through the player's
   slot or directly to the saved profile. */
struct s_profile_edit
{
	long player;
	long profile_index;
	s_player_profile_settings settings;
};



/* The window manager keeps the edited game variant and its file index. When the session
   supplies no variant, screen text uses the edited copy. */
#include "game_variant_edit.h"

/* Channel 5 follows the window's history. Channels 2 and 3 close the current screen. */
void window_manager_go_back(long channel, long index);

/* Returns true only when channel 5 finds the requested screen ID in the window's history.
   Channels 2 and 3 close the current screen and return false. */
bool window_manager_return_to_screen(long channel, long index, long value);

void profile_edit_begin(long player, s_player_profile_settings *settings, long profile_index);
void profile_edit_save();

/* Ending the edit calls profile_edit_save and clears the working copy even if no profile is saved. */
void profile_edit_end();

/* Widgets and their record pools use the user interface heap. */
void *__stdcall user_interface_memory_allocate(unsigned int size);
void __stdcall user_interface_memory_pool_return_block(void *pointer);

typedef c_ui_screen *(__stdcall *screen_load_proc)(s_screen_parameters *parameters);

/* Window channels queue these 0x20-byte requests. The helper screen_parameters_initialize
   takes the request as an s_message. The load procedure passes the controller mask,
   window channel (a) and window index (b) to the screen constructor. */
struct s_screen_parameters
{
	/* Bit 0 marks a return, bit 1 keeps the outgoing screen out of history and bit 2 clears history. */
	union
	{
		word type;
		struct
		{
			word type_bit0 : 1;
			word type_bit1 : 1;
			word type_bit2 : 1;
		};
	};
	word user_flags;
	long a;
	long b;
	dword field_c;
	dword id[3];
	screen_load_proc load;
};

/* Screen history stores the focus in the request's id array. On return, a saved list
   record takes precedence over the widget ID because scrolling can change its row. */
struct s_screen_focus
{
	long unknown00;
	long widget_id;
	long datum;
};

/* Screens can look up a value by block and position, for example to choose a label. */
struct s_screen_value_block
{
	byte unknown00[4];
	long count;
	long *values;
};

/* The skin supplies the widgets for each row. Bit 0 lets focus wrap between the ends of the list. */
struct s_list_definition
{
	dword flags;
	short skin_index;
	short item_count;
	short x;
	short y;
	short animation_index;
	short intro_delay;
};

/* The vertical coordinate increases upward in widget space. */
struct s_widget_bounds
{
	short top;
	short left;
	short bottom;
	short right;
};

/* Each pane label uses a 0x2c-byte definition. Bit 0 aligns text to the left. If it is clear,
   bit 1 centers the text and the default is right alignment. Bit 2 makes the text pulse.
   Bit 3 reveals the text one character at a time. Bit 4 selects a 32-character buffer. */
struct s_text_block
{
	dword flags;
	short animation_index;
	short intro_delay;
	short value08;
	short font;
	real alpha;
	color3f color;
	s_widget_bounds bounds;
	long string_handle;
	short layer;
	byte unknown2a[2];
};

/* In a button's 0x3c-byte definition, text_flags controls navigation. Bit 0 blocks
   changes of focus for directions 1 and 3, and bit 1 blocks directions 2 and 4. */
struct s_button_block
{
	dword flags;
	short animation_index;
	short intro_delay;
	byte unknown08[2];
	short font;
	byte unknown0c[4];
	color3f color;
	s_widget_bounds bounds;
	byte unknown24[4];
	long bitmap_tag_index;
	byte bitmap_offset[4];
	long string_handle;
	short layer;
	byte unknown36[2];
	dword text_flags;
};

struct s_bitmap_block;
struct s_model_block;
struct s_widget_block_24;

/* Each cell in the grid displays a copy of the widget group named by tag_index. */
struct s_widget_block_18
{
	byte unknown00[8];
	long tag_index;
	short x;
	short y;
	/* Order 0 fills the grid by rows. Order 1 fills it by columns. */
	char order;
	char count;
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
	long block_24_count;
	s_widget_block_24 *blocks_24;
	long block_18_count;
	s_widget_block_18 *blocks_18;
};

struct s_widget_point
{
	short x;
	short y;
};

/* A screen builds the buttons or list first, then the other widgets in this 0x4c-byte pane. */
struct s_screen_pane
{
	byte unknown00[2];
	short animation_index;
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
	long block_24_count;
	s_widget_block_24 *blocks_24;
	long block_18_count;
	s_widget_block_18 *blocks_18;
};

/* Bits 0, 3 and 4 select the title font and bounds in that order of priority.
   Bit 2 hides the title. With bit 1 set, a screen without a pane container builds
   its first pane and lets list focus changes select other panes. */
struct s_screen_definition
{
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword has_dynamic_panes : 1;
			dword no_title : 1;
			dword flag3 : 1;
			dword flag4 : 1;
			dword ignores_overlying_windows : 1;
		};
	};
	short screen_id;
	short subtitle_type;
	color4f subtitle_color;
	byte unknown18[0x1c - 0x18];
	long string_list_index;
	long pane_count;
	s_screen_pane *panes;
	short widget_set;
	byte unknown2a[2];
	long title_string_id;
	long value_block_count;
	s_screen_value_block *value_blocks;
	long bitmap_count;
	s_tag_reference *bitmaps;
};

/* Like s_lobby_text_buffer, this buffer starts empty and holds 256 characters including the terminator. */
struct s_text_256
{
	s_text_256()
	{
		text[0] = 0;
	}

	word text[0x100];
};

/* An activation handler reads the controller index at offset 4 of the input event. */
struct s_controller_reference
{
	byte unknown00[4];
	long controller_index;
};

/* Event types 1 through 4 move focus. Type 5 is a button press, with the button number in param. */
struct s_widget_event
{
	long type;
	long controller_index;
	long param;
};

/* Widening the flags before the shift matches the original's code. */
#define ANIMATION_FLAG(animation, bit) ((bool)(((dword)(animation).transition_options >> (bit)) & 1))

/* Each widget keeps 0x34 bytes of animation state. c_ui_widget::set_animation copies
   the definition and starts the clock. The duration field delays the first step in
   milliseconds, and end_time then tracks the time of the last step. */
struct s_ui_transition_state
{
	long type;
	long target;
	short keyframe_count;
	short keyframe_index;
	short direction;
	union
	{
		short transition_options;
		/* Window channels test these flags at widget offset 0x42. Bit 1 marks a closing animation. */
		struct
		{
			word is_opening : 1;
			word flag1 : 1;
			word flag2 : 1;
			word is_paused : 1;
		} flags;
	};
	long duration;
	/* Mode 0 stops, 1 repeats, 2 reverses once and 3 plays back and forth. */
	long loop_mode;
	long start_time;
	long end_time;
	long cycle_time;
	/* The x and y offsets move the widget. Larger z values place it farther away. */
	point3f offset;
	real scale;
};

/* Handlers carry their own links. Destroying a handler detaches it from its list.
   Destroying the list detaches all remaining handlers. */
struct s_list_node;
struct s_list_head;

void list_node_detach(s_list_node *node);
void list_remove(s_list_head *list, s_list_node *node);
void list_remove_all(s_list_head *list);
void list_append(s_list_head *list, s_list_node *node);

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

struct s_controller_reference;

/* A list sends each item handler the controller and the selected record's index.
   The handler's links follow the virtual table pointer. Its only slot calls the owner. */
class c_list_item_delegate : public s_list_node
{
public:
	virtual void invoke(s_controller_reference **controller, long *item) = 0;
};

void delegate_register(s_list_head *list, c_list_item_delegate *delegate);

/* Labels and buttons use the same drawing and cursor logic. Slot 1 sets the string
   in the derived class's buffer and slot 2 returns the buffer. */
class c_ui_text_base
{
public:
	c_ui_text_base();
	virtual ~c_ui_text_base() {}

	/* Both slots are pure virtual in the original table. */
	virtual void set_text(word *text) {}
	virtual word *widget_get_text_buffer() { return 0; }

	/* Changing the string restarts the cursor if the text is appearing one character at a time. */
	void update_length();

	/* The drawing settings are the font (value04), flags (value14), style (value18)
	   and alignment (value1c). */
	void setup(word *text, long value04, color3f const *color, short value14, long value18, long value1c, long value24);

	long font;
	color3f color;
	short flags;
	short draw_flags;
	long style;
	long justification;
	real scale;
	long value24;
	byte tab_stops[0x38 - 0x28];
	long tab_stop_count;
	short cursor;
	short length;
	long cursor_update_time;
};

class c_user_interface_text_buffer : public c_ui_text_base
{
public:
	c_user_interface_text_buffer();
	virtual void set_text(word *text);
	virtual word *widget_get_text_buffer();

	s_text_256 buffer;
};

/* Buttons and short labels use the 32-character buffer. Both buffer sizes keep the
   string at the same offset and share the same accessor in the original. */
class c_user_interface_text_buffer_32 : public c_ui_text_base
{
public:
	c_user_interface_text_buffer_32();
	virtual void set_text(word *text);
	virtual word *widget_get_text_buffer() { return buffer.text; }

	struct s_text_32
	{
		s_text_32()
		{
			text[0] = 0;
		}

		word text[0x20];
	} buffer;
};

class c_ui_widget
{
public:
	c_ui_widget(long type, word user_flags);
	virtual ~c_ui_widget();

	/* The screen assigns new IDs to this widget and its descendants. */
	virtual void v1();

	/* Lets the children release their resources, including any list records they own. */
	virtual void v2();

	/* Advances the animations of this widget and its descendants to the current time. */
	virtual void v3();

	/* The window passes the address of its rectangle to each widget it draws. */
	virtual void v4(long) {}

	/* The event pointer carries an s_ui_transition_state. Every widget in the subtree
	   receives the same animation. */
	virtual void v5(s_widget_event *event);

	/* Returns the delay in milliseconds before the opening animation starts. */
	virtual long v6() { return 0; }

	/* Focus starts at widget and follows the first child that can take it at each level. */
	virtual void v7(c_ui_widget *widget);

	/* The next and previous steps skip siblings that cannot take focus and wrap at either end. */
	virtual void v8();
	virtual void v9();

	/* Passes unhandled input to the parent. */
	virtual bool v10(s_widget_event *event);

	/* Slots 11 and 12 return the screen's window channel and index. Without a screen,
	   slot 12 returns 4, the window shared by all controllers. */
	virtual long v11();
	virtual long v12();

	/* The widget receives a call to v13 when it gains focus and to v14 when focus leaves its subtree. */
	virtual void v13() {}
	virtual void v14() {}
	virtual c_ui_text_base *widget_get_text_buffer() = 0;

	/* Drawing requires both value6d and is_visible to be set and the animation delay to have elapsed. */
	virtual bool v16();

	static void *operator new(unsigned int size)
	{
		return user_interface_memory_allocate(size);
	}

	/* Only children allocated separately on the user interface heap need to be freed.
	   Some children, such as a screen's title, are part of their parent. */
	void delete_children();

	/* Interpolates between keyframes at the given time in milliseconds. */
	void update(dword time);
	void set_animation(s_ui_transition_state *animation);

	/* The index counts children of the requested type. If no child matches, a recursive
	   search uses the original index in each subtree. */
	c_ui_widget *find_child(long type, short index, bool recursive);
	c_ui_screen *get_screen();
	bool has_screen();

	/* Returns true when this widget or one of its descendants has the window's focus. */
	bool is_in_window();

	/* Gives this widget focus or returns it to its parent. The previous widget and
	   any ancestors that lose focus receive a call to v14. */
	void function_22ecb4_2(bool focus);

	/* Only widget types 0 through 5 can take focus. */
	bool has_valid_type();
	real get_depth();

	/* Both rectangles include the animation offset. Only get_bounds drops the fractional part. */
	void get_bounds(s_widget_bounds *bounds);
	void get_real_bounds(box2f *bounds);
	void add_child(c_ui_widget *widget);
	void remove_child(c_ui_widget *widget);
	c_ui_widget *find_text(long index);
	c_ui_widget *find_bitmap(long index);

	/* This lookup selects a group (type 10). A model view has type 7. */
	c_ui_widget *find_model(short index);

	/* Shows or hides the child if it exists. */
	void set_child_value6e(long type, short index, bool value);
	c_ui_widget *find_by_id(long id);
	void set_user_flags(short user_flags);

	/* Searches all five windows in the channel for a focused descendant of this widget. */
	c_ui_screen *find_window_screen();
	long new_widget_id();

	/* Returns the lowest controller index set in user_flags, or NONE if bits 0 through 3 are clear. */
	long get_controller_index();

	/* Type 0 opens a new screen and 1 returns to an earlier one. Type 2 closes the
	   screen on the way back and 3 closes it when another replaces it. Type 4 is idle. */
	void build_animation(s_ui_transition_state *animation, short index, long type);
	void start_animation(long type);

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

	/* A widget with no siblings is its own neighbor in both directions. */
	__forceinline c_ui_widget *next_wrapped()
	{
		return next ? next : first_sibling();
	}
	__forceinline c_ui_widget *previous_wrapped()
	{
		return previous ? previous : last_sibling();
	}

	void widget_start_animation(long type) { start_animation(type); }

	long type;
	word user_flags;
	short definition_index;
	long unique_id;
	c_ui_widget *parent;
	c_ui_widget *child;
	c_ui_widget *next;
	c_ui_widget *previous;
	s_widget_bounds bounds;
	color3f color;
	s_ui_transition_state animation;
	short animation_index;
	short layer;
	bool is_heap_allocated;
	bool value6d;
	bool is_visible;
	byte unknown6f;
};

/* Labels have widget type 6. Slot 15 gives the drawing code access to the label's text. */
class c_label_widget_base : public c_ui_widget
{
public:
	c_label_widget_base(word user_flags);

	/* A controller index of NONE leaves the label available to any user. */
	c_label_widget_base(long controller_index);

	virtual c_ui_text_base *widget_get_text_buffer() = 0;
	virtual void v4(long screen_rect_address);
	virtual long v6();

	/* Looks up the handle in the screen's string list. NONE leaves the text unchanged. */
	void widget_text_set_from_screen(long string_handle);
	void widget_text_project_cursor_bounds(short_rectangle2d const *screen, long character_index, short_rectangle2d *bounds);
	void widget_text_project_selection_bounds(short_rectangle2d const *screen, short_rectangle2d *bounds);

	long animation_delay_time;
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

/* A button (type 3) combines a 32-character label with an optional bitmap.
   Its index in the first pane identifies it to the handlers. */
class c_menu_push_button : public c_ui_widget
{
public:
	c_menu_push_button(short valuef8, word user_flags);

	/* The focused button uses the title color. Other buttons use their definition's color. */
	virtual void v3();
	virtual void v4(long screen_rect_address);
	virtual long v6();

	/* A or Start runs the handlers. Unless blocked, directions 1 and 2 move focus to
	   the previous widget and 3 and 4 move it to the next one. */
	virtual bool v10(s_widget_event *event);
	virtual c_ui_text_base *widget_get_text_buffer();

	/* Returns frame 1 when the button has focus and a second frame exists, otherwise 0. */
	virtual long v17();

	/* The button takes its label from the string list of the enclosing screen. */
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

/* A screen (type 0) owns the widget tree for a window. Screens can override input
   handling in slot 10, setup in slots 17 through 19 and the load procedure in slot 26. */
class c_ui_screen : public c_ui_widget
{
public:
	c_ui_screen(long screen_id, long a, long b, word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* B and Back (buttons 1 and 13) ask the window to go back. */
	virtual bool v10(s_widget_event *event);

	/* In a group of screens, only the current one can be drawn. */
	virtual bool v16();

	/* The window calls v17 before giving the screen focus, then passes the load
	   request to v18 to build the contents. */
	virtual void v17() {}
	virtual void v18(void *parameters) {}

	/* Preloads the definition's bitmaps and fixes the screen ID for the rest of its lifetime. */
	virtual void v19();

	/* Slots 20 and 21 return the window channel (a) and its index in that channel (b). */
	virtual long v20();
	virtual long v21() { return b; }

	/* The window calls these before and after drawing the widgets in depth order. */
	virtual void v22(void *window) {}
	virtual void v23(void *window) {}

	/* Screen history uses v24 to save the focused widget and list record. On return,
	   v25 selects that record or falls back to the widget ID if no record was saved. */
	virtual void v24(s_screen_focus *focus);
	virtual void v25(s_screen_focus *focus);

	/* History keeps the procedure that allocates and constructs the screen so it can rebuild it. */
	virtual screen_load_proc get_load_proc() { return 0; }

	/* Returns bit 5 of the definition, stored at offset 0x5f4. When set, it tells
	   screen_higher_channel_window_in_use to ignore windows above this screen. */
	virtual bool v27();

	s_screen_pane *get_current_pane();
	s_screen_pane *get_first_pane();

	/* The title and subtitle use the first pane's animation index, or 0 if there is no pane. */
	short get_first_pane_value();
	bool set_screen_id(long id);

	/* A missing definition or an index outside either array gives 0. */
	long get_definition_value(long block, long index);

	/* Combines the pane definitions with the buttons and lists supplied by the screen. */
	void build(s_screen_layout *layout);

	/* Queues the screen as the next one to open, or frees it if the request fits no window. */
	void screen_queue_in_window(s_screen_parameters *parameters);

	/* The delegate selects a pane relative to first_pane_index and rebuilds its widgets. */
	void select_pane(short *pane_offset);

	long screen_id;
	long a;
	long b;
	long next_widget_id;
	c_long_label_widget title;
	c_long_label_widget subtitle;
	/* NONE means the screen has no current pane. */
	short current_pane_index;
	bool is_loaded;
	char first_pane_index;
	bool ignores_overlying_windows;
	byte unknown5f5[3];
	c_screen_delegate delegate;
};

/* Menu screens share a single pane layout. Each supplies its own list and load procedure. */
class c_screen_with_menu : public c_ui_screen
{
public:
	c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list);

	/* Builds the pane around the list, then assigns IDs to the widget tree. */
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() = 0;

	void *list;
};

class c_ui_item_list;

/* A container holds the child screens when several panes are built together.
   Each entry supplies buttons or a list for one pane. A count of NONE requests a rebuild. */
struct s_screen_layout
{
	c_ui_widget *container;
	long count;
	struct
	{
		long type;
		c_ui_widget **widget;
		c_ui_item_list *list;
		long unknownc;
	} lists[6];
};

/* Removes the screen from its window and from the queue of screens waiting for removal. */
void window_manager_remove_screen(c_ui_screen *screen);

/* A menu list (type 1) reuses its row widgets as the player scrolls through the records.
   In ui_widget_base.h, c_widget views a 24-slot list with the slots rotated by eight.
   Its slots 0 through 7 correspond to 16 through 23 here, and 8 through 23 to 0 through 15.
   Some signatures differ, and slot 22 serves different purposes in different lists. */
class c_ui_item_list : public c_ui_widget
{
public:
	c_ui_item_list(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Assigns IDs, fills the rows with the first records and gives the first row focus
	   if focus is outside the list. */
	virtual void v1();

	/* Releases the record pool only if the list owns it. */
	virtual void v2();

	/* Counts down the five updates for which a scroll arrow stays bright after a move. */
	virtual void v3();

	/* Draws arrows for records above or below the visible rows. An arrow dims to half
	   opacity when its counter reaches zero. Neither appears during transitions. */
	virtual void v4(long screen_rect_address);
	virtual long v6();

	/* Up and Down change the selection. A and Start activate the focused record
	   unless another window is in front. */
	virtual bool v10(s_widget_event *event);

	/* Passes focus to the first row and notifies the list's focus handlers. */
	virtual void v13();

	/* Slot 17 attaches the rows as children and gives them the list's controller mask.
	   Slots 18 and 19 supply the array of row widgets and its length. */
	virtual void v17();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;

	/* Each row passes itself and the skin index here to display its current record. */
	virtual void v20(c_ui_widget *, long) = 0;

	/* A row counts as focused when any widget in it has focus. */
	virtual bool v21(c_ui_widget *item);

	/* Returns the first list definition in the current pane, or null if there is none. */
	s_list_definition *particle_system_lookup_source_block();
	long get_skin_index();

	/* The skin uses animation 0 for focus, 1 for loss of focus and 2 for other rows. */
	void *get_item_animation(long index);
	c_ui_widget *find_item(long datum);
	c_ui_widget *get_focused_item();
	long get_focused_datum();

	/* Keeps the focused row in place and fills its neighbors from the records on either
	   side of datum. A dynamic screen uses the low 16 bits of datum as its pane offset. */
	void assign_items(long datum);

	/* The caller passes a full record index to select_datum and a pool slot to select_item. */
	void select_datum(long datum);
	void select_item(short item);
	long count_filled_items();
	void *list_widget_get_datum(long datum);

	s_record_pool *data;
	short up_arrow_flash_ticks;
	short down_arrow_flash_ticks;
	long animation_delay_time;
	bool can_wrap_focus;
	bool wraps;
	bool notify_screen;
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

/* In a 0x38-byte bitmap definition, bit 0 excludes the image from the parent's bounds.
   Bit 1 selects frames according to list focus. Bit 2 makes a progress bar whose size
   comes from the definition. An ordinary image starts at the size of the first bitmap. */
struct s_bitmap_block
{
	dword flags;
	short animation_index;
	short intro_delay;
	byte unknown08[2];
	short sequence;
	short x;
	short y;
	byte unknown10[0x1c - 0x10];
	long tag_index;
	short layer;
	byte unknown22[0x2a - 0x22];
	short height;
	byte role_string_id[0x38 - 0x2c];
};

struct s_bitmap_element;

/* A bitmap widget (type 8) occupies 0x90 bytes. The bitmap helpers in
   settings_and_options_screens.cpp access the same fields through s_picture_widget_view. */
class c_ui_image : public c_ui_widget
{
public:
	c_ui_image(s_bitmap_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Advances the bitmap and its scroll offsets, or sets the width of the progress
	   bar from fill_fraction clamped to the range 0 to 1. */
	virtual void v3();
	virtual void v4(long frame);

	/* Images, models and emblems share this method in the original. All three
	   definitions store the opening delay at offset 6. */
	virtual long v6();

	s_bitmap_block *definition;
	long start_time;
	long previous_frame_time;
	real scroll_offset_x;
	real scroll_offset_y;
	real fill_fraction;
	short sequence;
	byte unknown8a[2];
	s_bitmap_element *bitmap;
};

/* The pane reserves 0x4c bytes per model, including the bounds of the preview. */
struct s_model_block
{
	byte unknown00[4];
	short animation_index;
	short intro_delay;
	short layer;
	byte unknown0a[0x38 - 0x0a];
	s_widget_bounds bounds;
	byte unknown40[0x4c - 0x40];
};

/* A model view (type 7) occupies 0x74 bytes. It draws the named scene objects
   only in window 4, the window shared by all controllers. */
class c_ui_model_view : public c_ui_widget
{
public:
	c_ui_model_view(s_model_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Assigning the widget IDs also starts the model's animation. */
	virtual void v1();
	virtual void v4(long frame);
	virtual long v6()
	{
		if (definition)
			return definition->intro_delay;
		return 0;
	}

	s_model_block *definition;
};

/* The 0x24-byte emblem definition supplies the bitmap tag and the bounds of the emblem. */
struct s_widget_block_24
{
	byte unknown00[4];
	short animation_index;
	short intro_delay;
	short layer;
	byte unknown0a[0x10 - 0x0a];
	long tag_index;
	byte unknown14[0x1c - 0x14];
	s_widget_bounds bounds;
};

/* An emblem widget (type 9) keeps the player's appearance in its 0x88-byte record.
   The appearance stays empty until emblem_widget_set_appearance supplies it. */
class c_emblem_widget : public c_ui_widget
{
public:
	c_emblem_widget(s_widget_block_24 *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* Requests the images needed to draw the emblem while the widget updates. */
	virtual void v3();
	virtual void v4(long frame);
	virtual long v6()
	{
		if (definition)
			return definition->intro_delay;
		return 0;
	}

	s_widget_block_24 *definition;
	dword appearance[4];
	short value84;
	byte sequence[2];
};

/* Each grid cell uses a 0x78-byte group widget (type 10). The group starts hidden
   when v1 assigns IDs to it and its children. */
class c_widget_group : public c_container_widget
{
public:
	c_widget_group(long index, s_widget_block_18 *definition);
	virtual void v1();

	/* Builds the children relative to origin. An index outside the grid leaves the cell empty. */
	void place(s_widget_point *origin);

	long index;
	s_widget_block_18 *definition;
};

/* A row widget (type 2) takes 0x80 bytes. Lists that share the same get_item_data
   implementation keep their array of rows at offset 0x88. */
class c_ui_list_entry : public c_container_widget
{
public:
	c_ui_list_entry();

	/* Asks the list to fill the row, then selects bitmap frame 0 for the focused row,
	   1 for rows before it and 2 for rows after it. */
	virtual void v3();

	/* The delay occupies the same offset as the screen's channel, so this accessor
	   shares its code with c_ui_screen::v20 in the original. */
	virtual long v6() { return animation_delay_time; }

	/* A or Start runs the row's handlers before passing the press to the list. */
	virtual bool v10(s_widget_event *event);

	/* Focus changes leave opening and closing animations alone. Otherwise the row plays
	   the skin's focus animation. On losing focus, the first row gets an empty animation
	   if the current time is at most one millisecond past its animation's end_time. */
	virtual void v13();
	virtual void v14();

	/* Slot 16 skips empty rows. Slot 17 tests whether the row has a record. */
	virtual bool v16();
	virtual bool v17();

	long datum_index;
	long animation_delay_time;
	s_list_head focus_handlers;
	s_list_head activation_handlers;
};

/* Each table entry maps an item value to a string in the screen's string list. */
struct s_list_item_text
{
	short item;
	long string_handle;
};

/* A missing entry leaves the row's label unchanged and returns false. */
bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table, long text_index, long count);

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

/* The direct children of a menu list are its row widgets. */
inline c_ui_list_entry *widget_item(c_ui_widget *widget)
{
	return (c_ui_list_entry *)widget;
}

/* Matchmaking uses sixteen rows for the party or match roster. The current pane
   determines which players the list shows and how it sorts them. */
class c_matchmaking_list : public c_ui_item_list
{
public:
	c_matchmaking_list(word user_flags);

	virtual void v1();

	/* Rebuilds the roster. The last pane can sort by team, matchmaking level or both. */
	virtual void v3();

	/* The original shares the row accessor with c_legalese_acceptance_list and the
	   count with the other lists that have sixteen rows. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();

	/* Player indices 0 through 15 identify players, 16 marks an open slot and NONE
	   leaves the slot blank. */
	virtual void v20(c_ui_widget *item, long unused);

	c_ui_list_entry items[16];
};

/* The item value identifies a menu choice independently of its slot in the record pool. */
struct s_list_item_datum
{
	short salt;
	short item;
};

__forceinline void list_item_add(c_ui_item_list *list, short item)
{
	((s_list_item_datum *)list->data->data)[record_pool_allocate(list->data) & 0xffff].item = item;
}

/* Allocates the record pool on the user interface heap. The size is in bytes per record. */
s_record_pool *user_interface_data_new(const char *name, long maximum_count, long size);

/* Both the 23-slot and 26-slot lists use slot 22 to return an array and its count.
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

class c_list_widget_26 : public c_list_widget_with_items
{
public:
	virtual void v23() {}
	virtual void v24() {}
	virtual void v25() {}
};

/* Each 0x74-byte item supplies the contents of a widget group. Flags mark which fields
   are present. The function widget_group_apply_item hides a label, icon or emblem
   when the item has no data for it. */
struct s_widget_item
{
	union
	{
		dword flags;
		struct
		{
			dword has_value4 : 1;
			dword has_appearance : 1;
			dword has_value5c : 1;
			dword has_value58 : 1;
			dword has_inline_text : 1;
			dword has_value5e : 1;
			dword has_value60 : 1;
			dword has_value5f : 1;
			dword has_value64 : 1;
			dword has_color : 1;
			dword unknown_bits : 22;
		};
	};
	long display_text;
	byte inline_text[4];
	short x;
	short y;
	byte unknown10[0x48 - 0x10];
	dword appearance[4];
	long text_string_id;
	short team_index;
	bool shows_placeholder;
	bool uses_default_colors;
	short range_index;
	byte unknown62[2];
	long color_icon_frame;
	color3f color;

	s_widget_item();
};

#endif
