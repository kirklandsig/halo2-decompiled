// @flags /O1 /Oi /arch:SSE /Gr
// The windows that show the menus. A window (c_channel_window) opens a screen, lets the old one close behind it,
// draws both and hands input to the widget with focus. Widgets are screens and their controls.
// Start at c_channel_window::update and c_channel_window::render.
// The classes after it are the kinds of window that do more: the background of the main menu, the menus with their
// history of earlier screens, the priority dialog, and the online menu with its prompt and the notices of new
// messages. The drawing of a screen's widgets, back to front, and the blur behind them stand at the end.

#include "screen_transition.h"
#include "base_definitions.h"
#include <xtl.h>
#include <new>
#include <string.h>
#include <stdlib.h>
#include "window_channels.h"
#include "settings_and_options_screens.h"
#include "globals.h"
#include "player_slot_sign_in.h"
#include "online_tasks.h"
#include "window_manager.h"
#include "ui_definition.h"
#include "session_lobby.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "screen_widget_core.h"
#include "ui_heap_release_block.h"
#include "render_filters_and_visibility.h"
#include "render_targets.h"
#include "screen_ids.h"
#include "window_manager_variables.h"
#include "port_differences.h"

// The shell mode is the type of the loaded map (e_map_type), or NONE without one. In the window manager it is called
// map_type. The three depths limit which widgets are drawn (channel_window_draw_screen).
// In the PC version these are fields of the window manager (window_manager_variables.h).
CONSOLE_ONLY(char g_window_manager_shell_mode;)
CONSOLE_ONLY(real g_window_manager_near_depth;)
CONSOLE_ONLY(real g_window_manager_reference_depth;)
CONSOLE_ONLY(real g_window_manager_far_depth;)
CHECK_WINDOW_MANAGER_VARIABLES

// noinline keeps the blur a function of its own, as in the original.
__declspec(noinline) void channel_window_blur_background(real fade);
void channel_window_load_menu_background(c_channel_window *window);
void channel_window_draw_screen(c_ui_screen *screen, long screen_rect_address);

// Rounds a tint channel to an integer with the current floating-point rounding mode.
#define REAL_TO_LONG(x, result) __asm { fld x } __asm { fistp result }

enum
{
	k_screen_no_flags = 0,
	k_screen_no_users = 0,
	k_empty_focus_byte = 0xff // Filling a saved focus with this byte sets its fields to NONE.
};

// Makes an empty window with the shared index. window_manager_initialize assigns controller indices
// to the personal menu, submenu and dialog windows. The other windows keep the shared index.
// @retail 0x234e43
c_channel_window::c_channel_window() :
	controller_slot_index(k_window_channel_shared_window),
	current(0),
	next(0),
	previous(0),
	focus(0)
{
}

// Forgets the screens, the request and the focus without freeing anything.
// @retail 0x234e64
void c_channel_window::clear()
{
	current = 0;
	next = 0;
	memset(&request, 0, sizeof(request));
	previous = 0;
	focus = 0;
}

// Closes the window. Each kind of window runs its own dispose, since the call is virtual.
// @retail 0x234dc7
void c_channel_window::reset()
{
	dispose();
}

// Releases all three screens, including any waiting to open or still closing.
// @retail 0x234e81
void c_channel_window::dispose()
{
	if (current)
	{
		window_manager_remove_screen(current);
		current = 0;
	}
	if (next)
	{
		window_manager_remove_screen(next);
		next = 0;
	}
	if (previous)
	{
		window_manager_remove_screen(previous);
		previous = 0;
	}
	focus = 0;
}

// Loads the queued screen, makes it current and updates the widget trees.
// The old screen stays visible while it closes unless another screen replaces it.
// Going back reverses the transitions and tries to restore the saved focus.
// @retail 0x234ebc
void c_channel_window::update()
{
	if (next)
	{
		bool is_returning = TEST_FIELD_BIT(request.is_return);
		next->before_load();
		next->set_focus(true);
		next->load(&request);
		next->on_loaded();
		if (is_returning)
		{
			next->widget_start_animation(_widget_animation_open_on_return);
			next->restore_focus(&request.saved_focus);
		}
		else
		{
			next->widget_start_animation(_widget_animation_open);
		}

		// Only one closing screen can stay visible behind the new one.
		if (current)
		{
			if (previous)
				window_manager_remove_screen(previous);
			// go_back_by can leave the current screen in previous too. Removing it then clears both.
			if (current)
			{
				previous = current;
				if (is_returning)
					current->widget_start_animation(_widget_animation_close_on_return);
				else
					current->widget_start_animation(_widget_animation_close);
			}
		}
		current = next;
		next = 0;
		if (!current->has_focus_in_subtree())
			current->set_focus(true);
	}

	if (next)
		next->update_tree();
	if (current)
		current->update_tree();
	if (previous)
		previous->update_tree();
}

enum
{
	// During play the current screen with this ID contributes to the tint only if screen_has_underlying_window
	// returns true for it.
	// No entry in e_menu_screen has this number.
	k_screen_id_untinted_when_alone = 0xd4,
	k_default_tint_rgb = 0xf
};
#define k_default_tint_alpha 191.25

// Draws the window's screens back to front into the rectangle at screen_rect_address. The combined fade of the
// screens controls the tint and the blur of what is behind them.
// The animated picture of the campaign loading screen hides the widgets but keeps these effects.
// Campaign and multiplayer omit blur.
// @retail 0x234f8c
void c_channel_window::render(long screen_rect_address)
{
	s_ui_globals_definition *globals = ui_definition_get();
	bool blur = false;
	real fade = 0.f;
	short map_type = g_window_manager_shell_mode;

	// Include screens still opening or closing.
	if (previous && screen_has_underlying_window(previous))
	{
		fade = screen_get_fade(previous);
		blur = true;
	}
	if (current && screen_has_underlying_window(current))
	{
		fade += screen_get_fade(current);
		blur = true;
	}
	if (next && screen_has_underlying_window(next))
	{
		fade += screen_get_fade(next);
		blur = true;
	}

	/* During play the current screen can tint the view even with no window behind it, and nothing is blurred.
	   The map type is widened once and read through a pointer to match the original's code. */
	bool tint = blur;
	long widened_map_type = map_type;
	long const *map_type_reference = &widened_map_type;
	if (*map_type_reference >= _map_type_campaign && *map_type_reference <= _map_type_multiplayer)
	{
		if (!tint && current)
		{
			fade += screen_get_fade(current);
			tint = current->screen_id != k_screen_id_untinted_when_alone;
		}
		blur = false;
	}

	if (fade < 0.f)
		fade = 0.f;
	else if (fade > 1.f)
		fade = 1.f;

	// Fade only the alpha channel of the interface tint.
	dword color;
	if (globals)
	{
		long alpha, red, green, blue;
		real channel_value;
		channel_value = globals->tint.alpha * fade * k_ui_color_channel_scale;
		REAL_TO_LONG(channel_value, alpha);
		channel_value = globals->tint.red * k_ui_color_channel_scale;
		REAL_TO_LONG(channel_value, red);
		channel_value = globals->tint.green * k_ui_color_channel_scale;
		REAL_TO_LONG(channel_value, green);
		channel_value = globals->tint.blue * k_ui_color_channel_scale;
		REAL_TO_LONG(channel_value, blue);
		color = (((alpha << k_ui_color_channel_bits | red) << k_ui_color_channel_bits | green)
			<< k_ui_color_channel_bits) | blue;
	}
	else
	{
		/* Without the interface globals, the tint is dark blue at up to 75 percent opacity. */
		long alpha;
		real channel_value = (real)(fade * k_default_tint_alpha);
		REAL_TO_LONG(channel_value, alpha);
		color = alpha << k_ui_alpha_shift | k_default_tint_rgb;
	}

	// Draw the outgoing screen behind the one taking its place.
	// The renderer passes the address of the view rectangle as a long.
	if (tint)
		((c_render_window *)screen_rect_address)->window_fill_background(color);
	if (blur)
		channel_window_blur_background(fade);
	if (previous)
		channel_window_draw_screen(previous, screen_rect_address);
	if (current)
		channel_window_draw_screen(current, screen_rect_address);
	if (next)
		channel_window_draw_screen(next, screen_rect_address);
}

// Makes the screen the next one, with a copy of its request, and frees another that was waiting. Setting the
// same screen again is safe.
// @retail 0x23519d
void c_channel_window::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
{
	if (next == screen)
		next = 0;
	if (next)
	{
		window_manager_remove_screen(next);
		next = 0;
	}
	next = screen;
	// s_screen_request adds no fields of its own, so copying the base record copies the whole request.
	(s_screen_parameters &)request = *new_request;
}

// Starts closing the current screen, as on the way back, unless it is already closing. The window must have one.
// @retail 0x2351d4
void c_channel_window::go_back()
{
	if (!ANIMATION_FLAG(current->animation, _animation_closing_bit))
		current->widget_start_animation(_widget_animation_close_on_return);
}

// Takes the screen out of the window and frees it. The focus is cleared if it was on the screen or in it.
// @retail 0x2351ea
void c_channel_window::remove(c_ui_screen *screen)
{
	if (screen == current)
		current = 0;
	if (screen == next)
		next = 0;
	if (screen == previous)
		previous = 0;
	if (focus && (focus == screen || focus->get_screen() == screen))
		focus = 0;
	if (screen->is_loaded)
		screen->dispose();
	screen->~c_ui_screen();
	user_interface_memory_pool_return_block(screen);
}

// Frees the screens after saving a reload request for the current one, if any.
// Only c_screen_history_window::unload_screens calls this. Nothing in src/ calls that method or reload_screen.
// @retail 0x2352d3
void c_channel_window::unload_screens()
{
	if (current)
	{
		word users = current->user_flags;
		long load = (long)current->get_load_proc();
		long window_slot = current->get_window_slot();
		long channel = current->get_window_channel();
		screen_parameters_initialize(&request, k_screen_reload_type, 0, users, channel,
			window_slot, load);
	}
	dispose();
}

// Queues the screen that unload_screens saved, if there is one, as a fresh request. The screen does not get its old
// focus back. unload_screens saves none, and update tries to restore focus only when the return flag is set.
// @retail 0x23531c
void c_channel_window::reload_screen()
{
	if (request.open_flags == k_screen_reload_type)
	{
		s_screen_request new_request;
		request.open_flags = k_screen_no_flags;
		// build copies the new request's uninitialized focus into the old request, as in the original.
		new_request.build(k_screen_no_flags, &request.saved_focus, request.user_flags, request.channel, request.window_slot,
			(long)request.load);
		c_ui_screen *screen = request.load(&new_request);
		set_next(screen, &new_request);
	}
}

// Input and focus

/* Returns the first widget up the parent chain that accepts this controller, or NULL.
   The starting widget must be nonnull and is checked first. The mask is read as signed, which makes no
   difference for the low four bits, one per controller. */
static __forceinline c_ui_widget *widget_parent_for_user(c_ui_widget *widget, long controller_index)
{
	long user_bit = 1 << controller_index;
	do
	{
		if (user_bit & (short)widget->user_flags)
			break;
		widget = widget->parent;
	}
	while (widget);
	return widget;
}

// Sends an event to the focused widget or the nearest ancestor that accepts this controller's input.
// Returns true if a widget handles it, or false if none accepts the controller or handles the event.
// A window that cannot accept input sends nothing and returns true.
// @retail 0x23515d
bool channel_window_dispatch_event(c_channel_window *window, s_widget_event *event)
{
	if (channel_window_can_accept_input(window))
	{
		c_ui_widget *widget = window->focus;
		if (widget)
		{
			widget = widget_parent_for_user(widget, event->controller_index);
		}
		if (widget)
			return widget->on_event(event);
		return false;
	}
	return true;
}

// Returns true if the focus is in the current screen and that screen is neither opening nor closing.
// @retail 0x235246
bool channel_window_can_accept_input(c_channel_window *window)
{
	bool result = false;
	if (window->focus)
	{
		c_ui_screen *root = window->focus->get_screen();
		if (root && root == window->current && !ANIMATION_FLAG(root->animation, _animation_closing_bit) &&
			!TEST_FIELD_BIT(root->animation.flags.is_opening))
			result = true;
	}
	return result;
}

// Frees the previous screen without waiting for its closing animation.
// @retail 0x2352c0
void channel_window_release_previous_screen(c_channel_window *window)
{
	if (window->previous)
	{
		window_manager_remove_screen(window->previous);
		window->previous = 0;
	}
}

// Gives the window's focus to a screen or widget, or clears it for NULL. A widget other than a screen
// must belong to the current or next screen.
// @retail 0x23536a
void channel_window_set_focus(c_channel_window *window, c_ui_widget *widget)
{
	if (widget)
	{
		c_ui_screen *root = widget->get_screen();
		if ((!root || root != window->current && root != window->next) && widget->type != _ui_widget_screen)
			return;
	}
	window->focus = widget;
}

// Starts the exit animation on the current screen unless it is already closing.
// @retail 0x23538b
void channel_window_close_current_screen(c_channel_window *window)
{
	c_ui_screen *screen = window->current;
	if (screen && !ANIMATION_FLAG(screen->animation, _animation_closing_bit))
		screen->widget_start_animation(_widget_animation_close);
}

// Menu background

// What the background does behind the screen in front (c_menu_background_window::state).
enum
{
	_menu_background_hidden = 0,
	_menu_background_fades_out,
	_menu_background_fades_in,
	_menu_background_shown
};

enum
{
	k_menu_background_transition_milliseconds = 250,
	k_menu_background_play_forward = 1
};

// Makes the background window with no state chosen yet and a fade of a quarter of a second.
// @retail 0x234c64
c_menu_background_window::c_menu_background_window()
{
	state = NONE;
	transition_time = k_menu_background_transition_milliseconds;
	memset(&transition_keys, 0, sizeof(transition_keys));
}

// Forgets the fade and the screens without freeing anything.
// @retail 0x234c8b
void c_menu_background_window::clear()
{
	memset(&transition_keys, 0, sizeof(transition_keys));
	state = NONE;
	c_channel_window::clear();
}

// Resets the fade on every map and loads the background only on the main menu map.
// @retail 0x234ca4
void c_menu_background_window::prepare_for_map()
{
	channel_window_load_menu_background(this);
	state = NONE;
}

// Frees the screens and forgets the fade.
// @retail 0x234cb3
void c_menu_background_window::dispose()
{
	c_channel_window::dispose();
	memset(&transition_keys, 0, sizeof(transition_keys));
	state = NONE;
}

// Shows, hides or fades the background according to the screen with focus in the shared menu window.
// Loads the background first if the main menu has none. Then updates the background's widgets.
// @retail 0x234ccd
void c_menu_background_window::update()
{
	if (g_window_manager_shell_mode == _map_type_main_menu && !current)
	{
		channel_window_load_menu_background(this);
	}

	c_ui_screen *screen = current;
	if (screen)
	{
		// No focus and the title screen both hide the background.
		long new_state;
		long focused_screen_id = window_manager_focused_screen_id();
		switch (focused_screen_id)
		{
		case NONE:
		case _screen_title:
			new_state = _menu_background_hidden;
			break;
		case _screen_top_menu:
			new_state = _menu_background_fades_out;
			break;
		case _screen_level_select:
		case _screen_options_menu:
		case _screen_signin:
		case _screen_xbox_live_menu:
			new_state = _menu_background_fades_in;
			break;
		default:
			new_state = _menu_background_shown;
			break;
		}

		// A new fade starts at the previous target opacity even midfade. NONE counts as hidden.
		if (state != new_state)
		{
			real target_opacity;
			switch (new_state)
			{
			case _menu_background_hidden:
				start_opacity = 0.f;
				target_opacity = 0.f;
				break;
			case _menu_background_fades_out:
				if (state >= _menu_background_fades_out)
				{
					start_opacity = 1.f;
					target_opacity = 0.f;
				}
				else
				{
					start_opacity = 0.f;
					target_opacity = 0.f;
				}
				break;
			case _menu_background_fades_in:
				if (!(state >= _menu_background_fades_in))
				{
					start_opacity = 0.f;
					target_opacity = 1.f;
				}
				else
				{
					start_opacity = 1.f;
					target_opacity = 1.f;
				}
				break;
			case _menu_background_shown:
				start_opacity = 1.f;
				target_opacity = 1.f;
				break;
			default:
				start_opacity = 0.f;
				target_opacity = 0.f;
				break;
			}

			// The idle animation interpolates between the two opacities.
			end_opacity = target_opacity;
			screen->widget_start_animation(_widget_animation_idle);
			state = new_state;
		}
	}

	// Advance the animation with the rest of the widget tree.
	c_channel_window::update();
}

// Prepares the background for this map without a saved request.
// @retail 0x234dcc
void c_menu_background_window::reload_screen()
{
	prepare_for_map();
}

// Creates and builds the background screen in the main menu. It becomes the current
// screen at once, without an opening animation.
// @retail 0x234dd1
void channel_window_load_menu_background(c_channel_window *window)
{
	s_screen_request request;

	request.open_flags = k_screen_no_flags;
	request.user_flags = k_screen_no_users;
	request.channel = _window_channel_background;
	request.window_slot = k_window_channel_shared_window;
	memset(&request.saved_focus, NONE, sizeof(request.saved_focus));
	request.load = 0;
	if (g_window_manager_shell_mode == _map_type_main_menu)
	{
		request.load = main_menu_background_screen_load;
		if (request.load)
		{
			window->current = request.load(&request);
			window->current->load(&request);
		}
	}
}

// Screen history

// Makes a window with an empty history. Going back from its last screen does nothing,
// since nothing in the game sets closes_when_history_empty.
// @retail 0x23546b
c_screen_history_window::c_screen_history_window()
{
	history = 0;
	closes_when_history_empty = false;
	preserves_history = false;
}

// Creates a menu window with an empty screen history.
// The history window's constructor does all the work.
// @retail 0x234e33
c_menu_window::c_menu_window()
{
}

// Forgets the history and the screens without freeing anything.
// @retail 0x235486
void c_screen_history_window::clear()
{
	history = 0;
	c_channel_window::clear();
}

// Takes the latest request out of the history, which must not be empty.
// @retail 0x235626
void channel_window_pop_request(c_screen_history_window *window, s_screen_parameters *request)
{
	s_history_entry *entry = window->history;
	*request = entry->request;
	window->history = entry->next;
	user_interface_memory_pool_return_block(entry);
}

// Frees every request in the history.
// @retail 0x235647
void channel_window_clear_history(c_screen_history_window *window)
{
	s_screen_request request;
	while (window->history)
		channel_window_pop_request(window, &request);
}

// Pushes a request onto the history if allocation succeeds. go_back_to_screen finds the entry by its screen ID.
// The return itself calls the loader in the request.
// @retail 0x2355ed
void channel_window_push_request(c_screen_history_window *window, s_screen_parameters *request, long screen_id)
{
	s_history_entry *entry = new (user_interface_memory_allocate(sizeof(s_history_entry))) s_history_entry;
	if (entry)
	{
		(s_screen_parameters &)entry->request = *request;
		entry->next = window->history;
		entry->screen_id = screen_id;
		window->history = entry;
	}
}

// Frees the screens and clears the history unless unload_screens asked to keep it.
// @retail 0x23548f
void c_screen_history_window::dispose()
{
	if (!preserves_history)
		channel_window_clear_history(this);
	c_channel_window::dispose();
	preserves_history = false;
}

// Queues the next screen and tries to save the current screen's request and focus for a return.
// A request that skips or clears history saves nothing. Clearing history also drops all earlier entries.
// @retail 0x2354aa
void c_screen_history_window::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
{
	if (current && !(new_request->open_flags & (k_screen_skips_history_flag | k_screen_clears_history_flag)))
	{
		c_ui_screen *active = current;
		{
			s_screen_request previous_request;
			word users = active->user_flags;
			screen_load_proc load = active->get_load_proc();
			long window_slot = active->get_window_slot();
			long channel = active->get_window_channel();
			screen_parameters_initialize(&previous_request, k_screen_skips_history_flag, 0,
				users, channel, window_slot, (long)load);
			active->save_focus(&previous_request.saved_focus);
			channel_window_push_request(this, &previous_request, active->screen_id);
		}
	}
	if (new_request->open_flags & k_screen_clears_history_flag)
		channel_window_clear_history(this);
	c_channel_window::set_next(screen, new_request);
}

// Tries to go back one screen.
// @retail 0x235537
void c_screen_history_window::go_back()
{
	go_back_by(1);
}

// Goes back count screens, treating counts below one as one. The saved loader queues the destination
// without saving the screen it replaces. Popped entries are lost even if loading fails.
// If history runs out, the current screen starts closing only if closes_when_history_empty is set.
// @retail 0x23553f
void c_screen_history_window::go_back_by(short count)
{
	s_screen_request request;

	if (count > 1)
	{
		long to_skip = (word)(count - 1);
		do
		{
			if (history)
				channel_window_pop_request(this, &request);
		}
		while (--to_skip);
	}
	if (history)
	{
		channel_window_pop_request(this, &request);
		request.open_flags |= k_screen_is_return_flag | k_screen_skips_history_flag;
		request.load(&request);
	}
	else if (closes_when_history_empty && current)
	{
		if (previous)
		{
			window_manager_remove_screen(previous);
			previous = 0;
		}
		if (current)
		{
			// Nothing replaces the closing screen, so it is both current and previous until it is freed.
			previous = current;
			current->widget_start_animation(_widget_animation_close_on_return);
		}
	}
}

// Tries to reopen the nearest history entry with the requested ID.
// Returns how many screens back the entry is, even if loading fails. Returns 0 if there is no match.
// @retail 0x2355bd
short c_screen_history_window::go_back_to_screen(long screen_id)
{
	short steps = 1;
	s_history_entry *entry;
	for (entry = history; entry; entry = entry->next, steps++)
	{
		if (entry->screen_id == screen_id)
			break;
	}
	if (entry)
		go_back_by(steps);
	else
		steps = 0;
	return steps;
}

// Frees the screens but keeps the history and a request for the current screen.
// @retail 0x235661
void c_screen_history_window::unload_screens()
{
	preserves_history = true;
	c_channel_window::unload_screens();
}

// Priority dialogs, including the prompt to reconnect a controller. The keyframes of the background fade and the
// constructor of the dialog windows follow them.

// Creates the priority dialog window and clears both unused words.
// The second clear changes nothing and stands to match the original's code.
// @retail 0x235795
c_priority_dialog_window::c_priority_dialog_window()
{
	memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
	memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
}

// Updates the priority dialog's screens. A nonzero state would clear both words first.
// Nothing in the game sets that state to a nonzero value.
// @retail 0x2357b6
void c_priority_dialog_window::update()
{
	if (unused_dialog_state)
		memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
	c_channel_window::update();
}

// The background's fade keys and the dialog window

// Returns the keyframes of the main menu background fade and gives its duration, direction and frame count.
// Any animation index except NONE plays the opacity keys forward. NONE gives no keyframes.
// @retail 0x234d9e
void *c_menu_background_window::get_transition(short index, long *cycle_time, short *direction, short *frame_count)
{
	void *result = 0;

	if (index == NONE)
	{
		*cycle_time = 0;
		*direction = 0;
		*frame_count = 0;
	}
	else
	{
		*cycle_time = transition_time;
		*direction = k_menu_background_play_forward;
		*frame_count = (short)NUMBEROF(transition_keys);
		result = &transition_keys;
	}
	return result;
}

// Creates an empty window for dialogs and online tasks.
// The base window's constructor does all the work.
// @retail 0x2357c9
c_dialog_window::c_dialog_window()
{
}

// Online prompt and notices
// The prompt shows that the online menu is available. A notice names the sender of a new message if known.

enum
{
	k_notification_poll_milliseconds = 1000,
	k_notification_show_milliseconds = 5000
};

/* The frame of the notice's icon for each e_notification_type. Types not listed here show the message frame. */
enum
{
	_notification_frame_friend_request = 1,
	_notification_frame_message = 6,
	_notification_frame_game_invite = 0x12
};

// Makes the online menu's window without a prompt, a notice or messages.
// @retail 0x2357d9
c_online_menu_window::c_online_menu_window()
{
	online_prompt_screen = 0;
	notification_screen = 0;
	last_poll_time = 0;
	memset(slots, 0, sizeof(slots));
}

// Frees the prompt for the online menu, if it is up.
// @retail 0x235906
void channel_window_hide_online_prompt(c_online_menu_window *window)
{
	if (window->online_prompt_screen)
	{
		window->remove(window->online_prompt_screen);
		window->online_prompt_screen = 0;
	}
}

// Frees the notification screen, if it is up, and with it forgets the messages of all controllers and the time of
// the last poll.
// @retail 0x2359a9
void channel_window_clear_notifications(c_online_menu_window *window)
{
	if (window->notification_screen)
	{
		window->remove(window->notification_screen);
		memset(window->slots, 0, sizeof(window->slots));
		window->notification_screen = 0;
		window->last_poll_time = 0;
	}
}

// Returns the controller slot after index, or NONE after the last. It is a helper of its own to match the original's
// code.
static inline long notification_slot_next(long index)
{
	long result = NONE;

	if (index >= 0 && index < k_local_player_limit - 1)
		result = index + 1;
	return result;
}

/* Returns the name of the message's sender, or an empty string for a missing message. */
inline char const *message_entry_get_name(s_online_message_entry const *entry)
{
	char const *name = "";

	if (entry)
	{
		name = entry->name;
	}
	return name;
}

/* Opens a notice for the slot's message unless one is already open.
   Uses the sender's name if present and selects an icon by message type. */
// @retail 0x23591a
void channel_window_show_notification(c_online_menu_window *window, long index)
{
	if (!window->notification_screen)
	{
		s_screen_request request;

		request.open_flags = k_screen_no_flags;
		request.user_flags = k_screen_no_users;
		request.channel = _window_channel_online_menu;
		request.window_slot = k_window_channel_shared_window;
		memset(&request.saved_focus, k_empty_focus_byte, sizeof(request.saved_focus));
		request.load = notification_screen_load;
		window->notification_screen = notification_screen_load(&request);
		if (window->notification_screen)
		{
			s_online_message_entry *entry = &window->slots[index].message.entry;
			short icon_frame;

			window->notification_screen->start_animation(_widget_animation_open);
			// The loader returns the new c_notification_screen through its screen base class.
			((c_notification_screen *)window->notification_screen)->set_text(message_entry_get_name(entry));
			icon_frame = _notification_frame_message;
			switch (window->slots[index].message.type)
			{
			case _notification_type_friend_request:
				icon_frame = _notification_frame_friend_request;
				break;
			case _notification_type_game_invite:
				icon_frame = _notification_frame_game_invite;
				break;
			}
			((c_notification_screen *)window->notification_screen)->set_bitmap(icon_frame);
		}
	}
}

// Shows a notice for the first controller slot with a nonzero deadline and removes it once all deadlines have passed.
// The notice keeps the message it opened with. The update that opens it does not check whether the deadline has passed.
// @retail 0x235abc
void channel_window_update_notification(c_online_menu_window *window)
{
	if (window->notification_screen)
	{
		dword now = g_window_manager_time_ms;
		long index = 0;

		do
		{
			s_notification_slot *slot = &window->slots[index];

			if (slot->display_deadline_ms)
			{
				if (slot->display_deadline_ms >= now)
				{
					window->notification_screen->update_tree();
					return;
				}
				slot->display_deadline_ms = 0;
			}
			index = notification_slot_next(index);
		}
		while (index != NONE);
		channel_window_clear_notifications(window);
	}
	else
	{
		long index = 0;

		do
		{
			if (window->slots[index].display_deadline_ms)
			{
				channel_window_show_notification(window, index);
				if (window->notification_screen)
					window->notification_screen->update_tree();
				return;
			}
			index = notification_slot_next(index);
		}
		while (index != NONE);
	}
}

// Frees the prompt, the notice and the screens.
// @retail 0x235801
void c_online_menu_window::dispose()
{
	channel_window_hide_online_prompt(this);
	channel_window_clear_notifications(this);
	c_channel_window::dispose();
}

// Loads the prompt for the online menu, for all users who are online, and starts its opening animation.
// @retail 0x2358c3
void channel_window_show_online_prompt(c_online_menu_window *window)
{
	s_screen_request request;
	screen_parameters_initialize(&request, k_screen_no_flags, 0, player_slots_online_mask(),
		_window_channel_online_menu, k_window_channel_shared_window, (long)online_menu_prompt_screen_load);
	c_ui_screen *screen = request.load(&request);
	window->online_prompt_screen = screen;
	if (screen)
		screen->widget_start_animation(_widget_animation_open);
}

// Shows and updates the online menu prompt while logged on and hides it otherwise.
// A current or queued screen in the online menu's window, the campaign loading picture, player registration
// or match startup also hides it. A previous screen still closing does not hide it by itself.
// @retail 0x23586f
void channel_window_update_online_prompt(c_online_menu_window *window)
{
	if (!channel_window_has_screen(window) && online_is_logged_on() && !g_screen_transition.state.running &&
		session_matchmaking_get_stage() != _matchmaking_stage_match_ready &&
		session_matchmaking_get_stage() != _matchmaking_stage_starting)
	{
		if (!window->online_prompt_screen)
		{
			channel_window_show_online_prompt(window);
			if (!window->online_prompt_screen)
				return;
		}
		window->online_prompt_screen->update_tree();
		return;
	}
	channel_window_hide_online_prompt(window);
}

/* Polls the service for messages while logged on, normally at least a second apart. Each notification
   sets the pending and unread flags. Each controller keeps the newest message by send time.
   The first empty poll with a pending message and no active timer starts the five-second display timer.
   Removing the notice resets the last poll time to zero, so the next update can poll immediately. */
// @retail 0x2359ce
void channel_window_poll_notifications(c_online_menu_window *window)
{
	if (online_is_logged_on())
	{
		dword now = g_window_manager_time_ms;

		if (now - window->last_poll_time >= k_notification_poll_milliseconds)
		{
			long index = 0;

			// Each poll takes at most one message per online controller. Guests receive none.
			do
			{
				if (TEST_FIELD_BIT(g_player_slots[index].live))
				{
					s_notification_message message;

					if (online_notification_receive(index, &message))
					{
						// The two halves of each send time have the layout of a FILETIME.
						// A result of 1 means that the new message was sent later than the one kept.
						if (CompareFileTime((FILETIME const *)&message.entry.sent_time,
							(FILETIME const *)&window->slots[index].message.entry.sent_time) == 1)
						{
							window->slots[index].message = message;
						}
						window->slots[index].has_pending_message = true;
						// Only the full slot view names the unread message flag.
						((s_player_slot_view *)g_player_slots)[index].has_new_messages = true;
					}
					// Wait for a poll with no new message before starting the display timer.
					else if (window->slots[index].has_pending_message && !window->slots[index].display_deadline_ms)
					{
						window->slots[index].display_deadline_ms = g_window_manager_time_ms + k_notification_show_milliseconds;
						window->slots[index].has_pending_message = false;
					}
				}
				index = next_controller_index(index);
			}
			while (index != NONE);
			window->last_poll_time = now;
		}
	}
}

// Updates the prompt in the main menu, polls for messages, then updates the notice and the screens.
// @retail 0x235816
void c_online_menu_window::update()
{
	if (g_window_manager_shell_mode == _map_type_main_menu)
		channel_window_update_online_prompt(this);
	channel_window_poll_notifications(this);
	channel_window_update_notification(this);
	c_channel_window::update();
}

// Draws the online menu with the prompt and the notice in front of it.
// @retail 0x23583e
void c_online_menu_window::render(long screen_rect_address)
{
	c_channel_window::render(screen_rect_address);
	if (online_prompt_screen)
		channel_window_draw_screen(online_prompt_screen, screen_rect_address);
	if (notification_screen)
		channel_window_draw_screen(notification_screen, screen_rect_address);
}

// Widget drawing order

enum { k_drawn_widget_limit = 256 };

/* Maximum depth difference ignored when comparing two widgets. */
#define k_widget_depth_tolerance 0.001f

// Appends visible widgets to the draw list. A hidden parent hides its subtree.
// Children get space before their parent when the list fills up.
// @retail 0x23566a
void __stdcall screen_collect_visible_widgets(c_ui_widget *widget, s_screen_sort_entry *entries, long *count)
{
	if (widget->can_render())
	{
		for (c_ui_widget *child = widget->child; child; child = child->next)
			screen_collect_visible_widgets(child, entries, count);
		if (*count < k_drawn_widget_limit)
		{
			entries[*count].widget = widget;
			entries[*count].depth = widget->get_depth();
			entries[*count].layer = widget->layer;
			(*count)++;
		}
	}
}

// Compares widgets for qsort, far to near. Within the depth tolerance, lower layers come
// first and ties go to the higher widget type.
// @retail 0x2356d8
int __cdecl screen_compare_widget_depth(void const *first, void const *second)
{
	s_screen_sort_entry const *left = (s_screen_sort_entry const *)first;
	s_screen_sort_entry const *right = (s_screen_sort_entry const *)second;
	int result;
	real difference = left->depth - right->depth;
	real distance = difference >= 0.f ? difference : 0.f - difference;

	if (distance <= k_widget_depth_tolerance)
	{
		if (left->layer > right->layer)
			result = 1;
		else if (left->layer < right->layer)
			result = -1;
		else if (left->widget->type < right->widget->type)
			result = 1;
		else
			result = left->widget->type > right->widget->type ? -1 : 0;
	}
	else if (right->depth > left->depth)
		result = 1;
	else if (left->depth > right->depth)
		result = -1;
	else
		result = 0;
	return result;
}

// Draws the screen's visible widgets back to front, or nothing while the animated picture of the
// campaign loading screen runs (g_screen_transition).
// Collects at most 256 before clipping to the inclusive near and far limits relative to the reference depth.
// @retail 0x2353a5
void channel_window_draw_screen(c_ui_screen *screen, long screen_rect_address)
{
	if (!g_screen_transition.state.running)
	{
		s_screen_sort_entry entries[k_drawn_widget_limit];
		long count = 0;

		screen_collect_visible_widgets(screen, entries, &count);
		if (count > 0)
			qsort(entries, count, sizeof(s_screen_sort_entry), screen_compare_widget_depth);
		screen->before_render((void *)screen_rect_address);

		real nearest = g_window_manager_near_depth - g_window_manager_reference_depth;
		real farthest = g_window_manager_far_depth - g_window_manager_reference_depth;
		for (long i = 0; i < count; i++)
		{
			if (entries[i].depth >= nearest && farthest >= entries[i].depth)
				entries[i].widget->render(screen_rect_address);
		}
		screen->after_render((void *)screen_rect_address);
	}
}

#define k_window_blur_passes 3.75f
#define k_window_blur_brightness_weight 0.25f

// Blurs the image behind the screens according to the fade. At full fade the filter receives 3.75 and runs
// four passes with the last pass at three quarters of its usual sampling distance.
// The passes alternate between the frame buffer and the offscreen target, leaving the result in the frame buffer.
// @retail 0x235756
void channel_window_blur_background(real fade)
{
	render_filter_blur(_render_target_frame_buffer, fade * k_window_blur_passes, 1.f, 1.f,
		_render_target_offscreen, NONE, _render_target_frame_buffer, k_configure_blur_shader,
		k_blur_window_only, k_window_blur_brightness_weight, 0.f);
}
