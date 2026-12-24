// @flags /O1 /arch:SSE /Gr
/* UI_LIST_NAVIGATION.CPP: the methods of the widget class whose vtable is at
   0x4594e0 */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "ui_widget_base.h"
#include "window_channels.h"

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
dword g_window_manager_time_ms;
#endif


// @retail 0x24bb60
void c_ui_item_list::v17()
{
	c_list_view *list = (c_list_view *)this;
	c_ui_list_entry *items = (c_ui_list_entry *)list->get_first();
	long count = list->get_count();
	word flags = user_flags;

	for (long i = 0; i < count; i++)
	{
		c_ui_list_entry *item = &items[i];

		item->set_user_flags(flags);
		add_child(item);
	}
}

// @retail 0x24bb9c
void c_ui_item_list::v1()
{
	c_ui_widget::v1();
	list_assign_initial_records((c_widget *)(void *)this);
	if (!is_in_window() && child)
	{
		v7(child);
		list_notify_focus(child, (c_widget *)(void *)this);
	}
}

// @retail 0x24bbd0
void c_ui_item_list::v2()
{
	if (owns_record_pool)
	{
		s_record_pool *p = data;
		if (p)
		{
			data_dispose(p);
			data = 0;
		}
	}
	c_ui_widget::v2();
}

// @retail 0x24bd61
void c_ui_item_list::v3()
{
	if (list_has_items_above((c_widget *)(void *)this))
	{
		word value = up_arrow_flash_ticks;
		if (value)
		{
			up_arrow_flash_ticks = value - 1;
		}
	}
	if (list_has_items_below((c_widget *)(void *)this))
	{
		word value = down_arrow_flash_ticks;
		if (value)
		{
			down_arrow_flash_ticks = value - 1;
		}
	}
	c_ui_widget::v3();
}

// @retail 0x22e930
void c_ui_widget::v5(s_widget_event *event)
{
	set_animation((s_ui_transition_state *)event);
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->v5(event);
	}
}

// @retail 0x230130
long c_ui_item_list::v6()
{
	return animation_delay_time;
}

// @retail 0x22eb8c
void c_ui_widget::v7(c_ui_widget *widget)
{
	if (widget)
	{
		widget->function_22ecb4_2(true);
		for (c_ui_widget *item = widget->child; item; item = item->next)
		{
			if (item->has_valid_type())
			{
				widget->v7(item);
				break;
			}
		}
	}
}

// @retail 0x22ebc3
void c_ui_widget::v8()
{
	c_ui_widget *widget = next_wrapped();
	while (widget)
	{
		if (widget->has_valid_type())
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->next_wrapped();
	}
}

// @retail 0x22ec1b
void c_ui_widget::v9()
{
	c_ui_widget *widget = previous_wrapped();
	while (widget)
	{
		if (widget->has_valid_type())
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->previous_wrapped();
	}
}

bool window_manager_channel_window_in_use(long channel, long index);

/* whether a window over the widget's screen's window is in use */
// @retail 0x22ef1b
bool c_widget::widget_has_overlying_window()
{
	bool result;
	c_ui_screen *screen = (c_ui_screen *)widget_get_screen();
	long index = screen->v21();

	switch (screen->v20())
	{
	case 3:
		result = window_manager_channel_window_in_use(1, index) || g_window_manager.window_0.current || g_window_manager.window_0.next ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 5:
	case 6:
		result = window_manager_channel_window_in_use(1, index) || g_window_manager.window_0.current || g_window_manager.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(4, index) ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 4:
		result = window_manager_channel_window_in_use(1, index) || g_window_manager.window_0.current || g_window_manager.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(2, 4);
		break;
	case 2:
		result = window_manager_channel_window_in_use(1, index) || g_window_manager.window_0.current || g_window_manager.window_0.next;
		break;
	case 1:
		result = window_manager_channel_window_in_use(0, index);
		break;
	case 0:
		result = false;
		break;
	default:
		result = false;
		break;
	}
	return result;
}

// @retail 0x24c024
bool c_ui_item_list::v10(s_widget_event *event)
{
	bool handled = false;
	switch (event->type)
	{
	case 1:
		list_move_selection((c_widget *)(void *)this, -1);
		handled = true;
		break;
	case 3:
		list_move_selection((c_widget *)(void *)this, 1);
		handled = true;
		break;
	case 5:
		{
			long button = event->param;
			if ((button == 0 || button == 12) && !((c_widget *)(void *)this)->widget_has_overlying_window())
			{
				c_ui_widget *item = get_focused_item();
				if (item)
				{
					long type = *(long *)((byte *)item + 4);
					long datum = *(long *)((byte *)item + 0x70);
					volatile long key = type;
					key = datum;
					delegate_broadcast_widget_activation(&item_handlers, (s_event **)&event, (long *)&key);
				}
				handled = true;
			}
			break;
		}
	}
	if (!handled)
		handled = c_ui_widget::v10(event);
	return handled;
}

// @retail 0x22ec90
long c_ui_widget::v11()
{
	return get_screen()->v20();
}

// @retail 0x22ec9e
long c_ui_widget::v12()
{
	c_ui_screen *screen = get_screen();
	if (screen)
	{
		return screen->v21();
	}
	return 4;
}

// @retail 0x24c09d
void c_ui_item_list::v13()
{
	v7(child);
	list_notify_focus(child, (c_widget *)(void *)this);
}

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

static __forceinline void ui_list_draw_scroll_indicator(s_sprite_element *element, long left, long top,
	short x, short y, real scale, real opacity, short_rectangle2d const *screen)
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
	offset_y = (real)y;
	offset_x = (real)x;
	to.x0 += offset_x;
	to.y0 += offset_y;
	to.x1 += offset_x;
	to.y1 += offset_y;
	ui_project_rectangle(&to, scale, screen);
	opacity *= 255.0f;
	long alpha = real_to_long(opacity);
	ui_draw_sprite(element, &from, &to, (alpha << 24) | 0xffffff, 0, 0);
}

// @retail 0x24bda2
void c_ui_item_list::v4(long a)
{
	short x;
	short y;
	s_bounds bounds;

	ui_get_split_screen_offset((short_rectangle2d const *)a, &x, &y);
	if (widget_is_transitioning((c_widget *)(void *)this))
	{
		return;
	}
	s_sprite_placement *placement = ui_definition_get_skin(get_skin_index());
	if (!placement)
	{
		return;
	}
	long tag_index = placement->tag_index;
	s_sprite_tag *tag = (s_sprite_tag *)g_tag_instances[tag_index & 0xffff].flags;
	real scale = get_depth();
	get_bounds((s_widget_bounds *)&bounds.a);
	if (tag_index == NONE)
	{
		return;
	}
	if (list_has_items_above((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (up_arrow_flash_ticks == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->main;
		if (tag->sprite)
		{
			ui_list_draw_scroll_indicator(element, placement->main_x + bounds.b, placement->main_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
	if (list_has_items_below((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (down_arrow_flash_ticks == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->second;
		if (element)
		{
			ui_list_draw_scroll_indicator(element, placement->second_x + bounds.b, placement->second_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
}

