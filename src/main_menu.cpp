// @flags /O1 /Oi /Gr
/* The window manager opens the legal notice and the main menu during sign-in.
   The menu routes each choice to the right screen for the player's profile
   and connection, and remembers the last item selected. */

#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "main_menu.h"

/* The legal notice's virtual table at 0x4537b8 uses the same deleting destructor
   as the Appear Offline screen. */
class c_legalese_screen : public c_screen_with_menu
{
public:
	c_legalese_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_legalese_acceptance_list list;
};

/* The main menu's virtual table at 0x453828 shares a deleting destructor with
   the multiplayer controller settings screen. */
class c_main_menu_screen : public c_screen_with_menu
{
public:
	c_main_menu_screen(long a, long b, word user_flags);

	virtual void v3();
	virtual bool v10(s_widget_event *event);
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_main_menu_list list;
	long pending_live_controller_index;
};

/* The window manager shows this notice once before Press Start when online play is required. */
// @retail 0x14741b
c_ui_screen *__stdcall legalese_open(s_screen_parameters *parameters)
{
	c_legalese_screen *screen = new c_legalese_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x147459
c_legalese_screen::c_legalese_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xcb, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x14748e
screen_load_proc c_legalese_screen::get_load_proc()
{
	return legalese_open;
}

// @retail 0x14752c
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters)
{
	c_main_menu_screen *screen = new c_main_menu_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x14756a
c_main_menu_screen::c_main_menu_screen(long a, long b, word user_flags) :
	c_screen_with_menu(6, a, b, user_flags, &list),
	list(user_flags),
	pending_live_controller_index(NONE)
{
}

// @retail 0x1475a3
screen_load_proc c_main_menu_screen::get_load_proc()
{
	return main_menu_open;
}

// @retail 0x2304d2
c_legalese_acceptance_list::c_legalese_acceptance_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_legalese_acceptance_list::handle_item)
{
	data = user_interface_data_new("legalese acceptance list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
	accepted = false;
}

// @retail 0x230738
c_main_menu_list::c_main_menu_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_main_menu_list::handle_item)
{
	data = user_interface_data_new("main menu list", 5, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* The list shows Decline first and Accept second. */
// @retail 0x230591
void c_legalese_acceptance_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0xe000223;
			break;
		case 1:
			string_handle = 0x7000224;
			break;
		default:
			string_handle = 0;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

void __stdcall window_manager_open_initial_screen(long reason);
void xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2);

/* Declining opens the dashboard. Accepting continues to the initial screen. */
// @retail 0x2305d0
void c_legalese_acceptance_list::handle_item(s_controller_reference **controller, long *item)
{
	switch ((short)*item)
	{
	case 0:
		xbox_open_system_menu(0, 0, 0, 0);
		break;
	case 1:
		window_manager_open_initial_screen(0);
		break;
	}
}

/* Event 6 also accepts the notice without going through the list. */
// @retail 0x2305f5
bool c_legalese_screen::v10(s_widget_event *event)
{
	bool event_consumed_flag;
	if (event->type == 6)
	{
		window_manager_open_initial_screen(0);
		event_consumed_flag = true;
	}
	else
	{
		event_consumed_flag = c_ui_screen::v10(event);
	}
	return event_consumed_flag;
}

/* The low half of the item handle selects the label. Its index must agree with handle_item. */
// @retail 0x2307c8
void c_main_menu_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x800010b;
			break;
		case 1:
			string_handle = 0x9000283;
			break;
		case 2:
			string_handle = 0xb000284;
			break;
		case 3:
			string_handle = 0xa000285;
			break;
		case 4:
			string_handle = 0x8000286;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

struct s_player_profile
{
	dword data[0x78];
};

bool player_slots_has_online_user(void);
bool transport_is_started(void);
bool online_is_logged_on();
word player_slots_signed_in_mask(void);
void player_slots_sign_out_all(void);
void __stdcall main_menu_request(long a);
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_xbox_live(s_screen_parameters *parameters);
bool __stdcall dialog_callback_split_screen_sign_in(long controller_index);
bool __stdcall dialog_callback_system_link_sign_in(long controller_index);
bool __stdcall dialog_callback_dashboard_network_configuration(long controller_index);

/* The PC version keeps the last choice and dirty flag in saved preferences.
   The window manager holds the online play requirement and campaign choice. */

#include "saved_preferences.h"


/* The campaign flag brings a single online player back to this menu from the campaign options. */
// @retail 0x230888
void main_menu_list_choose_campaign(s_controller_reference **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(1, 0x32, 4, 1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)campaign_options_dialog_load);
		parameters.load(&parameters);
		g_window_manager.was_campaign_chosen = true;
	}
}

/* An online user can go straight to the Xbox Live sign-in screen. Otherwise the account
   picker needs a local profile, and the menu remembers which controller opened it. */
// @retail 0x2308e0
void __stdcall main_menu_list_choose_xbox_live(c_main_menu_list *list, s_controller_reference **controller)
{
	s_player_profile profile;
	s_screen_parameters parameters;

	parameters.field_c = 0;
	if (player_slots_has_online_user())
	{
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)signin_screen_load_xbox_live);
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
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)online_open_account_picker);
			parameters.load(&parameters);
			screen->pending_live_controller_index = (*controller)->controller_index;
		}
		else
		{
			player_slots_sign_out_all();
			main_menu_request(0);
		}
	}
	else
	{
		dialog_choice_show(1, 0x23, 4, 1 << (*controller)->controller_index, dialog_callback_dashboard_network_configuration, 0, 0);
	}
}

/* An online player must confirm leaving Xbox Live before split-screen sign-in. */
// @retail 0x2309ec
void main_menu_list_choose_split_screen(s_controller_reference **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(1, 0x32, 4, 1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		if (online_is_logged_on())
		{
			dialog_choice_show(3, 0x78, 4, 1 << (*controller)->controller_index, dialog_callback_split_screen_sign_in, 0, 0);
		}
		else
		{
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)signin_screen_load_split_screen);
			parameters.load(&parameters);
		}
	}
}

/* System Link asks online players to leave Xbox Live. If networking is unavailable
   at sign-in, the warning goes to all signed-in players. */
// @retail 0x230a64
void main_menu_list_choose_system_link(s_controller_reference **controller)
{
	bool connected = transport_is_started();

	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(1, 0x32, 4, 1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		if (online_is_logged_on())
		{
			dialog_choice_show(3, 0x78, 4, 1 << (*controller)->controller_index, dialog_callback_system_link_sign_in, 0, 0);
		}
		else if (connected)
		{
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)signin_screen_load_system_link);
			parameters.load(&parameters);
		}
		else
		{
			dialog_ok_show(1, 0x3b, 4, player_slots_signed_in_mask(), 0, 0);
		}
	}
}

// @retail 0x230aff
void main_menu_list_choose_settings(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)settings_screen_load);
	parameters.load(&parameters);
}

/* The menu remembers the choice even when it leads to a warning. */
// @retail 0x230827
void c_main_menu_list::handle_item(s_controller_reference **controller, long *item)
{
	long index = *item & 0xffff;

	global_preferences_globals.current.last_main_menu_item = index;
	global_preferences_globals.dirty = true;
	switch (index)
	{
	case 0:
		main_menu_list_choose_campaign(controller);
		break;
	case 1:
		main_menu_list_choose_xbox_live(this, controller);
		break;
	case 2:
		main_menu_list_choose_split_screen(controller);
		break;
	case 3:
		main_menu_list_choose_system_link(controller);
		break;
	case 4:
		main_menu_list_choose_settings(controller);
		break;
	}
}

void __stdcall window_manager_open_initial_screen(long reason);

/* Reason 1 skips the Xbox Live menu when the sign-out dialog finishes. */
// @retail 0x230c7d
void __stdcall main_menu_screen_sign_out_done(long player, bool signed_in)
{
	window_manager_open_initial_screen(1);
}



void session_lobby_initialize_game(long mode);
short player_slot_count_active(void);
void window_manager_sign_out();

/* Returning to the menu ends profile editing, resets the lobby and restores the last choice.
   If there is no longer exactly one active player, the menu starts sign-in over. */
// @retail 0x230b32
void c_main_menu_screen::v19()
{
	if (g_window_manager.profile_edit.profile_index != NONE)
		profile_edit_end();
	session_lobby_initialize_game(NONE);
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	set_user_flags(player_slots_signed_in_mask());
	c_ui_screen::v19();
	if (player_slot_count_active() != 1)
	{
		window_manager_sign_out();
		main_menu_request(0);
	}
	if (global_preferences_globals.current.last_main_menu_item >= 0 && global_preferences_globals.current.last_main_menu_item < 5)
		list.select_item((short)global_preferences_globals.current.last_main_menu_item);
	g_window_manager.was_campaign_chosen = false;
}

/* Once a user signs in, the menu repeats the Xbox Live choice for the original controller.
   A lost connection cancels the choice. Each pending content error appears only once. */
// @retail 0x230ba6
void c_main_menu_screen::v3()
{
	c_ui_widget::v3();
	long controller_index = pending_live_controller_index;
	if (controller_index != NONE)
	{
		if (!transport_is_started())
		{
			pending_live_controller_index = NONE;
		}
		else if (player_slots_has_online_user())
		{
			s_main_menu_selection press;
			s_main_menu_selection *reference = &press;

			press.type = 5;
			press.controller_index = controller_index;
			press.param = 0;
			press.source = 0xff;
			main_menu_list_choose_xbox_live(&list, (s_controller_reference **)&reference);
			pending_live_controller_index = NONE;
		}
	}
	if (g_window_manager.music_and_content_status[4])
	{
		dialog_ok_show(3, 0x2c, 4, player_slots_signed_in_mask(), 0, 0);
		g_window_manager.music_and_content_status[4] = false;
	}
}

/* Pressing B or Back asks a signed-in player whether to sign out. */
// @retail 0x230c2b
bool c_main_menu_screen::v10(s_widget_event *event)
{
	long controller_index = event->controller_index;
	if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[controller_index].signed_in) && event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			((s_player_slot_sign_in_view *)g_player_slots)[controller_index].profile.show_dialog(main_menu_screen_sign_out_done, 0x30);
			return true;
		}
	}
	return c_ui_screen::v10(event);
}
