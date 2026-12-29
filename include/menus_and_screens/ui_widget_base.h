/* Declares what the menu code shares for lists and drawing: c_widget, the records of a list's skin, and the
   functions that find rows, project rectangles into a window and draw sprites (images in a rectangle).
   A skin is the tag that supplies the scroll arrows, the row animations and the contents of each row.
   c_widget describes the menu widgets and lists of screen_widgets.h (c_ui_widget and c_ui_item_list) a second
   time, with the virtual functions of a postgame list in another order. Code casts a widget or list to c_widget to
   call its methods. Read the two classes in screen_widgets.h first, then start here at c_widget.
   Lists link rows to records. A move on a populated row can notify handlers even when focus stays put. */

#ifndef UI_WIDGET_BASE_H
#define UI_WIDGET_BASE_H

#include "base_definitions.h"
#include "data_array.h"
#include "bitmap_sequences.h"
#include "screen_widgets.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"

/* A player's online identity, with the fields of an XUID as three 32-bit values.
   The postgame list copies this identifier from the results into the player selection. */
struct s_id_triplet
{
	dword xuid_low;
	dword xuid_high;
	dword xuid_flags; /* includes the guest number */
};

/* Views a c_ui_item_list followed by the postgame row widgets. Some functions also
   accept other widgets or screens through this view.
   List slots 16 through 23 precede the destructor and slots 1 through 15 follow it.
   The objects keep their table in the order of c_ui_item_list, so an ordinary virtual call through this class
   would reach another function. Call virtual methods only by qualified name (list->c_widget::initialize()).
   Six forward to widget or list methods, two describe the rows and the rest are unused. */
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
	/* These unused methods stand in for postgame slots 20 through 23. The list fills rows on the
	   current tab from their records, tests focus, writes statistics and handles activation.
	   With selection enabled, the focus test matches the row containing the focus, or NULL if no row has focus. */
	virtual void bind_item_row(c_ui_widget *item, long unused) {}
	virtual bool focus_is_on_item(c_ui_widget *item) { return false; }
	virtual void fill_row(c_widget *item, long row) {}
	virtual void handle_item(s_widget_event_header **controller, long *record_index) {}
	virtual ~c_widget() {}
	/* Call the list methods that assign IDs and fill rows, release owned records and update the list.
	   These are list slots 1 through 3 in ui_list_navigation.cpp. */
	virtual void initialize() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::initialize(); }
	virtual void dispose() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::dispose(); }
	virtual void update_tree() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::update_tree(); }
	virtual void render(long screen_rect_address) {}
	virtual void set_subtree_animation(s_ui_transition_state *transition) {}
	virtual long get_intro_delay() { return 0; }
	virtual void focus_first_child(c_widget *widget) {}
	virtual void focus_next_sibling() {}
	virtual void focus_previous_sibling() {}
	/* Passes input to the list and returns true if the list or a parent handles it.
	   This is slot 10 in ui_list_navigation.cpp. */
	virtual bool on_event(s_widget_event *event)
	{
		return ((c_ui_item_list *)(void *)this)->c_ui_item_list::on_event(event);
	}
	virtual long get_screen_channel() { return 0; }
	virtual long get_screen_window_slot() { return 0; }
	virtual void on_focus() {}
	virtual void on_focus_lost() {}
	virtual c_ui_text_base *widget_get_text() { return 0; }

	/* Returns the topmost parent as a screen without checking its type.
	   With no parent, it returns the widget itself if it is a screen and NULL otherwise. */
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

	/* Do only what every widget does, without the additions of a list: widget_update_tree advances the animations of
	   the widget and everything in it, and widget_assign_tree_ids gives them all new IDs. */
	void widget_update_tree() { ((c_ui_widget *)(void *)this)->c_ui_widget::update_tree(); }
	void widget_assign_tree_ids() { ((c_ui_widget *)(void *)this)->c_ui_widget::initialize(); }

	/* Copies a string of the screen's string list into a 256-word buffer. The function takes this for a
	   c_ui_screen, so it works only on the screen itself. NONE or missing text gives an empty string. */
	void screen_get_string(long string_handle, word *buffer);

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
	/* Updates left for each arrow. With a focused row, list_move_selection sets one counter to five and the
	   other to zero. Without one, both stay unchanged. c_ui_item_list declares the same counters as shorts. */
	word up_arrow_flash_ticks; /* arrows stay opaque while their counters run */
	word down_arrow_flash_ticks;
	long animation_delay_time; /* milliseconds before the opening animation starts */
	byte can_wrap_focus; /* focus can jump between the first and last rows */
	byte wraps; /* records can cycle through the rows while focus stays put */
	byte notify_screen; /* assign_items selects the focused record's pane when available */
	byte owns_record_pool; /* dispose frees the records only for an owned pool */
	byte focus_handlers[sizeof(s_list_head)];
	byte item_handlers[sizeof(s_list_head)];

	/* Postgame lists keep the row widgets and their handler here. */
	byte items[k_default_list_row_count * sizeof(c_ui_list_entry)];
	byte handler[k_list_item_handler_bytes]; /* c_list_item_handler */
	byte selection_disabled;
	byte padding_after_selection_disabled[3];
	long count; /* player or team results, including any without allocated records */
	long row_kind; /* _postgame_row_player or _postgame_row_team (postgame_statistics.cpp) */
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

/* The list skin supplies an animation for each focus state. */
struct s_list_item_animation
{
	long unknown00;
	long playback_time; /* milliseconds for the whole cycle */
	short keyframe_count;
	short padding_after_keyframe_count;
	long keyframes; /* address of the keyframe array */
};

/* The start of a list's skin: its scroll arrows and row animations. The rest is in s_widget_group_definition
   (screen_widgets.h). The arrow positions are in pixels, to the right of the list's left edge and up from its
   bottom, and give the top left of each arrow. */
struct s_list_skin
{
	byte unknown00[8];
	long tag_index; /* The bitmap tag of the arrows, or NONE. The first image points up, the second down. */
	short up_arrow_x;
	short up_arrow_y;
	short down_arrow_x;
	short down_arrow_y;
	byte unknown14[4];
	/* Array of s_list_item_animation indexed by e_list_row_animation. */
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
void ui_get_split_screen_offset(short_rectangle2d const *window_bounds, short *x, short *y);

/* Return the list's skin index. A list without a definition uses skin zero. */
inline long list_get_skin_index(c_widget *widget) { return ((c_ui_item_list *)(void *)widget)->get_skin_index(); }

/* Return the list skin at the given index. Return NULL for a missing skin or an index
   outside the skin list. */
s_list_skin *ui_definition_get_skin(short index);

/* Return the widget's depth, which is its animation offset along z. */
inline real widget_get_depth(c_widget *widget) { return ((c_ui_widget *)(void *)widget)->get_depth(); }

/* Projects a rectangle that lies at one depth into the window, in place, and returns rect. The result is in
   pixels from the window's top left. */
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *window_bounds);

/* Draws a tinted sprite in the destination rectangle with the given blend mode if a texture is available.
   Supply a full s_bitmap_element for the texture flags. Sampling starts at the image's top left and uses
   the source rectangle's size in pixels. A nonzero low byte of clamp caps the right and bottom coordinates at
   the image edges. */
void ui_draw_sprite(
	s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long clamp, long mode);

/* Load a localized string from the UI definition into the buffer.
   The buffer holds one string including its terminator. */
inline void s_ui_string_buffer::load(long string_handle) { ui_definition_get_string(string_handle, text); }

#endif
