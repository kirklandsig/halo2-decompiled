// @flags /O1 /Oi /arch:SSE /Gr
// Each menu window (c_window_channel) opens and closes screens in a shared or per-controller slot.
// Widgets are screens and their controls. Outside opening and closing animations, input goes to
// the focused widget or the first parent that accepts the controller.
// Derived classes add the background, menu history, priority dialog, online menu prompt and notices.
// Rendering draws widgets back to front and takes the drawing rectangle's address as a long named window.
// Start at c_window_channel::update and c_window_channel::render.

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

// In the PC version these are fields of the window manager (window_manager_variables.h).
CONSOLE_ONLY(char g_window_manager_shell_mode;)
CONSOLE_ONLY(real g_window_manager_near_depth;)
CONSOLE_ONLY(real g_window_manager_reference_depth;)
CONSOLE_ONLY(real g_window_manager_far_depth;)
CHECK_WINDOW_MANAGER_VARIABLES

// noinline keeps the blur a function of its own, as in the original.
__declspec(noinline) void window_channel_blur_background(real fade);
void window_channel_load_menu_background(c_window_channel *channel);
void window_channel_draw_screen(c_ui_screen *screen, long window);

// Round the tint channels to integers with the current floating-point rounding mode.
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
c_window_channel::c_window_channel() :
	controller_slot_index(k_window_channel_shared_window),
	current(0),
	next(0),
	previous(0),
	focus(0)
{
}

// Forgets the screens, the request and the focus without freeing anything.
// @retail 0x234e64
void c_window_channel::clear()
{
	current = 0;
	next = 0;
	memset(&request, 0, sizeof(request));
	previous = 0;
	focus = 0;
}

// Closes the window. Each kind of window runs its own dispose, since the call is virtual.
// @retail 0x234dc7
void c_window_channel::reset()
{
	dispose();
}

// Releases all three screens, including any waiting to open or still closing.
// @retail 0x234e81
void c_window_channel::dispose()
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
void c_window_channel::update()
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
			// The request stores the three focus fields as an array of dwords.
			next->restore_focus((s_screen_focus *)request.id);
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
	// During play the current screen with this ID tints the view only when another window lies behind.
	// No entry in e_screen_id has this number.
	k_screen_id_untinted_when_alone = 0xd4,
	k_default_tint_rgb = 0xf
};
#define k_default_tint_alpha 191.25

// Draws the window's screens back to front. Their combined fade controls the tint and blur.
// The animated picture of the campaign loading screen hides the widgets but keeps these effects.
// Campaign and multiplayer omit blur.
// @retail 0x234f8c
void c_window_channel::render(long window)
{
	s_ui_globals_definition *globals = ui_definition_get();
	bool blur = false;
	real fade = 0.f;
	short mode = g_window_manager_shell_mode;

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
	   The mode is widened once and read through a pointer to match the original's code. */
	bool tint = blur;
	long widened_mode = mode;
	long const *mode_reference = &widened_mode;
	if (*mode_reference >= _map_type_campaign && *mode_reference <= _map_type_multiplayer)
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
		((c_render_window *)window)->window_fill_background(color);
	if (blur)
		window_channel_blur_background(fade);
	if (previous)
		window_channel_draw_screen(previous, window);
	if (current)
		window_channel_draw_screen(current, window);
	if (next)
		window_channel_draw_screen(next, window);
}

// Makes the screen the next one, with a copy of its request, and frees another that was waiting. Setting the
// same screen again is safe.
// @retail 0x23519d
void c_window_channel::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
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
void c_window_channel::go_back()
{
	if (!ANIMATION_FLAG(current->animation, _animation_closing_bit))
		current->widget_start_animation(_widget_animation_close_on_return);
}

// Takes the screen out of the window and frees it. The focus is cleared if it was on the screen or in it.
// @retail 0x2351ea
void c_window_channel::remove(c_ui_screen *screen)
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
// Nothing in src/ calls this method or reload_screen.
// @retail 0x2352d3
void c_window_channel::unload_screens()
{
	if (current)
	{
		word users = current->user_flags;
		long load = (long)current->get_load_proc();
		long window_slot = current->get_window_slot();
		long channel = current->get_channel();
		screen_parameters_initialize(&request, k_screen_reload_type, 0, users, channel,
			window_slot, load);
	}
	dispose();
}

// Queues the screen that unload_screens saved, if there is one, as a fresh request. build writes to saved_focus_out
// and does not read it, so the screen does not get its old focus back as on a return through the history.
// @retail 0x23531c
void c_window_channel::reload_screen()
{
	if (request.open_flags == k_screen_reload_type)
	{
		s_screen_request new_request;
		request.open_flags = k_screen_no_flags;
		// build copies the new request's uninitialized focus into the old request, as in the original.
		new_request.build(k_screen_no_flags, request.id, request.user_flags, request.channel, request.window_slot,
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
bool window_channel_dispatch_event(c_window_channel *channel, s_widget_event *event)
{
	if (window_channel_can_accept_input(channel))
	{
		c_ui_widget *widget = channel->focus;
		if (widget)
		{
			widget = widget_parent_for_user(widget, event->controller_index);
		}
		if (widget)
			return widget->handle_event(event);
		return false;
	}
	return true;
}

// Returns true if the focus is in the current screen and that screen is neither opening nor closing.
// @retail 0x235246
bool window_channel_can_accept_input(c_window_channel *channel)
{
	bool result = false;
	if (channel->focus)
	{
		c_ui_screen *root = channel->focus->get_screen();
		if (root && root == channel->current && !ANIMATION_FLAG(root->animation, _animation_closing_bit) &&
			!TEST_FIELD_BIT(root->animation.flags.is_opening))
			result = true;
	}
	return result;
}

// Frees the previous screen without waiting for its closing animation.
// @retail 0x2352c0
void window_channel_release_previous_screen(c_window_channel *channel)
{
	if (channel->previous)
	{
		window_manager_remove_screen(channel->previous);
		channel->previous = 0;
	}
}

// Gives the window's focus to a screen or widget, or clears it for NULL. A widget other than a screen
// must belong to the current or next screen.
// @retail 0x23536a
void window_channel_set_focus(c_window_channel *channel, c_ui_widget *widget)
{
	if (widget)
	{
		c_ui_screen *root = widget->get_screen();
		if ((!root || root != channel->current && root != channel->next) && widget->type != _ui_widget_screen)
			return;
	}
	channel->focus = widget;
}

// Starts the exit animation on the current screen unless it is already closing.
// @retail 0x23538b
void window_channel_close_current_screen(c_window_channel *channel)
{
	c_ui_screen *screen = channel->current;
	if (screen && !ANIMATION_FLAG(screen->animation, _animation_closing_bit))
		screen->widget_start_animation(_widget_animation_close);
}

// Menu background

// What the background does behind the screen in front (c_menu_background_channel::state).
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
c_menu_background_channel::c_menu_background_channel()
{
	state = NONE;
	transition_time = k_menu_background_transition_milliseconds;
	memset(&transition_keys, 0, sizeof(transition_keys));
}

// Forgets the fade and the screens without freeing anything.
// @retail 0x234c8b
void c_menu_background_channel::clear()
{
	memset(&transition_keys, 0, sizeof(transition_keys));
	state = NONE;
	c_window_channel::clear();
}

// Resets the fade on every map and loads the background only on the main menu map.
// @retail 0x234ca4
void c_menu_background_channel::prepare_for_map()
{
	window_channel_load_menu_background(this);
	state = NONE;
}

// Frees the screens and forgets the fade.
// @retail 0x234cb3
void c_menu_background_channel::dispose()
{
	c_window_channel::dispose();
	memset(&transition_keys, 0, sizeof(transition_keys));
	state = NONE;
}

// Shows, hides or fades the background according to the screen with focus in the shared menu window.
// Loads the background first if the main menu has none. Then updates the background's widgets.
// @retail 0x234ccd
void c_menu_background_channel::update()
{
	if (g_window_manager_shell_mode == _map_type_main_menu && !current)
	{
		window_channel_load_menu_background(this);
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
	c_window_channel::update();
}

// Prepares the background for this map without a saved request.
// @retail 0x234dcc
void c_menu_background_channel::reload_screen()
{
	prepare_for_map();
}

// Creates and builds the background screen in the main menu. It becomes the current
// screen at once, without an opening animation.
// @retail 0x234dd1
void window_channel_load_menu_background(c_window_channel *channel)
{
	s_screen_request request;

	request.open_flags = k_screen_no_flags;
	request.user_flags = k_screen_no_users;
	request.channel = _window_channel_background;
	request.window_slot = k_window_channel_shared_window;
	memset(&request.id, NONE, sizeof(request.id));
	request.load = 0;
	if (g_window_manager_shell_mode == _map_type_main_menu)
	{
		request.load = main_menu_background_screen_load;
		if (request.load)
		{
			channel->current = request.load(&request);
			channel->current->load(&request);
		}
	}
}

// Screen history

// Makes a window with an empty history. Going back from its last screen does nothing,
// since nothing in the game sets closes_when_history_empty.
// @retail 0x23546b
c_screen_history_channel::c_screen_history_channel()
{
	queue = 0;
	closes_when_history_empty = false;
	preserves_history = false;
}

// Creates a menu window with an empty screen history.
// The history window's constructor does all the work.
// @retail 0x234e33
c_menu_window_channel::c_menu_window_channel()
{
}

// Forgets the history and the screens without freeing anything.
// @retail 0x235486
void c_screen_history_channel::clear()
{
	queue = 0;
	c_window_channel::clear();
}

// Takes the latest request out of the history, which must not be empty.
// @retail 0x235626
void window_channel_pop_request(c_screen_history_channel *channel, s_screen_parameters *request)
{
	s_queued_request *queued = channel->queue;
	*request = queued->request;
	channel->queue = queued->next;
	user_interface_memory_pool_return_block(queued);
}

// Frees every request in the history.
// @retail 0x235647
void window_channel_clear_history(c_screen_history_channel *channel)
{
	s_screen_request request;
	while (channel->queue)
		window_channel_pop_request(channel, &request);
}

// Pushes a request onto the history if allocation succeeds. The screen ID gives the return destination.
// @retail 0x2355ed
void window_channel_push_request(c_screen_history_channel *channel, s_screen_parameters *request, long screen_id)
{
	s_queued_request *queued = new (user_interface_memory_allocate(sizeof(s_queued_request))) s_queued_request;
	if (queued)
	{
		(s_screen_parameters &)queued->request = *request;
		queued->next = channel->queue;
		queued->screen_id = screen_id;
		channel->queue = queued;
	}
}

// Frees the screens and clears the history unless unload_screens asked to keep it.
// @retail 0x23548f
void c_screen_history_channel::dispose()
{
	if (!preserves_history)
		window_channel_clear_history(this);
	c_window_channel::dispose();
	preserves_history = false;
}

// Queues the next screen and tries to save the current screen's request and focus for a return.
// A request that skips or clears history saves nothing. Clearing history also drops all earlier entries.
// @retail 0x2354aa
void c_screen_history_channel::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
{
	if (current && !(new_request->open_flags & (k_screen_skips_history_flag | k_screen_clears_history_flag)))
	{
		c_ui_screen *active = current;
		{
			s_screen_request previous_request;
			word users = active->user_flags;
			screen_load_proc load = active->get_load_proc();
			long window_slot = active->get_window_slot();
			long channel = active->get_channel();
			screen_parameters_initialize(&previous_request, k_screen_skips_history_flag, 0,
				users, channel, window_slot, (long)load);
			// The request's id array holds the focused widget ID and the selected list record.
			active->save_focus((s_screen_focus *)previous_request.id);
			window_channel_push_request(this, &previous_request, active->screen_id);
		}
	}
	if (new_request->open_flags & k_screen_clears_history_flag)
		window_channel_clear_history(this);
	c_window_channel::set_next(screen, new_request);
}

// Tries to go back one screen.
// @retail 0x235537
void c_screen_history_channel::go_back()
{
	go_back_by(1);
}

// Goes back count screens, treating counts below one as one. The saved loader queues the destination
// without saving the screen it replaces. Popped entries are lost even if loading fails.
// If history runs out, the current screen starts closing only if closes_when_history_empty is set.
// @retail 0x23553f
void c_screen_history_channel::go_back_by(short count)
{
	s_screen_request request;

	if (count > 1)
	{
		long to_skip = (word)(count - 1);
		do
		{
			if (queue)
				window_channel_pop_request(this, &request);
		}
		while (--to_skip);
	}
	if (queue)
	{
		window_channel_pop_request(this, &request);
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
short c_screen_history_channel::go_back_to_screen(long screen_id)
{
	short index = 1;
	s_queued_request *queued;
	for (queued = queue; queued; queued = queued->next, index++)
	{
		if (queued->screen_id == screen_id)
			break;
	}
	if (queued)
		go_back_by(index);
	else
		index = 0;
	return index;
}

// Frees the screens but keeps the history and a request for the current screen.
// @retail 0x235661
void c_screen_history_channel::unload_screens()
{
	preserves_history = true;
	c_window_channel::unload_screens();
}

// Priority dialogs, including the prompt to reconnect a controller

// Creates the priority dialog window and clears both unused words.
// The second clear changes nothing and stands to match the original's code.
// @retail 0x235795
c_priority_dialog_channel::c_priority_dialog_channel()
{
	memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
	memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
}

// Updates the priority dialog's screens. A nonzero state would clear both words first.
// Nothing in the game sets that state to a nonzero value.
// @retail 0x2357b6
void c_priority_dialog_channel::update()
{
	if (unused_dialog_state)
		memset(&unused_dialog_state, 0, sizeof(unused_dialog_state) + sizeof(unused_dialog_data));
	c_window_channel::update();
}

// The background's fade keys and the dialog window

// Returns the keyframes of the main menu background fade and gives its duration, direction and frame count.
// Any animation index except NONE plays the opacity keys forward. NONE gives no keyframes.
// @retail 0x234d9e
void *c_menu_background_channel::get_transition(short index, long *cycle_time, short *direction, short *frame_count)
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
c_dialog_window_channel::c_dialog_window_channel()
{
}

// Online prompt and notices
// The prompt shows that the online menu is available. A notice names the sender of a new message.

enum
{
	k_notification_poll_milliseconds = 1000,
	k_notification_show_milliseconds = 5000
};

/* The frame of the notice's icon for each e_channel_message_type. Types not listed here show the message frame. */
enum
{
	_notification_frame_friend_request = 1,
	_notification_frame_message = 6,
	_notification_frame_game_invite = 0x12
};

// Makes the online menu's window without a prompt, a notice or messages.
// @retail 0x2357d9
c_online_notification_channel::c_online_notification_channel()
{
	online_prompt_screen = 0;
	notification_screen = 0;
	last_poll_time = 0;
	memset(slots, 0, sizeof(slots));
}

// Frees the prompt for the online menu, if it is up.
// @retail 0x235906
void window_channel_hide_online_prompt(c_online_notification_channel *channel)
{
	if (channel->online_prompt_screen)
	{
		channel->remove(channel->online_prompt_screen);
		channel->online_prompt_screen = 0;
	}
}

// Frees the notification screen, if it is up, and with it forgets the messages of all controllers and the time of
// the last poll.
// @retail 0x2359a9
void window_channel_clear_notifications(c_online_notification_channel *channel)
{
	if (channel->notification_screen)
	{
		channel->remove(channel->notification_screen);
		memset(channel->slots, 0, sizeof(channel->slots));
		channel->notification_screen = 0;
		channel->last_poll_time = 0;
	}
}

// Returns the controller slot after index, or NONE after the last. It is a helper of its own to match the original's
// code.
static inline long channel_slot_next(long index)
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
void window_channel_show_notification(c_online_notification_channel *channel, long index)
{
	if (!channel->notification_screen)
	{
		s_screen_request request;

		request.open_flags = k_screen_no_flags;
		request.user_flags = k_screen_no_users;
		request.channel = _window_channel_online_menu;
		request.window_slot = k_window_channel_shared_window;
		memset(request.id, k_empty_focus_byte, sizeof(request.id));
		request.load = notification_screen_load;
		channel->notification_screen = notification_screen_load(&request);
		if (channel->notification_screen)
		{
			s_online_message_entry *entry = &channel->slots[index].message.entry;
			short icon_frame;

			channel->notification_screen->start_animation(_widget_animation_open);
			// The loader returns the new c_notification_screen through its screen base class.
			((c_notification_screen *)channel->notification_screen)->set_text(message_entry_get_name(entry));
			icon_frame = _notification_frame_message;
			switch (channel->slots[index].message.type)
			{
			case _channel_message_friend_request:
				icon_frame = _notification_frame_friend_request;
				break;
			case _channel_message_game_invite:
				icon_frame = _notification_frame_game_invite;
				break;
			}
			((c_notification_screen *)channel->notification_screen)->set_bitmap(icon_frame);
		}
	}
}

// Shows a notice for the first controller slot with a nonzero deadline and removes it once all deadlines have passed.
// The notice keeps the message it opened with. The update that opens it does not check whether the deadline has passed.
// @retail 0x235abc
void window_channel_update_notification(c_online_notification_channel *channel)
{
	if (channel->notification_screen)
	{
		dword now = g_window_manager_time_ms;
		long index = 0;

		do
		{
			s_channel_slot *slot = &channel->slots[index];

			if (slot->display_deadline_ms)
			{
				if (slot->display_deadline_ms >= now)
				{
					channel->notification_screen->update_tree();
					return;
				}
				slot->display_deadline_ms = 0;
			}
			index = channel_slot_next(index);
		}
		while (index != NONE);
		window_channel_clear_notifications(channel);
	}
	else
	{
		long index = 0;

		do
		{
			if (channel->slots[index].display_deadline_ms)
			{
				window_channel_show_notification(channel, index);
				if (channel->notification_screen)
					channel->notification_screen->update_tree();
				return;
			}
			index = channel_slot_next(index);
		}
		while (index != NONE);
	}
}

// Frees the prompt, the notice and the screens.
// @retail 0x235801
void c_online_notification_channel::dispose()
{
	window_channel_hide_online_prompt(this);
	window_channel_clear_notifications(this);
	c_window_channel::dispose();
}

// Loads the prompt for the online menu, for all users who are online, and starts its opening animation.
// @retail 0x2358c3
void window_channel_show_online_prompt(c_online_notification_channel *channel)
{
	s_screen_request request;
	screen_parameters_initialize(&request, k_screen_no_flags, 0, player_slots_online_mask(),
		_window_channel_online_menu, k_window_channel_shared_window, (long)online_menu_prompt_screen_load);
	c_ui_screen *screen = request.load(&request);
	channel->online_prompt_screen = screen;
	if (screen)
		screen->widget_start_animation(_widget_animation_open);
}

// Shows and updates the online menu prompt while logged on and hides it otherwise.
// A current or queued screen in this channel, the campaign loading picture, player registration
// or match startup also hides it. A previous screen still closing does not hide it by itself.
// @retail 0x23586f
void window_channel_update_online_prompt(c_online_notification_channel *channel)
{
	if (!window_channel_has_screen(channel) && online_is_logged_on() && !g_screen_transition.state.running &&
		session_matchmaking_get_stage() != _matchmaking_stage_match_ready &&
		session_matchmaking_get_stage() != _matchmaking_stage_starting)
	{
		if (!channel->online_prompt_screen)
		{
			window_channel_show_online_prompt(channel);
			if (!channel->online_prompt_screen)
				return;
		}
		channel->online_prompt_screen->update_tree();
		return;
	}
	window_channel_hide_online_prompt(channel);
}

/* Polls the service for messages while logged on, normally at least a second apart. Each notification
   sets the pending and unread flags. Each controller keeps the newest message by send time.
   The first empty poll with a pending message and no active timer starts the five-second display timer. */
// @retail 0x2359ce
void window_channel_poll_notifications(c_online_notification_channel *channel)
{
	if (online_is_logged_on())
	{
		dword now = g_window_manager_time_ms;

		if (now - channel->last_poll_time >= k_notification_poll_milliseconds)
		{
			long index = 0;

			// Each poll takes at most one message per online controller. Guests receive none.
			do
			{
				if (TEST_FIELD_BIT(g_player_slots[index].live))
				{
					s_channel_message message;

					if (online_notification_receive(index, &message))
					{
						// The two halves of each send time have the layout of a FILETIME.
						// A result of 1 means that the new message was sent later than the one kept.
						if (CompareFileTime((FILETIME const *)&message.entry.sent_time,
							(FILETIME const *)&channel->slots[index].message.entry.sent_time) == 1)
						{
							channel->slots[index].message = message;
						}
						channel->slots[index].has_pending_message = true;
						// Only the full slot view names the unread message flag.
						((s_player_slot_view *)g_player_slots)[index].has_new_messages = true;
					}
					// Wait for a poll with no new message before starting the display timer.
					else if (channel->slots[index].has_pending_message && !channel->slots[index].display_deadline_ms)
					{
						channel->slots[index].display_deadline_ms = g_window_manager_time_ms + k_notification_show_milliseconds;
						channel->slots[index].has_pending_message = false;
					}
				}
				index = next_controller_index(index);
			}
			while (index != NONE);
			channel->last_poll_time = now;
		}
	}
}

// Updates the prompt in the main menu, polls for messages, then updates the notice and the screens.
// @retail 0x235816
void c_online_notification_channel::update()
{
	if (g_window_manager_shell_mode == _map_type_main_menu)
		window_channel_update_online_prompt(this);
	window_channel_poll_notifications(this);
	window_channel_update_notification(this);
	c_window_channel::update();
}

// Draws the online menu with the prompt and the notice in front of it.
// @retail 0x23583e
void c_online_notification_channel::render(long window)
{
	c_window_channel::render(window);
	if (online_prompt_screen)
		window_channel_draw_screen(online_prompt_screen, window);
	if (notification_screen)
		window_channel_draw_screen(notification_screen, window);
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
void window_channel_draw_screen(c_ui_screen *screen, long window)
{
	if (!g_screen_transition.state.running)
	{
		s_screen_sort_entry entries[k_drawn_widget_limit];
		long count = 0;

		screen_collect_visible_widgets(screen, entries, &count);
		if (count > 0)
			qsort(entries, count, sizeof(s_screen_sort_entry), screen_compare_widget_depth);
		screen->before_render((void *)window);

		real nearest = g_window_manager_near_depth - g_window_manager_reference_depth;
		real farthest = g_window_manager_far_depth - g_window_manager_reference_depth;
		for (long i = 0; i < count; i++)
		{
			if (entries[i].depth >= nearest && farthest >= entries[i].depth)
				entries[i].widget->render(window);
		}
		screen->after_render((void *)window);
	}
}

#define k_window_blur_passes 3.75f
#define k_window_blur_brightness_weight 0.25f

// Blurs the image behind the screens with up to 3.75 passes according to the fade.
// The passes alternate between the frame buffer and the offscreen target, leaving the result in the frame buffer.
// @retail 0x235756
void window_channel_blur_background(real fade)
{
	render_filter_blur(_render_target_frame_buffer, fade * k_window_blur_passes, 1.f, 1.f,
		_render_target_offscreen, NONE, _render_target_frame_buffer, k_configure_blur_shader,
		k_blur_window_only, k_window_blur_brightness_weight, 0.f);
}
