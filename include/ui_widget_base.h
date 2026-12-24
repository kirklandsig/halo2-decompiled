/* A second view of the menu list class, c_widget, which many of the user interface's files use in place of
   c_ui_item_list (screen_widgets.h), and the small types and functions that lists, sprites and screens
   need. */

#ifndef UI_WIDGET_BASE_H
#define UI_WIDGET_BASE_H

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"

/* a player's identifier in the game results */
struct s_id_triplet
{
	dword a;
	dword b;
	dword c;
};

/* what a screen is loaded with: s_screen_parameters (screen_widgets.h) as screen_parameters_initialize takes
   it */
struct s_message
{
	byte unknown00[0xc];
	dword field_c;
	byte unknown10[0xc];
	void (__stdcall *callback)(s_message *message);
};

void screen_parameters_initialize(s_message *message, word type, dword *id, short user_flags, long channel, long window_slot, long load_proc);

/* An input event, as s_widget_event (screen_widgets.h). Some functions take a list item in its place; index
   is then the item's datum. */
struct s_event
{
	long type;
	long controller_index;
	long param;
	byte unknown0c[0x64];
	long index;

};

/* a widget's text, as far as its first two virtual functions (c_ui_text_base, screen_widgets.h) */
struct s_text_interface
{
	virtual void v0() {}
	virtual void set_text(word *text) {}
};

/* a widget seen only as the owner of a text: virtual function 15 returns the text */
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

/* a list seen only as the owner of its items: virtual functions 18 and 19, as c_ui_item_list::v17 calls
   them */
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

/* The list widget c_ui_item_list with its virtual functions in another order: vN here is virtual function N +
   16 of the list for N up to 7, and N - 8 above that. The numbers in the comments below are the list's own. A
   function that the list or the base widget defines is only passed on to it here. The two classes are kept
   apart because function 22 (v6 here) has another meaning in some lists, and several functions take other
   types. */
class c_widget
{
public:
	/* function 16, whether the widget is to be drawn (ui_widgets.cpp) */
	virtual bool v0() { return ((c_ui_widget *)(void *)this)->c_ui_widget::v16(); }
	/* function 17, which makes the items the list's children (ui_list_navigation.cpp) */
	virtual void v1() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v17(); }
	/* functions 18 and 19, the list's items and their number (get_item_data and get_item_count); each list
	   has its own (user_interface_list_methods.cpp) */
	virtual void *v2() { return items; }
	virtual long v3() { return 0x10; }
	/* functions 20 to 22; the lists of postgame_statistics.cpp use them to fill in a row */
	virtual void v4(s_event *event, long unused) {}
	virtual bool v5(s_event *event) { return false; }
	virtual void v6(c_widget *window, long row) {}
	virtual void v7(c_widget *child) {}
	virtual ~c_widget() {}
	/* functions 1, 2 and 3: assign IDs, release the records, update (ui_list_navigation.cpp) */
	virtual void v9() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v1(); }
	virtual void v10() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v2(); }
	virtual void v11() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v3(); }
	virtual void v12(long a) {}
	virtual void v13(s_event *event) {}
	virtual long v14() { return 0; }
	virtual void v15(c_widget *widget) {}
	virtual void v16() {}
	virtual void v17() {}
	/* function 10, which handles an input event (ui_list_navigation.cpp) */
	virtual bool v18(s_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::v10((s_widget_event *)event); }
	virtual long v19() { return 0; }
	virtual long v20() { return 0; }
	virtual void v21() {}
	virtual void v22(s_event *event, long index) {}
	virtual void v23() {}

	/* The functions from here to widget_get_bounds are functions of the base widget and the list under other
	   names, except for the two that are only declared here. */
	bool widget_has_valid_type() { return ((c_ui_widget *)(void *)this)->has_valid_type(); }
	void widget_set_focus(bool focus) { ((c_ui_widget *)(void *)this)->function_22ecb4_2(focus); }
	bool widget_is_in_focus_chain() { return ((c_ui_widget *)(void *)this)->is_in_window(); }
	c_widget *widget_get_screen() { return (c_widget *)((c_ui_widget *)(void *)this)->get_screen(); }
	/* whether a window in front of the one with this widget is in use (ui_list_navigation.cpp) */
	bool widget_has_overlying_window();
	__forceinline c_widget *next_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->next_wrapped(); }
	__forceinline c_widget *previous_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->previous_wrapped(); }
	void widget_release_child_resources() { ((c_ui_widget *)(void *)this)->c_ui_widget::v2(); }
	void widget_update_tree() { ((c_ui_widget *)(void *)this)->c_ui_widget::v3(); }
	void widget_assign_tree_ids() { ((c_ui_widget *)(void *)this)->c_ui_widget::v1(); }
	void widget_set_animation(s_event *event) { ((c_ui_widget *)(void *)this)->set_animation((s_ui_transition_state *)event); }
	bool widget_forward_event(s_event *event) { return ((c_ui_widget *)(void *)this)->c_ui_widget::v10((s_widget_event *)event); }
	/* whether an item is the list's focused one; the event stands for the item */
	bool list_has_selected_item(s_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::v21((c_ui_widget *)event); }
	/* a screen's own function: copies a string of its definition's string list */
	void screen_get_string(long id, word *buffer);
	c_widget_text_provider *widget_find_child(long type, long index, long flag) { return (c_widget_text_provider *)((c_ui_widget *)(void *)this)->find_child(type, (short)index, flag != 0); }
	void widget_get_bounds(short *bounds) { ((c_ui_widget *)(void *)this)->get_bounds((s_widget_bounds *)bounds); }

	byte unknown04[4];
	word m8;
	byte unknown0a[6];
	c_widget *parent;
	c_widget *child;
	c_widget *next;
	c_widget *prev;
	byte unknown20[0x30];
	dword m50;
	byte unknown54[0x19];
	byte m6d;
	byte m6e;
	byte unknown6f;
	s_record_pool *m70;
	word m74;
	word m76;
	long m78;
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

/* the buffer must hold 256 characters */
word *unicode_string_format(word *buffer, const word *format, ...);
void list_assign_initial_records(c_widget *widget);
void list_notify_focus(void *item, c_widget *widget);
bool list_has_items_above(c_widget *widget);
bool list_has_items_below(c_widget *widget);
inline c_widget *list_find_selected_row(c_widget *widget) { return (c_widget *)((c_ui_item_list *)(void *)widget)->get_focused_item(); }
void delegate_broadcast_widget_activation(void *list, s_event **event, long *key);
/* a negative direction moves up, any other one down */
void list_move_selection(c_widget *widget, char direction);

/* the part of an image of a bitmap tag that drawing a sprite reads */
struct s_sprite_element
{
	byte unknown00[4];
	short width;
	short height;
};

/* the first two images of a bitmap tag (0x74 bytes each): a list's arrows for more records above and below */
struct s_sprite
{
	s_sprite_element main;
	byte unknown08[0x74 - sizeof(s_sprite_element)];
	s_sprite_element second;
};

/* a bitmap tag, as far as its images */
struct s_sprite_tag
{
	byte unknown00[0x48];
	s_sprite *sprite;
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
	/* 16 bytes each (s_list_item_animation, ui_widgets.cpp): 0 for the focused item, 1 for an item that loses
	   the focus, 2 for the other items */
	byte *item_animations;
};

struct s_float_rect
{
	real x0;
	real x1;
	real y0;
	real y1;
};

/* a widget's bounds: top, left, bottom and right */
struct s_bounds
{
	short a;
	short b;
	short c;
	short d;
};

struct s_name_request;
void player_slot_get_online_user(long player, dword *out);
bool online_is_logged_on();
bool session_lobby_is_campaign();
bool session_lobby_is_offline();
bool player_slot_is_guest(long player);
void unicode_string_to_ascii(const word *source, char *destination, long maximum_count);
void __stdcall window_manager_set_target_player(s_name_request *request, long flag);
struct short_rectangle2d;
void ui_get_split_screen_offset(short_rectangle2d const *bounds, short *x, short *y);
bool widget_is_transitioning(c_widget *widget);
inline long list_get_skin_index(c_widget *widget) { return ((c_ui_item_list *)(void *)widget)->get_skin_index(); }
s_sprite_placement *ui_definition_get_skin(short index);
inline real widget_get_depth(c_widget *widget) { return ((c_ui_widget *)(void *)widget)->get_depth(); }
struct short_rectangle2d;
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *bounds);
void ui_draw_sprite(s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long a, long b);

/* copies a string of the user interface globals' string list (ui_drawing_and_resources.cpp) */
void ui_definition_get_string(long string_handle, word *buffer);

/* a buffer that strings of the user interface globals' string list load into */
struct s_global_string_buffer
{
	word text[256];
	void load(long string_handle) { ui_definition_get_string(string_handle, text); }
};

#endif
