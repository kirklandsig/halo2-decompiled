// @flags /O1 /Gr
/* The screens of the menus that are little more than a list: campaign options, settings, Xbox Live, clan and friend
   options, the pause menu and what it leads to, and the editors of profiles and variants. Each has a function that
   creates it and queues it in the named window, such as campaign_options_dialog_load. If no window fits, it returns
   a freed pointer. Menu history keeps what get_load_proc returns so that it can open the screen again when the
   player goes back.
   What a choice in a list does stands in the list's handle_item. The one of the Xbox Live menu is here
   (c_xbox_live_menu_list::handle_item) and shows how a choice opens a screen or starts a game. The one of the
   campaign's pause menu is in pause_game.cpp and the others are in settings_and_options_screens.cpp. */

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
#include "game_time.h"
#include "sound_playback.h"
#include "player_slots.h"
#include "mission_objectives.h"
#include "pause_game.h"
#include "localized_string_tables.h"
#include "unicode_strings.h"
#include "online_tasks.h"
#include "widget_buttons_and_text.h"
#include "online_daily_message.h"
#include "name_buffer.h"
#include "settings_menu_rows.h"
#include "saved_preferences.h"

#pragma intrinsic(memcpy)
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "window_channels.h"
#include "globals.h"
#include "dialog_screens.h"
#include "settings_and_options_screens.h"
#include "player_slot_sign_in.h"
#include "screen_ids.h"

/* The Xbox Live menu rows, then the string handles for their labels in the screen's string list.
   The high byte of a handle gives the length of the string's name (string_handles.h). */
enum e_xbox_live_menu_row
{
	_xbox_live_menu_row_last_playlist = 0,
	_xbox_live_menu_row_choose_playlist,
	_xbox_live_menu_row_custom_game,
	_xbox_live_menu_row_downloads,
	k_xbox_live_menu_row_count,

	_text_last_playlist = 0xa00041f,
	_text_choose_playlist = 0x9000420,
	_text_custom_game = 0xb000421,
	_text_downloads = 0x10000445
};

/* The labels and images that the code fills in, by their place among those of the screen's definition. */
enum
{
	_pause_label_subtitle = 1,
	_pause_label_objectives = 2,
	_pause_image_new_messages = 4,
	_xbox_live_label_message_of_the_day = 5
};

/* String handles for pause menu labels in the screen's string list. The rows are in pause_game.h.
   The settings label shares its handle with the profile editor (settings_menu_rows.h). */
enum
{
	_text_resume = 0x8000144,
	_text_revert_to_checkpoint = 0x130002ea,
	_text_restart_level = 0xd0002eb,
	_text_quit_level = 0xd0002ec,
	_text_quit_level_of_several = 0x40002ed
};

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
	virtual bool on_event(s_widget_event *event);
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
	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_pause_game_list list;
	s_ui_string_buffer text;
};

class c_mp_controller_settings_screen : public c_screen_with_menu
{
public:
	c_mp_controller_settings_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_mp_controller_settings_game_list list;
};

class c_mp_player_settings_screen : public c_screen_with_menu
{
public:
	c_mp_player_settings_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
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

	virtual bool on_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_player_profile_edit_list list;
	bool assigns_profile_on_exit;
};

// Creates and queues the dialog of campaign options, such as choosing a level or playing together. It describes
// the highlighted option and offers to resume a saved game when the active profile has one.
// @retail 0x230616
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters)
{
	c_campaign_options_dialog *screen = new c_campaign_options_dialog(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230656
c_campaign_options_dialog::c_campaign_options_dialog(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_campaign_options, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x23068b
screen_load_proc c_campaign_options_dialog::get_load_proc()
{
	return campaign_options_dialog_load;
}

// Creates and queues the settings menu.
// @retail 0x230691
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters)
{
	c_settings_screen *screen = new c_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets up the settings menu. It tries to save the variant being edited, unless that is built in, and clears the
// matchmaking playlist (hopper) selected in the menus. This also happens when menu history reopens the screen.
// @retail 0x2306cf
c_settings_screen::c_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_options_menu, channel, window_slot, user_flags, &list),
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

// Handles Xbox Live menu input and returns true if the event is handled. B or Back from a signed-in
// controller returns to the four-player sign-in screen. If that screen is no longer in the window
// history, the menu opens it in Xbox Live mode. The base screen handles other events.
// @retail 0x2311b1
bool c_xbox_live_menu_screen::on_event(s_widget_event *event)
{
	if (TEST_FIELD_BIT(g_player_slots[event->controller_index].signed_in) &&
		event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (!window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window, _screen_signin))
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize((s_screen_parameters *)&parameters,
					k_screen_is_return_flag | k_screen_skips_history_flag | k_screen_clears_history_flag, 0,
					player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window,
					(long)signin_screen_load_xbox_live);
				parameters.load(&parameters);
			}
			return true;
		}
	}
	return c_ui_screen::on_event(event);
}

// @retail 0x230c87
screen_load_proc c_xbox_live_menu_screen::get_load_proc()
{
	return xbox_live_menu_screen_load;
}

// Creates a row for each Xbox Live choice and connects selections to handle_item.
// @retail 0x230ea2
c_xbox_live_menu_list::c_xbox_live_menu_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_xbox_live_menu_list::handle_item)
{
	data = user_interface_data_new("xbox live menu list", k_xbox_live_menu_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* Sets the text of one row. The low half of the item ID is the row (e_xbox_live_menu_row), which also selects
   the matching action in handle_item. */
// @retail 0x230f36
void c_xbox_live_menu_list::bind_item_row(c_ui_widget *item, long unused)
{
	// The list supplies a row widget. The cast stays inline here for the original compiler.
	long datum = ((c_ui_list_entry *)item)->datum_index;

	if (datum != NONE)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);
		if (text)
		{
			long string_handle;

			switch (datum & k_record_pool_index_mask)
			{
			case _xbox_live_menu_row_last_playlist:
				string_handle = _text_last_playlist;
				break;
			case _xbox_live_menu_row_choose_playlist:
				string_handle = _text_choose_playlist;
				break;
			case _xbox_live_menu_row_custom_game:
				string_handle = _text_custom_game;
				break;
			case _xbox_live_menu_row_downloads:
				string_handle = _text_downloads;
				break;
			default:
				string_handle = 0;
				break;
			}
			text->widget_text_set_from_screen(string_handle);
		}
	}
}

// Creates and queues the Xbox Live menu.
// @retail 0x2310b7
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_menu_screen *screen = new c_xbox_live_menu_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2310f9
c_xbox_live_menu_screen::c_xbox_live_menu_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_xbox_live_menu, channel, window_slot, user_flags, &list),
	has_checked_daily_message(false),
	list(user_flags)
{
}

// @retail 0x23113d deleting c_xbox_live_menu_screen
// @retail 0x23115b destructor c_xbox_live_menu_screen
// @retail 0x2325c5 destructor c_xbox_live_menu_list

/* Choosing the last playlist asks the lobby leader to start the countdown on entry if the party qualifies. */
bool g_session_lobby_countdown_requested;

// Requests the content downloader after confirmation and returns true to let the dialog close.
// If the disc has the downloader, the game exits and starts it.
// @retail 0x230e98
bool __stdcall xbox_live_menu_download_confirmed(long controller_index)
{
	xbox_launch_content_downloader();
	return true;
}

// Carries out the chosen row. The first hosts a session on the player's last playlist and requests its countdown.
// The second opens the playlist selection screen, the third hosts a custom game and the fourth asks before leaving
// for the downloads. The menu remembers all choices except downloads. Without a list of playlists the first two rows
// open nothing. They only ask whether the list is downloading and ignore the answer.
// @retail 0x230f92
void c_xbox_live_menu_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_matchmaking_hopper_map_block block;

	if (*item != NONE)
	{
		long index = *item & k_record_pool_index_mask;

		if (index != _xbox_live_menu_row_downloads)
		{
			global_preferences_globals.current.last_xbox_live_menu_item = index;
			global_preferences_globals.dirty = true;
		}
		switch (index)
		{
		case _xbox_live_menu_row_last_playlist:
			if (matchmaking_is_available())
			{
				long hopper_index = player_slot_get_last_playlist((*controller)->controller_index);

				// Read the playlist's maps and game variants from disk before leaving either session.
// If the read fails, the player stays in both sessions.
				if (matchmaking_hopper_read_map_block(hopper_index, &block))
				{
					session_lobby_leave_both(true);
					if (network_session_manager_host_session(_network_session_type_online, NULL, NULL))
					{
						session_lobby_reset_settings();
						session_lobby_initialize_game(_lobby_game_matchmaking);
						network_session_interface_set_party_purpose(_party_purpose_matchmaking);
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
		case _xbox_live_menu_row_choose_playlist:
			if (matchmaking_is_available())
			{
				window_manager_open_menu_screen(1 << (*controller)->controller_index,
					(long)playlist_listing_screen_load_matchmaking);
			}
			else
			{
				matchmaking_hopper_file_is_downloading(NULL);
			}
			break;
		case _xbox_live_menu_row_custom_game:
			session_lobby_leave_both(true);
			if (network_session_manager_host_session(_network_session_type_online, NULL, NULL))
			{
				session_lobby_initialize_game(_lobby_game_custom);
			}
			break;
		case _xbox_live_menu_row_downloads:
			dialog_choice_show(_window_channel_dialog, _dialog_open_download_page, k_window_channel_shared_window,
				1 << (*controller)->controller_index, xbox_live_menu_download_confirmed, 0, 0);
			break;
		}
	}
}

// Prepares the menu when it opens. It clears the selected playlist and lets all signed-in controllers use the menu.
// It restores the last saved choice if the row is valid. Choosing downloads leaves the saved choice unchanged.
// @retail 0x231170
void c_xbox_live_menu_screen::on_loaded()
{
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.has_selected_hopper = false;
	set_user_flags(player_slots_signed_in_mask());
	c_ui_screen::on_loaded();
	if (global_preferences_globals.current.last_xbox_live_menu_item >= 0 &&
		global_preferences_globals.current.last_xbox_live_menu_item < k_xbox_live_menu_row_count)
	{
		list.select_item((short)global_preferences_globals.current.last_xbox_live_menu_item);
	}
}

// Creates and queues the clan options.
// @retail 0x2312c2
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters)
{
	c_clan_options_screen *screen = new c_clan_options_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x231304
c_clan_options_screen::c_clan_options_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_clan_options, channel, window_slot, user_flags, &list),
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

// Creates and queues the friend options.
// @retail 0x2313a8
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters)
{
	c_friends_options_screen *screen = new c_friends_options_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2313ea
c_friends_options_screen::c_friends_options_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_friends_options, channel, window_slot, user_flags, &list),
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

// Handles input on a pause menu row and returns true if the event is handled. Start closes the menu
// regardless of which row has focus. The base list entry handles other events.
// @retail 0x231e5c
bool c_pause_game_list_item::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_start)
	{
		get_screen()->start_animation(_widget_animation_close);
		return true;
	}
	return c_ui_list_entry::on_event(event);
}

// Creates the campaign pause menu rows and connects selections to handle_item in pause_game.cpp.
// @retail 0x231e88
c_pause_game_list::c_pause_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_pause_game_list::handle_item)
{
	data = user_interface_data_new("pause game list", k_pause_game_item_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Creates and queues the campaign's pause menu.
// @retail 0x2320c4
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters)
{
	c_pause_game_screen *screen = new c_pause_game_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets up the campaign's pause menu and pauses the game. Unless the game clock is already active and paused, the
// menu sets the pause flag and asks the sound system to pause eligible voice streams and impulse sounds.
// @retail 0x23203e
c_pause_game_screen::c_pause_game_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_campaign_paused, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	if (!(byte)game_time_is_paused())
	{
		g_game_time_globals->is_paused = true;
		sound_system_pause_or_resume(_sound_pause_request_pause);
	}
}

// @retail 0x231daf
screen_load_proc c_pause_game_screen::get_load_proc()
{
	return campaign_pause_screen_create;
}

// Creates and queues the controller settings, which the campaign and multiplayer pause menus share.
// @retail 0x231db5
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters)
{
	c_mp_controller_settings_screen *screen = new c_mp_controller_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x231df3
c_mp_controller_settings_screen::c_mp_controller_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_mp_controller_settings, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

/* Passes the event to the base screen and returns true if it handles the event.
   B or Back ends any active profile edit first. */
// @retail 0x2b51b7
bool c_mp_controller_settings_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (g_window_manager.profile_edit.profile_index != NONE)
			{
				profile_edit_end();
			}
			break;
		}
	}
	return c_ui_screen::on_event(event);
}

// @retail 0x1475a9 deleting c_mp_controller_settings_screen
// @retail 0x232519 destructor c_mp_controller_settings_screen

// @retail 0x231e28
screen_load_proc c_mp_controller_settings_screen::get_load_proc()
{
	return mp_controller_settings_screen_load;
}

// Creates and queues the player settings for the controller that chose them in the multiplayer pause menu.
// @retail 0x23252e
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters)
{
	c_mp_player_settings_screen *screen = new c_mp_player_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x23256c
c_mp_player_settings_screen::c_mp_player_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_mp_player_settings, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

/* Passes the event to the base screen and returns true if it handles the event.
   As in controller settings, B or Back ends any active profile edit first. */
bool c_mp_player_settings_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (g_window_manager.profile_edit.profile_index != NONE)
			{
				profile_edit_end();
			}
			break;
		}
	}
	return c_ui_screen::on_event(event);
}

// @retail 0x2325a1
screen_load_proc c_mp_player_settings_screen::get_load_proc()
{
	return mp_player_settings_screen_load;
}

// Creates and queues the screen for the squad's privacy setting, which determines who may join.
// @retail 0x2325fb
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters)
{
	c_squad_privacy_screen *screen = new c_squad_privacy_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x232639
c_squad_privacy_screen::c_squad_privacy_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_squad_privacy, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x23266b
screen_load_proc c_squad_privacy_screen::get_load_proc()
{
	return squad_privacy_screen_load;
}

// Creates and queues the screen where a player chooses a handicap. Each step takes a quarter off the player's
// shield limit and the damage the player deals to others.
// @retail 0x2323c3
c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters)
{
	c_handicap_settings_screen *screen = new c_handicap_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x232401
c_handicap_settings_screen::c_handicap_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_handicap, channel, window_slot, user_flags, &list),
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

// Creates and queues the screen where a player chooses a different team during a multiplayer game. The pause menu
// opens it.
// @retail 0x23246a
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters)
{
	c_mp_change_teams_screen *screen = new c_mp_change_teams_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2324a8
c_mp_change_teams_screen::c_mp_change_teams_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_mp_change_teams, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2324dd
screen_load_proc c_mp_change_teams_screen::get_load_proc()
{
	return mp_change_teams_screen_load;
}

// Creates and queues the variant editor, which groups the selected variant's settings by category.
// @retail 0x23764f
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters)
{
	c_variant_editing_screen *screen = new c_variant_editing_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x23768d
c_variant_editing_screen::c_variant_editing_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_variant_editing, channel, window_slot, user_flags, &list),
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

// Creates and queues the profile editor for a new profile. The flag makes the editor assign the profile to a
// controller on exit.
// @retail 0x237713
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters)
{
	c_profile_edit_menu_screen *screen = new c_profile_edit_menu_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->assigns_profile_on_exit = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates and queues the profile editor for an existing profile.
// @retail 0x2ba666
c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters)
{
	c_profile_edit_menu_screen *screen = new c_profile_edit_menu_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x237758
c_profile_edit_menu_screen::c_profile_edit_menu_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_profile_edit_menu, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	assigns_profile_on_exit = false;
}

/* Handles editor input and returns true if the event is handled. B or Back ends editing and
   returns to the previous screen. If the new profile loader opened the editor, the controller
   that closes it switches to the profile if already signed in, or starts signing in with it otherwise.
   This also happens when window history reopens an existing profile through that loader.
   The base screen handles other events. */
// @retail 0x2b7abe
bool c_profile_edit_menu_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (assigns_profile_on_exit)
			{
				long controller = event->controller_index;

				if (TEST_FIELD_BIT(g_player_slots[controller].signed_in))
				{
					player_slot_profile_get(controller)->apply_profile(g_window_manager.profile_edit.profile_index);
				}
				else
				{
					player_slot_sign_in_profile(controller, g_window_manager.profile_edit.profile_index);
				}
			}
			profile_edit_end();
			window_manager_go_back(get_window_channel(), get_window_slot());
			return true;
		}
	}
	return c_ui_screen::on_event(event);
}

// Gives the function that reopens the editor. Window history always reloads it through the new profile path, even
// for an existing profile.
// @retail 0x237791
screen_load_proc c_profile_edit_menu_screen::get_load_proc()
{
	return profile_edit_screen_load_new;
}

/* Opens nothing and returns null. Screens that cannot reopen by themselves, such as the tabs that the postgame
   report creates, give this function to the menu history. */
// @retail 0x2312af
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request)
{
	return 0;
}

// Sets the text of one row of the pause menu. The quit label changes when more than one player is active.
// @retail 0x231f6c
void c_pause_game_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _pause_game_item_resume:
			string_handle = _text_resume;
			break;
		case _pause_game_item_revert:
			string_handle = _text_revert_to_checkpoint;
			break;
		case _pause_game_item_restart_level:
			string_handle = _text_restart_level;
			break;
		case _pause_game_item_settings:
			string_handle = _text_controller_settings;
			break;
		case _pause_game_item_quit:
			string_handle = player_slot_count_active() > 1 ? _text_quit_level_of_several : _text_quit_level;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* The text of each objective begins at the same place, right of its box: 30 pixels from the left edge. The two bytes
   are one 16-bit entry of c_ui_text_base::tab_stops, low byte first. */
struct s_objective_tab_stops
{
	byte x_low;
	byte x_high;
};

static s_objective_tab_stops const g_pause_game_objectives_tab_stop = { 30, 0 };

/* the characters before an objective */
enum
{
	k_empty_box_character = 0x2610,
	k_checked_box_character = 0x2611,
	k_tab_character = 9
};

/* Writes the objectives of the level into the text of the pause screen, one a line. Hidden ones are left out. The
   others have an empty box until they are completed and a checked one from then on. */
// @retail 0x23223d
void pause_game_screen_update_objectives(c_pause_game_screen *screen)
{
	c_ui_widget *text = screen->find_child(_ui_widget_label, _pause_label_objectives, false);
	c_ui_text_base *text_object;

	if (text && (text_object = text->widget_get_text()) != NULL)
	{
		// A shared tab stop lines up the text after each box.
		long size = sizeof(g_pause_game_objectives_tab_stop);

		memcpy(text_object->tab_stops, &g_pause_game_objectives_tab_stop, size);

		word *buffer = screen->text.text;

		text_object->tab_stop_count = 1;
		buffer[0] = 0;

		// The level supplies the wording for each visible objective.
		long string_list_index = g_scenario->objectives_string_list_index;

		if (string_list_index != NONE)
		{
			for (long i = 0; i < k_mission_objective_count; i++)
			{
				long state = mission_objectives_state(i);

				if (state != _mission_objective_state_hidden)
				{
					word objective[k_localized_text_capacity];

					objective[0] = 0;
					if (state == _mission_objective_state_shown)
					{
						word box[] = { k_empty_box_character, k_tab_character, 0 };

						unicode_string_append(buffer, box, k_ui_text_capacity);
					}
					else
					{
						word checked_box[] = { k_checked_box_character, k_tab_character, 0 };

						unicode_string_append(buffer, checked_box, k_ui_text_capacity);
					}
					buffer[k_ui_text_capacity - 1] = 0;
					localized_text_copy(string_list_index, mission_objectives_text_id(i), objective);
					unicode_string_append(buffer, objective, k_ui_text_capacity);
					buffer[k_ui_text_capacity - 1] = 0;
					unicode_string_append(buffer, (word const *)L"\r\n", k_ui_text_capacity);
					buffer[k_ui_text_capacity - 1] = 0;
				}
			}
		}
		text->widget_get_text()->set_text(buffer);
	}
}

// Updates the pause screen with the controller's message indicator and the current level's objectives.
// @retail 0x23212c
void c_pause_game_screen::update_tree()
{
	c_ui_widget *bitmap = find_child(_ui_widget_image, _pause_image_new_messages, false);

	if (bitmap)
	{
		long controller_index = get_controller_index();

		if (controller_index != NONE)
		{
			// g_player_slots has the slots as s_player_slot, which does not name this field. s_player_slot_view does.
			bitmap->is_visible = ((s_player_slot_view *)g_player_slots)[controller_index].has_new_messages;
		}
	}
	c_ui_widget::update_tree();
	pause_game_screen_update_objectives(this);
}

/* Handles campaign pause screen input and returns true if the event is handled.
   B or Back starts this screen's closing animation. The multiplayer pause screen
   handles those buttons the same way. The base screen handles other events. */
// @retail 0x232102
bool c_pause_game_screen::on_event(s_widget_event *event)
{
	bool result;

	if (event->type == _widget_event_button && (event->param == _gamepad_button_back ||
		event->param == _gamepad_button_b))
	{
		start_animation(_widget_animation_close);
		result = true;
	}
	else
	{
		result = c_ui_screen::on_event(event);
	}
	return result;
}

/* Opens the list at the controller's current handicap, or at the first item without a controller. */
// @retail 0x232439
void c_handicap_settings_screen::on_loaded()
{
	long controller = get_controller_index();
	long handicap = 0;

	if (controller != NONE)
	{
		// The full controller slot includes the team and handicap after the profile.
		handicap = ((s_player_slot_view *)g_player_slots)[controller].handicap;
	}
	list.select_item((short)handicap);
	c_ui_screen::on_loaded();
}

/* Loads the campaign pause screen. Like the multiplayer pause screen, it substitutes the online
   subtitle when the console is on Xbox Live and the controller is not a guest. */
// @retail 0x232928
void c_pause_game_screen::load(void *parameters)
{
	c_screen_with_menu::load(parameters);

	c_long_label_widget *text = (c_long_label_widget *)find_child(_ui_widget_label, _pause_label_subtitle, false);
	if (text && online_is_logged_on() && !player_slot_is_guest(get_controller_index()))
	{
		widget_text_set_subtitle(text, _ui_subtitle_pause_while_online);
	}
}

// Shows the message of the day in the Xbox Live menu once it is available. The screen then keeps the text for as
// long as it lives, also an empty one if the read fails.
// @retail 0x231227
void c_xbox_live_menu_screen::update_tree()
{
	word buffer[k_ui_text_capacity];
	c_ui_widget *widget = find_child(_ui_widget_label, _xbox_live_label_message_of_the_day, false);

	if (!has_checked_daily_message)
	{
		buffer[0] = 0;
		message_of_the_day.text[0] = 0;
		if (message_of_the_day_available())
		{
			if (message_of_the_day_read((int)_daily_message_text, (s_name_buffer *)buffer))
			{
				name_buffer_set((s_name_buffer *)message_of_the_day.text, (wchar_t *)buffer);
			}
			has_checked_daily_message = true;
		}
	}
	if (widget)
	{
		widget->widget_get_text()->set_text(message_of_the_day.text);
	}
	c_ui_widget::update_tree();
}
