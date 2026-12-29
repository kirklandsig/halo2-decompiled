// @flags /O1 /arch:SSE /Gr
/* The common methods of all menu screens (c_ui_screen in screen_widgets.h). A screen gets its panes, text and
   bitmaps from a definition tag. A pane is one layout of the screen's contents.
   Start at screen_get_definition for the tag lookup and c_ui_screen::select_pane for how the screen rebuilds a pane.
   screen_widget_builder.cpp builds the contents when the screen loads.
   The screen handles B and Back and saves and restores focus for the window's screen history.
   screen_lower_channel_window_in_use looks for screens in front of this one and screen_has_underlying_window for
   screens behind it. The window uses the second test and screen_get_fade for the background tint and blur.
   At the end is c_screen_with_menu, the base of the screens with a single menu list. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "globals.h"
#include "screen_widget_core.h"
#include "window_manager.h"
#include "localized_string_tables.h"
#include "screen_widget_builder.h"
#include "ui_drawing_and_resources.h"
#include "online_y_menu.h"
#include "window_manager_events.h"
#include "window_manager_variables.h"

/* Returns the definition of a screen from the interface tags, or null if there is none for its screen ID. */
// @retail 0x22f871
s_screen_definition *screen_get_definition(c_ui_screen *screen)
{
	s_screen_definition *definition = 0;
	long tag_index = ui_definition_get_screen_tag(screen->screen_id);

	if (tag_index != NONE)
	{
		definition = (s_screen_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	}
	return definition;
}

/* Returns the selected pane's definition or null if missing. The index must be NONE or nonnegative. */
// @retail 0x22f899
s_screen_pane *c_ui_screen::get_current_pane()
{
	// The index is read through one pointer before and after the definition lookup to match the original's code.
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

/* Returns the definition of the first pane, or null without one. Buttons use it even when another pane is
   visible. */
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

/* Returns true if the screen is drawable and visible, its animation delay has elapsed and it is
   the current tab if it belongs to a tab bar. */
// @retail 0x22f6ab
bool c_ui_screen::can_render()
{
	bool result = c_ui_widget::can_render();

	if (result && parent && parent->type == _ui_widget_tab_bar)
	{
		result = this == ((c_y_menu_tab_bar *)parent)->focused;
	}
	return result;
}

/* Marks the screen as loaded and requests the textures in the screen's preload list.
   From then on the screen ID is locked and set_screen_id refuses a new one. */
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

// Tells whether the background tint and blur ignore the windows behind this screen.
// @retail 0x1473c9
bool c_ui_screen::skips_underlying_windows()
{
	return ignores_underlying_windows;
}

// Returns the first pane's animation number, which the title and subtitle use. Zero means no animation.
// @retail 0x2300cf
short c_ui_screen::get_first_pane_animation_index()
{
	s_screen_definition *definition = screen_get_definition(this);
	short animation_index = 0;

	if (definition && definition->pane_count > 0)
	{
		animation_index = definition->panes->animation_index;
	}
	return animation_index;
}

// Returns the window channel that the screen belongs to, an e_window_channel.
// @retail 0x23012c
long c_ui_screen::get_window_channel()
{
	return channel;
}

/* Stores the new screen ID and returns true if the ID has a definition and on_loaded
   has not started. Otherwise the ID stays unchanged and the function returns false. */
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

/* Returns a value such as a string handle from one of the definition's value blocks. An out-of-range block or
   entry index gives zero. */
// @retail 0x230195
long screen_definition_get_block_value(s_screen_definition *definition, long block_index, long index)
{
	long result = 0;

	if (block_index >= 0 && block_index < definition->value_block_count)
	{
		// The block and entry addresses are checked separately from the array bounds to match the original's code.
		s_screen_value_block *block = &definition->value_blocks[block_index];
		if (block && index >= 0 && index < block->count)
		{
			long *entry = &block->values[index];
			if (entry)
			{
				result = *entry;
			}
		}
	}
	return result;
}

// Returns a value from the value blocks of the screen's own definition. An absent definition gives the same zero
// as a missing entry.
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

/* Saves the focused widget ID and the first focused list record for screen history.
   Each missing ID becomes NONE. */
// @retail 0x2301c3
void c_ui_screen::save_focus(s_screen_focus *focus)
{
	c_ui_widget *focused_widget = find_focused_descendant();
	long focused_datum = NONE;
	c_ui_widget *widget = child;
	c_ui_widget *next = widget ? widget->next : 0;

	while (widget && focused_datum == NONE)
	{
		switch (widget->type)
		{
		case _ui_widget_list:
			focused_datum = ((c_ui_item_list *)widget)->get_focused_datum();
			break;
		}
		widget = next;
		next = next ? next->next : 0;
	}

	// The first field of the saved focus is unused. Only widget_id and datum are read on return.
	focus->unused_focus_word = 0;
	focus->widget_id = focused_widget ? focused_widget->unique_id : NONE;
	focus->datum = focused_datum;
}

/* Tries to restore the focus saved when the window left this screen.
   A saved list record takes precedence because a row can show a different record after a rebuild.
   The screen must then have a list among its direct children. The first list tries to select the record.
   If the record is gone, focus stays where it is. Only a request without a saved record uses the widget ID. */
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

// Handles B and Back and returns true. Other events go to the parent and return its result.
// B and Back ask the window manager to go back in the screen's window channel. This closes a submenu or
// keyboard and can return a menu to its previous screen. It requests the back sound for every window channel,
// even one where nothing else happens.
// @retail 0x2300ea
bool c_ui_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			window_manager_go_back(get_window_channel(), get_window_slot());
			return true;
		}
	}
	return c_ui_widget::on_event(event);
}

/* Copies a localized string from the screen's string list into a 256-word buffer.
   Call on the screen itself. NONE or a failed lookup gives an empty string. */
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

// Returns true if a channel in front of this screen has a current or queued screen in the same window slot.
// The search starts at the next lower channel number and works down to the priority dialog.
// @retail 0x230265
bool screen_lower_channel_window_in_use(c_ui_screen *screen)
{
	long window_slot = screen->get_window_slot();
	long channel = screen->get_window_channel();
	bool result = false;

	while (--channel >= _window_channel_priority_dialog)
	{
		if (window_manager_channel_window_in_use(channel, window_slot))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Returns true if a current or queued screen in the same slot counts as lying behind this screen
// for background tint and blur. The keyboard counts as behind a submenu even though it is drawn
// in front of it. The background channel never counts. A screen that ignores underlying windows
// always returns false.
// @retail 0x23029a
bool screen_has_underlying_window(c_ui_screen *screen)
{
	long window_slot = screen->get_window_slot();
	long channel = screen->get_window_channel();
	bool result = false;

	if (!screen->skips_underlying_windows())
	{
		switch (channel)
		{
		case _window_channel_priority_dialog:
			result = window_manager_channel_window_in_use(_window_channel_dialog, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_submenu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_keyboard, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_online_menu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_menu, window_slot);
			break;
		case _window_channel_dialog:
			result = window_manager_channel_window_in_use(_window_channel_submenu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_keyboard, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_online_menu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_menu, window_slot);
			break;
		case _window_channel_submenu:
			result = window_manager_channel_window_in_use(_window_channel_keyboard, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_online_menu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_menu, window_slot);
			break;
		case _window_channel_keyboard:
			result = window_manager_channel_window_in_use(_window_channel_online_menu, window_slot) ||
				window_manager_channel_window_in_use(_window_channel_menu, window_slot);
			break;
		case _window_channel_online_menu:
			result = window_manager_channel_window_in_use(_window_channel_menu, window_slot);
			break;
		default:
			result = false;
			break;
		}
	}
	return result;
}

// Returns background tint and blur strength from 0 to 1. Opening uses the elapsed
// fraction and closing the remaining fraction. With zero duration, strength is 1
// except at the instant opening starts, when it is 0.
// @retail 0x230374
real screen_get_fade(c_ui_screen *screen)
{
	real result;

	if (TEST_FIELD_BIT(screen->animation.flags.is_opening))
	{
		dword elapsed_ms = g_window_manager_time_ms - screen->animation.start_time;

		if (elapsed_ms)
		{
			result = (real)elapsed_ms / (real)(dword)screen->animation.cycle_time;
		}
		else
		{
			result = 0.0f;
		}
	}
	else if (ANIMATION_FLAG(screen->animation, _animation_closing_bit))
	{
		dword elapsed_ms = g_window_manager_time_ms - screen->animation.start_time;
		dword duration_ms = screen->animation.cycle_time;

		if (elapsed_ms && duration_ms > 0)
		{
			result = 1.0f - (real)elapsed_ms / (real)duration_ms;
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

// Switches to the pane at the given offset from first_pane_index and rebuilds its contents.
// A list supplies the low 16 bits of its focused record's index, which are the record's slot in the pool.
// The session lobby supplies the pane index for its game mode. Controls stay in place. The images and models
// of the widget set that several screens share are removed and not built again.
// @retail 0x230427
void c_ui_screen::select_pane(short *pane_offset)
{
	short pane_index = first_pane_index + *pane_offset;
	screen_remove_pane_widgets(this);
	current_pane_index = pane_index;
	screen_build_pane_widgets(this);
}

// Initializes a screen with the single menu list supplied by the derived screen.
// load attaches the list when it builds the pane.
// @retail 0x230451 abstract
c_screen_with_menu::c_screen_with_menu(long screen_id, long channel, long window_slot, word user_flags, void *list) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(list)
{
}

/* Builds the menu from a one-pane layout and assigns IDs to the screen and its widgets. */
// @retail 0x23047e
void c_screen_with_menu::load(void *parameters)
{
	/* Nothing here uses the result. The lookup still records the screen ID if it has no definition. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		NULL,
		1,
		{
			{ 0, NULL, (c_ui_item_list *)list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}
