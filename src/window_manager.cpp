// @flags /O1 /Oi /arch:SSE /Gr
/* The window manager places screens in windows, draws them, routes input and keeps the menus' selections,
   edited profiles and game variants. Dialogs, submenus and menus have shared and per-controller windows.
   A channel groups windows of one kind. The priority dialog draws last and gets input first.
   The manager also opens the initial menu, looks up a selected player's clan, handles saved files
   and shows dialogs for failed logons and saves. Start at window_manager_update near the end, then see
   window_manager_dispatch_controller_event for input and window_manager_render for drawing. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "x87_round.h"
#include "screen_widgets.h"
#include "render_view_records.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "globals.h"
#include "online_tasks.h"
#include "saved_game_storage.h"
#include <string.h>

#include "window_manager.h"
#include "online_task_screen.h"
#include "ui_definition.h"
#include "ui_drawing_and_resources.h"
#include "saved_game_variant_writer.h"
#include "saved_game_profile_writer.h"
#include "ui_heap_release_block.h"
#include "record_pool.h"
#include "game_time.h"
#include "window_manager_events.h"
#include "sound_playback.h"
#include "game_loop_status.h"
#include "game_loop.h"
#include "session_lobby_hosting.h"
#include "dialog_callbacks.h"
#include "pause_game.h"
#include "network_session_screens.h"
#include "saved_game_storage_blocks.h"
#include "level_catalog.h"
#include "online_logon.h"
#include "online_teams_enumerate.h"
#include "session_lobby.h"
#include "ui_heap_setup.h"
#include "saved_game_file_names.h"
#include "unicode_characters.h"
#include "screen_text_entry.h"
#include "player_slot_state.h"
#include "postgame_statistics.h"
#include "start_prompt_screen.h"
#include "main_menu.h"
#include "menu_screens.h"
#include "movie_player.h"
#include "interface_rectangle.h"
#include "saved_game_catalog.h"
#include "disc_error_overlay.h"
#include "player_slots_update.h"
#include "user_interface_attract_mode.h"
#include "main_menu_music.h"
#include "saved_game_storage_lifecycle.h"
#include "game_variant_presets.h"
#include "player_slots.h"
#include "player_slot_sign_in.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

/* In this file a call through a cast to a base class of the window goes by its virtual table, and a call on the window
   itself is direct. Both forms stand to match the original's code. */
c_window_manager g_window_manager;

/* Controller masks for a screen. Every bit is set in the first, which as a short is NONE: any controller can answer
   and none is required. The second has a bit for each of the four controllers and more, so it requires all four
   (window_manager_is_controller_required). */
#define k_any_controller_mask 0xffff
#define k_all_controllers_mask 0xff

// Constructs the menu windows. window_manager_initialize sets the plain fields.
// @retail 0x147645
c_window_manager::c_window_manager()
{
}

/* The last screen ID that had no definition. Only the test that sets it reads it. */
long g_window_manager_last_missing_screen = NONE;

void __stdcall player_slot_store_profile(long player, s_player_profile_settings *settings, long profile_index);

// Queues the screen for its window to load on update, or frees it if no window fits the request.
// Frees a different screen already queued. Skips the opening sound for Press Start and for a return
// to an earlier screen.
// @retail 0x147f6d
void c_ui_screen::screen_queue_in_window(s_screen_parameters *parameters)
{
	// This lookup rejects the background and unknown channels. The general window lookup
	// returns the background for both.
	long index = get_window_slot();
	c_window_channel *window;

	switch (parameters->channel)
	{
	case _window_channel_priority_dialog:
		window = index == k_window_channel_shared_window ? &g_window_manager.priority_dialog_window : 0;
		break;
	case _window_channel_dialog:
		window = &g_window_manager.dialog_windows[index];
		break;
	case _window_channel_keyboard:
		window = index == k_window_channel_shared_window ? &g_window_manager.keyboard_window : 0;
		break;
	case _window_channel_submenu:
		window = &g_window_manager.submenu_windows[index];
		break;
	case _window_channel_online_menu:
		window = index == k_window_channel_shared_window ? &g_window_manager.online_menu_window : 0;
		break;
	case _window_channel_menu:
		window = &g_window_manager.menu_windows[index];
		break;
	default:
		window = 0;
		break;
	}

	if (window)
	{
		if (!(parameters->open_flags & k_screen_is_return_flag) && screen_id != _screen_title)
		{
			ui_play_sound(_ui_sound_open_screen);
		}
		window->set_next(this, parameters);
	}
	else
	{
		this->~c_ui_screen();
		user_interface_memory_pool_return_block(this);
	}
}

// Returns the ID of the screen with focus in the shared menu window, or NONE.
// @retail 0x147f4f
long window_manager_focused_screen_id()
{
	long result = NONE;

	if (g_window_manager.menu_windows[k_window_channel_shared_window].focus)
	{
		c_ui_screen *screen = g_window_manager.menu_windows[k_window_channel_shared_window].focus->get_screen();
		if (screen)
		{
			result = screen->screen_id;
		}
	}
	return result;
}

// Returns the tag index of the screen with this ID in the current interface, or NONE if it has none.
// @retail 0x148098
long ui_definition_find_screen_tag(long screen_id)
{
	s_user_interface_shared_globals *globals = ui_mode_definition_get();
	long result = NONE;

	if (globals)
	{
		for (long i = 0; i < globals->screen_count; i++)
		{
			s_tag_reference_8 *reference = &globals->screens[i];
			if (reference->tag_index != NONE &&
				((s_screen_definition *)g_tag_instances[reference->tag_index & k_tag_index_mask].bytes)->screen_id ==
					screen_id)
			{
				result = reference->tag_index;
				break;
			}
		}
	}
	return result;
}

// Returns the tag index of the screen with this ID, or NONE. Records the last ID that had no definition.
// @retail 0x1480ff
long ui_definition_get_screen_tag(long screen_id)
{
	long result = ui_definition_find_screen_tag(screen_id);

	if (result == NONE && screen_id != g_window_manager_last_missing_screen)
	{
		g_window_manager_last_missing_screen = screen_id;
	}
	return result;
}

/* Resumes the game time and the sound once no window is in use. */
// @retail 0x1482c4
void window_manager_resume_game(void)
{
	if ((byte)game_time_is_paused() && !window_manager_any_window_in_use())
	{
		g_game_time_globals->is_paused = false;
		sound_system_pause_or_resume(_sound_pause_request_resume);
	}
}

// Returns the window for a channel and index, or null for a controller's index on the priority dialog,
// keyboard or online menu channel. The background and unknown channels give the background window for any index.
// @retail 0x148262
c_window_channel *window_manager_get_channel_window(long channel, long index)
{
	switch (channel)
	{
	case _window_channel_priority_dialog:
		return index == k_window_channel_shared_window ? &g_window_manager.priority_dialog_window : 0;
	case _window_channel_dialog:
		return &g_window_manager.dialog_windows[index];
	case _window_channel_keyboard:
		return index == k_window_channel_shared_window ? &g_window_manager.keyboard_window : 0;
	case _window_channel_submenu:
		return &g_window_manager.submenu_windows[index];
	case _window_channel_online_menu:
		return index == k_window_channel_shared_window ? &g_window_manager.online_menu_window : 0;
	case _window_channel_menu:
		return &g_window_manager.menu_windows[index];
	}
	return &g_window_manager.background_window;
}

/* Tells whether a window has a screen or one coming. */
// @retail 0x1473b6
inline bool window_channel_has_screen(c_window_channel *window)
{
	return window->current != 0 || window->next != 0;
}

/* Tells whether any window has a screen or one coming. window_manager_any_window_in_use tests the same windows;
   the original has the function twice. */
// @retail 0x147d13
bool window_manager_has_any_screen()
{
	bool active = false;

	if (window_channel_has_screen(&g_window_manager.background_window))
	{
		return true;
	}
	for (long i = 0; !active && i < k_windows_per_channel; i++)
	{
		active = window_channel_has_screen(&g_window_manager.menu_windows[i]) ||
			window_channel_has_screen(&g_window_manager.submenu_windows[i]) ||
			window_channel_has_screen(&g_window_manager.dialog_windows[i]) ||
			window_channel_has_screen(&g_window_manager.priority_dialog_window) ||
			window_channel_has_screen(&g_window_manager.online_menu_window) ||
			window_channel_has_screen(&g_window_manager.keyboard_window);
	}
	return active;
}

/* Nothing in the game opens dialogs 0x34, 0x76 and 0xa2. */
enum
{
	_dialog_unopened_34 = 0x34,
	_dialog_unopened_76 = 0x76,
	_dialog_unopened_a2 = 0xa2
};

/* Starts closing the online menu, all submenus and the dialogs that belong to it, and the keyboard. A dialog window
   closes its current screen if one of the listed dialogs is current or queued there. Without an online menu, current
   or queued, only the keyboard closes. */
// @retail 0x148523
void window_manager_online_menu_close()
{
	if (window_channel_has_screen(&g_window_manager.online_menu_window))
	{
		long dialog_ids[] =
		{
			_dialog_remove_clan_member,
			_dialog_unopened_34,
			_dialog_remove_friend,
			_dialog_transfer_clan_leadership,
			_dialog_unopened_76,
			_dialog_leave_clan,
			_dialog_join_accepted_invite,
			_dialog_nobody_signed_in,
			_dialog_friend_plays_other_title,
			_dialog_squad_is_closed,
			_dialog_no_online_squad,
			_dialog_squad_is_full,
			_dialog_squad_is_in_match,
			_dialog_leave_matchmaking,
			_dialog_leave_matchmaking_alone,
			_dialog_boot_player,
			_dialog_leave_match_results,
			_dialog_quit_network_game_as_leader,
			_dialog_unopened_a2,
			_dialog_open_download_page,
			_dialog_block_sender,
			_dialog_send_complaint,
			_dialog_change_clan_rank,
			_dialog_end_game,
			_dialog_quit_network_game_alone,
			_dialog_quit_as_guest,
			_dialog_quit_limited_hopper_alone,
			_dialog_quit_limited_hopper_as_leader,
			_dialog_quit_limited_hopper_as_member,
			_dialog_quit_open_hopper_alone,
			_dialog_quit_open_hopper_as_leader,
			_dialog_quit_open_hopper_as_member,
			_dialog_quit_online_game_as_leader,
			_dialog_quit_online_game_alone,
			_dialog_quit_online_game_as_member
		};

		// Only dialog windows need a match in the list.
		for (long i = 0; i < k_windows_per_channel; i++)
		{
			if (window_channel_has_screen(&g_window_manager.submenu_windows[i]))
			{
				window_channel_close_current_screen(&g_window_manager.submenu_windows[i]);
			}
			if (window_channel_has_screen(&g_window_manager.dialog_windows[i]))
			{
				for (dword j = 0; j < NUMBEROF(dialog_ids); j++)
				{
					if (window_manager_window_has_dialog(_window_channel_dialog, i, dialog_ids[j]))
					{
						window_channel_close_current_screen(&g_window_manager.dialog_windows[i]);
						break;
					}
				}
			}
		}
		// The back sound plays once for all these windows.
		window_channel_close_current_screen(&g_window_manager.online_menu_window);
		ui_play_sound(_ui_sound_go_back);
	}
	window_manager_keyboard_close();
}

/* Shows the dialog for a failed logon (online_task_get_logon_status) and leaves both sessions.
   It skips the dialog if the shared dialog window already shows it or has it queued.
   With keep_sessions set, an account that needs attention or an invalid user does not end the sessions.
   In a solo campaign, acknowledging a lost connection quits the game. */
// @retail 0x1486b8
void dialog_show_online_logon_error(long error, bool keep_sessions)
{
	// By default, either answer signs everyone out.
	dialog_choice_callback first = dialog_callback_sign_out_to_main_menu;
	dialog_choice_callback second = dialog_callback_sign_out_to_main_menu;
	bool choice = false;
	bool leave = false;
	long dialog_id;

	switch (error)
	{
	case _online_logon_in_progress:
	case _online_logon_connected:
		return;
	case _online_logon_update_required:
		dialog_id = _dialog_online_update_required;
		first = dialog_callback_leave_sessions;
		choice = true;
		leave = true;
		break;
	case _online_logon_account_needs_attention:
		dialog_id = _dialog_account_needs_attention;
		first = dialog_callback_dashboard_online_menu;
		choice = true;
		if (keep_sessions)
		{
			second = NULL;
		}
		else
		{
			leave = true;
		}
		break;
	case _online_logon_service_unreachable:
		dialog_id = _dialog_connection_unavailable;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	case _online_logon_invalid_user:
		dialog_id = _dialog_invalid_online_account;
		first = dialog_callback_dashboard_online_menu;
		choice = true;
		if (keep_sessions)
		{
			second = NULL;
			break;
		}
		leave = true;
		break;
	// These two errors give the player only an OK button.
	case _online_logon_signed_in_elsewhere:
		dialog_id = _dialog_signed_in_elsewhere;
		leave = true;
		break;
	case _online_logon_servers_busy:
		dialog_id = _dialog_online_servers_busy;
		leave = true;
		break;
	case _online_logon_connection_lost:
		dialog_id = _dialog_online_connection_lost;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	case _online_logon_unused_9:
		dialog_id = _dialog_online_connection_lost;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	default:
		dialog_id = _dialog_online_connection_lost;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	}

	// In solo campaign, acknowledging a lost connection quits the game.
	bool in_solo_campaign = game_loop_running() && g_current_game->game_type == _game_state_campaign && !game_is_cooperative();
	if (dialog_id == _dialog_online_connection_lost && in_solo_campaign)
	{
		choice = false;
		dialog_id = _dialog_connection_lost_in_campaign;
		first = pause_game_quit_confirmed;
	}
	if (!window_manager_window_has_dialog(_window_channel_dialog, k_window_channel_shared_window, dialog_id))
	{
		if (choice)
		{
			dialog_choice_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window, (long)NONE, first,
				second, 0);
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window, k_any_controller_mask,
				first, 0);
		}
	}
	// Leaving the sessions does not wait for an answer.
	if (leave)
	{
		session_lobby_leave_both(true);
	}
}

/* Takes a screen out of its window, frees it and clears it from the list of screens waiting for removal. The menus
   stop being active when no window has a current or queued screen left. */
// @retail 0x148148
void window_manager_remove_screen(c_ui_screen *screen)
{
	c_window_channel *window = window_manager_get_channel_window(screen->get_channel(), screen->get_window_slot());
	bool active;

	window->remove(screen);
	active = window_channel_has_screen(&g_window_manager.background_window) ||
		window_channel_has_screen(&g_window_manager.priority_dialog_window) ||
		window_channel_has_screen(&g_window_manager.online_menu_window) ||
		window_channel_has_screen(&g_window_manager.keyboard_window);
	for (long i = 0; !active && i < k_windows_per_channel; i++)
	{
		active = window_channel_has_screen(&g_window_manager.menu_windows[i]) ||
			window_channel_has_screen(&g_window_manager.submenu_windows[i]) ||
			window_channel_has_screen(&g_window_manager.dialog_windows[i]);
	}
	if (!active)
	{
		g_window_manager.active = false;
	}
	for (unsigned long i = 0; i < k_removed_screen_limit; i++)
	{
		if (g_window_manager.removed_screens[i] == screen)
		{
			g_window_manager.removed_screens[i] = 0;
		}
	}
}

// Copies the selected online player record to the caller if a destination is supplied.
// @retail 0x14887e
void window_manager_get_target_player(s_target_player_selection *selection)
{
	if (selection)
	{
		*selection = g_window_manager.target_player;
	}
}

/* Returns the widget with focus in a window, or null if nothing has it. The priority dialog, keyboard and online menu
   require the shared window's index. */
// @retail 0x148d91
c_ui_widget *window_manager_get_focused_widget(long channel, long index)
{
	c_window_channel *window;

	// The lookup is written out here to match the original code. The slot must be valid.
	switch (channel)
	{
	case _window_channel_priority_dialog:
		window = index == k_window_channel_shared_window ? &g_window_manager.priority_dialog_window : 0;
		break;
	case _window_channel_dialog:
		window = &g_window_manager.dialog_windows[index];
		break;
	case _window_channel_keyboard:
		window = index == k_window_channel_shared_window ? &g_window_manager.keyboard_window : 0;
		break;
	case _window_channel_submenu:
		window = &g_window_manager.submenu_windows[index];
		break;
	case _window_channel_online_menu:
		window = index == k_window_channel_shared_window ? &g_window_manager.online_menu_window : 0;
		break;
	case _window_channel_menu:
		window = &g_window_manager.menu_windows[index];
		break;
	default:
		window = &g_window_manager.background_window;
		break;
	}
	return window->focus;
}

/* Goes back in a menu, a submenu or the keyboard: a menu returns to the previous screen of its history, the
   others require a current screen and close it. */
// @retail 0x14800c
void window_manager_go_back(long channel, long index)
{
	switch (channel)
	{
	case _window_channel_keyboard:
		g_window_manager.keyboard_window.go_back();
		break;
	case _window_channel_menu:
		((c_window_channel *)&g_window_manager.menu_windows[index])->go_back();
		break;
	case _window_channel_submenu:
		((c_window_channel *)&g_window_manager.submenu_windows[index])->go_back();
		break;
	}
	ui_play_sound(_ui_sound_go_back);
}

// Goes back in a menu to the screen with the requested ID, if the window's history holds it; only then the
// result is true. In a submenu and in the keyboard it requires a current screen and closes it regardless of ID.
// @retail 0x148044
bool window_manager_return_to_screen(long channel, long index, long screen_id)
{
	bool result = false;

	switch (channel)
	{
	case _window_channel_keyboard:
		g_window_manager.keyboard_window.go_back();
		break;
	case _window_channel_submenu:
		((c_window_channel *)&g_window_manager.submenu_windows[index])->go_back();
		break;
	case _window_channel_menu:
		result = ((c_screen_history_channel *)&g_window_manager.menu_windows[index])->go_back_to_screen(screen_id) > 0;
		break;
	}
	if (result)
	{
		ui_play_sound(_ui_sound_go_back);
	}
	return result;
}

/* Tells whether the current interface has a definition for a screen ID. */
// @retail 0x1480ed
bool ui_definition_has_screen(long screen_id)
{
	bool result = ui_definition_find_screen_tag(screen_id) != NONE;

	return result;
}

/* Lists a screen for window_manager_update to remove. A screen that finds no free entry is not listed. */
// @retail 0x148119
void window_manager_queue_screen_removal(c_ui_screen *screen)
{
	unsigned long i;

	for (i = 0; i < k_removed_screen_limit; i++)
	{
		if (g_window_manager.removed_screens[i] == screen)
		{
			return;
		}
	}
	for (i = 0; i < k_removed_screen_limit; i++)
	{
		if (!g_window_manager.removed_screens[i])
		{
			g_window_manager.removed_screens[i] = screen;
			return;
		}
	}
}

/* Tells whether a window's current screen has this ID. Requires a valid window. */
// @retail 0x148222
long window_manager_is_current_screen(long channel, long index, long screen_id)
{
	c_ui_screen *screen = window_manager_get_channel_window(channel, index)->current;

	if (screen && screen->screen_id == screen_id)
	{
		return 1;
	}
	return 0;
}

// Starts closing the current screen only if it has the requested ID.
// @retail 0x148241
void window_manager_close_screen(long channel, long index, long screen_id)
{
	c_window_channel *window = window_manager_get_channel_window(channel, index);

	if (window && window->current && window->current->screen_id == screen_id)
	{
		window_channel_close_current_screen(window);
	}
}

// Returns the gamertag from a user, friend or typed name selection, or an empty string.
// @retail 0x148956
const char *window_manager_get_target_gamertag(s_target_player_selection *selection)
{
	const char *result = "";

	switch (selection->type)
	{
	case _target_player_user:
		result = selection->player.gamertag;
		break;
	case _target_player_friend:
		result = selection->player.gamertag;
		break;
	case _target_player_typed_gamertag:
		result = selection->typed_gamertag;
		break;
	}
	return result;
}

// Copies the cached clan and membership details for the selected player.
// @retail 0x14896e
void window_manager_get_target_clan(s_target_clan_words *clan, s_target_clan_member_words *membership)
{
	*clan = g_window_manager.team_details;
	*membership = g_window_manager.team_member_details;
}

// Stores the player record of the user controlling the online menu, or clears it for null.
// @retail 0x148995
void window_manager_set_menu_user(s_menu_user_words *user)
{
	if (user)
	{
		g_window_manager.online_menu_user = *user;
	}
	else
	{
		memset(&g_window_manager.online_menu_user, 0, sizeof(g_window_manager.online_menu_user));
	}
}

// Tries to save the edited variant unless it is built in. The manager clears the file index
// and working copy even if the save fails.
// @retail 0x148a58
void game_variant_commit_changes()
{
	if (g_window_manager.edited_variant_file_index != NONE)
	{
		if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
		{
			saved_game_store_variant(NONE, g_window_manager.edited_variant_file_index,
				g_window_manager.variant_edit_buffer, 0);
		}
		g_window_manager.edited_variant_file_index = NONE;
	}
	memset(g_window_manager.variant_edit_buffer, 0, sizeof(g_window_manager.variant_edit_buffer));
}

// Clears the variant index and edited settings without saving them.
// @retail 0x148a8d
void game_variant_edit_cancel()
{
	g_window_manager.edited_variant_file_index = NONE;
	memset(g_window_manager.variant_edit_buffer, 0, sizeof(g_window_manager.variant_edit_buffer));
}

/* Shows the controllers in the mask why a game variant could not be saved. The first choice opens the dashboard's
   memory page. */
// @retail 0x148aa3
void dialog_show_variant_storage_error(long error, word controller_flags)
{
	switch (error)
	{
	case _saved_game_error_too_many_files:
		dialog_choice_show(_window_channel_submenu, _dialog_too_many_variants, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory, dialog_callback_accept, 0);
		break;
	case _saved_game_error_no_space:
		dialog_choice_show(_window_channel_submenu, _dialog_no_space_for_variant, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
		break;
	default:
		dialog_choice_show(_window_channel_submenu, _dialog_variant_not_saved, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
		break;
	}
}

/* Starts editing a copy of a player's profile settings. */
// @retail 0x148ada
void profile_edit_begin(long player, s_player_profile_settings *settings, long profile_index)
{
	g_window_manager.profile_edit.player = player;
	g_window_manager.profile_edit.profile_index = profile_index;
	memcpy(&g_window_manager.profile_edit.settings, settings, sizeof(g_window_manager.profile_edit.settings));
}

/* Saves the edited settings: through the player's slot if the slot uses the edited profile, otherwise
   straight to the file, unless that is a built-in one. */
// @retail 0x148b8c
void profile_edit_save()
{
	long profile_index = g_window_manager.profile_edit.profile_index;

	if (profile_index != NONE)
	{
		long player = g_window_manager.profile_edit.player;
		// Clamping leaves only a valid slot index as it was.
		long pinned = player < 0 ? 0 : (player > k_player_slot_count - 1 ? k_player_slot_count - 1 : player);

		if (pinned == player)
		{
			// The slot copies a whole profile. Only its file index matters here.
			byte profile[sizeof(s_player_profile_settings)];
			long found_index;

			player_slot_get_profile(player, (s_player_profile *)profile, &found_index);
			if (found_index == profile_index)
			{
				player_slot_store_profile(player, &g_window_manager.profile_edit.settings, found_index);
				return;
			}
		}
		if (!SAVED_GAME_INDEX_IS_BUILTIN(profile_index))
		{
			player_game_store_profile(player, profile_index, &g_window_manager.profile_edit.settings, 0);
		}
	}
}

/* Stops editing the profile without saving it. */
// @retail 0x148c21
void profile_edit_cancel()
{
	memset(&g_window_manager.profile_edit.settings, 0, sizeof(g_window_manager.profile_edit.settings));
	g_window_manager.profile_edit.player = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
}

/* The bytes to reserve for one saved film. */
enum { k_saved_film_size = 0x40c400 };

/* Returns the storage blocks a saved film takes. */
// @retail 0x148c9d
long saved_film_size_in_blocks()
{
	return saved_game_file_size_in_blocks(k_saved_film_size);
}

/* Returns the blocks that a player profile, a game variant and a saved film take together, and one more. */
// @retail 0x148d0d
long minimal_storage_size_in_blocks()
{
	long variant_blocks = saved_game_file_type_size_in_blocks(k_saved_game_file_first_variant_type);
	return saved_game_file_type_size_in_blocks(_saved_game_type_profile) + variant_blocks +
		saved_film_size_in_blocks() + 1;
}

/* Tries to delete the edited game variant's file. For a built-in variant it only plays an error sound.
   Editing ends and the file index clears even if deletion fails. */
// @retail 0x148a2c
void game_variant_remove_custom()
{
	if (g_window_manager.edited_variant_file_index != NONE)
	{
		if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
		{
			saved_game_delete_and_reindex(g_window_manager.edited_variant_file_index);
		}
		else
		{
			ui_play_sound(_ui_sound_error);
		}
	}
	g_window_manager.edited_variant_file_index = NONE;
}

/* Tries to delete the edited profile's file. For a built-in profile it only plays an error sound.
   The profile index clears even if deletion fails. */
// @retail 0x148afb
void profile_edit_delete()
{
	if (g_window_manager.profile_edit.profile_index != NONE)
	{
		if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.profile_edit.profile_index))
		{
			saved_game_delete_and_reindex(g_window_manager.profile_edit.profile_index);
		}
		else
		{
			ui_play_sound(_ui_sound_error);
		}
	}
	g_window_manager.profile_edit.profile_index = NONE;
}

void global_preferences_set_playlist(long playlist_index);

// Stores the index of the chosen matchmaking hopper, the playlist that players are matched in, and remembers it in
// the preferences unless it is NONE.
// @retail 0x148cfc
void window_manager_set_hopper_index(long hopper_index)
{
	g_window_manager.has_selected_hopper = true;
	g_window_manager.selected_hopper_index = hopper_index;
	global_preferences_set_playlist(hopper_index);
}

// Stores the chosen campaign difficulty, clamped to the range from Easy to Legendary.
// @retail 0x148d42
void window_manager_set_campaign_difficulty(long difficulty)
{
	if (difficulty < 0)
	{
		g_window_manager.selected_challenge_level = _game_difficulty_easy;
	}
	else
	{
		g_window_manager.selected_challenge_level = difficulty > _game_difficulty_legendary ?
			_game_difficulty_legendary : difficulty;
	}
}

// Returns the selected campaign map entry by campaign and map ID, or null if none is found.
// @retail 0x148d61
s_campaign_path_entry *window_manager_get_campaign_map()
{
	return level_find_campaign_scenario(g_window_manager.campaign_id, g_window_manager.campaign_map_id);
}

// Returns the selected campaign map's file path, or null if the entry is missing or the path is empty.
// @retail 0x148d73
char *window_manager_campaign_map_path()
{
	char *result = 0;
	s_campaign_path_entry *entry = window_manager_get_campaign_map();
	/* The sum is the address of entry->map_path. It is written out so that the compiler keeps the test of name
	   below, to match the original's code. */
	char *name = (char *)entry + offsetof(s_campaign_path_entry, map_path);

	if (entry && name && *name)
	{
		result = name;
	}
	return result;
}

/* Tries to save the edited profile and stops editing it. Clears the settings, player slot and file
   index even if no profile is saved. */
// @retail 0x148bff
void profile_edit_end()
{
	profile_edit_save();
	memset(&g_window_manager.profile_edit.settings, 0, sizeof(g_window_manager.profile_edit.settings));
	g_window_manager.profile_edit.player = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
}

c_ui_screen *__stdcall online_task_screen_load(s_screen_parameters *parameters);

void network_session_manager_leave_party(bool close);
void network_session_manager_leave_match(bool close);

/* Leaves both sessions and ends the online logon. The online task screens in the dialogs' channel forget the
   tasks they wait for. */
// @retail 0x148823
void window_manager_sign_out()
{
	network_session_manager_leave_party(true);
	network_session_manager_leave_match(true);
	for (long i = 0; i < k_windows_per_channel; i++)
	{
		c_ui_screen *screens[3] =
		{
			g_window_manager.dialog_windows[i].current,
			g_window_manager.dialog_windows[i].next,
			g_window_manager.dialog_windows[i].previous
		};

		for (dword j = 0; j < NUMBEROF(screens); j++)
		{
			c_ui_screen *screen = screens[j];

			if (screen && screen->screen_id == _screen_online_task)
			{
				((c_online_task_screen *)screen)->task_index = NONE;
			}
		}
	}
	online_logon_end();
}

/* Opens the wait screen for one controller, or for all four if the index is k_player_slot_count or greater.
   Each update of the screen calls poll_task, or starts closing the screen if poll_task is null. B or Back cancels
   the wait only if cancelled is supplied. Both callbacks receive the screen (online_task_screen_callback), which
   holds callback_argument. */
// @retail 0x1487c3
void online_task_screen_open(long controller_index, long task_index, long poll_task, long cancelled,
	long callback_argument)
{
	s_screen_parameters parameters;
	c_online_task_screen *screen;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, controller_index < k_player_slot_count ?
		1 << controller_index : k_all_controllers_mask, _window_channel_dialog, k_window_channel_shared_window,
		(long)online_task_screen_load);
	screen = (c_online_task_screen *)parameters.load(&parameters);
	screen->task_index = task_index;
	screen->poll_task = (online_task_screen_callback)poll_task;
	screen->cancelled = (online_task_screen_callback)cancelled;
	// The screen stores the caller's value or address in a four-byte array.
	*(long *)screen->callback_argument = callback_argument;
}

/* Returns the ID of the selected user or friend, or null for a typed gamertag or no selection. */
static inline XUID *selection_get_xuid(s_target_player_selection *selection)
{
	XUID *result = NULL;

	switch (selection->type)
	{
	case _target_player_user:
		result = &selection->xuid;
		break;
	case _target_player_friend:
		result = &selection->xuid;
		break;
	}
	return result;
}

struct _XUID;

/* Selects the player the online screens act on, or nobody without a request. The clan lookups and their
   results are dropped unless the caller keeps them (e_target_player_clan). A new lookup needs the ID of a user or
   friend who is not a guest, and a signed-in controller that is not a guest either. */
// @retail 0x148893
void __stdcall window_manager_set_target_player(s_target_player_selection *request, long clan_lookup_action)
{
	if (clan_lookup_action != _target_player_clan_keep)
	{
		if (g_window_manager.team_task != NONE)
		{
			online_task_close(g_window_manager.team_task);
			g_window_manager.team_task = NONE;
		}
		if (g_window_manager.team_members_task != NONE)
		{
			online_task_close(g_window_manager.team_members_task);
			g_window_manager.team_members_task = NONE;
		}
		memset(&g_window_manager.team_details, 0, sizeof(g_window_manager.team_details));
		memset(&g_window_manager.team_member_details, 0, sizeof(g_window_manager.team_member_details));
	}
	if (request)
	{
		s_target_player_selection *selection = &g_window_manager.target_player;

		g_window_manager.target_player = *request;
		if (clan_lookup_action == _target_player_clan_look_up)
		{
			XUID *xuid = selection_get_xuid(selection);

			if (xuid && xuid->qwUserID && !XOnlineUserGuestNumber(xuid->dwUserFlags))
			{
				long controller_index = player_slot_find_signed_in(_signed_in_player_not_guest);

				if (controller_index >= 0 && controller_index < k_player_slot_count)
				{
					g_window_manager.team_task = online_teams_enumerate(controller_index, (_XUID const *)xuid);
				}
			}
		}
	}
	else
	{
		memset(&g_window_manager.target_player, 0, sizeof(g_window_manager.target_player));
	}
}

/* Shuts the user interface down with the game's other systems (game_subsystem_callbacks.cpp). */
// @retail 0x14783f
void window_manager_dispose(void)
{
	session_lobby_reset_tracking();
	window_manager_reset_all_windows();
	user_interface_memory_pool_release();
}

/* Clears the windows and stops all editing when a map ends. */
// @retail 0x147920
void window_manager_dispose_old_map(void)
{
	long i;

	g_window_manager.background_window.dispose();
	g_window_manager.shell_mode = NONE;
	for (i = 0; i < k_windows_per_channel; i++)
	{
		((c_window_channel *)&g_window_manager.menu_windows[i])->dispose();
		((c_window_channel *)&g_window_manager.submenu_windows[i])->dispose();
		((c_window_channel *)&g_window_manager.dialog_windows[i])->dispose();
		if (i == k_window_channel_shared_window)
		{
			g_window_manager.priority_dialog_window.dispose();
			g_window_manager.online_menu_window.dispose();
			g_window_manager.keyboard_window.dispose();
		}
	}
	g_window_manager.edited_variant_file_index = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
	g_window_manager.main_menu_music.sound_index = NONE;
	g_window_manager.active = false;
	g_window_manager.main_menu_music.applied_request = 0;
	g_window_manager.main_menu_music.wanted = 0;
	g_window_manager.main_menu_music.last_change_time_ms = 0;
	g_window_manager.main_menu_music.enabled = 0;
}

/* Shows the controllers in the mask why a player profile could not be saved. The first choice opens the dashboard's
   memory page. Other errors than these three show nothing. */
// @retail 0x148ca8
void dialog_show_profile_storage_error(long error, short controller_flags)
{
	switch (error)
	{
	case _saved_game_error_too_many_files:
		dialog_choice_show(_window_channel_submenu, _dialog_too_many_profiles, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory, dialog_callback_accept, 0);
		break;
	case _saved_game_error_no_space:
		dialog_choice_show(_window_channel_submenu, _dialog_no_space_for_profile, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
		break;
	case _saved_game_error_failed:
		dialog_choice_show(_window_channel_submenu, _dialog_profile_not_saved, k_window_channel_shared_window,
			controller_flags, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
		break;
	}
}

/* Returns true if it finds a free save name, gives it to the edited profile and opens the keyboard.
   Otherwise it returns false and asks for a storage error dialog. If all names are taken, the dialog
   reports the file limit. The original passes the controller's index as the controller mask. */
// @retail 0x148c3e
bool profile_edit_prompt_new_name(long controller, long keyboard_type)
{
	word name[k_saved_game_title_capacity];
	bool result = false;

	g_saved_game_storage_globals.last_error = _saved_game_error_none;
	if (saved_game_find_free_name(_saved_game_type_profile, (byte *)name))
	{
		// The capacity is read through a pointer to match the original's code.
		long maximum_count = k_profile_name_capacity;
		long const *maximum_reference = &maximum_count;
		unicode_string_copy(g_window_manager.profile_edit.settings.name, name, *maximum_reference);
		virtual_keyboard_open(controller, keyboard_type,
			g_window_manager.profile_edit.settings.name, maximum_count);
		result = true;
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, controller);
	}
	return result;
}

/* Clears the shared menu history and opens the postgame statistics for the signed in controllers. */
// @retail 0x1484f4
void window_manager_open_postgame_statistics(void)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, k_screen_clears_history_flag, 0,
		player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window,
		(long)postgame_create_match_report);
	parameters.load(&parameters);
}

/* Removes the previous screen, the one that is on its way out, from every window. */
// @retail 0x147ebe
void window_manager_release_previous_screens(void)
{
	window_channel_release_previous_screen(&g_window_manager.background_window);
	for (long i = 0; i < k_windows_per_channel; i++)
	{
		window_channel_release_previous_screen(&g_window_manager.menu_windows[i]);
		window_channel_release_previous_screen(&g_window_manager.submenu_windows[i]);
		window_channel_release_previous_screen(&g_window_manager.dialog_windows[i]);
	}
	window_channel_release_previous_screen(&g_window_manager.priority_dialog_window);
	window_channel_release_previous_screen(&g_window_manager.online_menu_window);
	window_channel_release_previous_screen(&g_window_manager.keyboard_window);
}

/* Copies the near, reference and far depths of the screens, which are stored as a color, from the globals
   tag. */
// @retail 0x147f1e
void window_manager_update_depth_range(void)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		g_window_manager.depth_range.red = globals->depth_range.red;
		g_window_manager.depth_range.green = globals->depth_range.green;
		g_window_manager.depth_range.blue = globals->depth_range.blue;
	}
}

/* Returns the window for a channel and index, as window_manager_get_channel_window does. The original has this second
   copy in line. */
static __forceinline c_window_channel *window_manager_get_window(long channel, long index)
{
	switch (channel)
	{
	case _window_channel_priority_dialog:
		return index == k_window_channel_shared_window ? &g_window_manager.priority_dialog_window : 0;
	case _window_channel_dialog:
		return &g_window_manager.dialog_windows[index];
	case _window_channel_keyboard:
		return index == k_window_channel_shared_window ? &g_window_manager.keyboard_window : 0;
	case _window_channel_submenu:
		return &g_window_manager.submenu_windows[index];
	case _window_channel_online_menu:
		return index == k_window_channel_shared_window ? &g_window_manager.online_menu_window : 0;
	case _window_channel_menu:
		return &g_window_manager.menu_windows[index];
	}
	return &g_window_manager.background_window;
}

/* Sets the focus of a window or clears it for null. A screen can take focus directly.
   Any other widget must belong to the current or queued screen. Otherwise the focus stays unchanged.
   The priority dialog, keyboard and online menu require the shared window's index. */
// @retail 0x148dfc
void window_manager_set_focused_widget(long channel, long index, c_ui_widget *widget)
{
	window_channel_set_focus(window_manager_get_window(channel, index), widget);
}

/* Returns true if the focused widget in a ready window accepts this controller's input.
   A window is ready when the focus is in its current screen and that screen is neither opening
   nor closing. Checks the first ready window in the controller's own slot, then the first ready
   shared window if the controller's own windows do not accept its input. */
// @retail 0x148e6d
bool __stdcall window_manager_can_accept_input(long controller_index)
{
	bool result = false;
	long index = controller_get_window_index(controller_index);

	if (index == NONE)
	{
		index = k_window_channel_shared_window;
	}
	for (;;)
	{
		c_window_channel *window;

		// Screens still opening or closing yield to windows behind them.
		if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(window = &g_window_manager.priority_dialog_window))
		{
			result = window->window_channel_has_user(controller_index);
		}
		else if (window_channel_can_accept_input(&g_window_manager.dialog_windows[index]))
		{
			result = g_window_manager.dialog_windows[index].window_channel_has_user(controller_index);
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(&g_window_manager.keyboard_window))
		{
			result = g_window_manager.keyboard_window.window_channel_has_user(controller_index);
		}
		else if (window_channel_can_accept_input(&g_window_manager.submenu_windows[index]))
		{
			result = g_window_manager.submenu_windows[index].window_channel_has_user(controller_index);
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(window = &g_window_manager.online_menu_window))
		{
			result = window->window_channel_has_user(controller_index);
		}
		else if (window_channel_can_accept_input(&g_window_manager.menu_windows[index]))
		{
			result = g_window_manager.menu_windows[index].window_channel_has_user(controller_index);
		}
		// Shared windows can still accept this player's input.
		if (index == k_window_channel_shared_window)
		{
			break;
		}
		index = k_window_channel_shared_window;
		if (result)
		{
			break;
		}
	}
	return result;
}

/* Tells whether a focused widget requires this controller. Searches the same windows as
   window_manager_can_accept_input. A mask of NONE accepts every controller and requires none. */
// @retail 0x148f36
bool __stdcall window_manager_is_controller_required(long controller)
{
	bool result = false;
	long index = controller_get_window_index(controller);

	if (index == NONE)
	{
		index = k_window_channel_shared_window;
	}
	for (;;)
	{
		c_window_channel *window;

		// A mask of NONE requires no controller. Other masks require each controller whose bit is set.
		// k_all_controllers_mask requires all four.
		if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(window = &g_window_manager.priority_dialog_window))
		{
			result = window->window_channel_is_controller_required(controller);
		}
		else if (window_channel_can_accept_input(&g_window_manager.dialog_windows[index]))
		{
			result = g_window_manager.dialog_windows[index].window_channel_is_controller_required(controller);
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(&g_window_manager.keyboard_window))
		{
			result = g_window_manager.keyboard_window.window_channel_is_controller_required(controller);
		}
		else if (window_channel_can_accept_input(&g_window_manager.submenu_windows[index]))
		{
			result = g_window_manager.submenu_windows[index].window_channel_is_controller_required(controller);
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_can_accept_input(window = &g_window_manager.online_menu_window))
		{
			result = window->window_channel_is_controller_required(controller);
		}
		else if (window_channel_can_accept_input(&g_window_manager.menu_windows[index]))
		{
			result = g_window_manager.menu_windows[index].window_channel_is_controller_required(controller);
		}
		// A shared window can still require this controller.
		if (index == k_window_channel_shared_window)
		{
			break;
		}
		index = k_window_channel_shared_window;
		if (result)
		{
			break;
		}
	}
	return result;
}

/* Returns true if the menus block normal gameplay input from this controller, even while a screen opens or closes.
   Checks whether the focused widget accepts this controller in the first window with a current or queued screen
   in the controller's own slot. If that test fails or there is no such window, checks the shared slot the same way. */
// @retail 0x148fff standard
bool __stdcall window_manager_is_input_captured(long controller_index)
{
	bool result = false;
	long index = controller_get_window_index(controller_index);

	if (index == NONE)
	{
		index = k_window_channel_shared_window;
	}
	for (;;)
	{
		c_window_channel *window = 0;
		bool found = false;

		// Even a queued screen takes precedence over windows behind it.
		if (index == k_window_channel_shared_window &&
			window_channel_has_screen(&g_window_manager.priority_dialog_window))
		{
			result = g_window_manager.priority_dialog_window.window_channel_has_user(controller_index);
		}
		else if (window_channel_has_screen(&g_window_manager.dialog_windows[index]))
		{
			window = &g_window_manager.dialog_windows[index];
			found = true;
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_has_screen(&g_window_manager.keyboard_window))
		{
			result = g_window_manager.keyboard_window.window_channel_has_user(controller_index);
		}
		else if (window_channel_has_screen(&g_window_manager.submenu_windows[index]))
		{
			window = &g_window_manager.submenu_windows[index];
			found = true;
		}
		else if (index == k_window_channel_shared_window &&
			window_channel_has_screen(&g_window_manager.online_menu_window))
		{
			result = g_window_manager.online_menu_window.window_channel_has_user(controller_index);
		}
		else if (window_channel_has_screen(&g_window_manager.menu_windows[index]))
		{
			window = &g_window_manager.menu_windows[index];
			found = true;
		}
		// A window without focus captures nobody's input.
		if (found)
		{
			result = window->window_channel_has_user(controller_index);
		}
		if (index == k_window_channel_shared_window)
		{
			break;
		}
		index = k_window_channel_shared_window;
		if (result)
		{
			break;
		}
	}
	return result;
}

long player_slot_find_session_user(long session_user_index);

/* Returns true if the session user has a signed-in controller and window_manager_can_accept_input
   finds a ready window whose focused widget accepts that controller. */
// @retail 0x147da5
bool session_user_has_ui_focus(long session_user_index)
{
	bool result = false;
	long controller_index = player_slot_find_session_user(session_user_index);

	if (controller_index != NONE)
	{
		result = window_manager_can_accept_input(controller_index);
	}
	return result;
}

void player_slots_refresh_profile_indices(void);
short player_slot_count_active(void);

/* Sends input to the first shared window with a current or queued screen. If the event is still unhandled,
   the first such window in the controller's own slot gets it. A window that is not ready for input counts
   it as handled. Unhandled input, or all input while a movie plays, goes to the game mode.
   The event must name controller 0 through 3. Any other index selects the shared slot again, so an
   unhandled event can repeat the shared pass forever. */
// @retail 0x147dbe
void window_manager_dispatch_controller_event(s_controller_event *event)
{
	// Widgets use the first three fields of the controller event and ignore the button amount.
	s_widget_event *message = (s_widget_event *)event;

	if (bink_playback_has_open_movie())
	{
		window_manager_handle_event(message);
	}
	else
	{
		long index = k_window_channel_shared_window;
		for (;;)
		{
			// Each pass stops at the first current or queued screen.
			bool handled = false;
			if (index == k_window_channel_shared_window &&
				window_channel_has_screen(&g_window_manager.priority_dialog_window))
			{
				handled = window_channel_dispatch_event(&g_window_manager.priority_dialog_window, message);
			}
			else if (window_channel_has_screen(&g_window_manager.dialog_windows[index]))
			{
				handled = window_channel_dispatch_event(&g_window_manager.dialog_windows[index], message);
			}
			else if (index == k_window_channel_shared_window &&
				window_channel_has_screen(&g_window_manager.keyboard_window))
			{
				handled = window_channel_dispatch_event(&g_window_manager.keyboard_window, message);
			}
			else if (window_channel_has_screen(&g_window_manager.submenu_windows[index]))
			{
				handled = window_channel_dispatch_event(&g_window_manager.submenu_windows[index], message);
			}
			else if (index == k_window_channel_shared_window &&
				window_channel_has_screen(&g_window_manager.online_menu_window))
			{
				handled = window_channel_dispatch_event(&g_window_manager.online_menu_window, message);
			}
			// The submenu is known to be empty here. The second test stands to match the original's code.
			else if (window_channel_has_screen(&g_window_manager.menu_windows[index]) &&
				!window_channel_has_screen(&g_window_manager.submenu_windows[index]))
			{
				handled = window_channel_dispatch_event(&g_window_manager.menu_windows[index], message);
			}

			if (handled)
			{
				break;
			}
			// The player's own windows get the next chance.
			if (index == k_window_channel_shared_window)
			{
				index = controller_get_window_index(event->controller_index);
				if (index != NONE)
				{
					continue;
				}
			}
			window_manager_handle_event(message);
			break;
		}
	}
	// Even an unhandled press postpones the attract movie.
	g_window_manager.last_input_time = g_window_manager_time_ms;
}

/* Selecting the legal notice sets this flag so later visits skip it. */
bool g_window_manager_legal_screen_shown;

/* Opens the first screen of the menus for an e_menu_open_reason. Those from _menu_open_reason_statistics to
   _menu_open_reason_match_over show statistics, but for the campaign lobby, which the game tries to host. A later reason
   signs everyone out. With no players, the legal notice replaces Press Start once if online play is required. Otherwise
   one player gets Main Menu and more get Press Start unless Xbox Live takes precedence. */
// @retail 0x1483c3 standard
void __stdcall window_manager_open_initial_screen(long reason)
{
	if (!g_window_manager.active)
	{
		player_slots_refresh_profile_indices();
		g_window_manager.last_input_time = g_window_manager_time_ms;
	}
	g_window_manager.active = true;
	if (reason > _menu_open_reason_back_to_main_menu)
	{
		if (reason == _menu_open_reason_statistics || reason != _menu_open_reason_campaign_lobby &&
			reason <= _menu_open_reason_match_over)
		{
			window_manager_open_postgame_statistics();
			goto done;
		}
		if (reason == _menu_open_reason_campaign_lobby)
		{
			bool online = online_is_logged_on();

			if (session_lobby_host_new_game(true, online))
			{
				session_lobby_reset_settings();
				session_lobby_initialize_game(_lobby_game_campaign);
			}
			goto done;
		}
		player_slots_sign_out_all();
	}
	{
		short count = player_slot_count_active();
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		/* The original fills in these parameters itself and does not call screen_parameters_initialize.
		   The mask is a word, so NONE is stored through a short. */
		*(short *)&parameters.user_flags = NONE;
		parameters.channel = _window_channel_menu;
		parameters.open_flags = k_screen_clears_history_flag;
		parameters.window_slot = k_window_channel_shared_window;
		memset(parameters.id, NONE, sizeof(parameters.id));
		parameters.load = press_start_screen_open;
		if (count == 0)
		{
			if (g_window_manager.requires_online_play && !g_window_manager_legal_screen_shown)
			{
				parameters.load = legalese_open;
				g_window_manager_legal_screen_shown = true;
			}
		}
		/* Xbox Live takes precedence unless the players go back to the main menu or a lone player chose campaign. */
		else if (online_is_logged_on() && reason != _menu_open_reason_back_to_main_menu)
		{
			parameters.user_flags = player_slots_signed_in_mask();
			if (count == 1 && g_window_manager.was_campaign_chosen)
			{
				parameters.load = main_menu_open;
			}
			else
			{
				parameters.load = xbox_live_menu_screen_load;
			}
		}
		else if (count == 1)
		{
			parameters.user_flags = player_slots_signed_in_mask();
			parameters.load = main_menu_open;
		}
		parameters.load(&parameters);
	}
done:
	g_window_manager.was_campaign_chosen = false;
}

void player_slots_initialize();

// Clears the windows, assigns their controller indices and initializes the player slots and menu selections
// when the game starts.
// @retail 0x1476c7
void window_manager_initialize()
{
	// The window slot occupies the first four bytes of the manager and is written as a long.
	*(long *)g_window_manager.render_window_index = NONE;
	g_window_manager.active = false;
	g_window_manager.debug_display_flags[_debug_display_safe_frame] = false;
	g_window_manager.debug_display_flags[_debug_display_unused_1] = false;
	g_window_manager.debug_display_flags[_debug_display_widget_numbers] = false;
	g_window_manager.requires_online_play = false;
	g_window_manager.pending_join_type = _pending_join_none;
	g_window_manager_shell_mode = (char)NONE;
	g_window_manager_near_depth = 0.f;
	g_window_manager_reference_depth = 0.f;
	g_window_manager_far_depth = 0.f;
	g_window_manager.background_window.clear();
	for (long i = 0; i < k_windows_per_channel; i++)
	{
		((c_window_channel *)&g_window_manager.menu_windows[i])->clear();
		g_window_manager.menu_windows[i].controller_slot_index = i;
		((c_window_channel *)&g_window_manager.submenu_windows[i])->clear();
		g_window_manager.submenu_windows[i].controller_slot_index = i;
		((c_window_channel *)&g_window_manager.dialog_windows[i])->clear();
		g_window_manager.dialog_windows[i].controller_slot_index = i;
		if (i == k_window_channel_shared_window)
		{
			g_window_manager.priority_dialog_window.c_window_channel::clear();
			g_window_manager.priority_dialog_window.controller_slot_index = i;
			g_window_manager.online_menu_window.c_window_channel::clear();
			g_window_manager.online_menu_window.controller_slot_index = i;
			g_window_manager.keyboard_window.c_window_channel::clear();
			g_window_manager.keyboard_window.controller_slot_index = i;
		}
	}

	/* the players and what the menus work on */
	player_slots_initialize();
	memset(&g_window_manager.target_player, 0, sizeof(g_window_manager.target_player));
	g_window_manager.team_task = NONE;
	g_window_manager.team_members_task = NONE;
	memset(&g_window_manager.team_details, 0, sizeof(g_window_manager.team_details));
	memset(&g_window_manager.team_member_details, 0, sizeof(g_window_manager.team_member_details));
	memset(&g_window_manager.inviting_clan, 0, sizeof(g_window_manager.inviting_clan));
	g_window_manager.has_selected_hopper = false;
	g_window_manager.is_campaign_resume_requested = false;
	g_window_manager.last_menu_focus_time = 0;
	memset(&g_session_lobby_state, 0, sizeof(g_session_lobby_state));
	g_window_manager.requires_online_play = false;
	g_window_manager.edited_variant_file_index = NONE;
	g_window_manager.profile_edit.player = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	g_window_manager.selected_challenge_level = NONE;
	memset(&g_window_manager.message_local_time, 0, sizeof(g_window_manager.message_local_time));
}

// Fills a rectangle of the screen with a packed ARGB color.
// @retail 0x147cbc
void window_fill_rectangle(short_rectangle2d const *rectangle, dword color)
{
	short_rectangle2d bounds = *rectangle;
	/* The original keeps this parameter on the stack; taking the address does that here. */
	dword const *color_reference = &color;
	interface_rectangle_fill((short_rectangle2d const *)&bounds, *color_reference);
}

// Fills the entire window with the given color using bounds relative to its upper left corner.
// @retail 0x147cdb
void c_render_window::window_fill_background(dword color)
{
	// The renderer passes the viewport rectangle itself as the window.
	short_rectangle2d bounds = *(short_rectangle2d const *)this;
	short top = -bounds.top;
	short left = -bounds.left;
	bounds.top += top;
	bounds.bottom += top;
	bounds.left += left;
	bounds.right += left;
	interface_rectangle_fill((short_rectangle2d const *)&bounds, color);
}

void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index);

// Returns the controller slot after index, or NONE after the last.
PRIVATE inline long saved_game_next_controller(long index)
{
	long result = NONE;
	if (index >= 0 && index < k_player_slot_count - 1)
	{
		result = index + 1;
	}
	return result;
}

// Tries to delete a saved file and updates the profile indices of signed-in players even if deletion fails.
// With a storage cache, each custom profile that comes later on the same storage unit moves down one slot
// and takes the cache's current generation. Built-in indices and indices without a cache stay unchanged.
// The profile index is read twice to match the original's code.
// @retail 0x148b27
void __stdcall saved_game_delete_and_reindex(long index)
{
	saved_game_file_remove_from_storage(index);
	long controller = 0;
	do
	{
		s_player_profile_settings profile;
		long profile_index;
		// The slot copies the saved profile into the menu's view of the same bytes.
		player_slot_get_profile(controller, (s_player_profile *)&profile, &profile_index);
		if (profile_index != NONE)
		{
			long current_index = *(volatile long *)&profile_index;
			long updated_index = saved_game_reindex_after_removal(current_index, index);
			if (updated_index != profile_index)
			{
				player_slot_set_profile(controller, &profile, updated_index);
			}
		}
		controller = saved_game_next_controller(controller);
	}
	while (controller != NONE);
}

struct s_main_menu_music;

#define k_ui_milliseconds_per_second 1000.f

// Updates the menus once a frame. Advances the UI clock in milliseconds from elapsed seconds, frees the screens queued
// for removal, then updates the windows. Restores the initial menu if needed and resumes a paused game when all windows
// are empty. Starts the attract movie when the main menu or Press Start sits idle long enough.
// @retail 0x1479c3
void __stdcall window_manager_update(real elapsed)
{
	/* the clock, and what changed outside the menus */
	g_window_manager_time_ms += (long)(elapsed * k_ui_milliseconds_per_second);
	disc_error_update();
	session_lobby_update_presence();
	window_manager_update_depth_range();
	window_manager_update_online();
	player_slots_update();

	/* the windows and their screens */
	for (dword i = 0; i < k_removed_screen_limit; i++)
	{
		if (g_window_manager.removed_screens[i])
		{
			window_manager_remove_screen(g_window_manager.removed_screens[i]);
		}
	}
	g_window_manager.background_window.update();
	for (long index = 0; index < k_windows_per_channel; index++)
	{
		g_window_manager.menu_windows[index].update();
		g_window_manager.submenu_windows[index].update();
		g_window_manager.dialog_windows[index].update();
		if (index == k_window_channel_shared_window)
		{
			g_window_manager.priority_dialog_window.update();
			g_window_manager.online_menu_window.update();
			g_window_manager.keyboard_window.update();
		}
	}
	session_lobby_update_screen();

	/* the first screen opens again if the shared menu has no screen showing or coming and no film plays */
	if (g_window_manager_shell_mode == _map_type_main_menu && g_scenario && !bink_playback_has_open_movie() &&
		!g_window_manager.menu_windows[k_window_channel_shared_window].current &&
			!g_window_manager.menu_windows[k_window_channel_shared_window].next)
	{
		window_manager_open_initial_screen(_menu_open_reason_none);
	}
	window_manager_resume_game();

	/* the film and the music of an idle menu */
	if (attract_movie_due())
	{
		attract_mode_play_movie();
	}
	// The music functions also use the stop tick behind the record (s_main_menu_music).
	main_menu_music_update((s_main_menu_music *)&g_window_manager.main_menu_music);
	if (game_loop_running() && g_current_game->game_type == _game_loop_state_main_menu &&
		window_manager_main_menu_focused())
	{
		g_window_manager.last_menu_focus_time = g_window_manager_time_ms;
	}
}

/* How the picture of the menus comes up after a map has loaded: black, then a fade, in milliseconds from the load. */
enum
{
	k_opening_black_end = 3000,
	k_opening_fade_end = 4000,
	k_opening_fade_length = k_opening_fade_end - k_opening_black_end
};

#define k_opening_fade_per_millisecond 0.001f
#define k_paused_game_shade 0x7f000000

/* The safe frame spans 85 percent of each dimension of a 640 by 480 screen. Its edges are this far from the middle. */
enum
{
	k_safe_frame_half_width = 272,
	k_safe_frame_half_height = 204
};

// Draws the windows of a controller, or the shared ones, from the menus up to the priority dialog. An index
// of NONE takes the fallback. If the game is paused and any window has a current or queued screen, the
// view darkens before the windows draw. The shared view outside a game stays black for the first three
// seconds after a map load and then fades in within one second.
// @retail 0x147af1
void window_manager_render(long index, long fallback_index, c_render_window *window)
{
	/* Two parameters are read through pointers to match the original's code. */
	long const *fallback_reference = &fallback_index;
	c_render_window *const *window_reference = &window;
	disc_error_set_overlay();
	if (index == NONE && *fallback_reference != NONE)
	{
		index = *fallback_reference;
	}
	*(long *)g_window_manager.render_window_index = index;
	if (!bink_playback_has_open_movie())
	{
		if (index >= 0 && index < k_windows_per_channel)
		{
			/* from the back to the front */
			if ((byte)game_time_is_paused() && window_manager_has_any_screen())
			{
				(*window_reference)->window_fill_background(k_paused_game_shade);
			}
			if (index == k_window_channel_shared_window)
			{
				g_window_manager.background_window.c_window_channel::render((long)*window_reference);
			}
			g_window_manager.menu_windows[index].render((long)*window_reference);
			if (index == k_window_channel_shared_window)
			{
				g_window_manager.online_menu_window.render((long)*window_reference);
			}
			g_window_manager.submenu_windows[index].render((long)*window_reference);
			if (index == k_window_channel_shared_window)
			{
				g_window_manager.keyboard_window.render((long)*window_reference);
			}
			g_window_manager.dialog_windows[index].render((long)*window_reference);
			if (index == k_window_channel_shared_window)
			{
				g_window_manager.priority_dialog_window.c_window_channel::render((long)*window_reference);
			}
		}
		if (index == k_window_channel_shared_window)
		{
			/* the fade at the start, which a game does not have */
			dword elapsed = g_window_manager_time_ms - g_window_manager.opening_fade_start_time;
			dword color;
			if (elapsed <= k_opening_black_end)
			{
				color = k_black_color;
			}
			else if (elapsed <= k_opening_fade_end)
			{
				dword fade_time = elapsed - k_opening_black_end;
				if (fade_time > k_opening_fade_length)
				{
					fade_time = k_opening_fade_length;
				}
				real fade = (1.f - (real)fade_time * k_opening_fade_per_millisecond) * k_ui_color_channel_scale;
				color = (dword)real_to_long(fade) << k_ui_alpha_shift;
			}
			else
			{
				color = 0;
			}
			if (game_loop_running() && (g_current_game->game_type == _game_state_campaign ||
				g_current_game->game_type == _game_state_multiplayer))
			{
				color = 0;
			}
			if (color)
			{
				(*window_reference)->window_fill_background(color);
			}
			if (g_window_manager.debug_display_flags[_debug_display_safe_frame])
			{
				color4f outline;
				short_rectangle2d bounds;
				outline.alpha = 1.f;
				outline.red = 0.f;
				outline.green = 1.f;
				outline.blue = 0.f;
				bounds.left = k_safe_frame_half_width;
				bounds.right = -k_safe_frame_half_width;
				bounds.top = k_safe_frame_half_height;
				bounds.bottom = -k_safe_frame_half_height;
				ui_draw_rectangle_outline(&bounds, 0.f, (short_rectangle2d *)*window_reference, &outline);
			}
		}
	}
}

// Sets the shell mode from the scenario's type and prepares the windows for a new map. In the main menu it
// also resets the built-in saved files and adds the game variant presets. It then tries any pending join.
// @retail 0x14784e
void window_manager_initialize_for_map()
{
	s_loaded_scenario *scenario = g_scenario;
	if (!g_window_manager.pending_join_type)
	{
		window_manager_set_target_player(NULL, _target_player_clan_forget);
	}
	long type = scenario ? scenario->type : NONE;
	g_window_manager_shell_mode = (char)type;
	g_window_manager.opening_fade_start_time = g_window_manager_time_ms;
	g_window_manager.background_window.c_menu_background_channel::prepare_for_map();
	for (long i = 0; i < k_windows_per_channel; i++)
	{
		((c_window_channel *)&g_window_manager.menu_windows[i])->prepare_for_map();
		((c_window_channel *)&g_window_manager.submenu_windows[i])->prepare_for_map();
		((c_window_channel *)&g_window_manager.dialog_windows[i])->prepare_for_map();
	}
	if (g_window_manager_shell_mode == _map_type_main_menu)
	{
		s_ui_globals_definition *globals = ui_definition_get();
		if (globals)
		{
			saved_game_initialize_for_menu(globals->string_list.tag_index);
		}
		s_user_interface_shared_globals *shared = (s_user_interface_shared_globals *)ui_mode_definition_get();
		if (shared && shared->game_variant_settings.tag_index != NONE)
		{
			game_variant_settings_add_presets(
				g_tag_instances[shared->game_variant_settings.tag_index & k_tag_index_mask].bytes);
		}
	}
	g_session_lobby_state.leave_was_chosen = false;
	g_session_lobby_state.session_booted = false;
	window_manager_send_pending_join();
	g_window_manager.last_menu_focus_time = 0;
}
