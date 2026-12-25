// @flags /O1 /Gr
/* The campaign, Xbox Live and settings menus queue screens on channel a in window b.
   The window manager saves the loader from slot 26 of each screen's virtual table so it can
   reopen that screen when the player goes back. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>

#include "menu_screens.h"
#include "window_manager.h"
#include "player_slot_state.h"
#include "online_y_menu_screen.h"
#include "postgame_statistics.h"
#include "signin_screen.h"
#include "record_pool.h"
#include "matchmaking_hopper_list.h"
#include "session_lobby_hosting.h"
#include "party_and_match_sessions.h"
#include "session_lobby.h"
#include "session_local_users.h"
#include "window_manager_events.h"
#include "xbox_image_launch.h"
#include "game_time_and_random.h"
#include "sound_playback.h"
#include "player_slots.h"
#include "mission_objectives.h"
#include "localized_string_tables.h"
#include "unicode_strings.h"
#include "online_tasks.h"
#include "widget_buttons_and_text.h"
#include "online_daily_message.h"
#include "name_buffer.h"

#pragma intrinsic(memcpy)
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "window_channels.h"
#include "globals.h"
#include "dialog_screens.h"
#include "settings_and_options_screens.h"
#include "player_slot_sign_in.h"

class c_settings_screen : public c_screen_with_menu
{
public:
	c_settings_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_profile_variant_menu list;
};

class c_xbox_live_menu_screen : public c_screen_with_menu
{
public:
	c_xbox_live_menu_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	bool has_checked_daily_message;
	s_ui_string_buffer message_of_the_day;
	c_xbox_live_menu_list list;
};

class c_pause_game_screen : public c_screen_with_menu
{
public:
	c_pause_game_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_pause_game_list list;
	s_ui_string_buffer text;
};

class c_mp_controller_settings_screen : public c_screen_with_menu
{
public:
	c_mp_controller_settings_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_mp_controller_settings_game_list list;
};

class c_mp_player_settings_screen : public c_screen_with_menu
{
public:
	c_mp_player_settings_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_mp_player_settings_game_list list;
};

class c_squad_privacy_screen : public c_screen_with_menu
{
public:
	c_squad_privacy_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_squad_privacy_setting_list list;
};

class c_handicap_settings_screen : public c_screen_with_menu
{
public:
	c_handicap_settings_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_handicap_settings_edit_list list;
};

class c_mp_change_teams_screen : public c_screen_with_menu
{
public:
	c_mp_change_teams_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_mp_change_teams_list list;
};

class c_variant_editing_screen : public c_screen_with_menu
{
public:
	c_variant_editing_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_variant_editing_options_list list;
};

class c_profile_edit_menu_screen : public c_screen_with_menu
{
public:
	c_profile_edit_menu_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_player_profile_edit_list list;
	bool is_new_profile;
};

// The dialog describes the highlighted campaign option. It offers to resume a saved game
// when the active profile has one.
// @retail 0x230616
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters)
{
	c_campaign_options_dialog *screen = new c_campaign_options_dialog(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230656
c_campaign_options_dialog::c_campaign_options_dialog(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xda, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x23068b
screen_load_proc c_campaign_options_dialog::get_load_proc()
{
	return campaign_options_dialog_load;
}

// @retail 0x230691
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters)
{
	c_settings_screen *screen = new c_settings_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opening Settings from the main menu saves the edited variant if writable and clears the selection.
// @retail 0x2306cf
c_settings_screen::c_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0x13, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	game_variant_commit_changes();
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.has_selected_hopper = false;
}

// @retail 0x230714
screen_load_proc c_settings_screen::get_load_proc()
{
	return settings_screen_load;
}

// @retail 0x23071a deleting c_settings_screen
// @retail 0x2326a7 destructor c_settings_screen
// @retail 0x232671 destructor c_profile_variant_menu
// @retail 0x14750b destructor c_ui_list_entry

// B or Back from a signed-in controller returns to the four-player sign-in screen.
// If that screen is no longer in the window history, the menu opens it in Xbox Live mode.
// @retail 0x2311b1
bool c_xbox_live_menu_screen::handle_event(s_widget_event *event)
{
	if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[event->controller_index].signed_in) && event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (!window_manager_return_to_screen(5, 4, 0x1e))
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_screen_parameters *)&parameters, k_screen_is_return_flag | k_screen_skips_history_flag | k_screen_clears_history_flag, 0, player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_xbox_live);
				parameters.load(&parameters);
			}
			return true;
		}
	}
	return c_ui_screen::handle_event(event);
}

// @retail 0x230c87
screen_load_proc c_xbox_live_menu_screen::get_load_proc()
{
	return xbox_live_menu_screen_load;
}

// @retail 0x230ea2
c_xbox_live_menu_list::c_xbox_live_menu_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_xbox_live_menu_list::handle_item)
{
	data = user_interface_data_new("xbox live menu list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* The low half of the item ID selects the label and the matching action in handle_item. */
// @retail 0x230f36
void c_xbox_live_menu_list::bind_item_row(c_ui_widget *item, long unused)
{
	long datum = ((c_ui_list_entry *)item)->datum_index;

	if (datum != NONE)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);
		if (text)
		{
			long string_handle;

			switch (datum & 0xffff)
			{
			case 0:
				string_handle = 0xa00041f;
				break;
			case 1:
				string_handle = 0x9000420;
				break;
			case 2:
				string_handle = 0xb000421;
				break;
			case 3:
				string_handle = 0x10000445;
				break;
			default:
				string_handle = 0;
				break;
			}
			text->widget_text_set_from_screen(string_handle);
		}
	}
}

// @retail 0x2310b7
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_menu_screen *screen = new c_xbox_live_menu_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2310f9
c_xbox_live_menu_screen::c_xbox_live_menu_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xba, channel, window_slot, user_flags, &list),
	has_checked_daily_message(false),
	list(user_flags)
{
}

// @retail 0x23113d deleting c_xbox_live_menu_screen
// @retail 0x23115b destructor c_xbox_live_menu_screen
// @retail 0x2325c5 destructor c_xbox_live_menu_list


/* The PC build keeps the last Xbox Live menu choice and the flag to save it in the shared preferences. */
#include "saved_preferences.h"
bool g_session_lobby_countdown_requested;

struct s_matchmaking_hopper_map_block
{
	byte data[0x15cb8];
};

// Confirming the download exits the game and starts the content downloader.
// @retail 0x230e98
bool __stdcall xbox_live_menu_download_confirmed(long controller_index)
{
	xbox_launch_content_downloader();
	return true;
}

// The first choice requests a countdown on the player's last playlist. The second opens the playlist
// selection screen and the third hosts a custom game. The menu remembers all choices except downloads.
// @retail 0x230f92
void c_xbox_live_menu_list::handle_item(s_controller_reference **controller, long *item)
{
	s_matchmaking_hopper_map_block block;

	if (*item != NONE)
	{
		long index = *item & 0xffff;

		if (index != 3)
		{
			global_preferences_globals.current.last_xbox_live_menu_item = index;
			global_preferences_globals.dirty = true;
		}
		switch (index)
		{
		case 0:
			if (matchmaking_is_available())
			{
				long hopper_index = player_slot_get_last_playlist((*controller)->controller_index);

				// The player stays in the current sessions if the map block cannot be read.
				if (matchmaking_hopper_read_map_block(hopper_index, &block))
				{
					session_lobby_leave_both(true);
					if (network_session_manager_host_session(2, NULL, NULL))
					{
						session_lobby_reset_settings();
						session_lobby_initialize_game(3);
						network_session_interface_set_lobby_mode(2);
						window_manager_set_hopper_index(hopper_index);
						session_lobby_set_hopper(hopper_index);
						g_session_lobby_countdown_requested = true;
					}
				}
			}
			else
			{
				matchmaking_hopper_file_is_downloading(NULL);
			}
			break;
		case 1:
			if (matchmaking_is_available())
			{
				window_manager_open_channel_5_screen(1 << (*controller)->controller_index, (long)playlist_listing_screen_load_matchmaking);
			}
			else
			{
				matchmaking_hopper_file_is_downloading(NULL);
			}
			break;
		case 2:
			session_lobby_leave_both(true);
			if (network_session_manager_host_session(2, NULL, NULL))
			{
				session_lobby_initialize_game(2);
			}
			break;
		case 3:
			dialog_choice_show(1, 0xa3, 4, 1 << (*controller)->controller_index, xbox_live_menu_download_confirmed, 0, 0);
			break;
		}
	}
}

// All signed-in controllers can use the menu. The saved choice determines which row has focus.
// @retail 0x231170
void c_xbox_live_menu_screen::on_loaded()
{
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.has_selected_hopper = false;
	set_user_flags(player_slots_signed_in_mask());
	c_ui_screen::on_loaded();
	if (global_preferences_globals.current.last_xbox_live_menu_item >= 0 && global_preferences_globals.current.last_xbox_live_menu_item < 4)
	{
		list.select_item((short)global_preferences_globals.current.last_xbox_live_menu_item);
	}
}

// @retail 0x2312c2
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters)
{
	c_clan_options_screen *screen = new c_clan_options_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x231304
c_clan_options_screen::c_clan_options_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xd9, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x23133f deleting c_clan_options_screen
// @retail 0x231393 destructor c_clan_options_screen
// @retail 0x23135d destructor c_clan_options_list

// @retail 0x231339
screen_load_proc c_clan_options_screen::get_load_proc()
{
	return clan_options_screen_load;
}

// @retail 0x2313a8
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters)
{
	c_friends_options_screen *screen = new c_friends_options_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2313ea
c_friends_options_screen::c_friends_options_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xd8, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x231425 deleting c_friends_options_screen
// @retail 0x231479 destructor c_friends_options_screen
// @retail 0x231443 destructor c_friends_options_list

// @retail 0x23141f
screen_load_proc c_friends_options_screen::get_load_proc()
{
	return friends_options_screen_load;
}

// @retail 0x231e2e
c_pause_game_list_item::c_pause_game_list_item()
{
}

// Start closes the pause menu regardless of which item has focus.
// @retail 0x231e5c
bool c_pause_game_list_item::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_start)
	{
		get_screen()->start_animation(3);
		return true;
	}
	return c_ui_list_entry::handle_event(event);
}

// @retail 0x231e88
c_pause_game_list::c_pause_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_pause_game_list::handle_item)
{
	data = user_interface_data_new("pause game list", 5, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2320c4
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters)
{
	c_pause_game_screen *screen = new c_pause_game_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Unless the game clock is already active and paused, the campaign menu sets the pause flag
// and asks the sound system to pause eligible voice streams and impulse sounds.
// @retail 0x23203e
c_pause_game_screen::c_pause_game_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0x12, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	if (!(byte)game_time_is_paused())
	{
		g_game_time_globals->is_paused = true;
		sound_system_pause_or_resume(0);
	}
}

// @retail 0x231daf
screen_load_proc c_pause_game_screen::get_load_proc()
{
	return campaign_pause_screen_create;
}

// The campaign and multiplayer pause menus share the controller settings screen.
// @retail 0x231db5
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters)
{
	c_mp_controller_settings_screen *screen = new c_mp_controller_settings_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x231df3
c_mp_controller_settings_screen::c_mp_controller_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xc8, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

/* B or Back ends any active profile edit before the screen handles the button. */
// @retail 0x2b51b7
bool c_mp_controller_settings_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (g_window_manager.profile_edit.profile_index != NONE)
				profile_edit_end();
			break;
		}
	}
	return c_ui_screen::handle_event(event);
}

// @retail 0x1475a9 deleting c_mp_controller_settings_screen
// @retail 0x232519 destructor c_mp_controller_settings_screen

// @retail 0x231e28
screen_load_proc c_mp_controller_settings_screen::get_load_proc()
{
	return mp_controller_settings_screen_load;
}

// The multiplayer pause menu opens player settings for the controller that chose them.
// @retail 0x23252e
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters)
{
	c_mp_player_settings_screen *screen = new c_mp_player_settings_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x23256c
c_mp_player_settings_screen::c_mp_player_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xc4, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

/* Player settings and controller settings share the same exit behavior. */
bool c_mp_player_settings_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (g_window_manager.profile_edit.profile_index != NONE)
				profile_edit_end();
			break;
		}
	}
	return c_ui_screen::handle_event(event);
}

// @retail 0x2325a1
screen_load_proc c_mp_player_settings_screen::get_load_proc()
{
	return mp_player_settings_screen_load;
}

// The squad's privacy setting determines who may join.
// @retail 0x2325fb
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters)
{
	c_squad_privacy_screen *screen = new c_squad_privacy_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x232639
c_squad_privacy_screen::c_squad_privacy_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0x19, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x23266b
screen_load_proc c_squad_privacy_screen::get_load_proc()
{
	return squad_privacy_screen_load;
}

// @retail 0x2323c3
c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters)
{
	c_handicap_settings_screen *screen = new c_handicap_settings_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x232401
c_handicap_settings_screen::c_handicap_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0x2d, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2325a7 deleting c_handicap_settings_screen
// @retail 0x2bb4bd destructor c_handicap_settings_screen

// @retail 0x232433
screen_load_proc c_handicap_settings_screen::get_load_proc()
{
	return handicap_settings_screen_load;
}

// Players can choose a different team from the pause menu during a multiplayer game.
// @retail 0x23246a
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters)
{
	c_mp_change_teams_screen *screen = new c_mp_change_teams_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2324a8
c_mp_change_teams_screen::c_mp_change_teams_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xc6, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2324dd
screen_load_proc c_mp_change_teams_screen::get_load_proc()
{
	return mp_change_teams_screen_load;
}

// The variant editor groups the current game's settings by category.
// @retail 0x23764f
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters)
{
	c_variant_editing_screen *screen = new c_variant_editing_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x23768d
c_variant_editing_screen::c_variant_editing_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0xb2, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b778a deleting c_variant_editing_screen
// @retail 0x2376fe destructor c_variant_editing_screen
// @retail 0x2376c8 destructor c_variant_editing_options_list

// @retail 0x2376c2
screen_load_proc c_variant_editing_screen::get_load_proc()
{
	return variant_editing_screen_load;
}

// The new profile flag makes the editor assign the profile to a controller on exit.
// @retail 0x237713
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters)
{
	c_profile_edit_menu_screen *screen = new c_profile_edit_menu_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->is_new_profile = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2ba666
c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters)
{
	c_profile_edit_menu_screen *screen = new c_profile_edit_menu_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x237758
c_profile_edit_menu_screen::c_profile_edit_menu_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(0x26, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	is_new_profile = false;
}

/* B or Back ends editing. For a new profile, the controller that closes the editor switches
   to the profile if already signed in, or signs in with it otherwise. */
// @retail 0x2b7abe
bool c_profile_edit_menu_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (is_new_profile)
			{
				long controller = event->controller_index;

				if (TEST_FIELD_BIT(g_player_slots[controller].signed_in))
				{
					player_slot_profile_get(controller)->set_profile(g_window_manager.profile_edit.profile_index);
				}
				else
				{
					player_slot_sign_in_profile(controller, g_window_manager.profile_edit.profile_index);
				}
			}
			profile_edit_end();
			window_manager_go_back(get_channel(), get_window_slot());
			return true;
		}
	}
	return c_ui_screen::handle_event(event);
}

// Window history always reloads this editor through the new profile path, even for an existing profile.
// @retail 0x237791
screen_load_proc c_profile_edit_menu_screen::get_load_proc()
{
	return profile_edit_screen_load_new;
}

/* The postgame report creates its own tabs. They cannot reopen as separate screens. */
// @retail 0x2312af
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request)
{
	return 0;
}

// The quit label changes when more than one player is active.
// @retail 0x231f6c
void c_pause_game_list::bind_item_row(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_item(widget)->datum_index)
		{
		case 0:
			string_handle = 0x8000144;
			break;
		case 1:
			string_handle = 0x130002ea;
			break;
		case 2:
			string_handle = 0xd0002eb;
			break;
		case 3:
			string_handle = 0x130002ef;
			break;
		case 4:
			string_handle = player_slot_count_active() > 1 ? 0x40002ed : 0xd0002ec;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

struct s_player_slot_new_messages_view
{
	byte unknown000[0x46d];
	bool messages_changed;
	byte unknown46e[0xc70 - 0x46e];
};

/* One two-byte tab stop aligns the objective text after each checkbox. */
struct s_text_tab_stop
{
	byte value0;
	byte value1;
};

static s_text_tab_stop const g_pause_game_objectives_tab_stop = { 0x1e, 0 };

struct s_text_object_view
{
	byte unknown00[0x28];
	s_text_tab_stop layout;
	byte unknown2a[0x38 - 0x2a];
	long tab_stop_count;
};

struct s_objectives_scenario_view
{
	byte unknown000[0x3bc];
	long objectives_string_list_index;
};

/* The five objective slots share one 256-character buffer. Hidden objectives take no space.
   Each visible objective gets an empty box while active and a check mark when complete. */
// @retail 0x23223d
void pause_game_screen_update_objectives(c_pause_game_screen *screen)
{
	c_ui_widget *text = screen->find_child(_ui_widget_label, 2, false);

	s_text_object_view *text_object;

	if (text && (text_object = (s_text_object_view *)text->widget_get_text_buffer()) != NULL)
	{
		long size = sizeof(text_object->layout);
		memcpy(&text_object->layout, &g_pause_game_objectives_tab_stop, size);

		word *buffer = screen->text.text;

		text_object->tab_stop_count = 1;
		buffer[0] = 0;

		long string_list_index = ((s_objectives_scenario_view *)g_scenario)->objectives_string_list_index;
		if (string_list_index != NONE)
		{
			for (long i = 0; i < 5; i++)
			{
				long state = mission_objectives_state(i);

				if (state)
				{
					word objective[0x100];

					objective[0] = 0;
					if (state == 1)
					{
						word box[] = { 0x2610, 9, 0 };

						unicode_string_append(buffer, box, 0x100);
					}
					else
					{
						word checked_box[] = { 0x2611, 9, 0 };

						unicode_string_append(buffer, checked_box, 0x100);
					}
					buffer[0xff] = 0;
					localized_text_copy(string_list_index, mission_objectives_text_id(i), objective);
					unicode_string_append(buffer, objective, 0x100);
					buffer[0xff] = 0;
					unicode_string_append(buffer, (word const *)L"\r\n", 0x100);
					buffer[0xff] = 0;
				}
			}
		}
		text->widget_get_text_buffer()->set_text(buffer);
	}
}

// The pause screen updates the controller's message indicator and the current level's objectives.
// @retail 0x23212c
void c_pause_game_screen::update_tree()
{
	c_ui_widget *bitmap = find_child(_ui_widget_image, 4, false);

	if (bitmap)
	{
		long controller_index = get_controller_index();

		if (controller_index != NONE)
		{
			bitmap->is_visible = ((s_player_slot_new_messages_view *)g_player_slots)[controller_index].messages_changed;
		}
	}
	c_ui_widget::update_tree();
	pause_game_screen_update_objectives(this);
}

/* B or Back starts the closing animation on both pause screens. */
// @retail 0x232102
bool c_pause_game_screen::handle_event(s_widget_event *event)
{
	bool result;

	if (event->type == _widget_event_button && (event->param == _gamepad_button_back || event->param == _gamepad_button_b))
	{
		start_animation(3);
		result = true;
	}
	else
	{
		result = c_ui_screen::handle_event(event);
	}
	return result;
}

struct s_handicap_player_slot_view
{
	byte unknown000[0x200];
	long handicap;
	byte unknown204[0xc70 - 0x204];
};

/* The list opens at the controller's current handicap, or at the first item without a controller. */
// @retail 0x232439
void c_handicap_settings_screen::on_loaded()
{
	long controller = get_controller_index();
	long handicap = 0;

	if (controller != NONE)
	{
		handicap = ((s_handicap_player_slot_view *)g_player_slots)[controller].handicap;
	}
	list.select_item((short)handicap);
	c_ui_screen::on_loaded();
}

/* Both pause screens use subtitle 14 for non-guests while Xbox Live is connected. */
// @retail 0x232928
void c_pause_game_screen::load(void *parameters)
{
	c_screen_with_menu::load(parameters);

	c_long_label_widget *text = (c_long_label_widget *)find_child(_ui_widget_label, 1, false);
	if (text && online_is_logged_on() && !player_slot_is_guest(get_controller_index()))
	{
		widget_text_set_subtitle(text, 14);
	}
}

// The menu waits for the message of the day to become available. It then caches the text for
// the life of this screen, including an empty string if the read fails.
// @retail 0x231227
void c_xbox_live_menu_screen::update_tree()
{
    word buffer[256];
    c_ui_widget *widget = find_child(_ui_widget_label, 5, false);
    if (!has_checked_daily_message)
    {
        buffer[0] = 0;
        message_of_the_day.text[0] = 0;
        if (message_of_the_day_available())
        {
            if (message_of_the_day_read(0, (s_name_buffer *)buffer))
                name_buffer_set((s_name_buffer *)message_of_the_day.text, (wchar_t *)buffer);
            has_checked_daily_message = true;
        }
    }
    if (widget)
        widget->widget_get_text_buffer()->set_text(message_of_the_day.text);
    c_ui_widget::update_tree();
}
