// @flags /O1 /Oi /arch:SSE /Gr
/* The window manager places newly loaded screens in windows, draws the windows, sends them input and keeps
   what the menus work on, such as the selected player and the edited profile. The windows are grouped in
   channels: 1, 3 and 5 have a window for each controller and a shared one (index 4), and 0, 2 and 4 have only
   the shared one. Channel 0 is drawn last and gets the input first. */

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

c_window_manager g_window_manager;

// @retail 0x147645
c_window_manager::c_window_manager()
{
}

long g_window_manager_last_missing_screen = NONE;

struct s_user_interface_shared_globals *ui_mode_definition_get(void);

void ui_play_sound(long sound);



struct s_player_profile; /* player_slots.cpp */
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
void __stdcall player_slot_store_profile(long player, s_player_profile_settings *settings, long profile_index);
void __stdcall saved_game_store_variant(long player, long profile_index, void *data, long flags);
void __stdcall player_game_store_profile(long player, long profile_index, s_player_profile_settings *settings, long flags);

// Sets the loaded screen as the next one in its window or frees it if no window fits the request. The opening
// sound is left out for the press start screen (9) and for a return to an earlier screen (bit 0 of the type).
// @retail 0x147f6d
void c_ui_screen::screen_queue_in_window(s_screen_parameters *parameters)
{
	long index = v21();
	c_window_channel *window;

	switch (parameters->a)
	{
	case 0:
		window = index == 4 ? &g_window_manager.window_0 : 0;
		break;
	case 1:
		window = &g_window_manager.windows_1[index];
		break;
	case 2:
		window = index == 4 ? &g_window_manager.window_2 : 0;
		break;
	case 3:
		window = &g_window_manager.windows_3[index];
		break;
	case 4:
		window = index == 4 ? &g_window_manager.window_4 : 0;
		break;
	case 5:
		window = &g_window_manager.windows_5[index];
		break;
	default:
		window = 0;
		break;
	}

	if (window)
	{
		if (!(parameters->type & 1) && screen_id != 9)
		{
			ui_play_sound(3);
		}
		window->set_next(this, parameters);
	}
	else
	{
		this->~c_ui_screen();
		user_interface_memory_pool_return_block(this);
	}
}

/* The shared interface globals contain a block of tag references to s_screen_definition records. */
struct s_screen_reference
{
	dword group_tag;
	long tag_index;
};

struct s_screen_references
{
	byte unknown00[8];
	long count;
	s_screen_reference *references;
};

// Returns the ID of the screen with focus in the shared menu window, or -1.
// @retail 0x147f4f
long window_manager_focused_screen_id()
{
	long result = NONE;

	if (g_window_manager.windows_5[4].focus)
	{
		c_ui_screen *screen = g_window_manager.windows_5[4].focus->get_screen();
		if (screen)
		{
			result = screen->screen_id;
		}
	}
	return result;
}

// Searches the current UI mode for the tag index of a screen ID, returning -1 if absent.
// @retail 0x148098
long ui_definition_find_screen_tag(long screen_id)
{
	s_screen_references *references = (s_screen_references *)ui_mode_definition_get();
	long result = NONE;

	if (references)
	{
		for (long i = 0; i < references->count; i++)
		{
			s_screen_reference *reference = &references->references[i];
			if (reference->tag_index != NONE &&
				((s_screen_definition *)g_tag_instances[reference->tag_index & 0xffff].bytes)->screen_id == screen_id)
			{
				result = reference->tag_index;
				break;
			}
		}
	}
	return result;
}

// Returns the screen tag index or -1, recording the last screen ID that had no definition.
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

long game_time_is_paused(void);
bool window_manager_any_window_in_use(void);
void sound_system_pause_or_resume(long value);

/* Resumes the game time and the sound once no window is in use. */
// @retail 0x1482c4
void window_manager_resume_game(void)
{
	if ((byte)game_time_is_paused() && !window_manager_any_window_in_use())
	{
		g_game_time_globals->is_paused = false;
		sound_system_pause_or_resume(1);
	}
}

// Returns the window for a channel and index, or null for a controller's index on a channel that has only the
// shared window. Any other channel gives the default window, which shows the main menu's background.
// @retail 0x148262
c_window_channel *window_manager_get_channel_window(long channel, long index)
{
	switch (channel)
	{
	case 0:
		return index == 4 ? &g_window_manager.window_0 : 0;
	case 1:
		return &g_window_manager.windows_1[index];
	case 2:
		return index == 4 ? &g_window_manager.window_2 : 0;
	case 3:
		return &g_window_manager.windows_3[index];
	case 4:
		return index == 4 ? &g_window_manager.window_4 : 0;
	case 5:
		return &g_window_manager.windows_5[index];
	}
	return &g_window_manager.default_window;
}

/* Tells whether a window has a screen or one coming. */
// @retail 0x1473b6
inline bool window_channel_has_screen(c_window_channel *window)
{
	return window->current != 0 || window->next != 0;
}

/* Tells whether any window has a screen or one coming. */
// @retail 0x147d13
bool window_manager_has_any_screen()
{
	bool active = false;

	if (window_channel_has_screen(&g_window_manager.default_window))
	{
		return true;
	}
	for (long i = 0; !active && i < 5; i++)
	{
		active = window_channel_has_screen(&g_window_manager.windows_5[i]) || window_channel_has_screen(&g_window_manager.windows_3[i]) ||
			window_channel_has_screen(&g_window_manager.windows_1[i]) || window_channel_has_screen(&g_window_manager.window_0) ||
			window_channel_has_screen(&g_window_manager.window_4) || window_channel_has_screen(&g_window_manager.window_2);
	}
	return active;
}

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

bool window_manager_window_has_dialog(long channel, long index, long dialog_id);
void window_channel_close_current_screen(c_window_channel *channel);
void window_manager_window_2_start_animation(void);
void ui_play_sound(long sound);

/* When channel 4 has a current or pending screen, starts closing the current screens in channels 4 and 3.
   In channel 1 a listed dialog ID on either the current or pending screen closes the current screen.
   Channel 2 starts closing even when channel 4 is empty. */
// @retail 0x148523
void window_manager_online_menu_close()
{
	if (window_channel_has_screen(&g_window_manager.window_4))
	{
		long screen_ids[0x23] =
		{
			0x2f, 0x34, 0x74, 0x75, 0x76, 0x7a, 0x7d, 0x7e, 0x7f, 0x83, 0x84, 0x85,
			0x86, 0x8c, 0x8d, 0x97, 0x98, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xaf,
			0xb0, 0xba, 0xbb, 0xb1, 0xb2, 0xbc, 0xbd, 0xbe, 0xb3, 0xb4, 0xb5
		};

		for (long i = 0; i < 5; i++)
		{
			if (window_channel_has_screen(&g_window_manager.windows_3[i]))
			{
				window_channel_close_current_screen(&g_window_manager.windows_3[i]);
			}
			if (window_channel_has_screen(&g_window_manager.windows_1[i]))
			{
				for (dword j = 0; j < NUMBEROF(screen_ids); j++)
				{
					if (window_manager_window_has_dialog(1, i, screen_ids[j]))
					{
						window_channel_close_current_screen(&g_window_manager.windows_1[i]);
						break;
					}
				}
			}
		}
		window_channel_close_current_screen(&g_window_manager.window_4);
		ui_play_sound(4);
	}
	window_manager_window_2_start_animation();
}

bool game_loop_running();
bool game_has_two_players();
void session_lobby_leave_both(bool close);
bool __stdcall dialog_callback_dashboard_network_configuration(long controller_index);
bool __stdcall dialog_callback_leave_sessions(long controller_index);
bool __stdcall dialog_callback_dashboard_online_menu(long controller);
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);
bool __stdcall pause_game_quit_confirmed(long controller_index);

/* Shows the dialog for a logon status (online_task_get_logon_status), unless it shows already, and leaves the
   sessions. With keep set, an account that needs attention (2) or an invalid user (6) does not end them. In a
   campaign with one player, the general failure dialog 0x38 becomes 0xb8, whose answer quits the game. */
// @retail 0x1486b8
void dialog_show_online_logon_error(long error, bool keep)
{
	dialog_choice_callback first = dialog_callback_sign_out_to_main_menu;
	dialog_choice_callback second = dialog_callback_sign_out_to_main_menu;
	bool choice = false;
	bool leave = false;
	long dialog_id;

	switch (error)
	{
	case 0:
	case 1:
		return;
	case 3:
		dialog_id = 0x24;
		first = dialog_callback_leave_sessions;
		choice = true;
		leave = true;
		break;
	case 2:
		dialog_id = 0x27;
		first = dialog_callback_dashboard_online_menu;
		choice = true;
		if (keep)
		{
			second = NULL;
		}
		else
		{
			leave = true;
		}
		break;
	case 4:
		dialog_id = 0x23;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	case 6:
		dialog_id = 0x9a;
		first = dialog_callback_dashboard_online_menu;
		choice = true;
		if (keep)
		{
			second = NULL;
			break;
		}
		leave = true;
		break;
	case 7:
		dialog_id = 0x26;
		leave = true;
		break;
	case 8:
		dialog_id = 0x25;
		leave = true;
		break;
	case 5:
		dialog_id = 0x38;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	case 9:
		dialog_id = 0x38;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	default:
		dialog_id = 0x38;
		first = dialog_callback_dashboard_network_configuration;
		choice = true;
		leave = true;
		break;
	}

	bool in_game = game_loop_running() && g_current_game_options->state == 1 && !game_has_two_players();
	if (dialog_id == 0x38 && in_game)
	{
		choice = false;
		dialog_id = 0xb8;
		first = pause_game_quit_confirmed;
	}
	if (!window_manager_window_has_dialog(1, 4, dialog_id))
	{
		if (choice)
		{
			dialog_choice_show(1, dialog_id, 4, (long)NONE, first, second, 0);
		}
		else
		{
			dialog_ok_show(1, dialog_id, 4, 0xffff, first, 0);
		}
	}
	if (leave)
	{
		session_lobby_leave_both(true);
	}
}

/* Takes a screen out of its window and out of the list of screens that wait to be removed. */
// @retail 0x148148
void window_manager_remove_screen(c_ui_screen *screen)
{
	c_window_channel *window = window_manager_get_channel_window(screen->v20(), screen->v21());
	bool active;

	window->remove(screen);
	active = window_channel_has_screen(&g_window_manager.default_window) || window_channel_has_screen(&g_window_manager.window_0) ||
		window_channel_has_screen(&g_window_manager.window_4) || window_channel_has_screen(&g_window_manager.window_2);
	for (long i = 0; !active && i < 5; i++)
	{
		active = window_channel_has_screen(&g_window_manager.windows_5[i]) || window_channel_has_screen(&g_window_manager.windows_3[i]) ||
			window_channel_has_screen(&g_window_manager.windows_1[i]);
	}
	if (!active)
	{
		g_window_manager.active = false;
	}
	for (unsigned long i = 0; i < 0x23; i++)
	{
		if (g_window_manager.screens[i] == screen)
		{
			g_window_manager.screens[i] = 0;
		}
	}
}

// Copies the selected online player record to the caller if a destination is supplied.
// @retail 0x14887e
void window_manager_get_target_player(s_window_manager_target_player *settings)
{
	if (settings)
	{
		*settings = g_window_manager.settings;
	}
}

/* Returns the window's focus, which can be null. Channels 0, 2 and 4 require index 4. */
// @retail 0x148d91
c_ui_screen *window_manager_get_focused_widget(long channel, long index)
{
	c_window_channel *window;

	switch (channel)
	{
	case 0:
		window = index == 4 ? &g_window_manager.window_0 : 0;
		break;
	case 1:
		window = &g_window_manager.windows_1[index];
		break;
	case 2:
		window = index == 4 ? &g_window_manager.window_2 : 0;
		break;
	case 3:
		window = &g_window_manager.windows_3[index];
		break;
	case 4:
		window = index == 4 ? &g_window_manager.window_4 : 0;
		break;
	case 5:
		window = &g_window_manager.windows_5[index];
		break;
	default:
		window = &g_window_manager.default_window;
		break;
	}
	return window->focus;
}

/* Goes back in a window of channel 2, 3 or 5: channel 5 returns to the previous screen of its history, the
   others close their screen. */
// @retail 0x14800c
void window_manager_go_back(long channel, long index)
{
	c_window_channel *window;

	switch (channel)
	{
	case 2:
		g_window_manager.window_2.v7();
		break;
	case 5:
		((c_window_channel *)&g_window_manager.windows_5[index])->v7();
		break;
	case 3:
		((c_window_channel *)&g_window_manager.windows_3[index])->v7();
		break;
	}
	ui_play_sound(4);
}

// Goes back in channel 5 to the screen whose ID is value, if the window's history holds it; only then the
// result is true. In channels 2 and 3 it closes the current screen.
// @retail 0x148044
bool window_manager_return_to_screen(long channel, long index, long value)
{
	bool result = false;
	c_window_channel *window;

	switch (channel)
	{
	case 2:
		g_window_manager.window_2.v7();
		break;
	case 3:
		((c_window_channel *)&g_window_manager.windows_3[index])->v7();
		break;
	case 5:
		result = ((c_screen_history_channel *)&g_window_manager.windows_5[index])->v12(value) > 0;
		break;
	}
	if (result)
	{
		ui_play_sound(4);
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

	for (i = 0; i < 0x23; i++)
	{
		if (g_window_manager.screens[i] == screen)
		{
			return;
		}
	}
	for (i = 0; i < 0x23; i++)
	{
		if (!g_window_manager.screens[i])
		{
			g_window_manager.screens[i] = screen;
			return;
		}
	}
}

/* Tells whether a window's current screen has this ID. */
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

void window_channel_close_current_screen(c_window_channel *channel);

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

/* Users (type 1) and friends (2) share a gamertag field. Typed names (3) use a separate field. */
struct s_window_manager_text
{
	long type;
	char typed_gamertag[0xc];
	char player_gamertag[1];
};

// Returns the gamertag from a user, friend or typed name selection, or an empty string.
// @retail 0x148956
const char *window_manager_get_target_gamertag(s_window_manager_text *text)
{
	const char *result = "";

	switch (text->type)
	{
	case 1:
		result = text->player_gamertag;
		break;
	case 2:
		result = text->player_gamertag;
		break;
	case 3:
		result = text->typed_gamertag;
		break;
	}
	return result;
}

// Copies the cached clan and membership details for the selected player.
// @retail 0x14896e
void window_manager_get_target_clan(s_window_manager_754 *a, s_window_manager_df6 *b)
{
	*a = g_window_manager.team_details;
	*b = g_window_manager.team_member_details;
}

// Stores or clears the player record of the user controlling the online menu.
// @retail 0x148995
void window_manager_set_menu_user(s_window_manager_e94 *value)
{
	if (value)
	{
		g_window_manager.online_menu_user = *value;
	}
	else
	{
		memset(&g_window_manager.online_menu_user, 0, sizeof(g_window_manager.online_menu_user));
	}
}

// Saves the edited variant, then clears its index and working copy. Bit 21 of a file index marks a built-in
// file, which is never written.
// @retail 0x148a58
void game_variant_commit_changes()
{
	if (g_window_manager.edited_variant_file_index != NONE)
	{
		if (!(bool)(((dword)g_window_manager.edited_variant_file_index >> 21) & 1))
		{
			saved_game_store_variant(NONE, g_window_manager.edited_variant_file_index, g_window_manager.variant_edit_buffer, 0);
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

bool __stdcall dialog_callback_dashboard_memory(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller);
bool __stdcall dialog_callback_accept(long controller);

/* Shows the controllers in the mask why a game variant could not be saved. Error 2 is too few free blocks.
   The first choice opens the dashboard's memory page. */
// @retail 0x148aa3
void dialog_show_variant_storage_error(long error, word controller_flags)
{
	switch (error)
	{
	case 1:
		dialog_choice_show(3, 0x4b, 4, controller_flags, dialog_callback_dashboard_memory, dialog_callback_accept, 0);
		break;
	case 2:
		dialog_choice_show(3, 0x4f, 4, controller_flags, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
		break;
	default:
		dialog_choice_show(3, 0xd, 4, controller_flags, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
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
   straight to the file, unless that is a built-in one (bit 21 of the index). */
// @retail 0x148b8c
void profile_edit_save()
{
	long profile_index = g_window_manager.profile_edit.profile_index;

	if (profile_index != NONE)
	{
		long player = g_window_manager.profile_edit.player;
		long pinned = player < 0 ? 0 : (player > 3 ? 3 : player);

		if (pinned == player)
		{
			byte profile[0x1e0];
			long found_index;

			player_slot_get_profile(player, (s_player_profile *)profile, &found_index);
			if (found_index == profile_index)
			{
				player_slot_store_profile(player, &g_window_manager.profile_edit.settings, found_index);
				return;
			}
		}
		if (!(bool)(((dword)profile_index >> 21) & 1))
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

long saved_game_file_size_in_blocks(long size);
long saved_game_file_type_size_in_blocks(long type);

/* Returns the storage blocks a saved film takes. Its size is 0x40c400 bytes. */
// @retail 0x148c9d
long saved_film_size_in_blocks()
{
	return saved_game_file_size_in_blocks(0x40c400);
}

/* Returns the blocks that a player profile, a game variant and a saved film take together, and one more. */
// @retail 0x148d0d
long minimal_storage_size_in_blocks()
{
	long profile = saved_game_file_type_size_in_blocks(1);
	return saved_game_file_type_size_in_blocks(0) + profile + saved_film_size_in_blocks() + 1;
}

void ui_play_sound(long sound);
void __stdcall saved_game_delete_and_reindex(long index);

/* Deletes the edited game variant's file, or only plays a sound for a built-in one, and stops editing it. */
// @retail 0x148a2c
void game_variant_remove_custom()
{
	if (g_window_manager.edited_variant_file_index != NONE)
	{
		if (!(bool)(((dword)g_window_manager.edited_variant_file_index >> 21) & 1))
		{
			saved_game_delete_and_reindex(g_window_manager.edited_variant_file_index);
		}
		else
		{
			ui_play_sound(2);
		}
	}
	g_window_manager.edited_variant_file_index = NONE;
}

/* Clears the profile index after deleting a custom profile or playing a sound for a built-in one. */
// @retail 0x148afb
void profile_edit_delete()
{
	if (g_window_manager.profile_edit.profile_index != NONE)
	{
		if (!(bool)(((dword)g_window_manager.profile_edit.profile_index >> 21) & 1))
		{
			saved_game_delete_and_reindex(g_window_manager.profile_edit.profile_index);
		}
		else
		{
			ui_play_sound(2);
		}
	}
	g_window_manager.profile_edit.profile_index = NONE;
}

void global_preferences_set_playlist(long value);

// Stores the index of the chosen matchmaking hopper and updates the playlist preference unless it is -1.
// @retail 0x148cfc
void window_manager_set_variant_index(long value)
{
	g_window_manager.has_selected_variant = true;
	g_window_manager.selected_variant_index = value;
	global_preferences_set_playlist(value);
}

// Clamps the selected campaign difficulty to the range from zero to three and stores it.
// @retail 0x148d42
void window_manager_set_campaign_difficulty(long value)
{
	if (value < 0)
	{
		g_window_manager.selected_challenge_level = 0;
	}
	else
	{
		g_window_manager.selected_challenge_level = value > 3 ? 3 : value;
	}
}

struct s_entry_a;
s_entry_a *level_find_campaign_scenario(long key0, long key1);

// Returns the selected campaign map entry by campaign and map ID, or null if none is found.
// @retail 0x148d61
s_entry_a *window_manager_get_campaign_map()
{
	return level_find_campaign_scenario(g_window_manager.campaign_id, g_window_manager.campaign_map_id);
}

// Returns the selected campaign map name, or null if the map or its name is missing.
// @retail 0x148d73
char *window_manager_campaign_map_name()
{
	char *result = 0;
	byte *entry = (byte *)window_manager_get_campaign_map();
	char *name = (char *)(entry + 8);

	if (entry && name && *name)
	{
		result = name;
	}
	return result;
}

/* Saves the edited profile and stops editing it. */
// @retail 0x148bff
void profile_edit_end()
{
	profile_edit_save();
	memset(&g_window_manager.profile_edit.settings, 0, sizeof(g_window_manager.profile_edit.settings));
	g_window_manager.profile_edit.player = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
}

/* The waiting screen in friends_and_clan_lists.cpp uses these fields to identify the task and callback. */
struct s_online_task_screen_view
{
	byte unknown000[0x610];
	long callback;
	long value;
	long context;
	long task_index;
};

c_ui_screen *__stdcall online_task_screen_load(s_screen_parameters *parameters);

void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
void online_logon_end(void);

/* Leaves both sessions and ends the online logon. The online task screens of channel 1 (0xb6) forget the
   tasks they wait for. */
// @retail 0x148823
void window_manager_sign_out()
{
	network_session_manager_leave_session_a(true);
	network_session_manager_leave_session_b(true);
	for (long i = 0; i < 5; i++)
	{
		c_ui_screen *screens[3] =
		{
			g_window_manager.windows_1[i].current,
			g_window_manager.windows_1[i].next,
			g_window_manager.windows_1[i].previous
		};

		for (dword j = 0; j < NUMBEROF(screens); j++)
		{
			c_ui_screen *screen = screens[j];

			if (screen && screen->screen_id == 0xb6)
			{
				((s_online_task_screen_view *)screen)->task_index = NONE;
			}
		}
	}
	online_logon_end();
}

/* Opens the screen that waits for an online task, for one controller, or for all if the index is above 3. */
// @retail 0x1487c3
void online_task_screen_open(long controller_index, long task_index, long callback, long value, long context)
{
	s_screen_parameters parameters;
	s_online_task_screen_view *screen;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, controller_index < 4 ? 1 << controller_index : 0xff, 1, 4, (long)online_task_screen_load);
	screen = (s_online_task_screen_view *)parameters.load(&parameters);
	screen->task_index = task_index;
	screen->callback = callback;
	screen->value = value;
	screen->context = context;
}

/* The selected player as the online screens pass it, kept in the window manager's settings: a user (type 1)
   or a friend (type 2), each starting with the player's ID. */
#pragma pack(push, 4)
struct s_selection_xuid
{
	unsigned __int64 id;
	dword flags;
};

struct s_name_request
{
	long type;
	union
	{
		s_selection_xuid user_xuid;
		s_selection_xuid friend_xuid;
	};
	byte unknown10[0x78 - 0x10];
};
#pragma pack(pop)

/* Returns the selected player's ID, or null for any other type. */
static inline s_selection_xuid *selection_get_xuid(s_name_request *selection)
{
	s_selection_xuid *result = NULL;

	switch (selection->type)
	{
	case 1:
		result = &selection->user_xuid;
		break;
	case 2:
		result = &selection->friend_xuid;
		break;
	}
	return result;
}

struct _XUID;
long player_slot_find_signed_in(long mode);
long online_teams_enumerate(long controller_index, _XUID const *xuid);

/* Selects the player the online screens act on, or nobody without a request. The clan lookups and their
   results are dropped unless mode is 2. Mode 0 requests the player's clans for a nonzero user or friend
   ID with both low flag bits clear, provided a signed-in controller is available that is not a guest. */
// @retail 0x148893
void __stdcall window_manager_set_target_player(s_name_request *request, long mode)
{
	if (mode != 2)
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
		s_name_request *selection = (s_name_request *)&g_window_manager.settings;

		g_window_manager.settings = *(s_window_manager_target_player *)request;
		if (!mode)
		{
			s_selection_xuid *xuid = selection_get_xuid(selection);

			if (xuid && xuid->id && !(xuid->flags & 3))
			{
				long controller_index = player_slot_find_signed_in(1);

				if (controller_index >= 0 && controller_index < 4)
				{
					g_window_manager.team_task = online_teams_enumerate(controller_index, (_XUID const *)xuid);
				}
			}
		}
	}
	else
	{
		memset(&g_window_manager.settings, 0, sizeof(g_window_manager.settings));
	}
}

void session_lobby_reset_tracking(void);
void window_manager_reset_all_windows(void);
void user_interface_memory_pool_release(void);

/* Shuts the user interface down with the game's other systems (game_engine_shared_rules.cpp). */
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

	g_window_manager.default_window.dispose();
	g_window_manager.shell_mode = NONE;
	for (i = 0; i < 5; i++)
	{
		((c_window_channel *)&g_window_manager.windows_5[i])->dispose();
		((c_window_channel *)&g_window_manager.windows_3[i])->dispose();
		((c_window_channel *)&g_window_manager.windows_1[i])->dispose();
		if (i == 4)
		{
			g_window_manager.window_0.dispose();
			g_window_manager.window_4.dispose();
			g_window_manager.window_2.dispose();
		}
	}
	g_window_manager.edited_variant_file_index = NONE;
	g_window_manager.profile_edit.profile_index = NONE;
	g_window_manager.main_menu_music.m10 = NONE;
	g_window_manager.active = false;
	g_window_manager.main_menu_music.playing = 0;
	g_window_manager.main_menu_music.wanted = 0;
	g_window_manager.main_menu_music.mc = 0;
	g_window_manager.main_menu_music.enabled = 0;
}

bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller);

/* Shows the controllers in the mask why a player profile could not be saved. Error 2 is too few free blocks.
   The first choice opens the dashboard's memory page. Other errors than these three show nothing. */
// @retail 0x148ca8
void dialog_show_profile_storage_error(long error, short controller_flags)
{
	switch (error)
	{
	case 1:
		dialog_choice_show(3, 0x4a, 4, controller_flags, dialog_callback_dashboard_memory, dialog_callback_accept, 0);
		break;
	case 2:
		dialog_choice_show(3, 0x4e, 4, controller_flags, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
		break;
	case 4:
		dialog_choice_show(3, 0xc, 4, controller_flags, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
		break;
	}
}

bool __stdcall saved_game_find_free_name(long game_type, byte *buffer);
void unicode_string_copy(word *destination, const word *source, long maximum_count);
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count);

/* Gives the edited profile the first free save name and opens the keyboard on it. Without a free name it
   shows the storage error, for which the original passes the controller's index as the controller mask. */
// @retail 0x148c3e
bool profile_edit_prompt_new_name(long controller, long type)
{
	word name[0x80];
	bool result = false;

	g_saved_game_storage_globals.last_error = 0;
	if (saved_game_find_free_name(0, (byte *)name))
	{
		long maximum_count = 0x20;
		long const *maximum_reference = &maximum_count;
		unicode_string_copy(g_window_manager.profile_edit.settings.name, name, *maximum_reference);
		virtual_keyboard_open(controller, type, g_window_manager.profile_edit.settings.name, maximum_count);
		result = true;
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, controller);
	}
	return result;
}

word player_slots_signed_in_mask(void);
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters);

/* Opens the postgame statistics for the signed in controllers. */
// @retail 0x1484f4
void window_manager_open_postgame_statistics(void)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 4, 0, player_slots_signed_in_mask(), 5, 4, (long)postgame_create_match_report);
	parameters.load(&parameters);
}

void window_channel_release_previous_screen(c_window_channel *channel);

/* Removes the previous screen, the one that is on its way out, from every window. */
// @retail 0x147ebe
void window_manager_release_previous_screens(void)
{
	window_channel_release_previous_screen(&g_window_manager.default_window);
	for (long i = 0; i < 5; i++)
	{
		window_channel_release_previous_screen(&g_window_manager.windows_5[i]);
		window_channel_release_previous_screen(&g_window_manager.windows_3[i]);
		window_channel_release_previous_screen(&g_window_manager.windows_1[i]);
	}
	window_channel_release_previous_screen(&g_window_manager.window_0);
	window_channel_release_previous_screen(&g_window_manager.window_4);
	window_channel_release_previous_screen(&g_window_manager.window_2);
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

void window_channel_set_focus(c_window_channel *channel, c_ui_screen *screen);
bool window_channel_can_accept_input(c_window_channel *channel);
long controller_get_window_index(long user_index);

/* The same as window_manager_get_channel_window. Written this way to match the original's code. */
static __forceinline c_window_channel *window_manager_get_window(long channel, long index)
{
	switch (channel)
	{
	case 0:
		return index == 4 ? &g_window_manager.window_0 : 0;
	case 1:
		return &g_window_manager.windows_1[index];
	case 2:
		return index == 4 ? &g_window_manager.window_2 : 0;
	case 3:
		return &g_window_manager.windows_3[index];
	case 4:
		return index == 4 ? &g_window_manager.window_4 : 0;
	case 5:
		return &g_window_manager.windows_5[index];
	}
	return &g_window_manager.default_window;
}

/* Gives a widget the focus of a window. */
// @retail 0x148dfc
void window_manager_set_focused_widget(long channel, long index, c_ui_screen *screen)
{
	window_channel_set_focus(window_manager_get_window(channel, index), screen);
}

/* Tells whether the focused widget of the first window that is ready for input takes this user's input. The
   user's own windows are asked first, then the shared ones, each in the order of the channels. */
// @retail 0x148e6d
bool __stdcall window_manager_can_accept_input(long user_index)
{
	bool result = false;
	long index = controller_get_window_index(user_index);

	if (index == NONE)
	{
		index = 4;
	}
	for (;;)
	{
		c_window_channel *window;

		if (index == 4 && window_channel_can_accept_input(window = &g_window_manager.window_0))
			result = window->window_channel_has_user(user_index);
		else if (window_channel_can_accept_input(&g_window_manager.windows_1[index]))
			result = g_window_manager.windows_1[index].window_channel_has_user(user_index);
		else if (index == 4 && window_channel_can_accept_input(&g_window_manager.window_2))
			result = g_window_manager.window_2.window_channel_has_user(user_index);
		else if (window_channel_can_accept_input(&g_window_manager.windows_3[index]))
			result = g_window_manager.windows_3[index].window_channel_has_user(user_index);
		else if (index == 4 && window_channel_can_accept_input(window = &g_window_manager.window_4))
			result = window->window_channel_has_user(user_index);
		else if (window_channel_can_accept_input(&g_window_manager.windows_5[index]))
			result = g_window_manager.windows_5[index].window_channel_has_user(user_index);
		if (index == 4)
		{
			break;
		}
		index = 4;
		if (result)
		{
			break;
		}
	}
	return result;
}

/* Makes the same search for a focused widget that names this controller, and not simply all of them. */
// @retail 0x148f36
bool __stdcall window_manager_is_controller_required(long controller)
{
	bool result = false;
	long index = controller_get_window_index(controller);

	if (index == NONE)
	{
		index = 4;
	}
	for (;;)
	{
		c_window_channel *window;

		if (index == 4 && window_channel_can_accept_input(window = &g_window_manager.window_0))
			result = window->window_channel_is_controller_required(controller);
		else if (window_channel_can_accept_input(&g_window_manager.windows_1[index]))
			result = g_window_manager.windows_1[index].window_channel_is_controller_required(controller);
		else if (index == 4 && window_channel_can_accept_input(&g_window_manager.window_2))
			result = g_window_manager.window_2.window_channel_is_controller_required(controller);
		else if (window_channel_can_accept_input(&g_window_manager.windows_3[index]))
			result = g_window_manager.windows_3[index].window_channel_is_controller_required(controller);
		else if (index == 4 && window_channel_can_accept_input(window = &g_window_manager.window_4))
			result = window->window_channel_is_controller_required(controller);
		else if (window_channel_can_accept_input(&g_window_manager.windows_5[index]))
			result = g_window_manager.windows_5[index].window_channel_is_controller_required(controller);
		if (index == 4)
		{
			break;
		}
		index = 4;
		if (result)
		{
			break;
		}
	}
	return result;
}

/* Like window_manager_can_accept_input, but the first window that has a screen or one coming counts, even
   while the screen opens or closes. */
// @retail 0x148fff standard
bool __stdcall window_manager_is_input_captured(long user_index)
{
	bool result = false;
	long index = controller_get_window_index(user_index);

	if (index == NONE)
	{
		index = 4;
	}
	for (;;)
	{
		c_window_channel *window = 0;
		bool found = false;

		if (index == 4 && window_channel_has_screen(&g_window_manager.window_0))
			result = g_window_manager.window_0.window_channel_has_user(user_index);
		else if (window_channel_has_screen(&g_window_manager.windows_1[index]))
		{
			window = &g_window_manager.windows_1[index];
			found = true;
		}
		else if (index == 4 && window_channel_has_screen(&g_window_manager.window_2))
			result = g_window_manager.window_2.window_channel_has_user(user_index);
		else if (window_channel_has_screen(&g_window_manager.windows_3[index]))
		{
			window = &g_window_manager.windows_3[index];
			found = true;
		}
		else if (index == 4 && window_channel_has_screen(&g_window_manager.window_4))
			result = g_window_manager.window_4.window_channel_has_user(user_index);
		else if (window_channel_has_screen(&g_window_manager.windows_5[index]))
		{
			window = &g_window_manager.windows_5[index];
			found = true;
		}
		if (found)
		{
			result = window->window_channel_has_user(user_index);
		}
		if (index == 4)
		{
			break;
		}
		index = 4;
		if (result)
		{
			break;
		}
	}
	return result;
}

long player_slot_find_session_user(long controller_id);

/* Tells whether the menus take the input of a session user. controller_id is the session user's index. */
// @retail 0x147da5
bool session_user_has_ui_focus(long controller_id)
{
	bool result = false;
	long user = player_slot_find_session_user(controller_id);

	if (user != NONE)
	{
		result = window_manager_can_accept_input(user);
	}
	return result;
}

void player_slots_refresh_profile_indices(void);
short player_slot_count_active(void);
bool online_is_logged_on();
void player_slots_sign_out_all(void);
bool session_lobby_host_new_game(bool offline, bool system_link);
void session_lobby_reset_settings(void);
void session_lobby_initialize_game(long mode);
c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters);
c_ui_screen *__stdcall legalese_open(s_screen_parameters *parameters);
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
#if !GAME_BUILD // The PC version keeps this in the window manager (globals.h).
extern dword g_window_manager_time_ms;
#endif

struct s_controller_event;
bool bink_playback_has_open_movie(void);
void window_manager_handle_event(s_event const *event);
bool window_channel_dispatch_event(c_window_channel *channel, s_event *event);

/* Sends input to the first shared window with a screen, then to the controller's own one, until a screen
   handles it. What is left, or all input while a movie plays, goes to the handler of the game mode. */
// @retail 0x147dbe
void window_manager_dispatch_controller_event(s_controller_event *event)
{
	s_event *message = (s_event *)event;

	if (bink_playback_has_open_movie())
	{
		window_manager_handle_event(message);
	}
	else
	{
		long index = 4;
		for (;;)
		{
			bool handled = false;
			if (index == 4 && window_channel_has_screen(&g_window_manager.window_0))
				handled = window_channel_dispatch_event(&g_window_manager.window_0, message);
			else if (window_channel_has_screen(&g_window_manager.windows_1[index]))
				handled = window_channel_dispatch_event(&g_window_manager.windows_1[index], message);
			else if (index == 4 && window_channel_has_screen(&g_window_manager.window_2))
				handled = window_channel_dispatch_event(&g_window_manager.window_2, message);
			else if (window_channel_has_screen(&g_window_manager.windows_3[index]))
				handled = window_channel_dispatch_event(&g_window_manager.windows_3[index], message);
			else if (index == 4 && window_channel_has_screen(&g_window_manager.window_4))
				handled = window_channel_dispatch_event(&g_window_manager.window_4, message);
			else if (window_channel_has_screen(&g_window_manager.windows_5[index]) && !window_channel_has_screen(&g_window_manager.windows_3[index]))
				handled = window_channel_dispatch_event(&g_window_manager.windows_5[index], message);

			if (handled)
				break;
			if (index == 4)
			{
				index = controller_get_window_index(message->controller_index);
				if (index != NONE)
					continue;
			}
			window_manager_handle_event(message);
			break;
		}
	}
	g_window_manager.last_input_time = g_window_manager_time_ms;
}


/* Selecting the legal notice sets this flag so later visits skip it. */
bool g_window_manager_legal_screen_shown;

/* Reasons 2, 4, 5 and 6 show statistics, 3 tries to host a lobby, and 7 or higher signs everyone out.
   With no players, the legal notice replaces Press Start once if online play is required.
   Otherwise one player gets Main Menu and more get Press Start unless Xbox Live takes precedence. */
// @retail 0x1483c3 standard
void __stdcall window_manager_open_initial_screen(long reason)
{
	if (!g_window_manager.active)
	{
		player_slots_refresh_profile_indices();
		g_window_manager.last_input_time = g_window_manager_time_ms;
	}
	g_window_manager.active = true;
	if (reason > 1)
	{
		if (reason == 2 || reason != 3 && reason <= 6)
		{
			window_manager_open_postgame_statistics();
			goto done;
		}
		if (reason == 3)
		{
			bool online = online_is_logged_on();

			if (session_lobby_host_new_game(true, online))
			{
				session_lobby_reset_settings();
				session_lobby_initialize_game(0);
			}
			goto done;
		}
		player_slots_sign_out_all();
	}
	{
		short count = player_slot_count_active();
		s_screen_parameters parameters;

		parameters.field_c = 0;
		/* Written this way to match the original's code. */
		*(short *)&parameters.user_flags = NONE;
		parameters.a = 5;
		parameters.type = 4;
		parameters.b = 4;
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
		/* Xbox Live takes precedence except for reason 1 or a lone player who chose campaign. */
		else if (online_is_logged_on() && reason != 1)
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

#if !GAME_BUILD // The PC version keeps these in the window manager (globals.h).
extern char g_window_manager_shell_mode;
extern real g_window_manager_near_depth, g_window_manager_reference_depth, g_window_manager_far_depth;
#endif
void player_slots_initialize();

// Clears the windows, assigns their controller indices and initializes the player slots and menu selections
// when the game starts.
// @retail 0x1476c7
void window_manager_initialize()
{
    *(long *)g_window_manager.render_window_index = NONE;
    g_window_manager.active = false;
    g_window_manager.debug_display_flags[0] = false;
    g_window_manager.debug_display_flags[1] = false;
    g_window_manager.debug_display_flags[2] = false;
    g_window_manager.requires_online_play = false;
    g_window_manager.pending_join_type = 0;
    g_window_manager_shell_mode = (char)0xff;
    g_window_manager_near_depth = 0.f;
    g_window_manager_reference_depth = 0.f;
    g_window_manager_far_depth = 0.f;
    g_window_manager.default_window.clear();
    for (long i = 0; i < 5; i++)
    {
        ((c_window_channel *)&g_window_manager.windows_5[i])->clear();
        g_window_manager.windows_5[i].controller_slot_index = i;
        ((c_window_channel *)&g_window_manager.windows_3[i])->clear();
        g_window_manager.windows_3[i].controller_slot_index = i;
        ((c_window_channel *)&g_window_manager.windows_1[i])->clear();
        g_window_manager.windows_1[i].controller_slot_index = i;
        if (i == 4)
        {
            g_window_manager.window_0.c_window_channel::clear();
            g_window_manager.window_0.controller_slot_index = i;
            g_window_manager.window_4.c_window_channel::clear();
            g_window_manager.window_4.controller_slot_index = i;
            g_window_manager.window_2.c_window_channel::clear();
            g_window_manager.window_2.controller_slot_index = i;
        }
    }
    player_slots_initialize();
    memset(&g_window_manager.settings, 0, sizeof(g_window_manager.settings));
    g_window_manager.team_task = NONE;
    g_window_manager.team_members_task = NONE;
    memset(&g_window_manager.team_details, 0, sizeof(g_window_manager.team_details));
    memset(&g_window_manager.team_member_details, 0, sizeof(g_window_manager.team_member_details));
    memset(g_window_manager.clan_invite_sender, 0, sizeof(g_window_manager.clan_invite_sender));
    g_window_manager.has_selected_variant = false;
    g_window_manager.is_campaign_resume_requested = false;
    g_window_manager.last_menu_focus_time = 0;
    memset(&g_session_lobby_state, 0, sizeof(g_session_lobby_state));
    g_window_manager.requires_online_play = false;
    g_window_manager.edited_variant_file_index = NONE;
    g_window_manager.profile_edit.player = NONE;
    g_window_manager.profile_edit.profile_index = NONE;
    g_window_manager.selected_variant_index = NONE;
    g_window_manager.campaign_id = NONE;
    g_window_manager.campaign_map_id = NONE;
    g_window_manager.selected_challenge_level = NONE;
    memset(g_window_manager.message_local_time, 0, sizeof(g_window_manager.message_local_time));
}

struct s_short_rectangle_edges
{
    short top;
    short left;
    short bottom;
    short right;
};

void interface_rectangle_fill(short_rectangle2d const *bounds, dword color);

// @retail 0x147cbc
void window_fill_rectangle(s_short_rectangle_edges const *window, dword color)
{
    s_short_rectangle_edges bounds = *window;
    /* Written this way to match the original's code. */
    dword const *color_reference = &color;
    interface_rectangle_fill((short_rectangle2d const *)&bounds, *color_reference);
}

// Fills the entire window with the given color using bounds relative to its upper left corner.
// @retail 0x147cdb
void c_render_window::window_fill_background(dword color)
{
    s_short_rectangle_edges bounds = *(s_short_rectangle_edges const *)this;
    short top = -bounds.top;
    short left = -bounds.left;
    bounds.top += top;
    bounds.bottom += top;
    bounds.left += left;
    bounds.right += left;
    interface_rectangle_fill((short_rectangle2d const *)&bounds, color);
}

void __stdcall saved_game_file_remove_from_storage(long file_index);
long saved_game_reindex_after_removal(long file_index, long removed_index);
void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index);

PRIVATE inline long saved_game_next_controller(long index)
{
    long result = NONE;
    if (index >= 0 && index < 3)
        result = index + 1;
    return result;
}

// Deletes a saved file and adjusts the profile indices of the player slots that its removal shifts. The
// volatile read matches the original's code.
// @retail 0x148b27
void __stdcall saved_game_delete_and_reindex(long index)
{
    saved_game_file_remove_from_storage(index);
    long controller = 0;
    do
    {
        s_player_profile_settings profile;
        long profile_index;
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
    } while (controller != NONE);
}

void disc_error_update();
void session_lobby_update_presence();
void window_manager_update_online();
void player_slots_update();
void session_lobby_update_screen();
bool attract_movie_due();
void attract_mode_play_movie();
bool window_manager_main_menu_focused();
struct s_main_menu_music;
void main_menu_music_update(s_main_menu_music *music);

// Advances the UI clock in milliseconds from elapsed seconds and removes queued screens before updating
// the windows. Restores the initial menu if needed, resumes a paused game when all windows are empty,
// and starts the attract movie when it is due.
// @retail 0x1479c3
void __stdcall window_manager_update(real elapsed)
{
    g_window_manager_time_ms += (long)(elapsed * 1000.f);
    disc_error_update();
    session_lobby_update_presence();
    window_manager_update_depth_range();
    window_manager_update_online();
    player_slots_update();
    for (dword i = 0; i < 0x23; i++)
    {
        if (g_window_manager.screens[i])
        {
            window_manager_remove_screen(g_window_manager.screens[i]);
        }
    }
    g_window_manager.default_window.update();
    for (long index = 0; index < 5; index++)
    {
        g_window_manager.windows_5[index].update();
        g_window_manager.windows_3[index].update();
        g_window_manager.windows_1[index].update();
        if (index == 4)
        {
            g_window_manager.window_0.update();
            g_window_manager.window_4.update();
            g_window_manager.window_2.update();
        }
    }
    session_lobby_update_screen();
    if (g_window_manager_shell_mode == 2 && g_scenario && !bink_playback_has_open_movie() &&
        !g_window_manager.windows_5[4].current && !g_window_manager.windows_5[4].next)
    {
        window_manager_open_initial_screen(0);
    }
    window_manager_resume_game();
    if (attract_movie_due())
    {
        attract_mode_play_movie();
    }
    main_menu_music_update((s_main_menu_music *)&g_window_manager.main_menu_music);
    if (game_loop_running() && g_current_game_options->state == 3 && window_manager_main_menu_focused())
    {
        g_window_manager.last_menu_focus_time = g_window_manager_time_ms;
    }
}

void disc_error_set_overlay();
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
    short_rectangle2d const *screen, color4f const *color);

// Draws the windows of a controller, or the shared ones for index 4, from channel 5 up to channel 0. An index
// of NONE takes the fallback. A paused game is darkened first. The shared view outside a game stays black for
// the first three seconds after a map load and then fades in within one second.
// @retail 0x147af1
void window_manager_render(long index, long fallback_index, c_render_window *window)
{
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
        if (index >= 0 && index < 5)
        {
            if ((byte)game_time_is_paused() && window_manager_has_any_screen())
            {
                (*window_reference)->window_fill_background(0x7f000000);
            }
            if (index == 4)
                g_window_manager.default_window.c_window_channel::render((long)*window_reference);
            g_window_manager.windows_5[index].render((long)*window_reference);
            if (index == 4)
                g_window_manager.window_4.render((long)*window_reference);
            g_window_manager.windows_3[index].render((long)*window_reference);
            if (index == 4)
                g_window_manager.window_2.render((long)*window_reference);
            g_window_manager.windows_1[index].render((long)*window_reference);
            if (index == 4)
                g_window_manager.window_0.c_window_channel::render((long)*window_reference);
        }
        if (index == 4)
        {
            dword elapsed = g_window_manager_time_ms - g_window_manager.opening_fade_start_time;
            dword color;
            if (elapsed <= 3000)
                color = 0xff000000;
            else if (elapsed <= 4000)
            {
                dword fade_time = elapsed - 3000;
                if (fade_time > 1000)
                    fade_time = 1000;
                real fade = (1.f - (real)fade_time * 0.001f) * 255.f;
                color = (dword)real_to_long(fade) << 24;
            }
            else
                color = 0;
            if (game_loop_running() && (g_current_game_options->state == 1 || g_current_game_options->state == 2))
                color = 0;
            if (color)
                (*window_reference)->window_fill_background(color);
            if (g_window_manager.debug_display_flags[0])
            {
                color4f outline;
                short_rectangle2d bounds;
                outline.alpha = 1.f;
                outline.red = 0.f;
                outline.green = 1.f;
                outline.blue = 0.f;
                bounds.left = 272;
                bounds.right = -272;
                bounds.top = 204;
                bounds.bottom = -204;
                ui_draw_rectangle_outline(&bounds, 0.f, (short_rectangle2d *)*window_reference, &outline);
            }
        }
    }
}

struct s_scenario_ui_type
{
    byte unknown00[0x10];
    short type;
};

struct s_ui_initial_selection
{
    byte unknown00[0x11c];
    long selection;
};

struct s_ui_initial_screen
{
    byte unknown00[0x14];
    long tag_index;
};

void saved_game_initialize_for_menu(long selection);
void __stdcall game_variant_settings_add_presets(void *screen);
void window_manager_send_pending_join();

// Sets the shell mode from the scenario's type and prepares the windows for a new map. In the main menu it
// also resets the built-in saved files and adds the game variant presets. It then tries any pending join.
// @retail 0x14784e
void window_manager_initialize_for_map()
{
    s_scenario_ui_type *scenario = (s_scenario_ui_type *)g_scenario;
    if (!g_window_manager.pending_join_type)
        window_manager_set_target_player(NULL, 1);
    long type = scenario ? scenario->type : NONE;
    g_window_manager_shell_mode = (char)type;
    g_window_manager.opening_fade_start_time = g_window_manager_time_ms;
    g_window_manager.default_window.c_menu_background_channel::v2();
    for (long i = 0; i < 5; i++)
    {
        ((c_window_channel *)&g_window_manager.windows_5[i])->v2();
        ((c_window_channel *)&g_window_manager.windows_3[i])->v2();
        ((c_window_channel *)&g_window_manager.windows_1[i])->v2();
    }
    if (g_window_manager_shell_mode == 2)
    {
        s_ui_initial_selection *globals = (s_ui_initial_selection *)ui_definition_get();
        if (globals)
            saved_game_initialize_for_menu(globals->selection);
        s_ui_initial_screen *screen = (s_ui_initial_screen *)ui_mode_definition_get();
        if (screen && screen->tag_index != NONE)
            game_variant_settings_add_presets(g_tag_instances[screen->tag_index & 0xffff].bytes);
    }
    g_session_lobby_state.leave_was_chosen = false;
    g_session_lobby_state.session_booted = false;
    window_manager_send_pending_join();
    g_window_manager.last_menu_focus_time = 0;
}
