// @flags /O1 /Gr
/* Up to four local players can sign in here, one per controller. The screen's mode
   determines which game or menu the players enter when they continue.
   Start at c_4way_signin_screen::handle_event, at the end. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "window_channels.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "player_slot_sign_in.h"
#include "globals.h"

#include "signin_screen.h"
#include "window_manager.h"
#include "input_gamepads.h"
#include "settings_and_options_screens.h"
#include "ui_widgets.h"
#include "record_pool.h"
#include "start_prompt_screen.h"
#include "online_tasks.h"
#include "player_slot_state.h"
#include "window_manager_events.h"
#include "session_lobby_hosting.h"
#include "session_lobby.h"
#include "saved_preferences.h"
#include "online_player_actions.h"
#include "menu_screens.h"
#include "network_session_screens.h"
#include "player_profile_storage.h"
#include "player_slots.h"
#include "player_model_names.h"
#include "screen_ids.h"

/* What the players enter when they go on from here. */
enum e_signin_mode
{
	_signin_mode_campaign = 0,
	_signin_mode_split_screen,
	_signin_mode_system_link,
	_signin_mode_xbox_live,
	_signin_mode_join_invite
};

/* The texts of a player's part of the screen. */
enum
{
	_text_press_to_join = 0xf00028a,
	_text_controller_missing = 0x1100028b,
	_text_signed_in_hint = 0x1300028c
};

/* The screen has one part for each of the four controllers. */
class c_4way_signin_screen : public c_ui_screen
{
public:
	c_4way_signin_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void update_tree();
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* An e_signin_mode. Campaign and split screen start a session. System link opens the squad browser and Xbox Live
	   its menu. To join by invitation a player must be on Xbox Live. */
	long mode;
};

class c_ui_model_view;
bool controller_is_connected(short index);

#pragma inline_depth(0)	/* the original inlines nothing here, not even the construction of the items */
// Refreshes all four sign-in slots and accepts input from every controller.
// Each slot shows the signed-in player's name, model and online status or a prompt for the controller.
// A disconnected controller always shows the empty slot, even if its profile is still signed in.
// @retail 0x252554
void c_4way_signin_screen::update_tree()
{
	set_user_flags(k_any_controller_mask);
	s_widget_item items[k_player_slot_count];
	long controller = 0;
	do
	{
		/* who is on this controller */
		bool connected = controller_is_connected((short)controller);
		s_player_slot *slot;
		bool signed_in;
		if (connected)
		{
			slot = &g_player_slots[controller];
			if (TEST_FIELD_BIT(g_player_slots[controller].signed_in))
			{
				signed_in = true;
			}
			else
			{
				signed_in = false;
			}
		}
		else
		{
			signed_in = false;
		}
		bool live = signed_in && TEST_FIELD_BIT(slot->live);
		dword const *appearance = 0;
		s_player_profile profile;
		long profile_index;
		if (signed_in)
		{
			player_slot_get_profile(controller, &profile, &profile_index);
			appearance = profile.appearance_words;
			s_widget_item *item = &items[controller];
			item->flags |= k_widget_item_has_appearance_flag;
			for (long word_index = 0; word_index < (long)NUMBEROF(item->appearance); ++word_index)
			{
				item->appearance[word_index] = appearance[word_index];
			}
			item->flags |= k_widget_item_has_text_flag;
			// The groups read this name after the local profile goes out of scope, as in the original.
			item->display_text = (long)profile.name_words;
		}
		/* The widgets of this controller. Labels, models and bitmaps are each numbered on their own. */
		long name_label, prompt_label, hint_label, signed_in_label, live_label1, live_label2, model0_widget,
			model1_widget, signed_in_bitmap, gamepad_bitmap;
		switch (controller)
		{
		case 0:
			name_label = 2;
			prompt_label = 22;
			hint_label = 3;
			signed_in_label = 10;
			live_label1 = 11;
			live_label2 = 12;
			model0_widget = 0;
			model1_widget = 4;
			signed_in_bitmap = 3;
			gamepad_bitmap = 7;
			break;
		case 1:
			name_label = 4;
			prompt_label = 23;
			hint_label = 5;
			signed_in_label = 13;
			live_label1 = 14;
			live_label2 = 15;
			model0_widget = 1;
			model1_widget = 5;
			signed_in_bitmap = 4;
			gamepad_bitmap = 8;
			break;
		case 2:
			name_label = 6;
			prompt_label = 24;
			hint_label = 7;
			signed_in_label = 16;
			live_label1 = 17;
			live_label2 = 18;
			model0_widget = 2;
			model1_widget = 6;
			signed_in_bitmap = 5;
			gamepad_bitmap = 9;
			break;
		default:
			name_label = 8;
			prompt_label = 25;
			hint_label = 9;
			signed_in_label = 19;
			live_label1 = 20;
			live_label2 = 21;
			model0_widget = 3;
			model1_widget = 7;
			signed_in_bitmap = 6;
			gamepad_bitmap = 10;
			break;
		}
		set_child_visible(_ui_widget_label, (short)name_label, signed_in);
		/* without a player: the prompt to join, or that there is no controller */
		c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, (short)prompt_label, false);
		if (text)
		{
			if (connected)
			{
				if (signed_in)
				{
					text->is_visible = false;
				}
				else
				{
					text->is_visible = true;
					text->widget_text_set_from_screen(_text_press_to_join);
				}
			}
			else
			{
				text->is_visible = true;
				text->widget_text_set_from_screen(_text_controller_missing);
			}
		}
		// Signed-in players see the hint even when offline.
		text = (c_label_widget_base *)find_child(_ui_widget_label, (short)hint_label, false);
		if (text)
		{
			if (signed_in)
			{
				text->is_visible = true;
				text->widget_text_set_from_screen(_text_signed_in_hint);
			}
			else
			{
				text->is_visible = false;
			}
		}
		set_child_visible(_ui_widget_label, (short)signed_in_label, signed_in);
		set_child_visible(_ui_widget_label, (short)live_label1, live);
		set_child_visible(_ui_widget_label, (short)live_label2, live);
		/* the player's figure: one widget for each of the two models */
		c_ui_widget *model = find_child(_ui_widget_model, (short)model0_widget, false);
		if (model)
		{
			model_widget_show_player((c_ui_model_view *)model, appearance, _profile_model_first);
		}
		model = find_child(_ui_widget_model, (short)model1_widget, false);
		if (model)
		{
			model_widget_show_player((c_ui_model_view *)model, appearance, _profile_model_second);
		}

		/* An empty slot shows the gamepad in place of the signed-in player's mark. */
		c_ui_widget *bitmap = find_child(_ui_widget_image, (short)signed_in_bitmap, false);
		if (bitmap)
		{
			bitmap->is_visible = signed_in;
		}
		bitmap = find_child(_ui_widget_image, (short)gamepad_bitmap, false);
		if (bitmap)
		{
			bitmap->is_visible = !signed_in;
			if (!signed_in)
			{
				/* Frame 0 means disconnected, 1 alternate and 2 standard or unrecognized. */
				short frame = input_get_gamepad_type((short)controller) > _gamepad_type_standard ?
					(short)(connected != 0) : (short)(connected ? 2 : 0);
				bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
			}
		}
		controller = player_slot_iterate_next(controller);
	} while (controller != NONE);
	widget_populate_item_groups(items, this, k_player_slot_count);
	c_ui_widget::update_tree();
}
#pragma inline_depth()

// Starts in split screen mode. Each loader below sets the mode of its own menu entry.
// @retail 0x2524cc
c_4way_signin_screen::c_4way_signin_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_signin, channel, window_slot, user_flags),
	mode(_signin_mode_split_screen)
{
}

// Creates the screen in the window that the request names. The caller sets its mode and queues it.
// @retail 0x2523e3
c_4way_signin_screen *signin_screen_new(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = new c_4way_signin_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	return screen;
}

// Opens the sign-in screen for a campaign game, queues it in the requested window and returns it.
// Each of the five modes has its own loader. All five queue and return the screen.
// @retail 0x2524a8
c_ui_screen *__stdcall signin_screen_load_campaign(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = _signin_mode_campaign;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the screen on the way to a split screen game.
// @retail 0x25240c
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = _signin_mode_split_screen;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the screen on the way to the list of system link games.
// @retail 0x252433
c_ui_screen *__stdcall signin_screen_load_system_link(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = _signin_mode_system_link;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the screen on the way to the Xbox Live menu.
// @retail 0x25245a
c_ui_screen *__stdcall signin_screen_load_xbox_live(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = _signin_mode_xbox_live;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the screen for a player who has accepted an invitation to a game.
// @retail 0x252481
c_ui_screen *__stdcall signin_screen_load_join_invite(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = _signin_mode_join_invite;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Returns the loader for this screen's mode, so that going back to it through the window history
// restores the mode.
// @retail 0x252b2c
screen_load_proc c_4way_signin_screen::get_load_proc()
{
	switch (mode)
	{
	case _signin_mode_campaign:
		return signin_screen_load_campaign;
	case _signin_mode_split_screen:
		return signin_screen_load_split_screen;
	case _signin_mode_system_link:
		return signin_screen_load_system_link;
	case _signin_mode_xbox_live:
		return signin_screen_load_xbox_live;
	}
	return signin_screen_load_join_invite;
}

/* Builds and initializes the sign-in screen. Opening it clears the window manager's choice of matchmaking
   playlist, called a hopper. */
// @retail 0x2524f8
void c_4way_signin_screen::load(void *parameters)
{
	/* The lookup records a missing screen definition even though its result is not used here. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, 0, 0 } /* without buttons or a list */
		}
	};

	build(&layout);
	c_ui_widget::initialize();
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.has_selected_hopper = false;
}

/* Opens the Press Start screen after a player confirms the choice to leave and always returns true.
   The request carries only the confirming controller's bit. */
// @retail 0x252a32
bool __stdcall signin_screen_back_confirmed(long controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, (word)(1 << controller),
		_window_channel_menu, k_window_channel_shared_window, (long)press_start_screen_open);
	parameters.load(&parameters);
	return true;
}

/* Consumes every button press from a controller whose player has yet to sign in and always returns true.
   A or Start requests the profile list. An invitation or an existing login selects online sign-in.
   If online play is required and the network is down, a dialog takes the place of the list.
   B or Back asks to return to Press Start only if nobody has signed in.
   Other button presses have no effect. */
// @retail 0x252a67
bool signin_screen_join_pressed(c_4way_signin_screen *screen, s_widget_event *event)
{
	long button = event->param;

	if (button == _gamepad_button_a || button == _gamepad_button_start)
	{
		bool live = online_is_logged_on() || screen->mode == _signin_mode_join_invite;

		player_slot_open_profile_screen(event->controller_index, live);
	}
	else if ((button == _gamepad_button_b || button == _gamepad_button_back) && player_slot_count_active() == 0)
	{
		dialog_choice_show(_window_channel_submenu, _dialog_nobody_signed_in, k_window_channel_shared_window,
			1 << event->controller_index, signin_screen_back_confirmed, 0, 0);
	}
	return true;
}

/* Handles A, Start, B and Back for a signed-in player and returns true for those buttons.
   Other buttons return false so the base screen can handle them.
   A or Start continues to the selected game or menu. B or Back leaves the screen for the last player.
   With several players signed in, a player can sign out only after their guests leave.
   Invitation mode skips the sign-out confirmation dialog. */
// @retail 0x25286d
bool signin_screen_continue_pressed(c_4way_signin_screen *screen, s_widget_event *event)
{
	bool result = true;
	long button = event->param;

	if (button == _gamepad_button_a || button == _gamepad_button_start)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, (word)(1 << event->controller_index),
			_window_channel_menu, k_window_channel_shared_window, 0);
		switch (screen->mode)
		{
		case _signin_mode_campaign:
		{
			bool live = online_is_logged_on();

			if (session_lobby_host_new_game(true, live))
			{
				long difficulty;

				session_lobby_reset_settings();
				session_lobby_initialize_game(_lobby_game_campaign);
				global_preferences_get_lobby_difficulty(&difficulty);
				window_manager_set_campaign_difficulty(difficulty);
				g_window_manager.is_campaign_resume_requested = false;
				session_lobby_set_difficulty((short)difficulty);
			}
			break;
		}
		case _signin_mode_split_screen:
			if (session_lobby_host_new_game(true, false))
			{
				session_lobby_initialize_game(_lobby_game_custom);
			}
			break;
		case _signin_mode_system_link:
			parameters.load = network_squad_browser_screen_load_system_link;
			break;
		case _signin_mode_xbox_live:
			parameters.load = xbox_live_menu_screen_load;
			break;
		case _signin_mode_join_invite:
			if (online_is_logged_on())
			{
				online_message_join_invited_game(event->controller_index, NULL, 0);
				// The next signed-in player to press A or Start opens the Xbox Live menu.
				screen->mode = _signin_mode_xbox_live;
			}
			else
			{
				dialog_ok_show(_window_channel_submenu, _dialog_invite_needs_online_play, k_window_channel_shared_window,
					(word)(1 << event->controller_index), 0, 0);
			}
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
	else if (button == _gamepad_button_b || button == _gamepad_button_back)
	{
		if (player_slot_count_active() == 1)
		{
			// back to the Xbox Live menu or else to the main menu, if the window's history has them
			if (!window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
				_screen_xbox_live_menu) &&
				!window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
					_screen_top_menu))
			{
				window_manager_open_initial_screen(_menu_open_reason_back_to_main_menu);
			}
		}
		else
		{
			long controller = event->controller_index;

			if (player_slot_count_guests(controller) > 0)
			{
				dialog_ok_show(_window_channel_submenu, _dialog_guests_still_signed_in, k_window_channel_shared_window,
					(word)(1 << controller), 0, 0);
			}
			else
			{
				s_player_slot_profile *profile = player_slot_profile_get(controller);

				if (screen->mode == _signin_mode_join_invite)
				{
					profile->callback = NULL;
					profile->sign_out();
				}
				else
				{
					profile->confirm_sign_out(NULL, _dialog_sign_out);
				}
			}
			screen->user_flags |= 1 << event->controller_index;
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// Routes events on the sign-in screen and returns true when the event is consumed.
// If the dialog channel has a current or queued screen, this handler consumes the event
// without acting on it. Progress screens also use that channel.
// A signed-out controller sends every button press to the join handler, which consumes it.
// A signed-in controller sends every button press to the continue handler. It consumes A, Start, B and Back.
// The base screen supplies the result for the remaining buttons and for all other event types.
// @retail 0x252ad7
bool c_4way_signin_screen::handle_event(s_widget_event *event)
{
	if (!window_manager_channel_in_use(_window_channel_dialog))
	{
		bool handled;

		if (TEST_FIELD_BIT(g_player_slots[event->controller_index].signed_in))
		{
			if (event->type != _widget_event_button)
			{
				return c_ui_screen::handle_event(event);
			}
			handled = signin_screen_continue_pressed(this, event);
		}
		else
		{
			if (event->type != _widget_event_button)
			{
				return c_ui_screen::handle_event(event);
			}
			handled = signin_screen_join_pressed(this, event);
		}
		if (handled)
		{
			return handled;
		}
		return c_ui_screen::handle_event(event);
	}
	return true;
}
