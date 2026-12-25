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
#include "havok_world.h"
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

PRIVATE void function_12b691(void)
{
}

// The second callback in each subsystem's table entry handles shutdown.
struct s_subsystem_dispose_view
{
    void (*dispose)(void);
    dword field_4[8];
};

// The limit on inlining matches the original's code.
#pragma inline_depth(0)
// The first loading screen can play the intro before the main menu gets the request.
// The loop checks exit request 1 between frames.
// @retail 0x12b690
void main_loop_run_until_exit(void)
{
    main_globals.intro_movie_pending = 1;
    main_frame_timing_reset();
    game_start_subsystems();
    while (!main_globals.exit_requests[1])
        main_loop_run_frame();
    main_unload_current_map();
    g_current_game_options = NULL;
    s_subsystem_dispose_view const *subsystem = &(*( s_subsystem_dispose_view const (*)[68])((byte const *)g_game_subsystem_callback_table + 4))[67];
    do
    {
        subsystem->dispose();
        subsystem--;
    }
    while ((long)subsystem >= (long)(*( s_subsystem_dispose_view const (*)[68])((byte const *)g_game_subsystem_callback_table + 4)));
}
#pragma inline_depth(255)
