// @flags /O2 /arch:SSE /Gr
// The main loop starts the game subsystems once and runs frames until exit.
// Shutdown unloads the last map before releasing the subsystems in reverse startup order.

#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"

#include "main_run_and_shut_down.h"
#include "main_frame_timing.h"
#include "game_startup.h"
#include "main_loop_frame.h"
#include "game_map_shutdown.h"
#include "effect_instances.h"
#include "simulation_setup.h"
#include "object_carrier_list.h"
#include "object_interpolated_values_setup.h"
#include "game_state_memory.h"
#include "sound_playback.h"
#include "visibility_query.h"
#include "interpolator_globals.h"
#include "render_device.h"
#include "window_manager.h"
#include "player_lifecycle.h"
#include "movie_player.h"
#include "contrail_points.h"
#include "decal_records.h"
#include "physlib_world.h"
#include "actor_firing_position_cleanup.h"
#include "physics_globals.h"
#include "biped_lunge_and_ragdoll.h"
#include "animation_frame_motion.h"
#include "saved_game_storage_lifecycle.h"
#include "player_input_lifecycle.h"
#include "sound_driver_voices_and_fades.h"
#include "object_render_cache.h"
#include "network_shutdown.h"
#include "object_lifecycle.h"
#include "multiplayer_map_packages.h"
#include "object_looping_sound_disposal.h"
#include "hs_node_disposal.h"
#include "transport.h"

/* Nothing calls this empty function. */
PRIVATE void main_loop_unused_noop(void)
{
}

// A row of g_game_subsystem_callback_table as the shutdown loop sees it. It runs from one dispose callback
// to the next.
// The compiler needs the reverse walk to start at the callback itself and step by whole rows.
struct s_subsystem_dispose_view
{
	t_subsystem_callback dispose;
	byte skip[sizeof(s_subsystem_callbacks) - sizeof(t_subsystem_callback)];
};
CHECK_SIZE(s_subsystem_dispose_view, sizeof(s_subsystem_callbacks));

// The limit on inlining matches the original's code.
#pragma inline_depth(0)
// Starts the game subsystems, runs frames until the program receives an exit request
// and shuts the game down. Quitting to the menu leaves this loop running.
// The first loading screen can play the intro before the main menu gets the request.
// @retail 0x12b690
void main_loop_run_until_exit(void)
{
	main_globals.intro_movie_pending = 1;
	main_frame_timing_reset();
	game_start_subsystems();
	while (!main_globals.exit_requests[_main_exit_request_quit])
		main_loop_run_frame();
	main_unload_current_map();
	g_current_game = NULL;
	s_subsystem_dispose_view const *subsystem =
		(s_subsystem_dispose_view const *)&g_game_subsystem_callback_table[k_game_subsystem_count - 1].dispose;
	do
	{
		subsystem->dispose();
		subsystem--;
	}
	while ((long)subsystem >= (long)&g_game_subsystem_callback_table[0].dispose);
}
#pragma inline_depth(255)
