/* Defines an alternate view of menu widgets and the helpers that draw them in a window.
   Start with c_widget and its description of how it shares fields and methods with c_ui_widget
   and c_ui_item_list. Lists link rows to records and notify handlers when focus changes.
   The skin supplies scroll arrows and animations for each row. */

#ifndef UI_WIDGET_BASE_H
#define UI_WIDGET_BASE_H

#include "base_definitions.h"
#include "data_array.h"
#include "bitmap_sequences.h"
#include "screen_widgets.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"

/* The postgame list copies this identifier from the results into the player selection. */
struct s_id_triplet
{
	dword xuid_low;
	dword xuid_high;
	dword xuid_flags; /* includes the guest number */
};

/* These slots match the first two virtual functions of c_ui_text_base in screen_widgets.h. v0 is its destructor. */
struct s_text_interface
{
	virtual void v0() {}
	virtual void set_text(word *text) {}
};

/* Slot 15 returns the widget's text object, or NULL if it has none.
   Call set_text on that object to change its character buffer.
   The numbered methods only fill the slots before it. */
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

/* c_ui_item_list::attach_items uses slots 18 and 19 to get the array of rows and its length.
   The numbered methods only fill the slots before them. */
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

/* A second view of a menu list, a c_ui_item_list with the row widgets of the postgame lists behind it. Code
   casts a list's pointer to it, and some functions here take any widget or a screen that way.
   The methods have the names that c_ui_widget, c_ui_item_list and c_postgame_statistics_list give them, but this
   view places list slots 16 through 23 before the destructor and slots 1 through 15 after it. So they can only be
   called by their qualified names (list->c_widget::initialize()). Most of those with a body forward to the method
   of the list or widget, and nothing calls the empty ones. */
class c_widget
{
public:
	enum
	{
		k_default_list_row_count = 16,
		k_list_item_handler_bytes = 0x18
	};

	/* Return true if the widget is visible and drawable and its animation delay has elapsed. */
	virtual bool can_render() { return ((c_ui_widget *)(void *)this)->c_ui_widget::can_render(); }
	/* Attaches the rows as children and gives them the list's controller mask.
	   This calls the implementation of list slot 17 in ui_list_navigation.cpp. */
	virtual void attach_items() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::attach_items(); }
	/* Return the row array and the number of row widgets, respectively.
	   These correspond to list slots 18 and 19. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return k_default_list_row_count; }
	/* Stand in for slots 20 through 23 of c_postgame_statistics_list. The bodies here are unused.
	   The postgame methods fill a row from its current record, test its focus, write its statistics
	   into the row's text fields and handle activation. The focus test returns true when selection
	   is enabled and the row or one of its descendants has focus. */
	virtual void bind_item_row(s_widget_event *item, long unused) {}
	virtual bool focus_is_on_item(s_widget_event *item) { return false; }
	virtual void fill_row(c_widget *item, long row) {}
	virtual void handle_item(s_controller_reference **controller, long *record_index) {}
	virtual ~c_widget() {}
	/* Call the list methods that assign IDs and fill rows, release owned records and update the list.
	   These are list slots 1 through 3 in ui_list_navigation.cpp. */
	virtual void initialize() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::initialize(); }
	virtual void dispose() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::dispose(); }
	virtual void update_tree() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::update_tree(); }
	virtual void render(long screen_rect_address) {}
	virtual void set_subtree_animation(s_widget_event *animation) {}
	virtual long get_intro_delay() { return 0; }
	virtual void focus_first_child(c_widget *widget) {}
	virtual void focus_next_sibling() {}
	virtual void focus_previous_sibling() {}
	/* Passes input to the list and returns true if the list or a parent handles it.
	   This is slot 10 in ui_list_navigation.cpp. */
	virtual bool handle_event(s_widget_event *event)
	{
		return ((c_ui_item_list *)(void *)this)->c_ui_item_list::handle_event(event);
	}
	virtual long get_screen_channel() { return 0; }
	virtual long get_screen_window_slot() { return 0; }
	virtual void on_focus() {}
	virtual void on_focus_lost() {}
	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }

	/* widget_type_can_take_focus returns true if the widget's type allows focus.
	   These methods use the widget tree shared with c_ui_widget and c_ui_item_list.
	   widget_set_focus(true) requests focus for this widget. With false, it requests focus for
	   the parent or clears focus if there is no parent, but only if this subtree has focus.
	   widget_is_in_focus_chain returns true if this widget or one of its descendants has the window's focus.
	   widget_get_screen treats the topmost parent as a screen without checking its type.
	   With no parent, it returns the widget itself if it is a screen and NULL otherwise. */
	bool widget_type_can_take_focus() { return ((c_ui_widget *)(void *)this)->type_can_take_focus(); }
	void widget_set_focus(bool focus) { ((c_ui_widget *)(void *)this)->set_focus(focus); }
	bool widget_is_in_focus_chain() { return ((c_ui_widget *)(void *)this)->has_focus_in_subtree(); }
	c_widget *widget_get_screen() { return (c_widget *)((c_ui_widget *)(void *)this)->get_screen(); }

	/* Return true if a current or pending screen in front of this widget blocks activation.
	   The widget must belong to a screen. */
	bool widget_has_overlying_window();

	/* Return the next or previous sibling. At either end, continue from the other end. */
	__forceinline c_widget *next_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->next_wrapped(); }
	__forceinline c_widget *previous_wrapped()
	{
		return (c_widget *)((c_ui_widget *)(void *)this)->previous_wrapped();
	}
	void widget_release_child_resources() { ((c_ui_widget *)(void *)this)->c_ui_widget::dispose(); }
	void widget_update_tree() { ((c_ui_widget *)(void *)this)->c_ui_widget::update_tree(); }
	void widget_assign_tree_ids() { ((c_ui_widget *)(void *)this)->c_ui_widget::initialize(); }
	/* Sets the widget's animation. The event pointer carries the transition state. */
	void widget_set_animation(s_widget_event *animation)
	{
		((c_ui_widget *)(void *)this)->set_animation((s_ui_transition_state *)animation);
	}
	/* Passes input to the parent and returns true if the parent handles it.
	   Returns false without a parent. */
	bool widget_forward_event(s_widget_event *event)
	{
		return ((c_ui_widget *)(void *)this)->c_ui_widget::handle_event(event);
	}

	/* Return true if the given row matches the list's focused row.
	   A row counts as focused when it or one of its descendants has focus.
	   A null row matches when no row has focus. The event pointer carries the row widget. */
	bool list_has_selected_item(s_widget_event *row)
	{
		return ((c_ui_item_list *)(void *)this)->c_ui_item_list::focus_is_on_item((c_ui_widget *)row);
	}

	/* Copies a string of the screen's string list into a 256-word buffer. The function takes this for a
	   c_ui_screen, so it works only on the screen itself. NONE or missing text gives an empty string. */
	void screen_get_string(long string_handle, word *buffer);

	/* Return the child at the given index among children of this type, or NULL if absent.
	   Indices start at zero. If the direct children have no match, a recursive search
	   retries the same index below each child. */
	c_widget_text_provider *widget_find_child(long type, long index, long recursive)
	{
		return (c_widget_text_provider *)((c_ui_widget *)(void *)this)->find_child(
			type, (short)index, recursive != 0);
	}

	/* Write top, left, bottom and right after applying the animation offset. */
	void widget_get_bounds(short *bounds) { ((c_ui_widget *)(void *)this)->get_bounds((s_widget_bounds *)bounds); }

	/* The common widget fields have the same offsets as in c_ui_widget. */
	long type;
	word user_flags; /* controllers that can use this widget */
	short definition_index;
	long unique_id;
	c_widget *parent;
	c_widget *child;
	c_widget *next;
	c_widget *previous;
	s_widget_bounds bounds;
	color3f color;
	s_ui_transition_state animation;
	short animation_index;
	short layer;
	bool is_heap_allocated;
	byte is_drawable;
	byte is_visible;
	byte unknown6f;

	s_record_pool *data; /* records shown in the rows */
	/* Navigation writes zero or five as words. c_ui_item_list reads the same counters as shorts. */
	word up_arrow_flash_ticks; /* arrows stay opaque while their counters run */
	word down_arrow_flash_ticks;
	long animation_delay_time; /* milliseconds before the opening animation starts */
	byte can_wrap_focus; /* focus can jump between the first and last rows */
	byte wraps; /* records can cycle through the rows while focus stays put */
	byte notify_screen; /* assigning records also selects the pane for the focused record */
	byte owns_record_pool; /* dispose frees the records only for an owned pool */
	byte focus_handlers[sizeof(s_list_head)];
	byte item_handlers[sizeof(s_list_head)];

	/* Postgame lists keep the row widgets and their handler here. */
	byte items[k_default_list_row_count * sizeof(c_ui_list_entry)];
	byte handler[k_list_item_handler_bytes]; /* c_list_item_handler */
	byte selection_disabled;
	byte unknown8a1[3];
	long count; /* rows in use among the 16 row widgets that get_item_count reports */
	long row_kind; /* player or team statistics */
};

CHECK_OFFSET(c_widget, animation, 0x34);
CHECK_OFFSET(c_widget, data, 0x70);
CHECK_OFFSET(c_widget, items, 0x88);
CHECK_OFFSET(c_widget, selection_disabled, 0x8a0);
CHECK_SIZE(c_widget, 0x8ac);

/* A screen string for a button, label or list row. */
struct s_string_buffer
{
	word text[k_ui_text_capacity];
	void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
};

/* The list reads this prefix of s_bitmap_element to size its arrows in pixels.
   Drawing requires the full bitmap element, including the flags beyond this prefix. */
struct s_sprite_element
{
	byte signature[sizeof(dword)]; /* _tag_code_bitmap */
	short width;
	short height;
};

/* The list reads the up arrow from the first bitmap and the down arrow from the second.
   Text entry uses this layout to draw a selection with the second bitmap. */
struct s_sprite
{
	s_sprite_element main;
	byte remaining_bitmap_fields[sizeof(s_bitmap_element) - sizeof(s_sprite_element)];
	s_sprite_element second;
};

/* The bitmap tag points to the array of images. */
struct s_sprite_tag
{
	byte fields_before_bitmaps[offsetof(s_bitmap_tag, bitmaps)];
	s_sprite *sprite;
};

/* The list skin supplies an animation for each focus state. */
struct s_list_item_animation
{
	long unknown00;
	long playback_time; /* milliseconds for the whole cycle */
	short keyframe_count;
	short unknown0a;
	long keyframes; /* address of the keyframe array */
};

/* The skin places each arrow in pixels from the left and bottom of the list and supplies the row animations. */
struct s_sprite_placement
{
	byte unknown00[8];
	long tag_index;
	short main_x;
	short main_y;
	short second_x;
	short second_y;
	byte unknown14[4];
	/* Array of s_list_item_animation indexed by e_list_item_animation. */
	byte *item_animations;
};

/* Opposite corners of a sprite or widget before or after projection.
   The HUD passes box2f texture bounds in the same order. */
struct s_float_rect
{
	real x0;
	real x1;
	real y0;
	real y1;
};

/* Give focus handlers a pointer to a temporary copy of the row's record index.
   A missing row or a record index of NONE sends nothing. */
void list_notify_focus(void *item, c_widget *widget);

/* Return true if the first row has a record with another before it, or the last row has
   a record with another after it, respectively. These tests control the scroll arrows. */
bool list_has_items_above(c_widget *widget);
bool list_has_items_below(c_widget *widget);

/* Return the first row with focus in its subtree, or NULL. */
inline c_widget *list_find_selected_row(c_widget *widget)
{
	return (c_widget *)((c_ui_item_list *)(void *)widget)->get_focused_item();
}

/* Gives how far the widgets of a split screen window move toward the center of the screen, in pixels. Top and
   bottom halves move 16 vertically. Quarter screens also move 20 horizontally, and so do side-by-side halves, which
   get the offsets of the top quarters. Positive y points up. Full-screen windows get zero on both axes. */
void ui_get_split_screen_offset(short_rectangle2d const *bounds, short *x, short *y);

/* Return the list's skin index. A list without a definition uses skin zero. */
inline long list_get_skin_index(c_widget *widget) { return ((c_ui_item_list *)(void *)widget)->get_skin_index(); }

/* Return the list skin at the given index. Return NULL for a missing skin or an index
   outside the skin list. */
s_sprite_placement *ui_definition_get_skin(short index);

/* Return the widget's depth, which is its animation offset along z. */
inline real widget_get_depth(c_widget *widget) { return ((c_ui_widget *)(void *)widget)->get_depth(); }

/* Project both corners at the same depth in place and return rect. */
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *bounds);

/* Draws a sprite in the rectangle to with the given tint and blend mode if the cache supplies a texture.
   The caller must supply a full s_bitmap_element because the texture flags follow the s_sprite_element prefix.
   Sampling starts at the image's top left and covers the width and height of from in pixels.
   A nonzero low byte of clamp limits sampling to the image edges. */
void ui_draw_sprite(
	s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long clamp, long mode);

/* Load a localized string from the UI definition into the buffer.
   The buffer holds one string including its terminator. */
inline void s_ui_string_buffer::load(long string_handle) { ui_definition_get_string(string_handle, text); }

#endif
