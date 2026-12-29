// @flags /O2 /arch:SSE /Gr
/* Lists the functions of each subsystem that the game calls at the start and end of the program, a map or a part
   of a level.
   The table also lists which subsystems need notice before a level section changes or when the visible
   or active areas change. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "game_subsystem_callbacks.h"
#include "render_device.h"
#include "object_render_cache.h"
#include "object_attachment.h"
#include "effect_instances.h"
#include "player_lifecycle.h"
#include "breakable_surface_state.h"
#include "decal_records.h"
#include "contrail_points.h"
#include "sound_playback.h"
#include "scenario_object_placement.h"
#include "render_filters_and_visibility.h"
#include "render_visibility_lists.h"
#include "simulation_setup.h"
#include "simulation_world_and_updates.h"
#include "simulation_map_dispose.h"
#include "transport.h"
#include "network_startup.h"
#include "network_shutdown.h"
#include "object_lifecycle.h"
#include "scenario_placement_setup.h"
#include "object_carrier_list.h"
#include "object_interpolated_values_setup.h"
#include "level_wind_lifecycle.h"
#include "static_memory_pool.h"
#include "game_state_lifecycle.h"
#include "visibility_query.h"
#include "interpolator_globals.h"
#include "cutscene_state.h"
#include "interface.h"
#include "game_time.h"
#include "random_numbers.h"
#include "window_manager.h"
#include "player_creation.h"
#include "camera_effects_memory.h"
#include "camera_effects.h"
#include "camera_lifecycle.h"
#include "camera_modes.h"
#include "bink_initialization.h"
#include "movie_player.h"
#include "camera_observer_initialize.h"
#include "resource_requests.h"
#include "breakable_surface_groups.h"
#include "player_control_allocation.h"
#include "player_control_view.h"
#include "object_looping_sound_lifecycle.h"
#include "object_looping_sound_disposal.h"
#include "multiplayer_map_packages.h"
#include "level_catalog.h"
#include "game_physlib_world.h"
#include "physlib_scenery_map.h"
#include "physlib_bsp_lifecycle.h"
#include "ai.h"
#include "actor_firing_position_cleanup.h"
#include "ai_bsp_initialization.h"
#include "game_allegiances.h"
#include "player_hint_state.h"
#include "physics_globals.h"
#include "kill_volumes.h"
#include "scenario_unit_playback.h"
#include "hs_scheduler.h"
#include "hs_node_disposal.h"
#include "sound_permutation_history.h"
#include "machine_portal_storage.h"
#include "machine_portals.h"
#include "machine_portal_cleanup.h"
#include "physics_medium_masses.h"
#include "saved_game_storage.h"
#include "saved_game_storage_lifecycle.h"
#include "player_input_lifecycle.h"
#include "sound_driver_voices_and_fades.h"
#include "gamepad_rumble.h"
#include "player_betrayal_limits.h"
#include "sound_effect_tracks.h"
#include "checkpoint_sequence.h"
#include "game_engine_shared_rules.h"

// Subsystems start in table order and stop in reverse order. Each row pairs the start and end functions
// for the program, a map and a section of the level called a structure BSP.
// The last three functions run before a BSP change, when visible clusters change and when active
// clusters change. Clusters are areas within the section.
// The row order also fixes the layout of a saved game, because many initialize functions reserve a block of
// the game state. That memory exists before the first row runs. game_start_subsystems calls
// game_state_allocate_storage first, so the call from its row below changes nothing.
// A row that holds only callback_empty and NULL does no work. decals_update_clusters takes the two mask addresses
// as numbers, so its row needs a cast.
s_subsystem_callbacks const g_game_subsystem_callback_table[k_game_subsystem_count] =
{
	// initialize, dispose, map_begin, map_end, bsp_begin, bsp_end,
	// before_bsp_change, visible_clusters_changed, active_clusters_changed
	{ transport_layer_create, transport_dispose, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, static_memory_pool_mark_initialized, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ random_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ network_create_subsystems, network_shut_down_subsystems, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ saved_game_storage_initialize, saved_game_storage_dispose, callback_empty, saved_game_on_map_unload, NULL, NULL, NULL, NULL, NULL },
	{ input_gamepad_state_initialize, player_input_clear_all, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ bink_playback_register_memory_callbacks, bink_playback_shutdown, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ level_handle_tables_initialize, level_handle_tables_dispose, level_lists_rebuild, level_lists_invalidate, NULL, NULL, NULL, NULL, NULL },
	{ visibility_allocate_queries, visibility_free_queries, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ player_betrayal_timers_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ game_state_allocate_storage, game_state_release_storage, game_state_map_begin, callback_empty, game_state_bsp_begin, callback_empty, NULL, NULL, NULL },
	{ game_time_globals_allocate, callback_empty, game_time_globals_initialize, game_time_stop, NULL, NULL, NULL, NULL, NULL },
	{ game_allegiance_globals_allocate, callback_empty, game_allegiances_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ players_allocate_state, players_clear_storage_references, players_reset_on_map_load, players_deactivate_on_map_unload, callback_empty, callback_empty, NULL, NULL, NULL },
	{ player_control_allocate_globals, callback_empty, player_control_reset_users, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ player_hint_state_initialize, callback_empty, player_hint_state_initialize_for_new_map, player_hint_state_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
	{ game_engine_state_allocate, callback_empty, game_engine_set_up_for_map, game_engine_close_for_map, NULL, NULL, NULL, NULL, NULL },
	{ simulation_initialize, simulation_dispose, simulation_begin_map, simulation_leave_map, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, level_wind_start_map, level_wind_end_map, NULL, NULL, NULL, NULL, NULL },
	{ physics_globals_initialize, physics_globals_dispose, physics_globals_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	{ objects_system_create, objects_system_shut_down, objects_system_begin_map, objects_system_end_map, objects_enter_structure_bsp, objects_leave_structure_bsp, NULL, NULL, objects_update_active_clusters },
	{ object_carrier_list_initialize, object_carrier_list_dispose, object_carrier_list_initialize_for_new_map, object_carrier_list_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
	{ object_interpolated_values_initialize, object_interpolated_values_dispose, object_interpolated_values_open, object_interpolated_values_close, NULL, NULL, NULL, NULL, NULL },
	{ kill_volumes_initialize, kill_volumes_dispose, kill_volumes_begin_map, kill_volumes_end_map, NULL, NULL, NULL, NULL, NULL },
	{ render_device_initialize, render_device_dispose, render_map_begin, render_map_end, render_bsp_begin, render_bsp_end, NULL, NULL, NULL },
	{ render_globals_setup, render_globals_teardown, render_reset_for_map, render_close_map_states, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ breakable_surface_initialize, callback_empty, breakable_surface_initialize_for_map, callback_empty, breakable_surface_initialize_for_bsp, breakable_surface_dispose_from_bsp, NULL, NULL, NULL },
	{ camera_initialize, callback_empty, camera_modes_reset, camera_clear_map_state, NULL, NULL, NULL, NULL, NULL },
	{ camera_observer_initialize, callback_empty, camera_observer_cameras_reset_all, callback_empty, camera_observer_cameras_enter_level_part, callback_empty, NULL, NULL, NULL },
	{ decals_allocate_pool, decals_free_vertex_memory, decals_initialize_for_new_map, decals_end_map, decals_update_locations, decals_leave_structure_bsp, NULL, (t_subsystem_cluster_callback)decals_update_clusters, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ contrails_pools_allocate, contrails_pools_forget, contrails_pools_make_valid, contrails_pools_make_invalid, contrails_update_locations, callback_empty, NULL, NULL, NULL },
	{ effects_pools_allocate, effects_dispose, effects_pools_make_valid, effects_dispose_from_old_map, effects_update_locations, callback_empty, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, placement_visible_nodes_clear, callback_empty, NULL, NULL, NULL },
	{ callback_empty, callback_empty, physics_initialize_medium_masses, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ sound_class_fades_initialize, sound_class_fades_dispose, sound_class_fades_begin_map, sound_class_fades_end_map, NULL, NULL, NULL, NULL, NULL },
	{ sound_system_initialize, sound_system_dispose, sound_system_reset_for_map, sound_system_fade_out_and_stop_all, sound_update_locations, callback_empty, NULL, NULL, NULL },
	{ sound_permutation_history_initialize, sound_permutation_history_dispose, sound_permutation_history_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ object_looping_sounds_initialize, object_looping_sounds_dispose, object_looping_sounds_initialize_for_new_map, object_looping_sounds_dispose_from_old_map, object_looping_sounds_initialize_for_new_structure_bsp, callback_empty, NULL, NULL, NULL },
	{ sound_effect_tracks_allocate, callback_empty, sound_effect_tracks_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ rumble_allocate_player_states, callback_empty, rumble_reset_player_effects, rumble_stop_on_map_exit, NULL, NULL, NULL, NULL, NULL },
	{ camera_effects_allocate, callback_empty, camera_effects_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ window_manager_initialize, window_manager_dispose, window_manager_initialize_for_map, window_manager_dispose_old_map, NULL, NULL, NULL, NULL, NULL },
	{ interface_start_parts, callback_empty, interface_initialize_for_new_map, interface_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ cutscene_initialize, callback_empty, cutscene_state_reset, cutscene_state_stop, NULL, NULL, NULL, NULL, NULL },
	{ hs_init, script_nodes_dispose, hs_map_begin, hs_map_end, NULL, NULL, NULL, NULL, NULL },
	{ recorded_animation_allocate_pool, callback_empty, recorded_animation_map_begin, recorded_animation_map_end, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ object_placement_allocate_globals, callback_empty, object_placement_on_map_load, callback_empty, object_placement_on_bsp_load, callback_empty, object_placement_on_bsp_change, NULL, NULL },
	{ ai_allocate_game_state, ai_free_position_owner_table, ai_reset_map_state, ai_dispose_from_old_map, ai_reassign_squads_and_flocks, ai_clear_structure_flocks, NULL, NULL, NULL },
	{ physlib_allocate_simulation_resources, physlib_release_simulation_resources, physlib_scenery_map_clear, callback_empty, physlib_start_structure_simulation, physlib_stop_structure_simulation, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, players_relocate_after_bsp_load, callback_empty, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
	{ machine_portals_initialize, callback_empty, callback_empty, callback_empty, machine_portals_initialize_for_bsp, machine_portals_dispose_from_bsp, NULL, NULL, NULL },
	{ interpolators_initialize, interpolators_dispose, interpolators_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
	{ checkpoint_sequence_allocate, callback_empty, checkpoint_sequence_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
	{ callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
};

// Fills table slots that require a callback even when the subsystem has nothing to do.
// @retail 0x175f40
void callback_empty()
{
}
