// @flags /O1 /arch:SSE /Gr
/* UNKNOWN_19B516.CPP: the methods of the widget class whose vtable is at
   0x4594e0 */

#include "unknown_11c920.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "unknown_19b516.h"
#include "unknown_234c64.h"

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
dword g_54d5b8;
#endif


// @retail 0x24bb60
void c_class_1474e8::v17()
{
	c_list_view *list = (c_list_view *)this;
	c_class_14750b *items = (c_class_14750b *)list->get_first();
	long count = list->get_count();
	word flags = user_flags;

	for (long i = 0; i < count; i++)
	{
		c_class_14750b *item = &items[i];

		item->set_user_flags(flags);
		add_child(item);
	}
}

// @retail 0x24bb9c
void c_class_1474e8::v1()
{
	c_class_1a2c81::v1();
	function_24c0c4((c_widget *)(void *)this);
	if (!is_in_window() && child)
	{
		v7(child);
		function_24c610(child, (c_widget *)(void *)this);
	}
}

// @retail 0x24bbd0
void c_class_1474e8::v2()
{
	if (value7f)
	{
		s_record_pool *p = data;
		if (p)
		{
			data_dispose(p);
			data = 0;
		}
	}
	c_class_1a2c81::v2();
}

// @retail 0x24bd61
void c_class_1474e8::v3()
{
	if (function_24c63e((c_widget *)(void *)this))
	{
		word value = value74;
		if (value)
		{
			value74 = value - 1;
		}
	}
	if (function_24c676((c_widget *)(void *)this))
	{
		word value = value76;
		if (value)
		{
			value76 = value - 1;
		}
	}
	c_class_1a2c81::v3();
}

// @retail 0x22e930
void c_class_1a2c81::v5(s_widget_event *event)
{
	set_animation((s_type_0cfb31 *)event);
	for (c_class_1a2c81 *widget = child; widget; widget = widget->next)
	{
		widget->v5(event);
	}
}

// @retail 0x230130
long c_class_1474e8::v6()
{
	return value78;
}

// @retail 0x22eb8c
void c_class_1a2c81::v7(c_class_1a2c81 *widget)
{
	if (widget)
	{
		widget->function_22ecb4_2(true);
		for (c_class_1a2c81 *item = widget->child; item; item = item->next)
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
void c_class_1a2c81::v8()
{
	c_class_1a2c81 *widget = next_wrapped();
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
void c_class_1a2c81::v9()
{
	c_class_1a2c81 *widget = previous_wrapped();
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
bool c_widget::function_22ef1b()
{
	bool result;
	c_class_1473c9 *screen = (c_class_1473c9 *)function_22eeee();
	long index = screen->v21();

	switch (screen->v20())
	{
	case 3:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 5:
	case 6:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(4, index) ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 4:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(2, 4);
		break;
	case 2:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next;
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
bool c_class_1474e8::v10(s_widget_event *event)
{
	bool handled = false;
	switch (event->type)
	{
	case 1:
		function_24c1c5((c_widget *)(void *)this, -1);
		handled = true;
		break;
	case 3:
		function_24c1c5((c_widget *)(void *)this, 1);
		handled = true;
		break;
	case 5:
		{
			long button = event->param;
			if ((button == 0 || button == 12) && !((c_widget *)(void *)this)->function_22ef1b())
			{
				c_class_1a2c81 *item = get_focused_item();
				if (item)
				{
					long type = *(long *)((byte *)item + 4);
					long datum = *(long *)((byte *)item + 0x70);
					volatile long key = type;
					key = datum;
					function_24c7e4(&item_handlers, (s_event **)&event, (long *)&key);
				}
				handled = true;
			}
			break;
		}
	}
	if (!handled)
		handled = c_class_1a2c81::v10(event);
	return handled;
}

// @retail 0x22ec90
long c_class_1a2c81::v11()
{
	return get_screen()->v20();
}

// @retail 0x22ec9e
long c_class_1a2c81::v12()
{
	c_class_1473c9 *screen = get_screen();
	if (screen)
	{
		return screen->v21();
	}
	return 4;
}

// @retail 0x24c09d
void c_class_1474e8::v13()
{
	v7(child);
	function_24c610(child, (c_widget *)(void *)this);
}

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

static __forceinline void draw_element_24bda2(s_sprite_element *element, long left, long top,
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
	function_23618e(&to, scale, screen);
	opacity *= 255.0f;
	long alpha = real_to_long(opacity);
	function_235e5e(element, &from, &to, (alpha << 24) | 0xffffff, 0, 0);
}

// @retail 0x24bda2
void c_class_1474e8::v4(long a)
{
	short x;
	short y;
	s_bounds bounds;

	function_2363d4((short_rectangle2d const *)a, &x, &y);
	if (function_22f0ff((c_widget *)(void *)this))
	{
		return;
	}
	s_sprite_placement *placement = ui_definition_get_skin(get_skin_index());
	if (!placement)
	{
		return;
	}
	long tag_index = placement->tag_index;
	s_sprite_tag *tag = (s_sprite_tag *)g_4e3b44[tag_index & 0xffff].flags;
	real scale = get_depth();
	get_bounds((s_widget_bounds *)&bounds.a);
	if (tag_index == NONE)
	{
		return;
	}
	if (function_24c63e((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (value74 == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->main;
		if (tag->sprite)
		{
			draw_element_24bda2(element, placement->main_x + bounds.b, placement->main_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
	if (function_24c676((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (value76 == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->second;
		if (element)
		{
			draw_element_24bda2(element, placement->second_x + bounds.b, placement->second_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
}

