/* A second view of the menu list class, c_widget, which many of the user interface's files use in place of
   c_ui_item_list (screen_widgets.h), and the small types and functions that lists, sprites and screens
   need. */

#ifndef UI_WIDGET_BASE_H
#define UI_WIDGET_BASE_H

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"

/* Game results identify each player with three words of 32 bits each. */
struct s_id_triplet
{
	dword a;
	dword b;
	dword c;
};

/* These slots match the first two virtual functions of c_ui_text_base in screen_widgets.h. */
struct s_text_interface
{
	virtual void v0() {}
	virtual void set_text(word *text) {}
};

/* Slot 15 returns the widget's text buffer. */
struct c_widget_text_provider
{
	virtual void v0() {}
	virtual void v1() {}
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual void v5() {}
	virtual void v6() {}
	virtual void v7() {}
	virtual void v8() {}
	virtual void v9() {}
	virtual void v10() {}
	virtual void v11() {}
	virtual void v12() {}
	virtual void v13() {}
	virtual void v14() {}
	virtual s_text_interface *widget_get_text_buffer() { return 0; }
};

/* c_ui_item_list::attach_items uses slots 18 and 19 to get the array of rows and its length. */
struct c_list_view
{
	virtual void s0() {}
	virtual void s1() {}
	virtual void s2() {}
	virtual void s3() {}
	virtual void s4() {}
	virtual void s5() {}
	virtual void s6() {}
	virtual void s7() {}
	virtual void s8() {}
	virtual void s9() {}
	virtual void s10() {}
	virtual void s11() {}
	virtual void s12() {}
	virtual void s13() {}
	virtual void s14() {}
	virtual void s15() {}
	virtual void s16() {}
	virtual void s17() {}
	virtual void *get_first() { return 0; }
	virtual long get_count() { return 0; }
};

/* This view places list slots 16 through 23 before the destructor and slots 1 through 15 after it.
   Qualified calls forward to the corresponding list or widget methods. */
class c_widget
{
public:
	/* Slot 16 checks whether the widget can be drawn (ui_widgets.cpp). */
	virtual bool can_render() { return ((c_ui_widget *)(void *)this)->c_ui_widget::can_render(); }
	/* Slot 17 attaches the items as children (ui_list_navigation.cpp). */
	virtual void attach_items() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::attach_items(); }
	/* Slots 18 and 19 correspond to get_item_data and get_item_count. Lists can share implementations
	   in user_interface_list_methods.cpp. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 0x10; }
	/* The lists in postgame_statistics.cpp use slots 20 to 22 to update rows, test focus and fill rows. */
	virtual void v4(s_widget_event *event, long unused) {}
	virtual bool v5(s_widget_event *event) { return false; }
	virtual void v6(c_widget *window, long row) {}
	virtual void v7(c_widget *child) {}
	virtual ~c_widget() {}
	/* Slots 1, 2 and 3 assign IDs, release records and update the list (ui_list_navigation.cpp). */
	virtual void initialize() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::initialize(); }
	virtual void dispose() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::dispose(); }
	virtual void update_tree() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::update_tree(); }
	virtual void v12(long a) {}
	virtual void v13(s_widget_event *event) {}
	virtual long v14() { return 0; }
	virtual void v15(c_widget *widget) {}
	virtual void v16() {}
	virtual void v17() {}
	/* Slot 10 passes input to the list (ui_list_navigation.cpp). */
	virtual bool handle_event(s_widget_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::handle_event((s_widget_event *)event); }
	virtual long v19() { return 0; }
	virtual long v20() { return 0; }
	virtual void v21() {}
	virtual void v22(s_widget_event *event, long index) {}
	virtual void v23() {}

	/* The functions from here to widget_get_bounds are functions of the base widget and the list under other
	   names, except for the two that are only declared here. */
	bool widget_has_valid_type() { return ((c_ui_widget *)(void *)this)->has_valid_type(); }
	void widget_set_focus(bool focus) { ((c_ui_widget *)(void *)this)->set_focus(focus); }
	bool widget_is_in_focus_chain() { return ((c_ui_widget *)(void *)this)->has_focus_in_subtree(); }
	c_widget *widget_get_screen() { return (c_widget *)((c_ui_widget *)(void *)this)->get_screen(); }
	/* A window in front can block list activation (ui_list_navigation.cpp). */
	bool widget_has_overlying_window();
	__forceinline c_widget *next_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->next_wrapped(); }
	__forceinline c_widget *previous_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->previous_wrapped(); }
	void widget_release_child_resources() { ((c_ui_widget *)(void *)this)->c_ui_widget::dispose(); }
	void widget_update_tree() { ((c_ui_widget *)(void *)this)->c_ui_widget::update_tree(); }
	void widget_assign_tree_ids() { ((c_ui_widget *)(void *)this)->c_ui_widget::initialize(); }
	void widget_set_animation(s_widget_event *event) { ((c_ui_widget *)(void *)this)->set_animation((s_ui_transition_state *)event); }
	bool widget_forward_event(s_widget_event *event) { return ((c_ui_widget *)(void *)this)->c_ui_widget::handle_event((s_widget_event *)event); }
	/* The event points to the item whose focus is being tested. */
	bool list_has_selected_item(s_widget_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::focus_is_on_item((c_ui_widget *)event); }
	/* The screen definition supplies the string list for this lookup. */
	void screen_get_string(long id, word *buffer);
	c_widget_text_provider *widget_find_child(long type, long index, long flag) { return (c_widget_text_provider *)((c_ui_widget *)(void *)this)->find_child(type, (short)index, flag != 0); }
	void widget_get_bounds(short *bounds) { ((c_ui_widget *)(void *)this)->get_bounds((s_widget_bounds *)bounds); }

	byte unknown04[4];
	word user_flags;
	byte unknown0a[6];
	c_widget *parent;
	c_widget *child;
	c_widget *next;
	c_widget *previous;
	byte unknown20[0x30];
	dword m50;
	byte unknown54[0x19];
	byte m6d;
	byte is_visible;
	byte unknown6f;
	s_record_pool *data;
	word up_arrow_flash_ticks;
	word down_arrow_flash_ticks;
	long animation_delay_time;
	byte unknown7c[3];
	byte owns_record_pool;
	byte unknown80[4];
	byte sub84[4];
	byte items[0x818];
	byte m8a0;
	byte unknown8a1[3];
	long m8a4;
	long m8a8;
};

void list_notify_focus(void *item, c_widget *widget);
bool list_has_items_above(c_widget *widget);
bool list_has_items_below(c_widget *widget);
inline c_widget *list_find_selected_row(c_widget *widget) { return (c_widget *)((c_ui_item_list *)(void *)widget)->get_focused_item(); }

/* Sprite drawing uses the image dimensions in pixels. */
struct s_sprite_element
{
	byte unknown00[4];
	short width;
	short height;
};

/* The first two images (0x74 bytes each) are the up and down arrows, in that order. */
struct s_sprite
{
	s_sprite_element main;
	byte unknown08[0x74 - sizeof(s_sprite_element)];
	s_sprite_element second;
};

/* The bitmap tag points to the array of images. */
struct s_sprite_tag
{
	byte unknown00[0x48];
	s_sprite *sprite;
};

/* an item animation of a list's skin (16 bytes); target is the address of the keyframes */
struct s_list_item_animation
{
	long unknown00;
	long playback_time;
	short frame_count;
	short unknown0a;
	long target;
};

/* A list's skin: the bitmap tag of its scroll arrows, the place of each arrow from the left and bottom of the
   list's bounds, and the animations of its items (ui_definition_get_skin). */
struct s_sprite_placement
{
	byte unknown00[8];
	long tag_index;
	short main_x;
	short main_y;
	short second_x;
	short second_y;
	byte unknown14[4];
	/* an array of s_list_item_animation: 0 for the row with the focus, 1 for one that loses it and 2 for the others */
	byte *item_animations;
};

struct s_float_rect
{
	real x0;
	real x1;
	real y0;
	real y1;
};

struct short_rectangle2d;
void ui_get_split_screen_offset(short_rectangle2d const *bounds, short *x, short *y);
inline long list_get_skin_index(c_widget *widget) { return ((c_ui_item_list *)(void *)widget)->get_skin_index(); }
s_sprite_placement *ui_definition_get_skin(short index);
inline real widget_get_depth(c_widget *widget) { return ((c_ui_widget *)(void *)widget)->get_depth(); }
struct short_rectangle2d;
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *bounds);
void ui_draw_sprite(s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long a, long b);

/* The buffer holds one localized UI string, including its terminator. */
inline void s_ui_string_buffer::load(long string_handle) { ui_definition_get_string(string_handle, text); }

#endif
