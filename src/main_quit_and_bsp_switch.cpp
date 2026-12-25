// @flags /O2 /arch:SSE /Gr
// The main loop handles requests to switch sections of a map or quit to the menu.
// A switch updates the campaign HUD. Quitting puts the saves on a shared progress screen.

#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include "main_messages.h"

#include "main_quit_and_bsp_switch.h"
#include "scenario_structure_change.h"
#include "hud_message_display.h"
#include "localized_string_tables.h"
#include "main_map_transitions.h"
#include "saved_game_progress.h"
#include "game_state_memory.h"
#include "player_slot_state.h"
#include "progress_screen.h"
#include "main_map_resources.h"
#include "record_pool.h"
#include "ui_heap_setup.h"
#include "loop_allocator.h"
#include "window_manager.h"
#include "game_loop.h"

// The first local campaign player gets the same message when a BSP switch finishes or is
// cancelled. Even a failed switch queues the message before recovery tries the main menu.
// @retail 0x12bd40
void main_perform_change_bsp(void)
{
	bool succeeded = structure_change(main_globals.requested_bsp_index, true);
	if (g_current_game_options->state == 1)
	{
		hud_messages_clear_all();
		long first_player = NONE;
		for (long slot_index = 0; slot_index < 4; slot_index++)
		{
			if (g_local_player_assignments->entries[slot_index] != NONE)
			{
				first_player = slot_index;
				break;
			}
		}
		word text[256];
		text[0] = 0;
		if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
			localized_text_copy(g_hud_tag_settings->string_list, 0xf0006a3, text);
		hud_message_queue_text(first_player, text);
	}
	if (!succeeded)
		main_recover_from_map_failure();
	main_globals.switch_structure_bsp = false;
	main_globals.requested_bsp_index = NONE;
}

#include "screen_widgets.h"
#include "party_and_match_sessions.h"
#include "settings_and_options_screens.h"
class c_saved_game_request_group;
struct s_storage_request;
#if !GAME_BUILD // The PC version keeps the interface clock in the window manager.
extern dword g_window_manager_time_ms;
#endif

// The progress screen uses the start time in milliseconds and tracks up to eight save requests.
struct s_quit_save_slots
{
	dword start_time;
	long requests[8];
};

// If the interface heap is full, closing old screens gives the allocation one more chance.
static inline void *loop_allocate_with_retry(long size)
{
	void *pointer;
	#pragma inline_depth(0)
	if (!loop_allocate(g_ui_heap, &pointer, size, 0, 0))
	{
		window_manager_release_previous_screens();
		if (!loop_allocate(g_ui_heap, &pointer, size, 0, 0))
			pointer = 0;
	}
	#pragma inline_depth()
	return pointer;
}

static inline s_quit_save_slots *quit_save_slots_construct(s_quit_save_slots *object)
{
	object->start_time = g_window_manager_time_ms;
	for (long index = 0; index < 8; index++)
		memset(&object->requests[index], 0, sizeof(long));
	return object;
}

// Quitting saves changed profiles and, for a solo campaign, the last checkpoint.
// The menu request can be made immediately because a map load waits for outstanding saves.
// @retail 0x12bbd0
void main_perform_quit(void)
{
	void *storage = loop_allocate_with_retry(sizeof(s_quit_save_slots));
	s_quit_save_slots *saves = storage ? quit_save_slots_construct((s_quit_save_slots *)storage) : NULL;
	// The limits on inlining keep these calls separate to match the original's code.
	if (g_current_game_options->state == 1 && !g_current_game_options->is_cooperative)
	{
		#pragma inline_depth(0)
		game_state_save_to_profile((s_saved_game_read *)saved_game_request_allocate((c_saved_game_request_group *)saves, false));
		#pragma inline_depth()
	}
	#pragma inline_depth(0)
	player_slots_start_saving_profiles((long)saves);
	#pragma inline_depth()
	if (!g_game_time_globals->active || !g_game_time_globals->is_paused)
		g_game_time_globals->is_paused = true;
	s_screen_parameters parameters;
	parameters.field_c = 0;
	parameters.type = 0;
	#pragma inline_depth(0)
	parameters.user_flags = player_slots_signed_in_mask();
	#pragma inline_depth()
	parameters.channel = 1;
	parameters.window_slot = 4;
	memset(parameters.id, 0xff, sizeof(parameters.id));
	parameters.load = progress_screen_load;
	#pragma inline_depth(0)
	byte *screen = (byte *)progress_screen_load(&parameters);
	#pragma inline_depth()
	// The screen polls the group each frame and frees it when the saves finish or the screen closes.
	*(s_quit_save_slots **)(screen + 0x610) = saves;
	*(long *)(screen + 0x624) = 0;
	*(long *)(screen + 0x61c) = (long)saved_game_batch_on_poll;
	*(long *)(screen + 0x620) = (long)saved_game_batch_on_cleanup;
	g_session_lobby_state.leave_was_chosen = true;
	// Reason 3 takes a cooperative campaign back to the lobby.
	if (game_has_two_players())
	{
		#pragma inline_depth(0)
		main_menu_request(3);
		#pragma inline_depth()
	}
	else
	{
		#pragma inline_depth(0)
		main_menu_request(0);
		#pragma inline_depth()
	}
	main_globals.quit_game = false;
}
