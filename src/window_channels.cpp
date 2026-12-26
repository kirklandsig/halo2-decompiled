// @flags /O1 /Oi /arch:SSE /Gr
/* The channels: the windows that show the user interface's screens, change from one screen to the next and
   pass input to the focused widget. Besides the common base there are the main menu's background, the menu
   windows with their history of screens, and the prompt and notices of the online service. The last part
   draws a screen's widgets back to front. */

#include "filter_storage.h"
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
#include "local_players.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "screen_widget_core.h"
#include "ui_heap_release_block.h"
#include "record_pool.h"
#include "render_filters_and_visibility.h"
#include "screen_ids.h"

#if !GAME_BUILD // in the PC version, fields of the window manager (globals.h)
char g_window_manager_shell_mode;
extern dword g_window_manager_time_ms;
real g_window_manager_near_depth;
real g_window_manager_reference_depth;
real g_window_manager_far_depth;
#endif

__declspec(noinline) void window_channel_blur_background(real fade);
void window_channel_poll_notifications(c_online_notification_channel *channel);
void window_channel_update_notification(c_online_notification_channel *channel);

void window_channel_load_menu_background(c_window_channel *channel);
void window_channel_draw_screen(c_ui_screen *screen, long window);

/* This rounds to the nearest whole number. */
#define REAL_TO_LONG(x, result) __asm { fld x } __asm { fistp result }

/* ---- the base channel ---- */

// Each window starts with the shared index until window_manager_initialize assigns its index.
// @retail 0x234e43
c_window_channel::c_window_channel() :
	controller_slot_index(k_window_channel_shared_window),
	current(0),
	next(0),
	previous(0),
	focus(0)
{
}

// @retail 0x234e64
void c_window_channel::clear()
{
	current = 0;
	next = 0;
	memset(&request, 0, sizeof(request));
	previous = 0;
	focus = 0;
}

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

// Builds the next screen, makes it the current one and starts the animations of both; the old screen stays as
// the previous one until its closing animation ends. On a return to an earlier screen (bit 0 of the request's
// type) the animations run backward and the focus kept in the request is restored.
// @retail 0x234ebc
void c_window_channel::update()
{
	if (next)
	{
		bool is_returning = TEST_FIELD_BIT(request.is_return);
		next->before_load();
		((c_widget *)next)->widget_set_focus(true);
		next->load(&request);
		next->on_loaded();
		if (is_returning)
		{
			next->widget_start_animation(_widget_animation_open_on_return);
			next->restore_focus((s_screen_focus *)&request.id);
		}
		else
		{
			next->widget_start_animation(_widget_animation_open);
		}
		if (current)
		{
			if (previous)
				window_manager_remove_screen(previous);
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
			((c_widget *)current)->widget_set_focus(true);
	}
	if (next)
		next->update_tree();
	if (current)
		current->update_tree();
	if (previous)
		previous->update_tree();
}

/* Not a member of e_screen_id: no screen has this number. */
enum { k_untinted_screen_id = 0xd4 };

// Adds the fades of screens that pass screen_has_underlying_window and caps the tint and blur at
// full strength. The campaign and multiplayer have no blur. If no screen passes the test there,
// the current screen still tints the view, whatever screen it is: k_untinted_screen_id is no screen's.
// @retail 0x234f8c
void c_window_channel::render(long window)
{
	s_ui_globals_definition *globals = ui_definition_get();
	bool fading = false;
	real fade = 0.f;
	short mode = g_window_manager_shell_mode;

	if (previous && screen_has_underlying_window(previous))
	{
		fade = screen_get_fade(previous);
		fading = true;
	}
	if (current && screen_has_underlying_window(current))
	{
		fade += screen_get_fade(current);
		fading = true;
	}
	if (next && screen_has_underlying_window(next))
	{
		fade += screen_get_fade(next);
		fading = true;
	}

	/* The mode is widened once and read through a pointer, as the original's code does. */
	bool tint = fading;
	long widened_mode = mode;
	long const *mode_reference = &widened_mode;
	if (*mode_reference >= _map_type_campaign && *mode_reference <= _map_type_multiplayer)
	{
		if (!tint && current)
		{
			fade += screen_get_fade(current);
			tint = current->screen_id != k_untinted_screen_id;
		}
		fading = false;
	}

	if (fade < 0.f)
		fade = 0.f;
	else if (fade > 1.f)
		fade = 1.f;

	dword color;
	if (globals)
	{
		long alpha, red, green, blue;
		real value;
		value = globals->tint.alpha * fade * 255.f;
		REAL_TO_LONG(value, alpha);
		value = globals->tint.red * 255.f;
		REAL_TO_LONG(value, red);
		value = globals->tint.green * 255.f;
		REAL_TO_LONG(value, green);
		value = globals->tint.blue * 255.f;
		REAL_TO_LONG(value, blue);
		color = (((alpha << 8 | red) << 8 | green) << 8) | blue;
	}
	else
	{
		/* Without the interface globals, the tint is dark blue at up to 75 percent opacity. */
		long alpha;
		real value = (real)(fade * 191.25);
		REAL_TO_LONG(value, alpha);
		color = alpha << 24 | 0xf;
	}

	if (tint)
		((c_render_window *)window)->window_fill_background(color);
	if (fading)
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
	(s_screen_parameters &)request = *new_request;
}

// Going back requires a current screen and starts its closing animation unless it is already closing.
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

// Frees the screens but keeps a request, marked by its type, to load the current one again.
// @retail 0x2352d3
void c_window_channel::unload_screens()
{
	if (current)
	{
		word users = current->user_flags;
		long load = (long)current->get_load_proc();
		long window_slot = current->get_window_slot();
		long channel = current->get_channel();
		screen_parameters_initialize((s_screen_parameters *)&request, k_screen_reload_type, 0, users, channel,
			window_slot, load);
	}
	dispose();
}

// Loads the screen again that unload_screens kept a request for.
// @retail 0x23531c
void c_window_channel::reload_screen()
{
	if (request.type == k_screen_reload_type)
	{
		s_screen_request new_request;
		request.type = 0;
		new_request.build(0, (dword *)&request.id, request.user_flags, request.channel, request.window_slot,
			(long)request.load);
		c_ui_screen *screen = request.load(&new_request);
		set_next(screen, &new_request);
	}
}

/* ---- helpers the window manager calls ---- */

/* Returns the first widget that accepts this user's input, starting at the widget and moving up. */
static __forceinline c_ui_widget *widget_parent_for_user(c_ui_widget *screen, long user)
{
	long users = 1 << user;
	do
	{
		if (users & (short)screen->user_flags)
			break;
		screen = screen->parent;
	}
	while (screen);
	return screen;
}

// Passes an event to the focused widget or its nearest ancestor that takes the user's input, and tells
// whether it was handled. While the window cannot accept input, every event counts as handled.
// @retail 0x23515d
bool window_channel_dispatch_event(c_window_channel *channel, s_widget_event *event)
{
	if (window_channel_can_accept_input(channel))
	{
		c_ui_widget *screen = channel->focus;
		if (screen)
		{
			screen = widget_parent_for_user(screen, event->controller_index);
		}
		if (screen)
			return screen->handle_event((s_widget_event *)event);
		return false;
	}
	return true;
}

// Checks that the focus is in the current screen and that this screen is neither opening nor closing.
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

// Clears the focus or gives it to a screen or a widget. A widget that is neither in the current nor in the
// next screen is ignored.
// @retail 0x23536a
void window_channel_set_focus(c_window_channel *channel, c_ui_screen *screen)
{
	if (screen)
	{
		c_ui_screen *root = screen->get_screen();
		if ((!root || root != channel->current && root != channel->next) && screen->type)
			return;
	}
	channel->focus = screen;
}

// Starts the exit animation on the current screen unless it is already closing.
// @retail 0x23538b
void window_channel_close_current_screen(c_window_channel *channel)
{
	c_ui_screen *screen = channel->current;
	if (screen && !ANIMATION_FLAG(screen->animation, _animation_closing_bit))
		screen->widget_start_animation(_widget_animation_close);
}

/* ---- the main menu's background ---- */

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
	k_menu_background_keyframe_count = 2,
	/* both keyframes, from transition_keys to transition_time */
	k_menu_background_keys_size = k_menu_background_keyframe_count * 0x14
};

// @retail 0x234c64
c_menu_background_channel::c_menu_background_channel()
{
	state = NONE;
	transition_time = k_menu_background_transition_milliseconds;
	memset(&transition_keys, 0, k_menu_background_keys_size);
}

// @retail 0x234c8b
void c_menu_background_channel::clear()
{
	memset(&transition_keys, 0, k_menu_background_keys_size);
	state = NONE;
	c_window_channel::clear();
}

// @retail 0x234ca4
void c_menu_background_channel::prepare_for_map()
{
	window_channel_load_menu_background(this);
	state = NONE;
}

// @retail 0x234cb3
void c_menu_background_channel::dispose()
{
	c_window_channel::dispose();
	memset(&transition_keys, 0, k_menu_background_keys_size);
	state = NONE;
}

// The screen with the focus sets the background's state: hidden behind the start screen, faded out behind the
// main menu, and faded in behind the level select, the settings, the sign-in and Xbox Live. Behind all others
// it shows at once.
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
		long new_state;
		long id = window_manager_focused_screen_id();
		switch (id)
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

		if (state != new_state)
		{
			real value;
			switch (new_state)
			{
			case _menu_background_hidden:
				start_scale = 0.f;
				value = 0.f;
				break;
			case _menu_background_fades_out:
				if (state >= _menu_background_fades_out)
				{
					start_scale = 1.f;
					value = 0.f;
				}
				else
				{
					start_scale = 0.f;
					value = 0.f;
				}
				break;
			case _menu_background_fades_in:
				if (!(state >= _menu_background_fades_in))
				{
					start_scale = 0.f;
					value = 1.f;
				}
				else
				{
					start_scale = 1.f;
					value = 1.f;
				}
				break;
			case _menu_background_shown:
				start_scale = 1.f;
				value = 1.f;
				break;
			default:
				start_scale = 0.f;
				value = 0.f;
				break;
			}
			end_scale = value;
			screen->widget_start_animation(_widget_animation_idle);
			state = new_state;
		}
	}
	c_window_channel::update();
}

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

	request.type = 0;
	request.user_flags = 0;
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

/* ---- the channels with a history of screens ---- */

// @retail 0x23546b
c_screen_history_channel::c_screen_history_channel()
{
	queue = 0;
	closes_when_history_empty = false;
	preserves_history = false;
}

// @retail 0x234e33
c_menu_window_channel::c_menu_window_channel()
{
}

// Forgets the history without freeing it.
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

// @retail 0x235647
void window_channel_clear_history(c_screen_history_channel *channel)
{
	s_screen_request request;
	while (channel->queue)
		window_channel_pop_request(channel, &request);
}

// Puts a request at the top of the history. The screen ID identifies the destination on return.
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

// Frees the screens and clears the history, unless unload_screens asked to keep it.
// @retail 0x23548f
void c_screen_history_channel::dispose()
{
	if (!preserves_history)
		window_channel_clear_history(this);
	c_window_channel::dispose();
	preserves_history = false;
}

// Sets the next screen and saves the current one, with its focus, in the history, unless the new request's type
// has a flag against it.
// @retail 0x2354aa
void c_screen_history_channel::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
{
	if (current && !(new_request->type & (k_screen_skips_history_flag | k_screen_clears_history_flag)))
	{
		c_ui_screen *active = current;
		{
			s_screen_request previous_request;
			word flags = active->user_flags;
			screen_load_proc load = active->get_load_proc();
			long window = active->get_window_slot();
			long channel = active->get_channel();
			screen_parameters_initialize((s_screen_parameters *)&previous_request, k_screen_skips_history_flag, 0,
				flags, channel, window, (long)load);
			active->save_focus((s_screen_focus *)&previous_request.id);
			window_channel_push_request(this, &previous_request, active->screen_id);
		}
	}
	if (new_request->type & k_screen_clears_history_flag)
		window_channel_clear_history(this);
	c_window_channel::set_next(screen, new_request);
}

// @retail 0x235537
void c_screen_history_channel::go_back()
{
	go_back_by(1);
}

// Goes back count screens. The request is loaded as a return that does not save the screen it replaces. With no
// history left, the current screen closes if closes_when_history_empty is set.
// @retail 0x23553f
void c_screen_history_channel::go_back_by(short count)
{
	s_screen_request request;

	if (count > 1)
	{
		long i = (word)(count - 1);
		do
		{
			if (queue)
				window_channel_pop_request(this, &request);
		} while (--i);
	}
	if (queue)
	{
		window_channel_pop_request(this, &request);
		request.type |= k_screen_is_return_flag | k_screen_skips_history_flag;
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
			previous = current;
			current->widget_start_animation(_widget_animation_close_on_return);
		}
	}
}

// Goes back to the screen with the requested ID and returns how many screens back it was, or 0 if it is
// not in the history.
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

// @retail 0x235661
void c_screen_history_channel::unload_screens()
{
	preserves_history = true;
	c_window_channel::unload_screens();
}

/* ---- the window in front, for dialogs such as the one to reconnect a controller ---- */

// The original clears the same eight bytes twice.
// @retail 0x235795
c_priority_dialog_channel::c_priority_dialog_channel()
{
	memset(&unknown38, 0, 8);
	memset(&unknown38, 0, 8);
}

// @retail 0x2357b6
void c_priority_dialog_channel::update()
{
	if (unknown38)
		memset(&unknown38, 0, 8);
	c_window_channel::update();
}

/* Gets the fade of the main menu's background as a widget animation: its two keyframes, their time together
   in milliseconds (value) and a count whose sign is the direction to play them in. NONE gets no keyframes. */
// @retail 0x234d9e
void *c_menu_background_channel::get_transition(short index, long *value, short *count, short *frames)
{
	void *result = 0;

	if (index == NONE)
	{
		*value = 0;
		*count = 0;
		*frames = 0;
	}
	else
	{
		*value = transition_time;
		*count = 1;
		*frames = k_menu_background_keyframe_count;
		result = &transition_keys;
	}
	return result;
}

// @retail 0x2357c9
c_dialog_window_channel::c_dialog_window_channel()
{
}

/* ---- the online prompt and notices ---- */

enum
{
	k_notification_poll_milliseconds = 1000,
	k_notification_show_milliseconds = 5000
};

/* The frame that the notice shows for each e_channel_message_type. */
enum
{
	_notification_frame_friend_request = 1,
	_notification_frame_message = 6,
	_notification_frame_game_invite = 0x12
};

// @retail 0x2357d9
c_online_notification_channel::c_online_notification_channel()
{
	online_prompt_screen = 0;
	notification_screen = 0;
	last_poll_time = 0;
	memset(slots, 0, sizeof(slots));
}

// @retail 0x235906
void window_channel_hide_online_prompt(c_online_notification_channel *channel)
{
	if (channel->online_prompt_screen)
	{
		channel->remove(channel->online_prompt_screen);
		channel->online_prompt_screen = 0;
	}
}

// If the notification screen is up, frees it and forgets the messages of all controllers.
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

/* Returns NONE after the last controller slot. */
static inline long channel_slot_next(long index)
{
	long result = NONE;

	if (index >= 0 && index < k_local_player_limit - 1)
		result = index + 1;
	return result;
}

/* A missing message gives an empty sender name. */
inline char const *message_entry_get_name(s_online_message_entry const *entry)
{
	char const *name = "";

	if (entry)
	{
		name = entry->name;
	}
	return name;
}

/* Opens the notification screen on a slot's message, with the sender's name and an icon for the message's
   type, unless the screen is open already. */
// @retail 0x23591a
void window_channel_show_notification(c_online_notification_channel *channel, long index)
{
	if (!channel->notification_screen)
	{
		s_screen_request request;

		request.type = 0;
		request.user_flags = 0;
		request.channel = _window_channel_online_menu;
		request.window_slot = k_window_channel_shared_window;
		memset(request.id, 0xff, sizeof(request.id));
		request.load = notification_screen_load;
		channel->notification_screen = notification_screen_load(&request);
		if (channel->notification_screen)
		{
			s_online_message_entry *entry = &channel->slots[index].message.entry;
			short bitmap;

			channel->notification_screen->start_animation(_widget_animation_open);
			((c_notification_screen *)channel->notification_screen)->set_text(message_entry_get_name(entry));
			bitmap = _notification_frame_message;
			switch (channel->slots[index].message.type)
			{
			case _channel_message_friend_request:
				bitmap = _notification_frame_friend_request;
				break;
			case _channel_message_game_invite:
				bitmap = _notification_frame_game_invite;
				break;
			}
			((c_notification_screen *)channel->notification_screen)->set_bitmap(bitmap);
		}
	}
}

/* Opens the first slot with a nonzero deadline, without checking for expiry until the next update.
   The same message stays on screen until all slots' deadlines have passed. */
// @retail 0x235abc
void window_channel_update_notification(c_online_notification_channel *channel)
{
	if (channel->notification_screen)
	{
		dword time = g_window_manager_time_ms;
		long index = 0;

		do
		{
			s_channel_slot *slot = &channel->slots[index];

			if (slot->time)
			{
				if (slot->time >= time)
				{
					channel->notification_screen->update_tree();
					return;
				}
				slot->time = 0;
			}
			index = channel_slot_next(index);
		} while (index != NONE);
		window_channel_clear_notifications(channel);
	}
	else
	{
		long index = 0;

		do
		{
			if (channel->slots[index].time)
			{
				window_channel_show_notification(channel, index);
				if (channel->notification_screen)
					channel->notification_screen->update_tree();
				return;
			}
			index = channel_slot_next(index);
		} while (index != NONE);
	}
}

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
	screen_parameters_initialize((s_screen_parameters *)&request, 0, 0, player_slots_online_mask(),
		_window_channel_online_menu, k_window_channel_shared_window, (long)online_menu_prompt_screen_load);
	c_ui_screen *screen = request.load(&request);
	channel->online_prompt_screen = screen;
	if (screen)
		screen->widget_start_animation(_widget_animation_open);
}

// Shows the prompt for the online menu while the online service is connected, the window has no other screen,
// no screen transition runs and no match is about to start; otherwise takes it away.
// @retail 0x23586f
void window_channel_update_online_prompt(c_online_notification_channel *channel)
{
	if (!window_channel_has_screen(channel) && online_is_logged_on() && !g_filter_storage.state.running &&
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

/* Polls at most once a second and keeps each online user's newest message by send time.
   When a poll finds no more notices for that user, it starts a five-second timer if none is running. */
// @retail 0x2359ce
void window_channel_poll_notifications(c_online_notification_channel *channel)
{
	if (online_is_logged_on())
	{
		dword time = g_window_manager_time_ms;

		if (time - channel->last_poll_time >= k_notification_poll_milliseconds)
		{
			long index = 0;

			do
			{
				if (TEST_FIELD_BIT(((s_player_slot_view *)g_player_slots)[index].live))
				{
					s_channel_message message;

					if (online_notification_receive(index, &message))
					{
						if (CompareFileTime((FILETIME const *)&message.entry.sent_time_low,
							(FILETIME const *)&channel->slots[index].message.entry.sent_time_low) == 1)
						{
							channel->slots[index].message = message;
						}
						channel->slots[index].has_pending_message = true;
						((s_player_slot_view *)g_player_slots)[index].has_new_messages = true;
					}
					else if (channel->slots[index].has_pending_message && !channel->slots[index].time)
					{
						channel->slots[index].time = g_window_manager_time_ms + k_notification_show_milliseconds;
						channel->slots[index].has_pending_message = false;
					}
				}
				index = next_controller_index(index);
			}
			while (index != NONE);
			channel->last_poll_time = time;
		}
	}
}

// @retail 0x235816
void c_online_notification_channel::update()
{
	if (g_window_manager_shell_mode == _map_type_main_menu)
		window_channel_update_online_prompt(this);
	window_channel_poll_notifications(this);
	window_channel_update_notification(this);
	c_window_channel::update();
}

// @retail 0x23583e
void c_online_notification_channel::render(long window)
{
	c_window_channel::render(window);
	if (online_prompt_screen)
		window_channel_draw_screen(online_prompt_screen, window);
	if (notification_screen)
		window_channel_draw_screen(notification_screen, window);
}

/* ---- drawing the screens back to front ---- */

/* The most widgets of a screen that are drawn. */
enum { k_drawn_widget_limit = 256 };

/* Widgets whose depths differ by no more than this lie in one plane. */
#define k_widget_depth_tolerance 0.001f

// Collects the visible widgets of the tree for drawing, children before their parent, up to
// k_drawn_widget_limit of them.
// @retail 0x23566a
void __stdcall screen_collect_visible_widgets(c_ui_widget *screen, s_screen_sort_entry *entries, long *count)
{
	if (screen->can_render())
	{
		for (c_ui_widget *child = screen->child; child; child = child->next)
			screen_collect_visible_widgets(child, entries, count);
		if (*count < k_drawn_widget_limit)
		{
			entries[*count].screen = screen;
			entries[*count].depth = widget_get_depth((c_widget *)screen);
			entries[*count].layer = screen->layer;
			(*count)++;
		}
	}
}

// Orders widgets back to front, for qsort: the greater depth first. Between widgets in one plane
// the lower layer goes first, and in one layer the higher widget type.
// @retail 0x2356d8
int __cdecl screen_compare_widget_depth(void const *a, void const *b)
{
	s_screen_sort_entry const *x = (s_screen_sort_entry const *)a;
	s_screen_sort_entry const *y = (s_screen_sort_entry const *)b;
	int result;
	real difference = x->depth - y->depth;
	real distance = difference >= 0.f ? difference : 0.f - difference;

	if (distance <= k_widget_depth_tolerance)
	{
		if (x->layer > y->layer)
			result = 1;
		else if (x->layer < y->layer)
			result = -1;
		else if (x->screen->type < y->screen->type)
			result = 1;
		else
			result = x->screen->type > y->screen->type ? -1 : 0;
	}
	else if (y->depth > x->depth)
		result = 1;
	else if (x->depth > y->depth)
		result = -1;
	else
		result = 0;
	return result;
}

// Skips drawing during a screen transition. Otherwise draws visible widgets within the window manager's
// depth range back to front. The screen's before_render runs before the widgets are drawn and its after_render after them.
// @retail 0x2353a5
void window_channel_draw_screen(c_ui_screen *screen, long window)
{
	if (!g_filter_storage.state.running)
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
				entries[i].screen->render(window);
		}
		screen->after_render((void *)window);
	}
}

// Blurs the image behind the screens, with up to 3.75 passes as the fade goes from 0 to 1.
// @retail 0x235756
void window_channel_blur_background(real fade)
{
	render_filter_blur(0, fade * 3.75f, 1.f, 1.f,
		1, NONE, 0, 1, 0, 0.25f, 0.f);
}
