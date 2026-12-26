// @flags /O1 /arch:SSE /Gr
/* A screen gets its panes, text and bitmaps from a definition tag. Its window uses the screen's fade
   during transitions and saves the focused widget or list item for the player's return. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "globals.h"
#include "screen_widget_core.h"
#include "window_manager.h"
#include "localized_string_tables.h"
#include "screen_widget_builder.h"
#include "ui_drawing_and_resources.h"
#include "record_pool.h"
#include "window_manager_events.h"

/* Returns null if the interface has no definition tag for this screen ID. */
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

/* Returns null before the screen selects a pane or if its definition lacks that pane. */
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

/* Buttons use the first pane's definitions even when another pane is visible. */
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

struct s_screen_group_view
{
	byte unknown00[0x70];
	c_ui_screen *current;
};

/* In a tab bar only the screen of the current tab is drawn. */
// @retail 0x22f6ab
bool c_ui_screen::can_render()
{
	bool result = c_ui_widget::can_render();

	if (result && parent && parent->type == _ui_widget_tab_bar)
	{
		result = this == ((s_screen_group_view *)parent)->current;
	}
	return result;
}

/* Locks the screen ID and requests the textures of all bitmap groups in the screen definition. */
// @retail 0x22f672
void c_ui_screen::on_loaded()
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

/* A flag of the screen definition tells screen_has_underlying_window to ignore other windows. */
// @retail 0x1473c9
bool c_ui_screen::skips_underlying_windows()
{
	return ignores_underlying_windows;
}

/* The title and subtitle use the first pane's animation index, or zero if there is no pane. */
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

/* Returns the window channel. The window index comes from get_window_slot. */
// @retail 0x23012c
long c_ui_screen::get_channel()
{
	return channel;
}

/* The screen can switch definitions only until on_loaded starts loading the bitmaps. */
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

/* Screens use these blocks to look up values such as string handles. An out-of-range block or
   entry index gives zero. */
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

/* Saves the focused widget's ID and the first focused list record for the window's screen history. */
// @retail 0x2301c3
void c_ui_screen::save_focus(s_screen_focus *focus)
{
	c_ui_screen *focused_widget = find_focused_descendant();
	long datum = NONE;
	c_ui_widget *widget = child;
	c_ui_widget *next = widget ? widget->next : 0;

	while (widget && datum == NONE)
	{
		switch (widget->type)
		{
		case _ui_widget_list:
			datum = ((c_ui_item_list *)widget)->get_focused_datum();
			break;
		}
		widget = next;
		next = next ? next->next : 0;
	}
	focus->unknown00 = 0;
	focus->widget_id = focused_widget ? focused_widget->unique_id : NONE;
	focus->datum = datum;
}

/* A list row can show a different record after a rebuild. On return, the screen selects the saved
   record in the first list. It uses the widget ID only when there is no saved record. */
// @retail 0x23021e
void c_ui_screen::restore_focus(s_screen_focus *focus)
{
	if (focus->datum != NONE)
	{
		c_ui_widget *widget;

		for (widget = child; widget; widget = widget->next)
		{
			if (widget->type == _ui_widget_list)
			{
				break;
			}
		}
		((c_ui_item_list *)widget)->select_datum(focus->datum);
	}
	else if (focus->widget_id != NONE)
	{
		focus_first_child(find_by_id(focus->widget_id));
	}
}

/* B and Back close a submenu and the keyboard. In a menu they
   return to the previous screen if one is saved. With no history, the window closes the screen
   only if closes_when_history_empty is set. */
// @retail 0x2300ea
bool c_ui_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			window_manager_go_back(get_channel(), get_window_slot());
			return true;
		}
	}
	return c_ui_widget::handle_event(event);
}

/* Copies a localized string from the screen's string list. A handle of NONE gives an empty string. */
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

#if !GAME_BUILD // On PC, globals.h reads the timer directly from the window manager to avoid a second copy.
extern dword g_window_manager_time_ms;
#endif

/* Checks the same window index on lower channels in descending numerical order. */
// @retail 0x230265
bool screen_lower_channel_window_in_use(c_ui_screen *screen)
{
	long index = screen->get_window_slot();
	long channel = screen->get_channel();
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

/* For the background tint, the window checks channels after its own in the order 0, 1, 3, 2, 4, 5.
   Only windows with the same index count. */
// @retail 0x23029a
bool screen_has_underlying_window(c_ui_screen *screen)
{
	long index = screen->get_window_slot();
	long channel = screen->get_channel();
	bool result = false;

	if (!screen->skips_underlying_windows())
	{
		switch (channel)
		{
		case _window_channel_priority_dialog:
			result = window_manager_channel_window_in_use(_window_channel_dialog, index) ||
				window_manager_channel_window_in_use(_window_channel_submenu, index) ||
				window_manager_channel_window_in_use(_window_channel_keyboard, index) ||
					window_manager_channel_window_in_use(_window_channel_online_menu, index) ||
				window_manager_channel_window_in_use(_window_channel_menu, index);
			break;
		case _window_channel_dialog:
			result = window_manager_channel_window_in_use(_window_channel_submenu, index) ||
				window_manager_channel_window_in_use(_window_channel_keyboard, index) ||
				window_manager_channel_window_in_use(_window_channel_online_menu, index) ||
					window_manager_channel_window_in_use(_window_channel_menu, index);
			break;
		case _window_channel_submenu:
			result = window_manager_channel_window_in_use(_window_channel_keyboard, index) ||
				window_manager_channel_window_in_use(_window_channel_online_menu, index) ||
				window_manager_channel_window_in_use(_window_channel_menu, index);
			break;
		case _window_channel_keyboard:
			result = window_manager_channel_window_in_use(_window_channel_online_menu, index) ||
				window_manager_channel_window_in_use(_window_channel_menu, index);
			break;
		case _window_channel_online_menu:
			result = window_manager_channel_window_in_use(_window_channel_menu, index);
			break;
		default:
			result = false;
			break;
		}
	}
	return result;
}

/* The background tint and blur vary from 0 to 1 over one animation cycle. Opening uses
   the elapsed fraction of the cycle and closing uses the fraction left. Both the elapsed
   time and cycle length are in milliseconds. */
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
	else if (ANIMATION_FLAG(screen->animation, _animation_closing_bit))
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

/* The list passes the low 16 bits of the focused record ID as an offset from first_pane_index.
   The screen rebuilds the selected pane's contents and keeps the list in place. */
// @retail 0x230427
void c_ui_screen::select_pane(short *pane_offset)
{
	short pane_index = first_pane_index + *pane_offset;
	screen_remove_pane_widgets(this);
	current_pane_index = pane_index;
	screen_build_pane_widgets(this);
}

// @retail 0x230451 abstract
c_screen_with_menu::c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(list)
{
}

/* Builds a single pane around the menu list and assigns IDs to the screen and its widgets. */
// @retail 0x23047e
void c_screen_with_menu::load(void *parameters)
{
	/* The lookup records missing screen IDs. The unused result matches the original's code. */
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
	c_ui_widget::initialize();
}
