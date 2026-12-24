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

#if !GAME_BUILD // in the PC version, fields of the window manager (globals.h)
char g_window_manager_shell_mode;
extern dword g_window_manager_time_ms;
real g_window_manager_near_depth;
real g_window_manager_reference_depth;
real g_window_manager_far_depth;
#endif

bool online_is_logged_on();
long window_manager_focused_screen_id(void);
s_ui_globals_definition *ui_definition_get(void);
long session_matchmaking_get_stage(void);
word player_slots_online_mask(void);
c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *request);
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *request);
bool screen_higher_channel_window_in_use(c_ui_screen *screen);
real screen_get_fade(c_ui_screen *screen);
__declspec(noinline) void window_channel_blur_background(real fade);
void window_channel_poll_notifications(c_online_notification_channel *channel);
void window_channel_update_notification(c_online_notification_channel *channel);
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters);

void window_channel_load_menu_background(c_window_channel *channel);
bool window_channel_can_accept_input(c_window_channel *channel);
void window_channel_draw_screen(c_ui_screen *screen, long window);

/* This rounds to the nearest whole number. */
#define REAL_TO_LONG(x, result) __asm { fld x } __asm { fistp result }

/* ---- the base channel ---- */

// Each window starts at the shared index 4 until window_manager_initialize assigns its index.
// @retail 0x234e43
c_window_channel::c_window_channel() :
	controller_slot_index(4),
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
		bool modal = TEST_FIELD_BIT(request.type_bit0);
		next->v17();
		((c_widget *)next)->widget_set_focus(true);
		next->v18(&request);
		next->v19();
		if (modal)
		{
			next->widget_start_animation(1);
			next->v25((s_screen_focus *)&request.id);
		}
		else
		{
			next->widget_start_animation(0);
		}
		if (current)
		{
			if (previous)
				window_manager_remove_screen(previous);
			if (current)
			{
				previous = current;
				if (modal)
					current->widget_start_animation(2);
				else
					current->widget_start_animation(3);
			}
		}
		current = next;
		next = 0;
		if (!current->is_in_window())
			((c_widget *)current)->widget_set_focus(true);
	}
	if (next)
		next->v3();
	if (current)
		current->v3();
	if (previous)
		previous->v3();
}

// Adds the fades of screens that pass screen_higher_channel_window_in_use and caps the tint and blur at
// full strength. In game modes 0 and 1 there is no blur. If no screen passes the test in those modes,
// the current screen still tints the view unless its ID is 0xd4.
// @retail 0x234f8c
void c_window_channel::render(long window)
{
	s_ui_globals_definition *globals = ui_definition_get();
	bool fading = false;
	real fade = 0.f;
	short mode = g_window_manager_shell_mode;

	if (previous && screen_higher_channel_window_in_use(previous))
	{
		fade = screen_get_fade(previous);
		fading = true;
	}
	if (current && screen_higher_channel_window_in_use(current))
	{
		fade += screen_get_fade(current);
		fading = true;
	}
	if (next && screen_higher_channel_window_in_use(next))
	{
		fade += screen_get_fade(next);
		fading = true;
	}

	/* Written this way to match the original's code. */
	bool tint = fading;
	long widened_mode = mode;
	long const *mode_reference = &widened_mode;
	if (*mode_reference >= 0 && *mode_reference <= 1)
	{
		if (!tint && current)
		{
			fade += screen_get_fade(current);
			tint = current->screen_id != 0xd4;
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
void c_window_channel::v7()
{
	if (!ANIMATION_FLAG(current->animation, 1))
		current->widget_start_animation(2);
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
		screen->v2();
	screen->~c_ui_screen();
	user_interface_memory_pool_return_block(screen);
}

// Frees the screens but keeps a request, marked by the type 0x7fff, to load the current one again.
// @retail 0x2352d3
void c_window_channel::v9()
{
	if (current)
	{
		word users = current->user_flags;
		long load = (long)current->get_load_proc();
		long b = current->v21();
		long a = current->v20();
		screen_parameters_initialize((s_message *)&request, 0x7fff, 0, users, a, b, load);
	}
	dispose();
}

// Loads the screen again that v9 kept a request for.
// @retail 0x23531c
void c_window_channel::v10()
{
	if (request.type == 0x7fff)
	{
		s_screen_request new_request;
		request.type = 0;
		new_request.build(0, (dword *)&request.id, request.user_flags, request.a, request.b, (long)request.load);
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
bool window_channel_dispatch_event(c_window_channel *channel, s_event *event)
{
	if (window_channel_can_accept_input(channel))
	{
		c_ui_widget *screen = channel->focus;
		if (screen)
		{
			screen = widget_parent_for_user(screen, event->controller_index);
		}
		if (screen)
			return screen->v10((s_widget_event *)event);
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
		if (root && root == channel->current && !ANIMATION_FLAG(root->animation, 1) && !TEST_FIELD_BIT(root->animation.flags.is_opening))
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
	if (screen && !ANIMATION_FLAG(screen->animation, 1))
		screen->widget_start_animation(3);
}

/* ---- the main menu's background ---- */

// A change between background states takes 250 milliseconds.
// @retail 0x234c64
c_menu_background_channel::c_menu_background_channel()
{
	state = NONE;
	transition_time = 250;
	memset(&transition_keys, 0, 0x28);
}

// @retail 0x234c8b
void c_menu_background_channel::clear()
{
	memset(&transition_keys, 0, 0x28);
	state = NONE;
	c_window_channel::clear();
}

// @retail 0x234ca4
void c_menu_background_channel::v2()
{
	window_channel_load_menu_background(this);
	state = NONE;
}

// @retail 0x234cb3
void c_menu_background_channel::dispose()
{
	c_window_channel::dispose();
	memset(&transition_keys, 0, 0x28);
	state = NONE;
}

// The focused shared menu sets the background state. No focus or Start (9) gives 0, and Main Menu (6)
// gives 1. Level Select (11), Settings (19), sign-in (30) and Xbox Live (186) give 2. All others give 3.
// It fades in from 0 or 1 to 2 and out from 2 or 3 to 1. State 0 hides it and 3 shows it immediately.
// @retail 0x234ccd
void c_menu_background_channel::update()
{
	if (g_window_manager_shell_mode == 2 && !current)
		window_channel_load_menu_background(this);

	c_ui_screen *screen = current;
	if (screen)
	{
		long new_state;
		long id = window_manager_focused_screen_id();
		switch (id)
		{
		case NONE:
		case 9: new_state = 0; break;
		case 6: new_state = 1; break;
		case 11:
		case 19:
		case 30:
		case 186: new_state = 2; break;
		default: new_state = 3; break;
		}

		if (state != new_state)
		{
			real value;
			switch (new_state)
			{
			case 0:
				start_scale = 0.f;
				value = 0.f;
				break;
			case 1:
				if (state >= 1)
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
			case 2:
				if (!(state >= 2))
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
			case 3:
				start_scale = 1.f;
				value = 1.f;
				break;
			default:
				start_scale = 0.f;
				value = 0.f;
				break;
			}
			end_scale = value;
			screen->widget_start_animation(4);
			state = new_state;
		}
	}
	c_window_channel::update();
}

// @retail 0x234dcc
void c_menu_background_channel::v10()
{
	v2();
}

// Creates and builds the background screen if the shell is in the main menu (mode 2). It becomes the current
// screen at once, without an opening animation.
// @retail 0x234dd1
void window_channel_load_menu_background(c_window_channel *channel)
{
	s_screen_request request;

	request.type = 0;
	request.user_flags = 0;
	request.a = 6;
	request.b = 4;
	memset(&request.id, NONE, sizeof(request.id));
	request.load = 0;
	if (g_window_manager_shell_mode == 2)
	{
		request.load = main_menu_background_screen_load;
		if (request.load)
		{
			channel->current = request.load(&request);
			channel->current->v18(&request);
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

// Puts a request at the top of the history. The window argument is the ID of the screen that it loads.
// @retail 0x2355ed
void window_channel_push_request(c_screen_history_channel *channel, s_screen_parameters *request, long window)
{
	s_queued_request *queued = new (user_interface_memory_allocate(sizeof(s_queued_request))) s_queued_request;
	if (queued)
	{
		(s_screen_parameters &)queued->request = *request;
		queued->next = channel->queue;
		queued->window = window;
		channel->queue = queued;
	}
}

// Frees the screens and clears the history unless v9 called for the history to survive this disposal.
// @retail 0x23548f
void c_screen_history_channel::dispose()
{
	if (!preserves_history)
		window_channel_clear_history(this);
	c_window_channel::dispose();
	preserves_history = false;
}

// Sets the next screen and saves the current one, with its focus, in the history. Bit 1 of the new request's
// type leaves the current screen out of the history; bit 2 does so too and clears the history.
// @retail 0x2354aa
void c_screen_history_channel::set_next(c_ui_screen *screen, s_screen_parameters *new_request)
{
	if (current && !(new_request->type & 6))
	{
		c_ui_screen *active = current;
		{
			s_screen_request previous_request;
			word flags = active->user_flags;
			screen_load_proc load = active->get_load_proc();
			long window = active->v21();
			long channel = active->v20();
			screen_parameters_initialize((s_message *)&previous_request, 2, 0, flags, channel, window, (long)load);
			active->v24((s_screen_focus *)&previous_request.id);
			window_channel_push_request(this, &previous_request, active->screen_id);
		}
	}
	if (new_request->type & 4)
		window_channel_clear_history(this);
	c_window_channel::set_next(screen, new_request);
}

// @retail 0x235537
void c_screen_history_channel::v7()
{
	v11(1);
}

// Goes back count screens. The request is loaded as a return (bit 0) that does not save the screen it
// replaces (bit 1). With no history left, the current screen closes if closes_when_history_empty is set.
// @retail 0x23553f
void c_screen_history_channel::v11(short count)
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
		request.type |= 3;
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
			current->widget_start_animation(2);
		}
	}
}

// Goes back to the screen with the ID given as window and returns how many screens back it was, or 0 if it is
// not in the history.
// @retail 0x2355bd
short c_screen_history_channel::v12(long window)
{
	short index = 1;
	s_queued_request *queued;
	for (queued = queue; queued; queued = queued->next, index++)
	{
		if (queued->window == window)
			break;
	}
	if (queued)
		v11(index);
	else
		index = 0;
	return index;
}

// @retail 0x235661
void c_screen_history_channel::v9()
{
	preserves_history = true;
	c_window_channel::v9();
}

/* ---- the window in front, for dialogs such as the one to reconnect a controller ---- */

// The same eight bytes are cleared twice to match the original's code.
// @retail 0x235795
c_priority_dialog_channel::c_priority_dialog_channel()
{
	memset(&m38, 0, 8);
	memset(&m38, 0, 8);
}

// @retail 0x2357b6
void c_priority_dialog_channel::update()
{
	if (m38)
		memset(&m38, 0, 8);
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
		*frames = 2;
		result = &transition_keys;
	}
	return result;
}

// @retail 0x2357c9
c_dialog_window_channel::c_dialog_window_channel()
{
}

/* ---- the online prompt and notices ---- */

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

	if (index >= 0 && index < 3)
		result = index + 1;
	return result;
}

/* A missing message gives an empty sender name. */
inline char const *message_entry_get_name(s_entry const *entry)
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
		request.a = 4;
		request.b = 4;
		memset(request.id, 0xff, sizeof(request.id));
		request.load = notification_screen_load;
		channel->notification_screen = notification_screen_load(&request);
		if (channel->notification_screen)
		{
			s_entry *entry = &channel->slots[index].message.entry;
			short bitmap;

			channel->notification_screen->start_animation(0);
			((c_notification_screen *)channel->notification_screen)->set_text(message_entry_get_name(entry));
			bitmap = 6;
			switch (channel->slots[index].message.type)
			{
			case 1:
				bitmap = 1;
				break;
			case 2:
				bitmap = 0x12;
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
					channel->notification_screen->v3();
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
					channel->notification_screen->v3();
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
	screen_parameters_initialize((s_message *)&request, 0, 0, player_slots_online_mask(), 4, 4, (long)online_menu_prompt_screen_load);
	c_ui_screen *screen = request.load(&request);
	channel->online_prompt_screen = screen;
	if (screen)
		screen->widget_start_animation(0);
}

// Shows the prompt for the online menu while the online service is connected, the window has no other screen,
// no screen transition runs and the matchmaking stage is not 6 or 7; otherwise takes it away.
// @retail 0x23586f
void window_channel_update_online_prompt(c_online_notification_channel *channel)
{
	if (!window_channel_has_screen(channel) && online_is_logged_on() && !g_filter_storage.state.changed &&
		session_matchmaking_get_stage() != 6 && session_matchmaking_get_stage() != 7)
	{
		if (!channel->online_prompt_screen)
		{
			window_channel_show_online_prompt(channel);
			if (!channel->online_prompt_screen)
				return;
		}
		channel->online_prompt_screen->v3();
		return;
	}
	window_channel_hide_online_prompt(channel);
}

bool online_is_logged_on();
bool online_notification_receive(long controller_index, s_channel_message *message);

/* The parts of a player slot read here. messages_changed tells the user of new messages on the pause screen
   until the online menu is opened. */
struct s_player_slot_messages_changed_view
{
	dword flags0 : 5;
	dword live : 1;
	dword : 26;
	byte unknown004[0x46d - 4];
	bool messages_changed;
	byte unknown46e[0xc70 - 0x46e];
};

/* Polls at most once a second and keeps each online user's newest message by send time.
   When a poll finds no more notices for that user, it starts a five-second timer if none is running. */
// @retail 0x2359ce
void window_channel_poll_notifications(c_online_notification_channel *channel)
{
	if (online_is_logged_on())
	{
		dword time = g_window_manager_time_ms;

		if (time - channel->last_poll_time >= 1000)
		{
			long index = 0;

			do
			{
				if (TEST_FIELD_BIT(((s_player_slot_messages_changed_view *)g_player_slots)[index].live))
				{
					s_channel_message message;

					if (online_notification_receive(index, &message))
					{
						if (CompareFileTime((FILETIME const *)&message.entry.sent_time_low, (FILETIME const *)&channel->slots[index].message.entry.sent_time_low) == 1)
						{
							channel->slots[index].message = message;
						}
						channel->slots[index].shown = true;
						((s_player_slot_messages_changed_view *)g_player_slots)[index].messages_changed = true;
					}
					else if (channel->slots[index].shown && !channel->slots[index].time)
					{
						channel->slots[index].time = g_window_manager_time_ms + 5000;
						channel->slots[index].shown = false;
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
	if (g_window_manager_shell_mode == 2)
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

// Collects the visible widgets of the tree for drawing, children before their parent, up to 256 of them.
// @retail 0x23566a
void __stdcall screen_collect_visible_widgets(c_ui_widget *screen, s_screen_sort_entry *entries, long *count)
{
	if (screen->v16())
	{
		for (c_ui_widget *child = screen->child; child; child = child->next)
			screen_collect_visible_widgets(child, entries, count);
		if (*count < 256)
		{
			entries[*count].screen = screen;
			entries[*count].depth = widget_get_depth((c_widget *)screen);
			entries[*count].layer = screen->layer;
			(*count)++;
		}
	}
}

// Orders widgets back to front, for qsort: the greater depth first. Depths within 0.001 count as equal; then
// the lower layer goes first, and in one layer the higher widget type.
// @retail 0x2356d8
int __cdecl screen_compare_widget_depth(void const *a, void const *b)
{
	s_screen_sort_entry const *x = (s_screen_sort_entry const *)a;
	s_screen_sort_entry const *y = (s_screen_sort_entry const *)b;
	int result;
	real difference = x->depth - y->depth;
	real distance = difference >= 0.f ? difference : 0.f - difference;

	if (distance <= 0.001f)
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
// depth range back to front. The screen's v22 runs before the widgets are drawn and its v23 after them.
// @retail 0x2353a5
void window_channel_draw_screen(c_ui_screen *screen, long window)
{
	if (!g_filter_storage.state.changed)
	{
		s_screen_sort_entry entries[256];
		long count = 0;

		screen_collect_visible_widgets(screen, entries, &count);
		if (count > 0)
			qsort(entries, count, sizeof(s_screen_sort_entry), screen_compare_widget_depth);
		screen->v22((void *)window);

		real nearest = g_window_manager_near_depth - g_window_manager_reference_depth;
		real farthest = g_window_manager_far_depth - g_window_manager_reference_depth;
		for (long i = 0; i < count; i++)
		{
			if (entries[i].depth >= nearest && farthest >= entries[i].depth)
				entries[i].screen->v4(window);
		}
		screen->v23((void *)window);
	}
}

long render_filter_blur(long value, real alpha, real first, real second, long mode, long index, long flags, long option, long unused, real scale, real offset);

// Blurs the image behind the screens, with up to 3.75 passes as the fade goes from 0 to 1.
// @retail 0x235756
void window_channel_blur_background(real fade)
{
	render_filter_blur(0, fade * 3.75f, 1.f, 1.f,
		1, NONE, 0, 1, 0, 0.25f, 0.f);
}
