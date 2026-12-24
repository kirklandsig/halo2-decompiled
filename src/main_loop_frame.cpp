// @flags /O2 /arch:SSE /Gr
/* MAIN_LOOP_FRAME.CPP: one pass of the main loop: the requests the loop
   keeps (core loads, level resets, saves, quitting, bsp switches), the
   background services, then the game time and the systems it advances */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "main_globals.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"

void xbox_start_disc_demo_menu(void);
void __stdcall main_menu_request(long reason);
void main_perform_pending_map_change(void);
bool main_start_player_revert(void);
void main_perform_revert(void);
void main_perform_level_restart(void);
void main_perform_change_bsp(void);
void main_perform_checkpoint_save(void);
void main_perform_quit(void);
void game_state_restore_from_core_file(char const *name);
void main_perform_profile_save(void);
void input_update_all(void);
void input_apply_layouts(void);
struct s_saved_game_directory_list;
void saved_game_storage_list_files(long memory_unit, s_saved_game_directory_list *list);
void global_preferences_write_if_changed(void);
void font_cache_update(void);
long async_count_pending_tasks(void);
bool cache_copy_advance(void);
void map_load_request_update(void);
real main_time_advance_frame(void);
void __stdcall window_manager_update(real elapsed);
void bink_playback_poll_frame_and_skip(bool synchronous);
class c_packet_link;
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void simulation_update(void);
void network_session_manager_update(void);
bool simulation_is_running(void);
void game_time_compute_frame_ticks(real seconds, real *elapsed, long *ticks_due);
void __stdcall player_control_submit_local_actions(real arg_0, real arg_1);
void game_loop_run_ticks(long arg_1, real *arg_2);
void network_send_frame_updates(void);
void game_loop_frame_update(real arg_1);
void camera_modes_update(real elapsed);
void __stdcall camera_observer_update_all(real dt);
void rumble_advance_gamepad_effects(real seconds);
void render_draw_and_present_frame(void);
void sound_system_update(void);
void simulation_flush_watcher_changes(void);
void rumble_clear_all(void);
void main_loop_run_frame(void);

extern long g_main_map_state;
extern bool g_main_map_change_pending;
extern void *g_saved_game_storage_cache;
#if GAME_BUILD // a field of the saved preferences in the whole game
#include "saved_preferences.h"
#else
extern bool g_global_preferences_dirty;
#endif
extern bool g_main_loop_suspended;
extern bool g_network_subsystems_running;
extern c_packet_link *g_network_packet_transport;

/* the number of jobs the async queue still holds, as of this pass: the async queue's last field (async_globals +
   0x259c, include/async.h), which 0x120ba0 and the other queue functions read and write at 0x4e28f0 as well (verified
   at 0x12b560 and 0x120ba1: both reach 0x4e28f0) */
#include "async.h"

// Runs one pass of the main loop: waiting requests, background work, game ticks, drawing and sound.
// @retail 0x12b450
void main_loop_run_frame(void)
{
	if (main_globals.exit_requests[0])
	{
		main_globals.exit_requests[0] = false;
		xbox_start_disc_demo_menu();
	}
	if (g_main_map_state != 2 && g_main_map_state != 5 && !g_main_map_change_pending)
		main_menu_request(0);
	main_perform_pending_map_change();
	if (main_globals.player_revert_pending)
		main_start_player_revert();
	if (main_globals.revert_pending)
		main_perform_revert();
	if (main_globals.reset_map)
		main_perform_level_restart();
	if (main_globals.switch_structure_bsp)
		main_perform_change_bsp();
	if (main_globals.save_map)
		main_perform_checkpoint_save();
	if (main_globals.quit_game)
		main_perform_quit();
	if (main_globals.core_load_pending && g_current_game_options && g_current_game_options->is_running)
	{
		game_state_restore_from_core_file(main_globals.core_file_name);
		main_globals.core_load_pending = false;
	}
	if (main_globals.profile_save_pending)
		main_perform_profile_save();
	input_update_all();
	input_apply_layouts();
	if (g_saved_game_storage_initialized && g_saved_game_storage_cache && (g_saved_game_storage_refresh_flags & 1))
	{
		saved_game_storage_list_files(0, (s_saved_game_directory_list *)((byte *)g_saved_game_storage_cache + 0xbef8));
		g_saved_game_storage_refresh_flags &= ~1;
	}
	if (g_global_preferences_dirty)
		global_preferences_write_if_changed();
	font_cache_update();
	async_globals.tasks_added = async_count_pending_tasks();
	if (g_cache_copy_globals.done)
		cache_copy_advance();
	map_load_request_update();
	if (!g_main_loop_suspended)
	{
		real elapsed = 0.0f;
		long ticks = 0;
		real dt = main_time_advance_frame();
		real seconds = g_main_loop_suspended ? 0.0f : dt;

		window_manager_update(dt);
		bink_playback_poll_frame_and_skip(false);
		if (g_network_subsystems_running)
		{
			g_network_time_is_fixed = true;
			g_network_time_fixed_value = GetTickCount();
			network_link_receive(g_network_packet_transport);
			g_network_time_is_fixed = false;
			g_network_time_fixed_value = GetTickCount();
		}
		network_update_services();
		simulation_update();
		network_session_manager_update();
		if (simulation_is_running())
		{
			game_time_compute_frame_ticks(seconds, &elapsed, &ticks);
			player_control_submit_local_actions(seconds, elapsed);
			game_loop_run_ticks(ticks, &elapsed);
			network_send_frame_updates();
			game_loop_frame_update(elapsed);
			camera_modes_update(seconds);
			camera_observer_update_all(seconds);
			rumble_advance_gamepad_effects(seconds);
		}
		else
		{
			simulation_flush_watcher_changes();
			network_send_frame_updates();
			rumble_clear_all();
		}
		render_draw_and_present_frame();
		sound_system_update();
	}
}
