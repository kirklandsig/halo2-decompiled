/* UI_WIDGET_BASE.H: the widget class whose 24-slot vtable is at 0x4594e0
   (slots 22 and 23 are library/other code), and the types its methods use */

#ifndef UI_WIDGET_BASE_H
#define UI_WIDGET_BASE_H

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"

struct s_id_triplet
{
	dword a;
	dword b;
	dword c;
};

struct s_message
{
	byte unknown00[0xc];
	dword field_c;
	byte unknown10[0xc];
	void (__stdcall *callback)(s_message *message);
};

void screen_parameters_initialize(s_message *message, word type, dword *id, short user_flags, long channel, long window_slot, long load_proc);

struct s_event
{
	long type;
	long controller_index;
	long param;
	byte unknown0c[0x64];
	long index;

};


struct s_text_interface
{
	virtual void v0() {}
	virtual void set_text(word *text) {}
};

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

/* slots 18 and 19 as 24bb60 calls them */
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

/* This is the list whose real 24-slot vtable is at 0x4594a0, viewed with its
   slots rotated by 8: vN here is real slot N+16 for N <= 7 and N-8 otherwise.
   screen_widgets.h's c_ui_item_list is the same list family numbered by the
   real slots; the eight matched members of this view (v9, v10, v11, v12, v14,
   v18, v21 and v1, real slots 1, 2, 3, 4, 6, 10, 13 and 17) are defined there,
   and are inline forwarders here for the callers that name them (its lists
   call v9, v10 and v11 here as their base methods). They are not merged yet:
   real slot 22 here (v6, 0x234a97) clashes with the get_items slot of the 23-
   and 26-slot lists, several slots differ in signature, and the members and
   virtual calls here would need retyping. */
class c_widget
{
public:
	/* the base class's slot 16 (ui_widgets.cpp) */
	virtual bool v0() { return ((c_ui_widget *)(void *)this)->c_ui_widget::v16(); }
	/* the list's slot 17 (c_ui_item_list::v17; ui_list_navigation.cpp) */
	virtual void v1() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v17(); }
	/* the list's slots 18 and 19 (get_item_data and get_item_count): retail's
	   0x19b516 and 0x232d3f are defined on the lists that share them
	   (user_interface_list_methods.cpp); placeholders here */
	virtual void *v2() { return items; }
	virtual long v3() { return 0x10; }
	/* the postgame statistics lists' slots 20 to 22 (postgame_statistics.cpp) */
	virtual void v4(s_event *event, long unused) {}
	virtual bool v5(s_event *event) { return false; }
	virtual void v6(c_widget *window, long row) {}
	virtual void v7(c_widget *child) {}
	virtual ~c_widget() {}
	/* the list's slots 1, 2 and 3 (c_ui_item_list::v1, v2 and v3; ui_list_navigation.cpp) */
	virtual void v9() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v1(); }
	virtual void v10() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v2(); }
	virtual void v11() { ((c_ui_item_list *)(void *)this)->c_ui_item_list::v3(); }
	virtual void v12(long a) {}
	virtual void v13(s_event *event) {}
	virtual long v14() { return 0; }
	virtual void v15(c_widget *widget) {}
	virtual void v16() {}
	virtual void v17() {}
	/* the list's slot 10 (c_ui_item_list::v10; ui_list_navigation.cpp; the lists' marked 0x230f31 forwards to it) */
	virtual bool v18(s_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::v10((s_widget_event *)event); }
	virtual long v19() { return 0; }
	virtual long v20() { return 0; }
	virtual void v21() {}
	virtual void v22(s_event *event, long index) {}
	virtual void v23() {}

	/* the base class's has_valid_type (ui_widgets.cpp) */
	bool widget_has_valid_type() { return ((c_ui_widget *)(void *)this)->has_valid_type(); }
	/* the base class's function_22ecb4_2 (ui_widgets.cpp) */
	void widget_set_focus(bool focus) { ((c_ui_widget *)(void *)this)->function_22ecb4_2(focus); }
	/* the base class's is_in_window (ui_widgets.cpp) */
	bool widget_is_in_focus_chain() { return ((c_ui_widget *)(void *)this)->is_in_window(); }
	/* the base class's get_screen (ui_widgets.cpp) */
	c_widget *widget_get_screen() { return (c_widget *)((c_ui_widget *)(void *)this)->get_screen(); }
	bool widget_has_overlying_window();
	/* the base class's next_wrapped and previous_wrapped (screen_widgets.h) */
	__forceinline c_widget *next_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->next_wrapped(); }
	__forceinline c_widget *previous_wrapped() { return (c_widget *)((c_ui_widget *)(void *)this)->previous_wrapped(); }
	/* the base class's slots 1 and 2 (ui_widgets.cpp) */
	void widget_release_child_resources() { ((c_ui_widget *)(void *)this)->c_ui_widget::v2(); }
	/* the base class's slot 3 (ui_widgets.cpp) */
	void widget_update_tree() { ((c_ui_widget *)(void *)this)->c_ui_widget::v3(); }
	void widget_assign_tree_ids() { ((c_ui_widget *)(void *)this)->c_ui_widget::v1(); }
	/* the base class's set_animation (ui_widgets.cpp) */
	void widget_set_animation(s_event *event) { ((c_ui_widget *)(void *)this)->set_animation((s_ui_transition_state *)event); }
	/* the base class's slot 10 (ui_widgets.cpp) */
	bool widget_forward_event(s_event *event) { return ((c_ui_widget *)(void *)this)->c_ui_widget::v10((s_widget_event *)event); }
	/* the list's slot 21 (list_widget_navigation.cpp) */
	bool list_has_selected_item(s_event *event) { return ((c_ui_item_list *)(void *)this)->c_ui_item_list::v21((c_ui_widget *)event); }
	void screen_get_string(long id, word *buffer);
	/* the base class's find_child (ui_widgets.cpp) */
	c_widget_text_provider *widget_find_child(long type, long index, long flag) { return (c_widget_text_provider *)((c_ui_widget *)(void *)this)->find_child(type, (short)index, flag != 0); }
	/* the base class's get_bounds (ui_widgets.cpp) */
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

word *unicode_string_format(word *buffer, const word *format, ...);
void list_assign_initial_records(c_widget *widget);
void list_notify_focus(void *item, c_widget *widget);
bool list_has_items_above(c_widget *widget);
bool list_has_items_below(c_widget *widget);
/* the list's get_focused_item (list_widget_navigation.cpp) */
inline c_widget *list_find_selected_row(c_widget *widget) { return (c_widget *)((c_ui_item_list *)(void *)widget)->get_focused_item(); }
void delegate_broadcast_widget_activation(void *list, s_event **event, long *key);
void list_move_selection(c_widget *widget, char direction);



/* the sprite pair drawn by 24bda2: the two elements are drawn from the tag's
   element at +0x48 */
struct s_sprite_element
{
	byte unknown00[4];
	short width;
	short height;
};

struct s_sprite
{
	s_sprite_element main;
	byte unknown08[0x74 - sizeof(s_sprite_element)];
	s_sprite_element second;
};

struct s_sprite_tag
{
	byte unknown00[0x48];
	s_sprite *sprite;
};

struct s_sprite_placement
{
	byte unknown00[8];
	long tag_index;
	short main_x;
	short main_y;
	short second_x;
	short second_y;
	byte unknown14[4];
	/* the list items' animations (16 bytes each) */
	byte *item_animations;
};

struct s_float_rect
{
	real x0;
	real x1;
	real y0;
	real y1;
};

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
/* the list's get_skin_index (list_widget_navigation.cpp) */
inline long list_get_skin_index(c_widget *widget) { return ((c_ui_item_list *)(void *)widget)->get_skin_index(); }
s_sprite_placement *ui_definition_get_skin(short index);
/* the base class's get_depth (ui_widgets.cpp) */
inline real widget_get_depth(c_widget *widget) { return ((c_ui_widget *)(void *)widget)->get_depth(); }
struct short_rectangle2d;
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *bounds);
void ui_draw_sprite(s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long a, long b);

/* a string of the user interface globals' string list (ui_drawing_and_resources.cpp) */
void ui_definition_get_string(long string_handle, word *buffer);

/* a buffer that strings of the user interface globals' string list load into */
struct s_global_string_buffer
{
	word text[256];
	void load(long string_handle) { ui_definition_get_string(string_handle, text); }
};

#endif
