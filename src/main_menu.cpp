// @flags /O1 /Oi /Gr
/* The window manager can open the legal notice before sign-in and the main menu after sign-in.
   The menu routes each choice to the right screen for the player's profile
   and connection, and remembers the last item selected.
   Start at legalese_open or main_menu_open, then c_main_menu_list::handle_item for the menu choices. */

#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "main_menu.h"

#include "window_manager.h"
#include "level_catalog.h"
#include "record_pool.h"
#include "xbox_image_launch.h"
#include "player_slot_state.h"
#include "transport_state.h"
#include "online_tasks.h"
#include "main_map_resources.h"
#include "menu_screens.h"
#include "online_account_picker.h"
#include "signin_screen.h"
#include "dialog_callbacks.h"
#include "session_lobby.h"
#include "settings_menu_rows.h"
#include "player_profile_storage.h"
#include "saved_preferences.h"
#include "screen_ids.h"

/* The rows of the legal notice, then the string handles of their labels (see string_handles.h). */
enum
{
	_legal_notice_row_decline = 0,
	_legal_notice_row_accept,
	k_legal_notice_row_count,

	_text_legal_notice_decline = 0xe000223,
	_text_legal_notice_accept = 0x7000224
};

/* The rows of the main menu. */
enum e_main_menu_row
{
	_main_menu_row_campaign = 0,
	_main_menu_row_xbox_live,
	_main_menu_row_split_screen,
	_main_menu_row_system_link,
	_main_menu_row_settings,
	k_main_menu_row_count
};

enum
{
	/* String handles for the labels of three rows. Those of Campaign and Settings are in settings_menu_rows.h. */
	_text_xbox_live = 0x9000283,
	_text_split_screen = 0xb000284,
	_text_system_link = 0xa000285
};

/* The legal notice, a screen with a list of two answers, Decline and Accept.
   Its virtual table at 0x4537b8 uses the same deleting destructor as the Appear Offline screen. */
class c_legalese_screen : public c_screen_with_menu
{
public:
	c_legalese_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_legalese_acceptance_list list;
};

/* The main menu, a screen with a list of five choices. pending_live_controller_index is the controller
   whose choice of Xbox Live waits until a user is signed in online, or NONE.
   The virtual table at 0x453828 shares a deleting destructor with the multiplayer controller settings screen. */
class c_main_menu_screen : public c_screen_with_menu
{
public:
	c_main_menu_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_main_menu_list list;
	long pending_live_controller_index;
};

/* Queues the legal notice in the requested window and returns its screen.
   The window manager shows it once before Press Start if online play is required
   and no player is signed in. */
// @retail 0x14741b
c_ui_screen *__stdcall legalese_open(s_screen_parameters *parameters)
{
	c_legalese_screen *screen = new c_legalese_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Builds the notice with its own list of choices.
// @retail 0x147459
c_legalese_screen::c_legalese_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_legalese, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Returns the function that reopens the legal notice.
// @retail 0x14748e
screen_load_proc c_legalese_screen::get_load_proc()
{
	return legalese_open;
}

// Queues the main menu in the requested window and returns the new screen.
// @retail 0x14752c
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters)
{
	c_main_menu_screen *screen = new c_main_menu_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Builds the main menu with no pending Xbox Live choice.
// @retail 0x14756a
c_main_menu_screen::c_main_menu_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_top_menu, channel, window_slot, user_flags, &list),
	list(user_flags),
	pending_live_controller_index(NONE)
{
}

// Returns the function that reopens the main menu.
// @retail 0x1475a3
screen_load_proc c_main_menu_screen::get_load_proc()
{
	return main_menu_open;
}

// Creates the Decline and Accept rows and connects them to the notice handler.
// @retail 0x2304d2
c_legalese_acceptance_list::c_legalese_acceptance_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_legalese_acceptance_list::handle_item)
{
	data = user_interface_data_new("legalese acceptance list", k_legal_notice_row_count, sizeof(s_list_item_datum));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
	unused_acceptance_flag = false;
}

// Allocates one record per menu choice and connects the list to its selection handler.
// @retail 0x230738
c_main_menu_list::c_main_menu_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_main_menu_list::handle_item)
{
	data = user_interface_data_new("main menu list", k_main_menu_row_count, sizeof(s_list_item_datum));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* Sets the row's label to Decline for the first row or Accept for the second. */
// @retail 0x230591
void c_legalese_acceptance_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_item(widget)->datum_index)
		{
		case _legal_notice_row_decline:
			string_handle = _text_legal_notice_decline;
			break;
		case _legal_notice_row_accept:
			string_handle = _text_legal_notice_accept;
			break;
		default:
			string_handle = 0;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Handles the player's choice on the legal notice.
   Decline opens the dashboard. Accept opens the initial screen. */
// @retail 0x2305d0
void c_legalese_acceptance_list::handle_item(s_controller_reference **controller, long *item)
{
	switch ((short)*item)
	{
	case _legal_notice_row_decline:
		xbox_open_system_menu(_dashboard_page_main_menu, 0, 0, 0);
		break;
	case _legal_notice_row_accept:
		window_manager_open_initial_screen(_menu_open_reason_none);
		break;
	}
}

/* Handles a legal notice event and returns true if the screen consumes it.
   Continue accepts the notice without going through the list. The base screen
   handles other events. */
// @retail 0x2305f5
bool c_legalese_screen::handle_event(s_widget_event *event)
{
	bool event_consumed_flag;

	if (event->type == _widget_event_continue)
	{
		window_manager_open_initial_screen(_menu_open_reason_none);
		event_consumed_flag = true;
	}
	else
	{
		event_consumed_flag = c_ui_screen::handle_event(event);
	}
	return event_consumed_flag;
}

/* Sets the menu row's label according to its place in the list. */
// @retail 0x2307c8
void c_main_menu_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_item(widget)->datum_index)
		{
		case _main_menu_row_campaign:
			string_handle = _text_campaign;
			break;
		case _main_menu_row_xbox_live:
			string_handle = _text_xbox_live;
			break;
		case _main_menu_row_split_screen:
			string_handle = _text_split_screen;
			break;
		case _main_menu_row_system_link:
			string_handle = _text_system_link;
			break;
		case _main_menu_row_settings:
			string_handle = _text_settings;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* Opens the campaign options, or a warning if the game requires online play.
   was_campaign_chosen brings a single online player back to this menu from the campaign options. */
// @retail 0x230888
void main_menu_list_choose_campaign(s_controller_reference **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(_window_channel_dialog, _dialog_online_play_required, k_window_channel_shared_window,
			1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
			_window_channel_submenu, k_window_channel_shared_window, (long)campaign_options_dialog_load);
		parameters.load(&parameters);
		g_window_manager.was_campaign_chosen = true;
	}
}

/* Opens the Xbox Live sign-in screen if a user is online, or else the account picker. The menu
   remembers which controller opened the picker. A missing profile signs everyone out.
   Without a connection a dialog offers the dashboard's network settings. */
// @retail 0x2308e0
void __stdcall main_menu_list_choose_xbox_live(c_main_menu_list *list, s_controller_reference **controller)
{
	s_player_profile profile;
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	if (player_slots_has_online_user())
	{
		screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
			_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_xbox_live);
		parameters.load(&parameters);
	}
	else if (transport_is_started())
	{
		c_main_menu_screen *screen = (c_main_menu_screen *)list->get_screen();
		s_controller_reference *reference = *controller;
		s_player_slot_profile *slot_profile = player_slot_profile_get(reference->controller_index);
		long profile_index;

		player_slot_get_profile(reference->controller_index, &profile, &profile_index);
		if (profile_index != NONE)
		{
			slot_profile->initialize(reference->controller_index);
			slot_profile->set_profile_index(profile_index);
			screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
				_window_channel_submenu, k_window_channel_shared_window, (long)online_open_account_picker);
			parameters.load(&parameters);
			screen->pending_live_controller_index = (*controller)->controller_index;
		}
		else
		{
			player_slots_sign_out_all();
			main_menu_request(_menu_open_reason_none);
		}
	}
	else
	{
		dialog_choice_show(_window_channel_dialog, _dialog_connection_unavailable, k_window_channel_shared_window,
			1 << (*controller)->controller_index, dialog_callback_dashboard_network_configuration, 0, 0);
	}
}

/* Opens split-screen sign-in, or a warning if the game requires online play.
   An online player must first confirm leaving Xbox Live. */
// @retail 0x2309ec
void main_menu_list_choose_split_screen(s_controller_reference **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(_window_channel_dialog, _dialog_online_play_required, k_window_channel_shared_window,
			1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		if (online_is_logged_on())
		{
			dialog_choice_show(_window_channel_submenu, _dialog_leave_online_service, k_window_channel_shared_window,
				1 << (*controller)->controller_index, dialog_callback_split_screen_sign_in, 0, 0);
		}
		else
		{
			screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
				_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_split_screen);
			parameters.load(&parameters);
		}
	}
}

/* Opens System Link sign-in, or a warning if the game requires online play. Online players must first
   confirm leaving Xbox Live. If networking is unavailable, the warning goes to all signed-in players. */
// @retail 0x230a64
void main_menu_list_choose_system_link(s_controller_reference **controller)
{
	bool connected = transport_is_started();

	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(_window_channel_dialog, _dialog_online_play_required, k_window_channel_shared_window,
			1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		if (online_is_logged_on())
		{
			dialog_choice_show(_window_channel_submenu, _dialog_leave_online_service, k_window_channel_shared_window,
				1 << (*controller)->controller_index, dialog_callback_system_link_sign_in, 0, 0);
		}
		else if (connected)
		{
			screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
				_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_system_link);
			parameters.load(&parameters);
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, _dialog_system_link_unavailable, k_window_channel_shared_window,
				player_slots_signed_in_mask(), 0, 0);
		}
	}
}

// Opens Settings for the controller that selected it.
// @retail 0x230aff
void main_menu_list_choose_settings(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
		_window_channel_menu, k_window_channel_shared_window, (long)settings_screen_load);
	parameters.load(&parameters);
}

/* Opens the screen of the chosen row, whose number is the low word of the item's index.
   The menu remembers the choice even when it leads to a warning. */
// @retail 0x230827
void c_main_menu_list::handle_item(s_controller_reference **controller, long *item)
{
	long index = *item & k_record_pool_index_mask;

	global_preferences_globals.current.last_main_menu_item = index;
	global_preferences_globals.dirty = true;
	switch (index)
	{
	case _main_menu_row_campaign:
		main_menu_list_choose_campaign(controller);
		break;
	case _main_menu_row_xbox_live:
		main_menu_list_choose_xbox_live(this, controller);
		break;
	case _main_menu_row_split_screen:
		main_menu_list_choose_split_screen(controller);
		break;
	case _main_menu_row_system_link:
		main_menu_list_choose_system_link(controller);
		break;
	case _main_menu_row_settings:
		main_menu_list_choose_settings(controller);
		break;
	}
}

/* Reopens the initial screen after sign-out, skipping the Xbox Live menu.
   One remaining player gets the main menu. Otherwise the game shows Press Start unless
   no players remain and online play requires a legal notice that has not yet appeared. */
// @retail 0x230c7d
void __stdcall main_menu_screen_sign_out_done(long player, bool succeeded_immediately)
{
	window_manager_open_initial_screen(_menu_open_reason_back_to_main_menu);
}

short player_slot_count_active(void);

/* Sets up the main menu when it loads. Ends profile editing, updates the lobby names and restores
   the last choice if it is a valid menu row.
   If the number of active players is not one, the menu ends the online logon and reopens the initial screen. */
// @retail 0x230b32
void c_main_menu_screen::on_loaded()
{
	if (g_window_manager.profile_edit.profile_index != NONE)
	{
		profile_edit_end();
	}
	session_lobby_initialize_game(NONE);
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	set_user_flags(player_slots_signed_in_mask());
	c_ui_screen::on_loaded();
	if (player_slot_count_active() != 1)
	{
		window_manager_sign_out();
		main_menu_request(_menu_open_reason_none);
	}
	if (global_preferences_globals.current.last_main_menu_item >= 0 &&
		global_preferences_globals.current.last_main_menu_item < k_main_menu_row_count)
	{
		list.select_item((short)global_preferences_globals.current.last_main_menu_item);
	}
	g_window_manager.was_campaign_chosen = false;
}

/* Updates the menu widgets, checks for a pending Xbox Live choice and reports content errors.
   Once a user signs in, the menu repeats the choice for the original controller.
   A lost connection cancels the choice. Each pending content error appears only once. */
// @retail 0x230ba6
void c_main_menu_screen::update_tree()
{
	c_ui_widget::update_tree();
	long controller_index = pending_live_controller_index;

	if (controller_index != NONE)
	{
		if (!transport_is_started())
		{
			pending_live_controller_index = NONE;
		}
		else if (player_slots_has_online_user())
		{
			s_controller_event press;
			s_controller_event *reference = &press;

			// The menu handler reads the controller index from this simulated A press.
			// Its first two fields have the same layout as s_controller_reference.
			press.type = _widget_event_button;
			press.controller_index = controller_index;
			press.param = _gamepad_button_a;
			press.amount = (int)k_menu_event_button_amount;
			main_menu_list_choose_xbox_live(&list, (s_controller_reference **)&reference);
			pending_live_controller_index = NONE;
		}
	}
	if (g_window_manager.music_and_content_status[k_content_failed_status])
	{
		dialog_ok_show(_window_channel_submenu, _dialog_content_search_failed, k_window_channel_shared_window,
			player_slots_signed_in_mask(), 0, 0);
		g_window_manager.music_and_content_status[k_content_failed_status] = false;
	}
}

/* Handles a main menu event and returns true if the screen consumes it.
   B or Back asks a signed-in player whether to sign out. The base screen
   handles other events. */
// @retail 0x230c2b
bool c_main_menu_screen::handle_event(s_widget_event *event)
{
	long controller_index = event->controller_index;

	if (TEST_FIELD_BIT(g_player_slots[controller_index].signed_in) &&
		event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			// The sign-in view is another layout of the same slot, which names the pending profile.
			// The lookup is the one in player_slot_profile_get. It stays written out to match the original's code.
			((s_player_slot_sign_in_view *)g_player_slots)[controller_index].sign_in_profile.show_dialog(
				main_menu_screen_sign_out_done, _dialog_sign_out);
			return true;
		}
	}
	return c_ui_screen::handle_event(event);
}
