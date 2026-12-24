// @flags /O1 /arch:SSE /Gr
/* SCREEN_WIDGET_CORE.CPP: the screen widget (c_ui_screen, vtable
   0x458840): its definition tag and panes, its window channel and index,
   the focus it remembers, its fade, and the screen with a list
   (c_screen_with_menu, vtable 0x4588c0). The widget and screen constructors
   they build on (0x22e27b, 0x22f5ca) are in ui_widgets.cpp, building the
   panes in screen_widget_builder.cpp. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "globals.h"

long ui_definition_get_screen_tag(long screen_id);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
void screen_remove_pane_widgets(c_ui_screen *screen);
void __stdcall screen_build_pane_widgets(c_ui_screen *screen);

/* the screen's definition tag, or 0 when its screen id names none */
// @retail 0x22f871
s_screen_definition *screen_get_definition(c_ui_screen *screen)
{
	s_screen_definition *definition = 0;
	long tag_index = ui_definition_get_screen_tag(screen->screen_id);

	if (tag_index != NONE)
	{
		definition = (s_screen_definition *)g_tag_instances[tag_index & 0xffff].bytes;
	}
	return definition;
}

/* the pane the screen shows, or 0 when it shows none */
// @retail 0x22f899
s_screen_pane *c_ui_screen::get_current_pane()
{
	short *pane_index = &current_pane_index;
	s_screen_pane *active_pane_ptr = 0;

	if (*pane_index != NONE)
	{
		s_screen_definition *definition = screen_get_definition(this);
		if (definition && *pane_index < definition->pane_count)
		{
			active_pane_ptr = &definition->panes[*pane_index];
		}
	}
	return active_pane_ptr;
}

/* the first pane of the screen's definition */
// @retail 0x22f8c7
s_screen_pane *c_ui_screen::get_first_pane()
{
	s_screen_pane *result = 0;
	s_screen_definition *definition = screen_get_definition(this);

	if (definition && definition->pane_count > 0)
	{
		result = definition->panes;
	}
	return result;
}

/* a screen in a group (type 5) shows only while it is the group's current one */
struct s_screen_group_view
{
	byte unknown00[0x70];
	c_ui_screen *current;
};

/* slot 16: whether the screen shows and its animation has ended; in a
   group, only while it is the current one */
// @retail 0x22f6ab
bool c_ui_screen::v16()
{
	bool result = c_ui_widget::v16();

	if (result && parent && parent->type == 5)
	{
		result = this == ((s_screen_group_view *)parent)->current;
	}
	return result;
}

void ui_preload_bitmap_group(long tag_index);

/* slot 19: loads the bitmaps of the screen's definition */
// @retail 0x22f672
void c_ui_screen::v19()
{
	is_loaded = true;
	s_screen_definition *definition = screen_get_definition(this);
	if (definition)
	{
		for (long i = 0; i < definition->bitmap_count; i++)
		{
			s_tag_reference *bitmap = &definition->bitmaps[i];
			if (bitmap->tag_index != NONE)
			{
				ui_preload_bitmap_group(bitmap->tag_index);
			}
		}
	}
}

/* slot 27: whether the screen ignores the windows over it (its
   definition's flag 5, see screen_higher_channel_window_in_use) */
// @retail 0x1473c9
bool c_ui_screen::v27()
{
	return ignores_overlying_windows;
}

/* the value at offset 2 of the definition's first pane */
// @retail 0x2300cf
short c_ui_screen::get_first_pane_value()
{
	s_screen_definition *definition = screen_get_definition(this);
	short result = 0;

	if (definition && definition->pane_count > 0)
	{
		result = definition->panes->animation_index;
	}
	return result;
}

/* slot 20: the screen's window channel */
// @retail 0x23012c
long c_ui_screen::v20()
{
	return a;
}

bool ui_definition_has_screen(long screen_id);

/* switches to another screen definition until the bitmaps are loaded */
// @retail 0x230154
bool c_ui_screen::set_screen_id(long id)
{
	bool result = false;

	if (!is_loaded && ui_definition_has_screen(id))
	{
		screen_id = id;
		result = true;
	}
	return result;
}

/* one value of one value block of a screen definition, 0 when either
   index is out of range */
// @retail 0x230195
long screen_definition_get_block_value(s_screen_definition *definition, long block_index, long index)
{
	long result = 0;

	if (block_index >= 0 && block_index < definition->value_block_count)
	{
		s_screen_value_block *block = &definition->value_blocks[block_index];
		if (block && index >= 0 && index < block->count)
		{
			long *value = &block->values[index];
			if (value)
			{
				result = *value;
			}
		}
	}
	return result;
}

/* one value of one value block of the screen's definition */
// @retail 0x230172
long c_ui_screen::get_definition_value(long block_index, long index)
{
	long result = 0;
	s_screen_definition *definition = screen_get_definition(this);

	if (definition)
	{
		result = screen_definition_get_block_value(definition, block_index, index);
	}
	return result;
}

/* slot 24: remembers the focused widget's id and the list's focused datum */
// @retail 0x2301c3
void c_ui_screen::v24(s_screen_focus *focus)
{
	c_ui_screen *screen = find_window_screen();
	long datum = NONE;
	c_ui_widget *widget = child;
	c_ui_widget *next = widget ? widget->next : 0;

	while (widget && datum == NONE)
	{
		switch (widget->type)
		{
		case 1:
			datum = ((c_ui_item_list *)widget)->get_focused_datum();
			break;
		}
		widget = next;
		next = next ? next->next : 0;
	}
	focus->unknown00 = 0;
	focus->widget_id = screen ? screen->unique_id : NONE;
	focus->datum = datum;
}

/* slot 25: focuses the remembered datum of the list, or else the
   remembered widget */
// @retail 0x23021e
void c_ui_screen::v25(s_screen_focus *focus)
{
	if (focus->datum != NONE)
	{
		c_ui_widget *widget;

		for (widget = child; widget; widget = widget->next)
		{
			if (widget->type == 1)
			{
				break;
			}
		}
		((c_ui_item_list *)widget)->select_datum(focus->datum);
	}
	else if (focus->widget_id != NONE)
	{
		v7(find_by_id(focus->widget_id));
	}
}

/* slot 10: a press of B or back (button 1 or 13) leaves the window's screen */
// @retail 0x2300ea
bool c_ui_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			window_manager_go_back(v20(), v21());
			return true;
		}
	}
	return c_ui_widget::v10(event);
}

/* the string with this handle from the screen definition's string list
   (an empty string for NONE) */
// @retail 0x230134
void c_widget::screen_get_string(long string_handle, word *buffer)
{
	buffer[0] = 0;
	if (string_handle != NONE)
	{
		s_screen_definition *definition = screen_get_definition((c_ui_screen *)this);
		if (definition)
			localized_text_copy(definition->string_list_index, string_handle, buffer);
	}
}

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
bool window_manager_channel_window_in_use(long channel, long index);

/* whether a window of a lower channel with the same index is in use */
// @retail 0x230265
bool screen_lower_channel_window_in_use(c_ui_screen *screen)
{
	long index = screen->v21();
	long channel = screen->v20();
	bool result = false;

	while (--channel >= 0)
	{
		if (window_manager_channel_window_in_use(channel, index))
		{
			result = true;
			break;
		}
	}
	return result;
}

/* whether a window over the screen's (with the same index) is in use: the
   channels lie in the order 0, 1, 3, 2, 4, 5 */
// @retail 0x23029a
bool screen_higher_channel_window_in_use(c_ui_screen *screen)
{
	long index = screen->v21();
	long channel = screen->v20();
	bool result = false;

	if (!screen->v27())
	{
		switch (channel)
		{
		case 0:
			result = window_manager_channel_window_in_use(1, index) || window_manager_channel_window_in_use(3, index) ||
				window_manager_channel_window_in_use(2, index) || window_manager_channel_window_in_use(4, index) ||
				window_manager_channel_window_in_use(5, index);
			break;
		case 1:
			result = window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(2, index) ||
				window_manager_channel_window_in_use(4, index) || window_manager_channel_window_in_use(5, index);
			break;
		case 3:
			result = window_manager_channel_window_in_use(2, index) || window_manager_channel_window_in_use(4, index) ||
				window_manager_channel_window_in_use(5, index);
			break;
		case 2:
			result = window_manager_channel_window_in_use(4, index) || window_manager_channel_window_in_use(5, index);
			break;
		case 4:
			result = window_manager_channel_window_in_use(5, index);
			break;
		default:
			result = false;
			break;
		}
	}
	return result;
}

/* how far the screen has faded in (its animation's flag 0) or not yet faded
   out (flag 1) */
// @retail 0x230374
real screen_get_fade(c_ui_screen *screen)
{
	real result;

	if (TEST_FIELD_BIT(screen->animation.flags.is_opening))
	{
		dword elapsed = g_window_manager_time_ms - screen->animation.start_time;

		if (elapsed)
		{
			result = (real)elapsed / (real)(dword)screen->animation.cycle_time;
		}
		else
		{
			result = 0.0f;
		}
	}
	else if (ANIMATION_FLAG(screen->animation, 1))
	{
		dword elapsed = g_window_manager_time_ms - screen->animation.start_time;
		dword duration = screen->animation.cycle_time;

		if (elapsed && duration > 0)
		{
			result = 1.0f - (real)elapsed / (real)duration;
		}
		else
		{
			result = 1.0f;
		}
	}
	else
	{
		result = 1.0f;
	}
	if (result < 0.0f)
	{
		result = 0.0f;
	}
	else if (result > 1.0f)
	{
		result = 1.0f;
	}
	return result;
}

/* the delegate's method: shows the pane at this offset from the screen's
   first pane (value5f3), rebuilding its widgets */
// @retail 0x230427
void c_ui_screen::select_pane(short *pane_offset)
{
	short pane_index = first_pane_index + *pane_offset;
	screen_remove_pane_widgets(this);
	current_pane_index = pane_index;
	screen_build_pane_widgets(this);
}

/* the screen with a list */
// @retail 0x230451 abstract
c_screen_with_menu::c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(list)
{
}

/* slot 18: builds the screen from its definition, the list making its one
   pane */
// @retail 0x23047e
void c_screen_with_menu::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, (c_ui_item_list *)list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}
