// @flags /O2 /arch:SSE /Gr
// The main loop starts the game subsystems once and runs frames until exit.
// Shutdown unloads the last map before releasing the subsystems in reverse startup order.

#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"

void main_frame_timing_reset(void);
void game_start_subsystems(void);
void main_loop_run_frame(void);
void main_unload_current_map(void);
void effects_dispose(void);
void simulation_dispose(void);
void object_list_dispose(void);
void object_interpolated_values_dispose(void);
void game_state_release_storage(void);
void sound_system_dispose(void);
void visibility_free_queries(void);
void scenario_ramps_dispose(void);
void render_device_dispose(void);
void window_manager_dispose(void);
void players_clear_storage_references(void);
void bink_playback_shutdown(void);
void contrails_pools_forget(void);
void decals_free_vertex_memory(void);
void havok_release_simulation_resources(void);
void ai_free_position_owner_table(void);
void physics_globals_dispose(void);
void kill_volumes_dispose(void);
void sound_permutation_history_dispose(void);
void saved_game_storage_dispose(void);
void player_input_clear_all(void);
void sound_class_fades_dispose(void);
void render_globals_teardown(void);
void network_shut_down_subsystems(void);
void objects_system_shut_down(void);
void level_handle_tables_dispose(void);
void object_looping_sounds_dispose(void);
void script_nodes_dispose(void);
void transport_dispose(void);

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
