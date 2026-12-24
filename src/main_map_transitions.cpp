#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_session_options;
struct s_saved_game_header;
struct s_game_options;
struct s_game_options_map_path;
struct s_campaign_start_options_view;
struct s_map_start_options_view
{
    long game_type;
    byte field_4[0x120 - 4];
    short initial_bsp_index;
    byte field_122[0x264 - 0x122];
    long menu_reason;
    byte field_268[0x1118 - 0x268];
};
struct s_map_restart_options
{
    union
    {
        s_map_start_options_view start_options;
        double field_8;
    };
};
struct s_simulation_map_start_view
{
    byte field_0[0x2f];
    bool can_create_views;
};
extern bool g_main_map_restart_in_progress;
extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern long g_main_map_state;
extern long g_saved_game_request_count;
extern s_game_options g_main_pending_game_options;
long g_4ed3a4;
bool g_main_map_failure_recovery_active;

void main_unload_current_map(void);
void main_map_enter_unloaded_state(void);
void game_memory_switch_stage(s_saved_game_header const *arg_0);
void main_menu_build_game_options(s_game_options *arg_0, long arg_1);
void main_request_map_unload(void);
bool main_play_intro_movie(void);
bool window_manager_has_listed_dialog(void);
void players_prepare_for_map_reset(void);
bool __stdcall structure_change(short arg_0, bool arg_1);
void game_bsp_end(void);
void game_map_end(void);
void __stdcall game_map_begin(s_game_options const *arg_0);
void game_add_from_options(void);
void object_placement_spawn_map_objects(bool arg_0);
void lights_create_from_scenario(long arg_0);
void game_engine_start_game(void);
void game_launch_file_wake_script(void);
void squad_spawn_on_map_start(void);
bool main_load_from_options(s_game_options_map_path const *arg_0);
void __stdcall campaign_on_map_started(s_campaign_start_options_view const *arg_0);
void __stdcall window_manager_open_initial_screen(long arg_0);
void main_recover_from_map_failure(void);
bool __stdcall main_change_map(s_session_options const *arg_0);

// Creates map objects, lights and players, activates the starting BSP and runs startup scripts.
// @retail 0x18f000
bool main_start_loaded_map(s_map_start_options_view const *arg_0)
{
    bool local_0 = false;
    game_map_begin((s_game_options const *)arg_0);
    object_placement_spawn_map_objects(false);
    lights_create_from_scenario(g_current_game_options->state);
    game_add_from_options();
    short local_1 = arg_0->initial_bsp_index;
    if (structure_change(local_1, true))
    {
        g_current_game_options->is_running = true;
        if (g_simulation_initialized && !((s_simulation_map_start_view *)g_simulation_shared_game)->can_create_views)
            ((s_simulation_map_start_view *)g_simulation_shared_game)->can_create_views = true;
        game_engine_start_game();
        game_launch_file_wake_script();
        long local_2 = g_current_game_options->mode;
        long local_3 = g_current_game_options->state;
        if (local_2 != 4 && (local_3 == 1 || local_3 == 2))
            squad_spawn_on_map_start();
        local_0 = true;
    }
    else
        game_map_end();
    return local_0;
}

#pragma inline_depth(0)
// Tries to load the main menu after map startup fails and requests an unload if recovery also fails.
// @retail 0x18efa0
void main_recover_from_map_failure(void)
{
    s_map_start_options_view local_0;
    main_unload_current_map();
    if (!g_main_map_failure_recovery_active)
    {
        g_main_map_failure_recovery_active = true;
        main_menu_build_game_options((s_game_options *)&local_0, 0);
        main_change_map((s_session_options *)&local_0);
        g_main_map_failure_recovery_active = false;
    }
    else
    {
        main_map_enter_unloaded_state();
        main_request_map_unload();
    }
}
#pragma inline_depth(255)

#pragma inline_depth(0)
// Ends the current game, loads and starts the requested map or unloads it if no options were given.
// @retail 0x18e8b0
bool __stdcall main_change_map(s_session_options const *arg_0)
{
    bool local_0 = false;
    s_session_options const *const *local_9 = &arg_0;
    main_unload_current_map();
    s_session_options const *local_1 = *(s_session_options const *volatile *)local_9;
    main_globals.switch_structure_bsp = false;
    main_globals.reset_map = false;
    main_globals.revert_pending = false;
    main_globals.player_revert_pending = false;
    main_globals.save_map = false;
    main_globals.quit_game = false;
    game_memory_switch_stage((s_saved_game_header const *)local_1);
    if (!local_1)
    {
        main_map_enter_unloaded_state();
        local_0 = true;
        goto local_2;
    }
    memset(g_input_globals.gamepad_states, 0, 0x120);
    if (main_load_from_options((s_game_options_map_path const *)local_1) && main_start_loaded_map((s_map_start_options_view const *)local_1))
    {
        if (((s_map_start_options_view const *)local_1)->game_type == 1)
            campaign_on_map_started((s_campaign_start_options_view const *)local_1);
        else if (((s_map_start_options_view const *)local_1)->game_type == 3 && !main_play_intro_movie())
            window_manager_open_initial_screen(((s_map_start_options_view const *)local_1)->menu_reason);
        local_0 = true;
        goto local_2;
    }
    else
        main_recover_from_map_failure();
local_2:
    return local_0;
}
#pragma inline_depth(255)

// Restarts the map with its current game options and attempts recovery if startup fails.
// @retail 0x18e700
void main_restart_current_map(void)
{
    s_map_restart_options local_0;
    g_main_map_restart_in_progress = true;
    players_prepare_for_map_reset();
    local_0.start_options = *(s_map_start_options_view *)((byte *)g_current_game_options + 8);
    if (local_0.start_options.initial_bsp_index == g_scenario_loaded_structure)
        game_bsp_end();
    else
        structure_change(NONE, true);
    game_map_end();
    memset(g_input_globals.gamepad_states, 0, 0x120);
    bool local_1 = main_start_loaded_map(&local_0.start_options);
    g_main_map_restart_in_progress = false;
    if (!local_1)
        main_recover_from_map_failure();
}

// Carries out a pending map change or unload once dialogs and any blocking storage requests clear.
// @retail 0x18e810
void main_perform_pending_map_change(void)
{
    bool local_0 = g_main_map_change_pending;
    if (g_main_map_change_pending && !g_main_map_unload_requested && g_saved_game_request_count > 0)
        local_0 = false;
    if (!window_manager_has_listed_dialog() && local_0)
    {
        if (g_main_map_unload_requested)
        {
            if (g_main_map_state != 5)
            {
                main_unload_current_map();
                main_globals.switch_structure_bsp = false;
                main_globals.reset_map = false;
                main_globals.revert_pending = false;
                main_globals.player_revert_pending = false;
                main_globals.save_map = false;
                main_globals.quit_game = false;
                game_memory_switch_stage(NULL);
                main_map_enter_unloaded_state();
            }
        }
        else
            main_change_map((s_session_options const *)&g_main_pending_game_options);
        g_main_map_change_pending = false;
        g_main_map_unload_requested = false;
        g_4ed3a4 = 0;
    }
}
