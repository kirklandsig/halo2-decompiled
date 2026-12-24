// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include "main_messages.h"

bool __stdcall structure_change(short arg_0, bool arg_1);
void localized_text_copy(long arg_0, long arg_1, word *arg_2);
void main_recover_from_map_failure(void);

// Changes to the structure bsp asked for and tells the player; leaves the game if it does not load.
// @retail 0x12bd40
void main_perform_change_bsp(void)
{
	bool local_0 = structure_change(main_globals.requested_bsp_index, true);
	if (g_current_game_options->state == 1)
	{
		hud_messages_clear_all();
		long local_1 = NONE;
		for (long local_2 = 0; local_2 < 4; local_2++)
		{
			if (g_local_player_assignments->entries[local_2] != NONE)
			{
				local_1 = local_2;
				break;
			}
		}
		word local_3[256];
		local_3[0] = 0;
		if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
			localized_text_copy(g_hud_tag_settings->string_list, 0xf0006a3, local_3);
		hud_message_queue_text(local_1, local_3);
	}
	if (!local_0)
		main_recover_from_map_failure();
	main_globals.switch_structure_bsp = false;
	main_globals.requested_bsp_index = NONE;
}

#include "screen_widgets.h"
#include "party_and_match_sessions.h"
#include "settings_and_options_screens.h"
class c_saved_game_request_group;
struct s_storage_request;
#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *arg_0, byte arg_1);
void __stdcall saved_game_batch_on_cleanup(c_saved_game_request_group *arg_0);
long __stdcall saved_game_batch_on_poll(c_saved_game_request_group *arg_0, long *arg_1, real *arg_2, long *arg_3);
void game_state_save_to_profile(s_saved_game_read *arg_0);
void player_slots_start_saving_profiles(long arg_0);
word player_slots_signed_in_mask(void);
c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *arg_0);
void __stdcall main_menu_request(long arg_0);

struct s_quit_save_slots
{
	dword start_time;
	long requests[8];
};

struct s_loop_allocator;
extern s_loop_allocator *g_ui_heap;
bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
void window_manager_release_previous_screens(void);

bool game_has_two_players();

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

// Quits the game: saves campaign and profiles behind a progress screen and goes to the main menu.
// @retail 0x12bbd0
void main_perform_quit(void)
{
	void *local_5 = loop_allocate_with_retry(sizeof(s_quit_save_slots));
	s_quit_save_slots *local_0 = local_5 ? quit_save_slots_construct((s_quit_save_slots *)local_5) : NULL;
	if (g_current_game_options->state == 1 && !g_current_game_options->is_cooperative)
	{
		#pragma inline_depth(0)
		game_state_save_to_profile((s_saved_game_read *)saved_game_request_allocate((c_saved_game_request_group *)local_0, false));
		#pragma inline_depth()
	}
	#pragma inline_depth(0)
	player_slots_start_saving_profiles((long)local_0);
	#pragma inline_depth()
	if (!g_game_time_globals->active || !g_game_time_globals->is_paused)
		g_game_time_globals->is_paused = true;
	s_screen_parameters local_2;
	local_2.field_c = 0;
	local_2.type = 0;
	#pragma inline_depth(0)
	local_2.user_flags = player_slots_signed_in_mask();
	#pragma inline_depth()
	local_2.a = 1;
	local_2.b = 4;
	memset(local_2.id, 0xff, sizeof(local_2.id));
	local_2.load = progress_screen_load;
	#pragma inline_depth(0)
	byte *local_3 = (byte *)progress_screen_load(&local_2);
	#pragma inline_depth()
	*(s_quit_save_slots **)(local_3 + 0x610) = local_0;
	*(long *)(local_3 + 0x624) = 0;
	*(long *)(local_3 + 0x61c) = (long)saved_game_batch_on_poll;
	*(long *)(local_3 + 0x620) = (long)saved_game_batch_on_cleanup;
	g_session_lobby_state.leave_was_chosen = true;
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
