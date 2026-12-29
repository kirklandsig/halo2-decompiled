// @flags /O1 /arch:SSE /Gr
/* How a menu list sets up, updates and draws itself and answers the player's input, and how any widget passes
   the focus to a child or a sibling. Widgets can also pass an animation down to all their children, and tell which
   window they are in and whether another window in front of it blocks them.
   A list reuses its rows to show different records. Its skin supplies the scroll arrows.
   Moving the selection through a list's records is in
   list_widget_navigation.cpp. Some functions there take the same list as a c_widget (ui_widget_base.h).
   Start at c_ui_item_list::on_event. */

#include "base_definitions.h"
#include "globals.h"
#include "bitmap_pixels.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "window_manager_events.h"
#include "list_widget_navigation.h"
#include "widget_event_delegates.h"
#include "x87_round.h"
#include "ui_widgets.h"
#include "render_pass_states.h"
#include "port_differences.h"

enum
{
	_list_step_up = -1,
	_list_step_down = 1,
	k_arrow_unclamped = 0
};

#define k_idle_arrow_opacity 0.5f
#define k_arrow_alpha_scale 255.0f

// The UI clock in milliseconds, which drives the widget animations. This file only defines it.
// In the PC version the clock is a field of the window manager (window_manager_variables.h).
CONSOLE_ONLY(dword g_window_manager_time_ms;)

/* Makes the rows children of the list and gives them the list's user flags, which have one bit for each controller. */
// @retail 0x24bb60
void c_ui_item_list::attach_items()
{
	c_ui_list_entry *items = (c_ui_list_entry *)get_item_data();
	long count = get_item_count();
	word list_user_flags = user_flags;

	for (long i = 0; i < count; i++)
	{
		c_ui_list_entry *item = &items[i];

		item->set_user_flags(list_user_flags);
		add_child(item);
	}
}

/* Assigns widget IDs and fills the rows with the first records. If focus is outside the list,
   the list requests focus for its first row. It calls the list's focus handlers if that row has
   a record, even if the window rejects the focus request. */
// @retail 0x24bb9c
void c_ui_item_list::initialize()
{
	c_ui_widget::initialize();
	list_assign_initial_records((c_widget *)(void *)this);
	if (!has_focus_in_subtree() && child)
	{
		focus_first_child(child);
		list_notify_focus(child, (c_widget *)(void *)this);
	}
}

/* Frees the records, if they belong to the list, and lets the children release theirs. */
// @retail 0x24bbd0
void c_ui_item_list::dispose()
{
	if (owns_record_pool)
	{
		s_record_pool *records = data;
		if (records)
		{
			data_dispose(records);
			data = 0;
		}
	}
	c_ui_widget::dispose();
}

/* Counts down the scroll arrow flash timers and updates the list and its children. Each timer counts down
   only while there are records in that direction. With a focused row, list_move_selection starts the timer
   for the requested direction even on a blocked move. */
// @retail 0x24bd61
void c_ui_item_list::update_tree()
{
	if (list_has_items_above((c_widget *)(void *)this))
	{
		word ticks_left = up_arrow_flash_ticks;
		if (ticks_left)
		{
			up_arrow_flash_ticks = ticks_left - 1;
		}
	}
	if (list_has_items_below((c_widget *)(void *)this))
	{
		word ticks_left = down_arrow_flash_ticks;
		if (ticks_left)
		{
			down_arrow_flash_ticks = ticks_left - 1;
		}
	}
	c_ui_widget::update_tree();
}

/* Sets the same animation on the widget and everything in it. */
// @retail 0x22e930
void c_ui_widget::set_subtree_animation(s_ui_transition_state *transition)
{
	set_animation(transition);
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->set_subtree_animation(transition);
	}
}

/* Returns the delay in milliseconds before the list's opening animation. build_animation asks for it when the
   screen opens (_widget_animation_open) and when the player comes back to it (_widget_animation_open_on_return). */
// @retail 0x230130
long c_ui_item_list::get_intro_delay()
{
	return animation_delay_time;
}

/* Requests focus for a widget, then for its first child whose type allows focus, and so on down the tree.
   The search continues even if the window rejects a request. */
// @retail 0x22eb8c
void c_ui_widget::focus_first_child(c_ui_widget *widget)
{
	if (widget)
	{
		widget->set_focus(true);
		for (c_ui_widget *item = widget->child; item; item = item->next)
		{
			if (item->type_can_take_focus())
			{
				widget->focus_first_child(item);
				break;
			}
		}
	}
}

/* Requests focus for the next sibling whose type allows focus, wrapping from the last sibling to the first.
   The search stops even if the window rejects the request.
   This widget or one of its siblings must have a type that allows focus. Otherwise the search never ends. */
// @retail 0x22ebc3
void c_ui_widget::focus_next_sibling()
{
	c_ui_widget *widget = next_wrapped();
	while (widget)
	{
		if (widget->type_can_take_focus())
		{
			set_focus(false);
			widget->set_focus(true);
			return;
		}
		widget = widget->next_wrapped();
	}
}

/* Requests focus for the previous sibling whose type allows focus, wrapping from the first sibling to the last.
   The search stops even if the window rejects the request.
   This widget or one of its siblings must have a type that allows focus. Otherwise the search never ends. */
// @retail 0x22ec1b
void c_ui_widget::focus_previous_sibling()
{
	c_ui_widget *widget = previous_wrapped();
	while (widget)
	{
		if (widget->type_can_take_focus())
		{
			set_focus(false);
			widget->set_focus(true);
			return;
		}
		widget = widget->previous_wrapped();
	}
}

/* Returns true if a current or pending screen in front blocks list activation.
   The widget must belong to a screen. Its channel (e_window_channel) determines which screens can block it.
   From front to back the channels are priority dialog, dialog, keyboard, submenu, online menu, menu and background.
   A menu does not block a widget in the background.
   Menus, submenus and dialogs have a window for each controller and a shared window.
   Other channels have only a shared window. The function checks dialogs and submenus at the widget's
   window slot. A lookup of a shared-only channel succeeds only at the shared slot. */
// @retail 0x22ef1b
bool c_widget::widget_has_overlying_window()
{
	bool result;
	c_ui_screen *screen = (c_ui_screen *)widget_get_screen();
	long window_slot = screen->get_window_slot();

	switch (screen->get_window_channel())
	{
	case _window_channel_submenu:
		result = window_manager_channel_window_in_use(_window_channel_dialog, window_slot) ||
			g_window_manager.priority_dialog_window.current || g_window_manager.priority_dialog_window.next ||
			window_manager_channel_window_in_use(_window_channel_keyboard, k_window_channel_shared_window);
		break;
	case _window_channel_menu:
	case _window_channel_background:
		result = window_manager_channel_window_in_use(_window_channel_dialog, window_slot) ||
			g_window_manager.priority_dialog_window.current || g_window_manager.priority_dialog_window.next ||
			window_manager_channel_window_in_use(_window_channel_submenu, window_slot) ||
			window_manager_channel_window_in_use(_window_channel_online_menu, window_slot) ||
			window_manager_channel_window_in_use(_window_channel_keyboard, k_window_channel_shared_window);
		break;
	case _window_channel_online_menu:
		result = window_manager_channel_window_in_use(_window_channel_dialog, window_slot) ||
			g_window_manager.priority_dialog_window.current || g_window_manager.priority_dialog_window.next ||
			window_manager_channel_window_in_use(_window_channel_submenu, window_slot) ||
			window_manager_channel_window_in_use(_window_channel_keyboard, k_window_channel_shared_window);
		break;
	case _window_channel_keyboard:
		result = window_manager_channel_window_in_use(_window_channel_dialog, window_slot) ||
			g_window_manager.priority_dialog_window.current || g_window_manager.priority_dialog_window.next;
		break;
	case _window_channel_dialog:
		result = window_manager_channel_window_in_use(_window_channel_priority_dialog, window_slot);
		break;
	case _window_channel_priority_dialog:
		result = false;
		break;
	default:
		result = false;
		break;
	}
	return result;
}

/* Handles list input and returns true if the list or a parent handles the event.
   Up and down move the selection. A and Start activate the focused row when no window is in front.
   They count as handled even without a focused row. The handlers get the focused row's record index,
   which can be NONE. Other events go to the parent. */
// @retail 0x24c024
bool c_ui_item_list::on_event(s_widget_event *event)
{
	bool handled = false;
	switch (event->type)
	{
	case _widget_event_up:
		list_move_selection((c_widget *)(void *)this, _list_step_up);
		handled = true;
		break;
	case _widget_event_down:
		list_move_selection((c_widget *)(void *)this, _list_step_down);
		handled = true;
		break;
	case _widget_event_button:
		{
			long button = event->param;
			if ((button == _gamepad_button_a || button == _gamepad_button_start) &&
				!((c_widget *)(void *)this)->widget_has_overlying_window())
			{
				c_ui_widget *item = get_focused_item();
				if (item)
				{
					long item_type = item->type;
					long record_index = ((c_ui_list_entry *)item)->datum_index;
					/* key is volatile and set twice to match the original's code. Only the record's index is used. */
					volatile long key = item_type;
					key = record_index;
					delegate_broadcast_widget_activation(&item_handlers, &event, (long *)&key);
				}
				handled = true;
			}
			break;
		}
	}
	if (!handled)
		handled = c_ui_widget::on_event(event);
	return handled;
}

/* Gets the channel of the window that the widget's screen is in. The widget must be in a screen. */
// @retail 0x22ec90
long c_ui_widget::get_screen_channel()
{
	return get_screen()->get_window_channel();
}

// Gets the window slot of the widget's screen in its channel, or the shared slot if the widget has no screen.
// @retail 0x22ec9e
long c_ui_widget::get_screen_window_slot()
{
	c_ui_screen *screen = get_screen();
	if (screen)
	{
		return screen->get_window_slot();
	}
	return k_window_channel_shared_window;
}

/* Requests focus for the first row. If that row has a record, the list notifies its focus handlers
   even if the window rejects the request. */
// @retail 0x24c09d
void c_ui_item_list::on_focus()
{
	focus_first_child(child);
	list_notify_focus(child, (c_widget *)(void *)this);
}

// Draws a scroll arrow. left and top are widget coordinates, where y grows upward. window_x and window_y are the
// offset of a split screen window, which is added before the arrow is projected.
static __forceinline void ui_list_draw_scroll_indicator(s_sprite_element *element, long left, long top,
	short window_x, short window_y, real depth, real opacity, short_rectangle2d const *screen)
{
	real offset_x, offset_y;
	s_float_rect from, to;
	from.x0 = from.y0 = 0.0f;
	from.x1 = (real)element->width;
	from.y1 = (real)element->height;
	to.x0 = (real)left;
	to.y0 = (real)top;
	to.y1 = to.y0 - element->height;
	to.x1 = to.x0 + element->width;
	offset_y = (real)window_y;
	offset_x = (real)window_x;
	to.x0 += offset_x;
	to.y0 += offset_y;
	to.x1 += offset_x;
	to.y1 += offset_y;
	ui_project_rectangle(&to, depth, screen);
	opacity *= k_arrow_alpha_scale;
	long alpha = real_to_long(opacity);
	ui_draw_sprite(element, &from, &to, (alpha << k_ui_alpha_shift) | k_pixel32_rgb_mask,
		k_arrow_unclamped, _blend_mode_alpha);
}

/* Draws the skin's scroll arrows when more records lie above or below, except during a transition.
   Each arrow is half transparent unless its flash timer is nonzero. Then it is opaque.
   The argument is the address of the window's rectangle. */
// @retail 0x24bda2
void c_ui_item_list::render(long screen_rect_address)
{
	short window_x;
	short window_y;
	s_widget_bounds bounds;

	ui_get_split_screen_offset((short_rectangle2d const *)screen_rect_address, &window_x, &window_y);
	if (widget_is_transitioning((c_widget *)(void *)this))
	{
		return;
	}
	s_list_skin *skin = ui_definition_get_skin(get_skin_index());
	if (!skin)
	{
		return;
	}
	long tag_index = skin->tag_index;
	// The tag lookup precedes the check for NONE, as in the original.
	s_bitmap_tag *bitmap = g_tag_instances[tag_index & k_tag_index_mask].bitmap;
	real depth = get_depth();
	// The address of the first field preserves the stack layout to match the original's code.
	get_bounds((s_widget_bounds *)&bounds.top);
	if (tag_index == NONE)
	{
		return;
	}

	// The first bitmap points up and the second points down. s_sprite_element is the start of a bitmap's record,
	// with the width and height. ui_draw_sprite also reads the flags behind it.
	if (list_has_items_above((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (up_arrow_flash_ticks == 0)
		{
			opacity = k_idle_arrow_opacity;
		}
		s_sprite_element *element = (s_sprite_element *)&bitmap->bitmaps[0];
		if (bitmap->bitmaps)
		{
			ui_list_draw_scroll_indicator(element, skin->up_arrow_x + bounds.left, skin->up_arrow_y + bounds.bottom,
				window_x, window_y, depth, opacity,
				(short_rectangle2d const *)screen_rect_address);
		}
	}
	if (list_has_items_below((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (down_arrow_flash_ticks == 0)
		{
			opacity = k_idle_arrow_opacity;
		}
		/* The second element is one bitmap past the base. Its address can be nonzero
		   even when the array pointer is null. */
		s_sprite_element *element = (s_sprite_element *)&bitmap->bitmaps[1];
		if (element)
		{
			ui_list_draw_scroll_indicator(element, skin->down_arrow_x + bounds.left,
				skin->down_arrow_y + bounds.bottom, window_x, window_y, depth, opacity,
				(short_rectangle2d const *)screen_rect_address);
		}
	}
}

