// @flags /O2 /Ob1 /arch:SSE /Gr
// A map change ends the current game and starts the next map at its chosen structure BSP.
// A restart reuses the loaded map. If startup fails, the game tries to return to the main menu.

#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include <string.h>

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

// The union keeps the alignment of the saved options to match the original's code.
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
void game_memory_switch_stage(s_saved_game_header const *header);
void main_menu_build_game_options(s_game_options *options, long value);
void main_request_map_unload(void);
bool main_play_intro_movie(void);
bool window_manager_has_listed_dialog(void);
void players_prepare_for_map_reset(void);
bool __stdcall structure_change(short bsp_index, bool unload_previous);
void game_bsp_end(void);
void game_map_end(void);
void __stdcall game_map_begin(s_game_options const *options);
void game_add_from_options(void);
void object_placement_spawn_map_objects(bool skip_existing);
void lights_create_from_scenario(long mode);
void game_engine_start_game(void);
void game_launch_file_wake_script(void);
void squad_spawn_on_map_start(void);
bool main_load_from_options(s_game_options_map_path const *options);
void __stdcall campaign_on_map_started(s_campaign_start_options_view const *options);
void __stdcall window_manager_open_initial_screen(long reason);
void main_recover_from_map_failure(void);
bool __stdcall main_change_map(s_session_options const *requested_options);

// The game sets up objects, lights and players before it activates the starting BSP.
// If that BSP fails to load, the game ends the map before the engine or launch script starts.
// @retail 0x18f000
bool main_start_loaded_map(s_map_start_options_view const *options)
{
    bool started = false;
    game_map_begin((s_game_options const *)options);
    object_placement_spawn_map_objects(false);
    lights_create_from_scenario(g_current_game_options->state);
    game_add_from_options();
    short starting_bsp = options->initial_bsp_index;
    if (structure_change(starting_bsp, true))
    {
        g_current_game_options->is_running = true;
        if (g_simulation_initialized && !((s_simulation_map_start_view *)g_simulation_shared_game)->can_create_views)
            ((s_simulation_map_start_view *)g_simulation_shared_game)->can_create_views = true;
        game_engine_start_game();
        game_launch_file_wake_script();
        // Campaign and multiplayer games spawn squads here unless this machine is a distributed client.
        long simulation_mode = g_current_game_options->mode;
        long game_type = g_current_game_options->state;
        if (simulation_mode != 4 && (game_type == 1 || game_type == 2))
            squad_spawn_on_map_start();
        started = true;
    }
    else
        game_map_end();
    return started;
}

#pragma inline_depth(0)
// Recovery tries the menu map once. If that map also fails, the game stays in the unloaded
// state and reports a load error instead of trying the menu again.
// @retail 0x18efa0
void main_recover_from_map_failure(void)
{
    s_map_start_options_view menu_options;
    main_unload_current_map();
    if (!g_main_map_failure_recovery_active)
    {
        g_main_map_failure_recovery_active = true;
        main_menu_build_game_options((s_game_options *)&menu_options, 0);
        main_change_map((s_session_options *)&menu_options);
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
// The change discards pending requests for the old map. Null options mean an unload only.
// A failed load or startup returns false even if recovery succeeds in opening the menu.
// @retail 0x18e8b0
bool __stdcall main_change_map(s_session_options const *requested_options)
{
    bool succeeded = false;
    // The indirect read after unloading matches the original's code.
    s_session_options const *const *options_reference = &requested_options;
    main_unload_current_map();
    s_session_options const *options = *(s_session_options const *volatile *)options_reference;
    main_globals.switch_structure_bsp = false;
    main_globals.reset_map = false;
    main_globals.revert_pending = false;
    main_globals.player_revert_pending = false;
    main_globals.save_map = false;
    main_globals.quit_game = false;
    game_memory_switch_stage((s_saved_game_header const *)options);
    if (!options)
    {
        main_map_enter_unloaded_state();
        succeeded = true;
        goto done;
    }
    memset(g_input_globals.gamepad_states, 0, 0x120);
    if (main_load_from_options((s_game_options_map_path const *)options) && main_start_loaded_map((s_map_start_options_view const *)options))
    {
        if (((s_map_start_options_view const *)options)->game_type == 1)
            campaign_on_map_started((s_campaign_start_options_view const *)options);
        else if (((s_map_start_options_view const *)options)->game_type == 3 && !main_play_intro_movie())
            window_manager_open_initial_screen(((s_map_start_options_view const *)options)->menu_reason);
        succeeded = true;
        goto done;
    }
    else
        main_recover_from_map_failure();
done:
    return succeeded;
}
#pragma inline_depth(255)

// The restart flag preserves the players and simulation while the game reuses its start options.
// If the starting BSP is still loaded, its data stays in memory across the restart.
// @retail 0x18e700
void main_restart_current_map(void)
{
    s_map_restart_options restart_options;
    g_main_map_restart_in_progress = true;
    players_prepare_for_map_reset();
    restart_options.start_options = *(s_map_start_options_view *)((byte *)g_current_game_options + 8);
    if (restart_options.start_options.initial_bsp_index == g_scenario_loaded_structure)
        game_bsp_end();
    else
        structure_change(NONE, true);
    game_map_end();
    memset(g_input_globals.gamepad_states, 0, 0x120);
    bool started = main_start_loaded_map(&restart_options.start_options);
    g_main_map_restart_in_progress = false;
    if (!started)
        main_recover_from_map_failure();
}

// The shared window's blocking dialogs delay both loads and unloads. Only a load has to
// wait for outstanding saved game requests.
// @retail 0x18e810
void main_perform_pending_map_change(void)
{
    bool change_ready = g_main_map_change_pending;
    if (g_main_map_change_pending && !g_main_map_unload_requested && g_saved_game_request_count > 0)
        change_ready = false;
    if (!window_manager_has_listed_dialog() && change_ready)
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
