// @flags /O2 /arch:SSE /Gr
/* Runs one frame of the main loop. Each frame starts with pending game requests and background work.
   These still run while g_main_loop_suspended stops game updates, drawing and sound.
   Nothing in src or include sets that flag. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "main_globals.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"

#include "main_loop_frame.h"
#include "xbox_image_launch.h"
#include "main_map_resources.h"
#include "main_map_transitions.h"
#include "main_requests.h"
#include "main_revert.h"
#include "main_quit_and_bsp_switch.h"
#include "game_state_memory.h"
#include "input_gamepads.h"
#include "input_gamepad_mapping.h"
#include "saved_game_directory_scan.h"
#include "font_character_loading.h"
#include "cache_copy_state_machine.h"
#include "loading.h"
#include "main_frame_timing.h"
#include "window_manager.h"
#include "movie_player.h"
#include "link_endpoints_and_routes.h"
#include "network_frame.h"
#include "simulation_world_and_updates.h"
#include "party_and_match_sessions.h"
#include "game_time.h"
#include "player_control_action_submission.h"
#include "game_loop.h"
#include "camera_modes.h"
#include "resource_requests.h"
#include "gamepad_rumble.h"
#include "render_frame_views.h"
#include "sound_playback.h"
#include "link_connection.h"
#include "saved_preferences.h"
#include "async.h"
#include "map_copy_pace.h"
#include "port_differences.h"

void global_preferences_write_if_changed(void);

// Runs one frame of the main loop. Handles map and save requests before reading input.
// Input and background loading continue while the loop is suspended. When the loop runs
// but the simulation is stopped, it still sends network updates, clears controller rumble
// and updates the display and sound.
// @retail 0x12b450
void main_loop_run_frame(void)
{
	if (main_globals.exit_requests[_main_exit_request_disc_demo])
	{
		main_globals.exit_requests[_main_exit_request_disc_demo] = false;
		xbox_start_disc_demo_menu();
	}

	// If no map is active and no map change is pending, ask for the main menu. The state with only the
	// interface texture cache is left alone, because an unload ends in it.
	if (g_main_map_state != _main_map_caches_active && g_main_map_state != _main_map_texture_cache_only &&
		!g_main_map_change_pending)
		main_menu_request(_menu_open_reason_none);
	main_perform_pending_map_change();

	// An accepted player revert sets revert_pending for the next test.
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
	if (main_globals.core_load_pending && g_current_game && g_current_game->is_running)
	{
		game_state_restore_from_core_file(main_globals.core_file_name);
		main_globals.core_load_pending = false;
	}
	if (main_globals.profile_save_pending)
		main_perform_profile_save();

	// Refresh input and the saved games shown by the menus.
	input_update_all();
	input_apply_layouts();
	// The same test and scan as in saved_game_storage_update. The cache is stored as a void pointer.
	if (g_saved_game_storage_globals.is_initialized && g_saved_game_storage_cache &&
		(g_saved_game_storage_globals.refresh_flags & k_saved_game_refresh_disk_flag))
	{
		saved_game_storage_list_files(k_saved_game_hard_disk,
			&((s_saved_game_storage_cache *)g_saved_game_storage_cache)->locations);
		g_saved_game_storage_globals.refresh_flags &= ~k_saved_game_refresh_disk_flag;
	}
	if (global_preferences_globals.dirty)
		global_preferences_write_if_changed();

	// Background loading continues even while the main loop is suspended.
	font_cache_update();
	// Count pending tasks, including the running one. async_task_submit adds new tasks to this count.
	async_globals.tasks_added = async_count_pending_tasks();

	// done means the last file operation has finished and the map copy can take its next step.
	if (g_cache_copy_globals.done)
		PORT_OR_CONSOLE(map_copy_advance_for_picture(), cache_copy_advance());
	map_load_request_update();

	if (!g_main_loop_suspended)
	{
		real game_seconds = 0.0f;
		long ticks = 0;
		real frame_seconds = main_time_advance_frame();
		// The loop is not suspended here, so this second test always picks frame_seconds.
		real unscaled_seconds = g_main_loop_suspended ? 0.0f : frame_seconds;

		window_manager_update(frame_seconds);
		bink_playback_poll_frame_and_skip(false);

		// Receive packets before advancing the session and deciding whether to run ticks.
		if (g_network_subsystems_running)
		{
			// All packets received in this pass share one timestamp.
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
			// Compute game time at the current speed. The tick loop can shorten it after actions are sampled.
			// Cameras and rumble keep the unscaled frame time.
			game_time_compute_frame_ticks(unscaled_seconds, &game_seconds, &ticks);
			player_control_submit_local_actions(unscaled_seconds, game_seconds);
			game_loop_run_ticks(ticks, &game_seconds);
			network_send_frame_updates();
			game_loop_frame_update(game_seconds);
			camera_modes_update(unscaled_seconds);
			camera_observer_update_all(unscaled_seconds);
			rumble_advance_gamepad_effects(unscaled_seconds);
		}
		else
		{
			// Send pending changes even on a frame with no running simulation.
			simulation_flush_watcher_changes();
			network_send_frame_updates();
			rumble_clear_all();
		}

		render_draw_and_present_frame();
		sound_system_update();
	}
}
