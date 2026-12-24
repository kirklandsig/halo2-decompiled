/* SCREEN_WIDGETS.H: the user interface widget classes of the screens and
   lists in 0x2b0000..0x2cb8c0, numbered by their retail vtable slots.

   Three base layouts recur in the vtables at 0x458788..0x45d920:
   - the widget (17 slots, e.g. 0x458788);
   - the screen (28 slots, e.g. 0x458840): slot 26 returns the screen's load
     procedure (the __stdcall function that allocates and constructs it, which
     the screen history uses to rebuild it), slot 27 reads a flag at +0x5f4;
   - the list (22 slots, e.g. 0x458988): slot 18 returns the list's item
     data, slot 19 its item count, slot 20 fills in one item.
   The slots not decompiled yet have empty bodies here. ui_widget_base.h views
   the 24-slot list at 0x4594a0 as c_widget, with its slots rotated by 8. */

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

/* a player profile's settings (0x1e0 bytes); the settings screens edit a
   copy at 0x54e5d8 */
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

/* the profile being edited (0x54e5d0): its player, its datum and a copy of
   its settings */
struct s_profile_edit
{
	long player;
	long profile_index;
	s_player_profile_settings settings;
};

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern s_profile_edit g_profile_edit_state;
#endif

/* the game variant being edited (or shown when no session holds one) and
   its saved game file index (user_interface_text_parser.cpp) */
#include "game_variant_edit.h"

/* window_manager.cpp */
void window_manager_go_back(long channel, long index);
bool window_manager_return_to_screen(long channel, long index, long value);
void profile_edit_begin(long player, s_player_profile_settings *settings, long profile_index);
void profile_edit_save();
void profile_edit_end();

/* the user interface heap (user_interface_allocator.cpp) */
void *__stdcall user_interface_memory_allocate(unsigned int size);
void __stdcall user_interface_memory_pool_return_block(void *pointer);

typedef c_ui_screen *(__stdcall *screen_load_proc)(s_screen_parameters *parameters);

/* what a screen is loaded with (0x20 bytes, built by screen_parameters_initialize, which
   ui_widget_base.h declares with this as an s_message): the controllers it is
   for, the two values its constructor takes, and its load procedure. The
   window channels queue these as requests (window_channels.h). */
struct s_screen_parameters
{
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

/* the focus a screen keeps when it is rebuilt: the focused widget and the
   focused datum of its list */
struct s_screen_focus
{
	long unknown00;
	long widget_id;
	long datum;
};

/* a block of values of a screen definition */
struct s_screen_value_block
{
	byte unknown00[4];
	long count;
	long *values;
};

/* a list's definition in its screen's pane */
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

/* a widget's bounds */
struct s_widget_bounds
{
	short top;
	short left;
	short bottom;
	short right;
};

/* a text of a pane (0x2c bytes): flag 0 left-justifies, flag 1 centres
   (else right), flag 3 makes it an editable text, flag 4 gives it a buffer
   of 0x20 characters */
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

/* a button of a pane (0x3c bytes) */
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

/* a bitmap, a model and the two other kinds of widget a pane holds */
struct s_bitmap_block;
struct s_model_block;
struct s_widget_block_24;
struct s_widget_block_18
{
	byte unknown00[8];
	/* the definition of the group each widget shows */
	long tag_index;
	short x;
	short y;
	/* 0 fills the grid row by row, else column by column */
	char order;
	char count;
	char rows;
	char columns;
	short y_step;
	short x_step;
};

/* a group of widgets (the definition a group widget shows) */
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

/* where a group's widgets go */
struct s_widget_point
{
	short x;
	short y;
};

/* a pane of a screen definition (0x4c bytes) */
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

/* a screen's definition tag: flag 0 (else 3, else 4) picks the title's size,
   flag 1 builds the first pane of several, flag 2 hides the title */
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

/* a text buffer of 0x100 characters, empty when constructed (retail's
   out-of-line copy of the constructor is 0x7f8a0) */
struct s_text_256
{
	s_text_256()
	{
		text[0] = 0;
	}

	word text[0x100];
};

/* a reference to a controller (the index at +4) */
struct s_controller_reference
{
	byte unknown00[4];
	long controller_index;
};

/* an input event (type 5 is a button press; param is the button) */
struct s_widget_event
{
	long type;
	long controller_index;
	long param;
};

/* an animation of a widget (0x34 bytes): the definition is copied into the
   widget's state by c_ui_widget::set_animation */
/* a widget animation flag tested by shifting the flags word, widened to a
   dword, rather than as a bitfield: this gives retail's zero-extended byte
   load, shr and test of the low byte (xor ecx, ecx; mov cl, [x + 0x42];
   shr ecx, 1; test cl, 1) */
#define ANIMATION_FLAG(animation, bit) ((bool)(((dword)(animation).transition_options >> (bit)) & 1))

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
		/* the window channels test these at widget +0x42 */
		struct
		{
			word is_opening : 1;
			word flag1 : 1;
			word flag2 : 1;
			word is_paused : 1;
		} flags;
	};
	long duration;
	long loop_mode;
	long start_time;
	long end_time;
	long cycle_time;
	/* x and y move the widget; z is its depth */
	point3f offset;
	real scale;
};

/* an intrusive doubly linked list: a node, and the list's head (a node
   leaves its list when it dies; a dying list empties itself) */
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

/* a list's item handler (vtable 0x45bdb0 for every instance: the one slot
   calls a method of the owner). The list node follows the vtable pointer. */
class c_list_item_delegate : public s_list_node
{
public:
	virtual void invoke(s_controller_reference **controller, long *item) = 0;
};

void delegate_register(s_list_head *list, c_list_item_delegate *delegate);

/* a widget's text (vtable 0x4576d0): slot 1 sets the string, slot 2 returns
   it */
class c_ui_text_base
{
public:
	c_ui_text_base();
	virtual ~c_ui_text_base() {}
	/* pure in retail (the stand-ins cannot construct an abstract class) */
	virtual void set_text(word *text) {}
	virtual word *widget_get_text_buffer() { return 0; }

	void update_length();
	/* sets the text and how it shows (ui_widgets.cpp) */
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

/* a text with its own buffer (vtable 0x458930) */
class c_user_interface_text_buffer : public c_ui_text_base
{
public:
	c_user_interface_text_buffer();
	virtual void set_text(word *text);
	virtual word *widget_get_text_buffer();

	s_text_256 buffer;
};

/* a text with a buffer of 0x20 characters (vtable 0x4588b0) */
class c_user_interface_text_buffer_32 : public c_ui_text_base
{
public:
	c_user_interface_text_buffer_32();
	virtual void set_text(word *text);
	/* folded with c_user_interface_text_buffer's */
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
	/* gives the widget and its children new ids */
	virtual void v1();
	virtual void v2();
	/* updates the widget and its children */
	virtual void v3();
	virtual void v4(long) {}
	/* gives the widget and its children the animation the event stands for (an s_ui_transition_state; ui_list_navigation.cpp) */
	virtual void v5(s_widget_event *event);
	virtual long v6() { return 0; }
	/* focuses the widget and its first child that has a valid type (ui_list_navigation.cpp) */
	virtual void v7(c_ui_widget *widget);
	/* moves the focus to the next sibling that has a valid type, wrapping round */
	virtual void v8();
	/* moves the focus to the previous sibling that has a valid type, wrapping round */
	virtual void v9();
	/* passes the event up to the parent */
	virtual bool v10(s_widget_event *event);
	/* the window channel and index of the widget's screen (ui_list_navigation.cpp); the index is 4 without a screen */
	virtual long v11();
	virtual long v12();
	virtual void v13() {}
	virtual void v14() {}
	virtual c_ui_text_base *widget_get_text_buffer() = 0;
	/* whether the widget shows and its animation has ended */
	virtual bool v16();

	/* the widgets are allocated from the user interface heap */
	static void *operator new(unsigned int size)
	{
		return user_interface_memory_allocate(size);
	}

	/* ui_widgets.cpp */
	void delete_children();
	/* steps the widget's animation */
	void update(dword time);
	void set_animation(s_ui_transition_state *animation);
	c_ui_widget *find_child(long type, short index, bool recursive);
	c_ui_screen *get_screen();
	bool has_screen();
	bool is_in_window();
	/* focuses the widget in its window (or gives the focus back to its
	   parent), telling the widgets that lose the focus */
	void function_22ecb4_2(bool focus);
	bool has_valid_type();
	real get_depth();
	void get_bounds(s_widget_bounds *bounds);
	void get_real_bounds(box2f *bounds);
	void add_child(c_ui_widget *widget);
	void remove_child(c_ui_widget *widget);
	c_ui_widget *find_text(long index);
	c_ui_widget *find_bitmap(long index);
	c_ui_widget *find_model(short index);
	void set_child_value6e(long type, short index, bool value);
	c_ui_widget *find_by_id(long id);
	void set_user_flags(short user_flags);
	c_ui_screen *find_window_screen();
	long new_widget_id();
	/* the first controller of the widget's user flags (widget_controller_index.cpp) */
	long get_controller_index();
	void build_animation(s_ui_transition_state *animation, short index, long type);
	void start_animation(long type);

	/* list_widget_navigation.cpp */
	long child_count();
	c_ui_widget *get_child(long index);
	/* the first and the last of the widget's siblings */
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
	/* the sibling after the widget, wrapping round to the first */
	__forceinline c_ui_widget *next_wrapped()
	{
		return next ? next : first_sibling();
	}
	/* the sibling before the widget, wrapping round to the last */
	__forceinline c_ui_widget *previous_wrapped()
	{
		return previous ? previous : last_sibling();
	}

	/* the old name of start_animation */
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

/* a text widget (type 6, vtable 0x45a5e0); slot 15 returns its text */
class c_label_widget_base : public c_ui_widget
{
public:
	c_label_widget_base(word user_flags);
	/* for one controller's user (any user when NONE) */
	c_label_widget_base(long controller_index);

	/* pure in retail's table too */
	virtual c_ui_text_base *widget_get_text_buffer() = 0;
	virtual void v4(long screen_rect_address);
	virtual long v6();

	/* shows the string with this id from the screen's string list */
	void widget_text_set_from_screen(long string_handle);
	void widget_text_project_cursor_bounds(short_rectangle2d const *screen, long character_index, short_rectangle2d *bounds);
	void widget_text_project_selection_bounds(short_rectangle2d const *screen, short_rectangle2d *bounds);

	long animation_delay_time;
};

/* a text widget with its own text buffer (vtable 0x458940); a screen has two */
class c_long_label_widget : public c_label_widget_base
{
public:
	c_long_label_widget(word user_flags);
	c_long_label_widget(long controller_index);
	virtual c_ui_text_base *widget_get_text_buffer();

	c_user_interface_text_buffer text;
};

/* a text widget with a buffer of 0x20 characters (retail folded its vtable
   with 0x458940's) */
class c_text_widget_32 : public c_label_widget_base
{
public:
	c_text_widget_32(word user_flags);
	c_text_widget_32(long controller_index);
	/* folded with c_long_label_widget's */
	virtual c_ui_text_base *widget_get_text_buffer() { return &text; }

	c_user_interface_text_buffer_32 text;
};

/* a button (type 3, vtable 0x45a628; widget_buttons_and_text.cpp): a text of 0x20
   characters, and the handlers its press runs */
class c_menu_push_button : public c_ui_widget
{
public:
	c_menu_push_button(short valuef8, word user_flags);

	/* colours the text: focused or as the definition says */
	virtual void v3();
	virtual void v4(long screen_rect_address);
	virtual long v6();
	/* a press of A or start runs the handlers; the directions move the
	   focus unless the definition's flags stop them */
	virtual bool v10(s_widget_event *event);
	virtual c_ui_text_base *widget_get_text_buffer();
	/* whether the focused button's bitmap has more than one frame */
	virtual long v17();

	/* shows the string with this id from the screen's string list
	   (widget_buttons_and_text.cpp) */
	void widget_text_set_from_screen(long string_handle);

	c_user_interface_text_buffer_32 text;
	long navigation_block_flags;
	short button_index;
	s_list_head handlers;
};

/* the screen's delegate (vtable 0x45bdb0: retail folded its one slot with
   the list item delegates') */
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

/* the screen widget (vtable 0x458840); the screens override slots 10, 17,
   18, 19 and 26 */
class c_ui_screen : public c_ui_widget
{
public:
	c_ui_screen(long screen_id, long a, long b, word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	/* 0x2300ea: a press of B or back leaves the screen (screen_widget_core.cpp) */
	virtual bool v10(s_widget_event *event);
	virtual bool v16();

	virtual void v17() {}
	virtual void v18(void *parameters) {}
	/* loads the bitmaps of the screen's definition */
	virtual void v19();
	/* the screen's window: its channel and index */
	virtual long v20();
	virtual long v21() { return b; }
	virtual void v22(void *window) {}
	virtual void v23(void *window) {}
	/* remembers the focused widget and the list's focused datum */
	virtual void v24(s_screen_focus *focus);
	/* focuses the list's datum or the widget the focus names */
	virtual void v25(s_screen_focus *focus);
	virtual screen_load_proc get_load_proc() { return 0; }
	virtual bool v27();

	/* screen_widget_core.cpp */
	s_screen_pane *get_current_pane();
	s_screen_pane *get_first_pane();
	short get_first_pane_value();
	bool set_screen_id(long id);
	long get_definition_value(long block, long index);

	/* builds the screen from its definition (screen_widget_builder.cpp) */
	void build(s_screen_layout *layout);

	/* places the newly loaded screen in its window (window_manager.cpp) */
	void screen_queue_in_window(s_screen_parameters *parameters);

	/* the delegate's method: shows the pane at this offset from the first
	   (screen_widget_core.cpp) */
	void select_pane(short *pane_offset);

	long screen_id;
	/* the window channel (v20) and index (v21) the screen opens in */
	long a;
	long b;
	long next_widget_id;
	c_long_label_widget title;
	c_long_label_widget subtitle;
	/* the pane shown (NONE for none) */
	short current_pane_index;
	/* set once the bitmaps load (v19); the screen id is fixed from then */
	bool is_loaded;
	/* the first pane select_pane counts from */
	char first_pane_index;
	/* the definition's flag 5: ignores the windows over it (v27) */
	bool ignores_overlying_windows;
	byte unknown5f5[3];
	c_screen_delegate delegate;
};

/* the screen with a list (vtable 0x4588c0, constructed by 0x230451) */
class c_screen_with_menu : public c_ui_screen
{
public:
	c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list);

	/* builds the screen around its list */
	virtual void v18(void *parameters);
	/* pure in retail's table too */
	virtual screen_load_proc get_load_proc() = 0;

	void *list;
};

class c_ui_item_list;

/* what a screen's panes are built from (function_22f8df): the widget that
   holds the panes when there are several, and each pane's buttons or list */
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


/* the window manager disposes of a screen (not decompiled yet) */
void window_manager_remove_screen(c_ui_screen *screen);

/* ui_widget_base.h's c_widget is a list of this family (vtable 0x4594a0)
   with its slots rotated by 8; its v9, v10, v11, v12, v14, v18, v21 and v1 are
   the slots 1, 2, 3, 4, 6, 10, 13 and 17 defined here (ui_list_navigation.cpp).
   See the note there on why the two views are still separate. */
class c_ui_item_list : public c_ui_widget
{
public:
	c_ui_item_list(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	/* the list's slots 1 to 4, 6, 10 and 13 (ui_list_navigation.cpp) */
	virtual void v1();
	virtual void v2();
	virtual void v3();
	/* draws the list's two sprites, dimmed when their counters are 0 (the argument is a screen rectangle's address) */
	virtual void v4(long screen_rect_address);
	virtual long v6();
	virtual bool v10(s_widget_event *event);
	virtual void v13();
	/* gives the list's items the list's user flags and adds them as children (ui_list_navigation.cpp) */
	virtual void v17();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void v20(c_ui_widget *, long) = 0;
	/* whether the item is the focused one (list_widget_navigation.cpp) */
	virtual bool v21(c_ui_widget *item);

	/* list_widget_navigation.cpp */
	s_list_definition *particle_system_lookup_source_block();
	long get_skin_index();
	void *get_item_animation(long index);
	c_ui_widget *find_item(long datum);
	c_ui_widget *get_focused_item();
	long get_focused_datum();
	void assign_items(long datum);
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

/* the widget base of the list items (vtable 0x45c4d0) */
class c_container_widget : public c_ui_widget
{
public:
	c_container_widget(long type, word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
};

/* a bitmap of a pane (0x38 bytes): flag 2 sizes the widget from the
   definition rather than from the bitmap */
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

/* a bitmap widget (type 8, vtable 0x45ad60, 0x90 bytes; the helpers that
   view it as s_picture_widget_view are in settings_and_options_screens.cpp) */
class c_ui_image : public c_ui_widget
{
public:
	c_ui_image(s_bitmap_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void v3();
	virtual void v4(long frame);
	/* the definition's word at +6 (the other two widgets' v6 fold onto it) */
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

/* a model of a pane (0x4c bytes) */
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

/* a model widget (type 7, vtable 0x45ada8, 0x74 bytes) */
class c_ui_model_view : public c_ui_widget
{
public:
	c_ui_model_view(s_model_block *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void v1();
	virtual void v4(long frame);
	/* folded with c_ui_image's (settings_and_options_screens.cpp) */
	virtual long v6()
	{
		if (definition)
			return definition->intro_delay;
		return 0;
	}

	s_model_block *definition;
};

/* the third kind of widget of a pane (0x24 bytes) */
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

/* its widget (type 9, vtable 0x45adf0, 0x88 bytes) */
class c_emblem_widget : public c_ui_widget
{
public:
	c_emblem_widget(s_widget_block_24 *definition);
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void v3();
	virtual void v4(long frame);
	/* folded with c_ui_image's (settings_and_options_screens.cpp) */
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

/* a widget of a group of a pane's fourth kind (type 10, vtable 0x45ad18,
   0x78 bytes) */
class c_widget_group : public c_container_widget
{
public:
	c_widget_group(long index, s_widget_block_18 *definition);
	virtual void v1();

	void place(s_widget_point *origin);

	long index;
	s_widget_block_18 *definition;
};

/* a list's item widget (vtable 0x459f10, 0x80 bytes); every list keeps an
   array of them at +0x88 */
class c_ui_list_entry : public c_container_widget
{
public:
	c_ui_list_entry();

	/* lets the list fill the item, then shows its focus */
	virtual void v3();
	/* folded with c_ui_screen's v20 (screen_widget_core.cpp) */
	virtual long v6() { return animation_delay_time; }
	/* a press of A or start chooses the item */
	virtual bool v10(s_widget_event *event);
	/* starts the item's animations of the list's skin */
	virtual void v13();
	virtual void v14();
	virtual bool v16();
	/* whether the item shows a datum */
	virtual bool v17();

	long datum_index;
	long animation_delay_time;
	s_list_head focus_handlers;
	s_list_head activation_handlers;
};

/* an item's text, chosen by the item from a table (list_item_set_table_text) */
struct s_list_item_text
{
	short item;
	long string_handle;
};

bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table, long text_index, long count);

typedef void (c_ui_item_list::*list_item_method)(s_controller_reference **controller, long *item);

/* the item handler a list's constructor registers (vtable 0x45bdb0; retail
   folded every list's copy of its one slot into 0x2b27f9) */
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

/* a list's item widget (a list's children are its items) */
inline c_ui_list_entry *widget_item(c_ui_widget *widget)
{
	return (c_ui_list_entry *)widget;
}

/* "matchmaking list" (vtable 0x45a340; network_session_screens.cpp): sixteen items,
   sorted by slot 3. Declared here so that its item count, retail's 0x232d3f
   that the lists with sixteen items share, can be defined in
   user_interface_list_methods.cpp */
class c_matchmaking_list : public c_ui_item_list
{
public:
	c_matchmaking_list(word user_flags);

	virtual void v1();
	/* fills the list with the session's players */
	virtual void v3();
	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void v20(c_ui_widget *item, long unused);

	c_ui_list_entry items[16];
};

/* a list's datum: the item it shows */
struct s_list_item_datum
{
	short salt;
	short item;
};

/* adds a datum showing this item to a list's data */
__forceinline void list_item_add(c_ui_item_list *list, short item)
{
	((s_list_item_datum *)list->data->data)[record_pool_allocate(list->data) & 0xffff].item = item;
}

/* creates a data array in the user interface heap */
s_record_pool *user_interface_data_new(const char *name, long maximum_count, long size);

/* the lists with a 23rd slot (0x45b3e0, 0x45b510) and the 26-slot lists of
   the vtable at 0x459e88 (0x45af88): slot 22 returns the items and their
   count */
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

/* a widget definition item (0x74 bytes; read by 0x2afeae): its optional
   fields are present when their flag is set */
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
