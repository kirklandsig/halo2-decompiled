// @flags /O2 /arch:SSE /Gr
// Runs the simulation ticks of a frame and updates the world in each running tick. Start at game_loop_run_ticks.
// game_loop_frame_update handles effects, looping sounds and graphics changes after the ticks.
// This file also checks game options, counts down to a revert or the end of the game, limits ragdolls,
// tracks visible and active parts of the map (clusters) and wakes the script named in the launch file.
// In the campaign, game_random_seed_stir uses the players' facing angles to advance the random seed.

#include "base_definitions.h"
#include "x87_round.h"
#include "render_device_settings.h"
#include "real_math_types.h"
#include "main_globals.h"
#include "globals.h"
#include "hud_messages.h"
#include "simulation_view_records.h"
#include "game_subsystem_callbacks.h"
#include "object_queries.h"
#include "game_loop.h"
#include "ai_clumps.h"
#include <float.h>
#include <stdio.h>
#include <string.h>

#include "game_startup.h"
#include "main_requests.h"
#include "object_datum.h"
#include "object_render_cache.h"
#include "contrail_points.h"
#include "decal_records.h"
#include "object_widgets.h"
#include "sound_frame_sources.h"
#include "level_wind.h"
#include "scenario_value_interpolation.h"
#include "render_device.h"
#include "render_lights_shadows_sky.h"
#include "effect_instances.h"
#include "camera_lifecycle.h"
#include "camera_observer_motion.h"
#include "simulation_world_and_updates.h"
#include "player_lifecycle.h"
#include "ai_tick.h"
#include "scenario_unit_playback.h"
#include "sound_permutations.h"
#include "multiplayer_match_transitions.h"
#include "game_results_record_and_updates.h"
#include "hs_scheduler.h"
#include "object_lifecycle.h"
#include "physlib_world_step.h"
#include "impacts.h"
#include "dynamic_lights.h"
#include "game_allegiances.h"
#include "checkpoint_sequence.h"
#include "cutscene_state.h"
#include "animation_cache.h"
#include "player_betrayal_limits.h"
#include "first_person_users.h"
#include "camera_effects.h"
#include "hud.h"
#include "resource_requests.h"
#include "game_state_lifecycle.h"
#include "object_looping_sound_lifecycle.h"
#include "structure_location.h"
#include "player_queries.h"
#include "hs_evaluation.h"
#include "player_interaction.h"
#include "bitset.h"
#include "cutscene_camera_motion.h"
#include "ai.h"
#include "cutscene_points.h"

enum
{
	k_ragdoll_player_limit = 8,
	k_active_ragdoll_limit = 3,
	k_ragdoll_limit_without_priority = 2,
	_ragdoll_has_priority = 0,
	_ragdoll_lacks_priority = 1,
	k_launch_script_buffer_size = 256,
	k_game_input_player_count = 16,
	k_positive_pitch_draws = 1,
	k_negative_pitch_draws = 2,
	k_positive_yaw_draws = 4,
	k_other_yaw_draws = 8
};

// Last positive frame duration in game seconds.
real g_game_loop_frame_seconds;

// Advances effects and looping sounds after the frame's ticks and reconfigures the graphics device if needed.
// Effects also get a frame when no game time has passed.
// After an even count of frames the new frame buffer textures would stand for each other's buffer for one frame
// (frame_apply_parameters waits for an odd one). Nothing changes the settings during play, so it does not happen.
// @retail 0x137ed0
void game_loop_frame_update(real seconds)
{
	if (seconds > 0.0f)
	{
		contrails_advance_frame(seconds);
		decals_frame_update();
		object_widgets_update_frame(*(long *)&seconds);  // The widgets take the bits of the float in a long.
		game_looping_sounds_update(seconds);
		level_wind_update();
		interpolators_update(seconds);
		if (memcmp(&g_runtime_device_configuration, &g_device_setup_storage.settings, sizeof(g_device_setup_storage.settings)) != 0)
		{
			frame_buffers_release();
			render_device_configure(&g_device_setup_storage.settings);
			frame_buffers_create();
		}
		g_game_loop_frame_seconds = seconds;
		camera_tumbling_axes_update(seconds);
	}
	effects_advance_frame(seconds);
	g_render_time += seconds;
}

// Runs the ticks of a frame until a request to the main loop stops them or all have run.
// If a request cuts the run short, subtracts skipped ticks from the frame time or clears it if none ran.
// @retail 0x137f70
void game_loop_run_ticks(long tick_count, real *elapsed_seconds)
{
	long ticks_run = 0;
	while (ticks_run < tick_count)
	{
		if (main_has_pending_request())
			break;
		game_loop_tick();
		ticks_run++;
	}
	if (ticks_run < tick_count)
	{
		if (ticks_run == 0)
		{
			*elapsed_seconds = 0.0f;
		}
		else
		{
			real seconds_left = *elapsed_seconds - (tick_count - ticks_run) * g_game_time_globals->seconds_per_tick;
			*elapsed_seconds = seconds_left > 0.0f ? seconds_left : 0.0f;
		}
	}
}

// The player mask and facing angles in a tick's controls (s_simulation_tick_controls), for stirring the seed.
// This view is used in place of the actions array because a walk from the start of each action compiles
// differently. Each stride starts at facing_yaw, four bytes past the start of a player action.
struct s_game_input_view
{
	byte tick_header_bytes[offsetof(s_simulation_tick_controls, player_mask)];
	dword player_mask;
	byte first_action_buttons_bytes[offsetof(s_player_action, facing_yaw)];
	struct
	{
		real facing_yaw;
		real facing_pitch;
		byte remaining[sizeof(s_player_action) - 2 * sizeof(real)];
	} facing[k_game_input_player_count];
};
CHECK_OFFSET(s_game_input_view, player_mask, offsetof(s_simulation_tick_controls, player_mask));
CHECK_OFFSET(s_game_input_view, facing, offsetof(s_simulation_tick_controls, actions) + offsetof(s_player_action, facing_yaw));
CHECK_SIZE(s_game_input_view, 0x10 + k_game_input_player_count * sizeof(s_player_action));

void game_random_seed_stir(s_game_input_view const *input);
void game_clusters_update(void);
void game_revert_countdown_update();
void game_finish_countdown_update();

// Runs the game subsystems for one running tick. The caller handles the simulation update and the clock.
static __forceinline void game_loop_tick_update(s_simulation_block_data *block)
{
	// Apply player input before AI and scripts decide what to do.
	players_update_spawns_and_actions((byte const *)block);
	game_random_seed_stir((s_game_input_view const *)block);
	ai_run_tick();
	recorded_animation_update();
	sound_update_cooldowns();
	game_engine_tick_gameplay();
	game_results_update();
	hs_scheduler_update();

	// Determine which parts of the map need object and physics updates.
	game_clusters_update();
	objects_run_tick_updates();
	physlib_world_step();
	objects_update_after_physics();
	objects_finish_tick();
	impacts_update();
	effects_advance_tick();
	lights_advance_tick();

	// Resolve the round and check for a revert or the end of the game.
	game_engine_update_round_transitions();
	players_late_update();
	game_allegiances_update();
	game_revert_countdown_update();
	game_finish_countdown_update();
	checkpoint_sequence_update();

	// Update what each player sees after the world has moved.
	cutscene_update();
	animation_cache_update();
	player_betrayal_limits_update();
	first_person_users_tick_all();
	camera_effects_update();
	hud_tick_all_players();
	resource_loading_start_requested_waits();

	// Advance the scripted camera by one tick.
	s_camera_scripting_storage *timer = g_camera_scripting_globals;
	timer->ticks = timer->ticks - 1 < 0 ? 0 : timer->ticks - 1;
	timer->field_of_view.time += g_game_time_globals->seconds_per_tick;
}

// Distributes the update and returns whether this tick advances the clock.
static __forceinline bool game_loop_tick_end(s_simulation_block_data *block)
{
	simulation_distribute_tick_update((byte *)block);
	return block->running_byte != 0;
}

// Applies the next simulation update and runs the game subsystems if the tick is running.
// Even a stopped simulation applies updates. In synchronous play the host sends the update
// to clients but keeps the running flag and actor controls local. In distributed play the host
// sends player and actor controls. Clients send nothing here. Only running ticks advance the clock.
// @retail 0x137fe0 standard
void game_loop_tick(void)
{
	s_simulation_block_data block;
	_control87(k_game_x87_control, k_game_x87_control_mask);
	simulation_get_next_tick_update(&block);
	simulation_apply_tick_update((byte *)&block);
	if (block.running_byte)
		game_loop_tick_update(&block);
	if (game_loop_tick_end(&block))
		g_game_time_globals->game_time++;
}

// Game options and countdowns

// Returns true only for a cooperative campaign.
// @retail 0x138820
bool game_has_coop_players()
{
	return g_current_game->game_mode == _game_mode_campaign_level && g_current_game->is_cooperative;
}

// Returns true for either host or client in a network simulation.
// @retail 0x138840
bool game_simulation_uses_network()
{
	bool result = false;
	long mode = g_current_game->simulation_mode;
	if (mode >= k_first_network_simulation_mode && mode <= k_last_network_simulation_mode)
	{
		result = true;
	}
	return result;
}

// Tells whether this machine is a distributed client that leaves event outcomes to the host.
// The switch is written this way to match the original's code.
// @retail 0x138880
bool game_is_distributed_client()
{
	bool result = false;
	long mode = g_current_game->simulation_mode;
	switch (mode)
	{
	case _simulation_distributed_client:
		result = true;
		break;
	}
	return result;
}

// Returns true if this machine resolves events itself.
// @retail 0x138860
bool game_decides_own_outcomes()
{
	return !game_is_distributed_client();
}

// Returns true if the rules allow a dead player to return to a surviving teammate.
// Legendary difficulty and the modifier that disables cooperative respawns prevent this in the campaign.
// Outside the campaign the result is true.
// @retail 0x1388a0
bool game_allows_cooperative_respawn()
{
	s_current_game *game = g_current_game;
	long game_mode = game->game_mode;
	return !(game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_no_cooperative_respawn]) &&
		game_options_difficulty(game) != _game_difficulty_legendary;
}

// Starts or stops the countdown to a return to the last checkpoint.
// Counts quick reverts only when the countdown starts. Repeated quick reverts can select the older checkpoint.
// @retail 0x138960
void game_revert_countdown_set(bool start)
{
	if (start)
	{
		if (!g_current_game->is_reverting)
		{
			g_current_game->is_reverting = true;
			g_current_game->revert_ticks_left = real_to_long(g_game_time_globals->ticks_per_second * k_game_revert_countdown_seconds);
			game_state_count_quick_reverts();
		}
	}
	else if (g_current_game->is_reverting)
	{
		g_current_game->is_reverting = false;
	}
}

// Starts the countdown to the end of the game. Repeated requests leave the original finish time in place.
// @retail 0x1389c0
void game_finish_countdown_start()
{
	s_current_game *game = g_current_game;
	if (!game->finish_countdown_started)
	{
		game->finish_countdown_started = true;
		game->finish_ticks_left = real_to_long(g_game_time_globals->ticks_per_second * k_game_finish_countdown_seconds);
		game->finish_sound_faded = false;
	}
}

// Returns true once the finish countdown has run out.
// @retail 0x138a10
bool game_finish_countdown_done()
{
	return g_current_game->finish_countdown_started && g_current_game->finish_ticks_left == 0;
}

// Counts down to the end of the game by a tick. Starts fading sound once as the countdown nears its end.
// @retail 0x138eb0
void game_finish_countdown_update()
{
	s_current_game *game = g_current_game;
	if (game->finish_countdown_started && game->finish_ticks_left > 0)
	{
		game->finish_ticks_left--;
		if (!game->finish_sound_faded &&
			k_game_finish_sound_fade_seconds >= game->finish_ticks_left * g_game_time_globals->seconds_per_tick)
		{
			sound_classes_fade_on_finish();
			g_current_game->finish_sound_faded = true;
		}
	}
}

// Updates the campaign's revert countdown and requests a revert when it reaches zero.
// The countdown runs while everyone is dead. In co-op without respawns, one death is enough.
// Distributed clients leave the countdown to the host.
// @retail 0x138e40
void game_revert_countdown_update()
{
	s_current_game *game = g_current_game;
	if (game->game_mode == _game_mode_campaign_level && game->simulation_mode != _simulation_distributed_client)
	{
		bool start;
		if (game->is_cooperative && !game_allows_cooperative_respawn())
		{
			start = g_local_player_assignments->any_player_dead;
		}
		else
		{
			start = g_local_player_assignments->every_player_is_dead;
		}
		game_revert_countdown_set(start);

		if (game->is_reverting)
		{
			if (game->revert_ticks_left > 0)
			{
				game->revert_ticks_left--;
			}
			if (game->revert_ticks_left == 0)
			{
				main_globals.revert_pending = true;
			}
		}
	}
}

// Sets the scripted focus to the cluster containing the scenario camera point.
// This keeps the area visible from that cluster active even without players nearby.
// NONE or a point outside all clusters clears the focus.
// @retail 0x138a40
void game_focus_point_set(short point_index)
{
	if (point_index == NONE)
	{
		g_current_game->focus_type = _game_focus_none;
		return;
	}

	s_location location;
	location_find_for_position(&location, &g_scenario->camera_points[point_index].position);
	if (location.cluster_index == NONE)
	{
		g_current_game->focus_type = _game_focus_none;
	}
	else
	{
		g_current_game->focus_type = _game_focus_cluster;
		g_current_game->focus_cluster_index = location.cluster_index;
	}
}

// Returns the cluster the game focuses on, or NONE.
// An attached object uses its outermost parent's cluster. Losing the object cancels the focus.
// @retail 0x138ab0
short game_focus_cluster_get()
{
	short result = NONE;
	s_current_game *game = g_current_game;
	switch (game->focus_type)
	{
	case _game_focus_object:
		if (object_try_get(game->focus_object_index, NONE))
		{
			long object_index = object_get_root(g_current_game->focus_object_index);
			// This form stands to match the original's code.
			s_object_location_view *object = (s_object_location_view *)OBJECT_DATUM_AT(object_index);
			if (TEST_FIELD_BIT(object->is_in_clusters) && object->location.cluster_index != NONE)
				result = object->location.cluster_index;
		}
		else
			game->focus_type = _game_focus_none;
		break;
	case _game_focus_cluster:
		result = game->focus_cluster_index;
		break;
	}
	return result;
}

// Advances the running campaign's random seed using each player's facing angles.
// Each player with input accounts for four to ten calls to the random number generator.
// Pitch contributes zero, one or two calls. Yaw adds four or eight.
// @retail 0x138db0
void game_random_seed_stir(s_game_input_view const *input)
{
	if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_campaign_level)
	{
		dword *seed = &g_random_seeds->deterministic_seed;
		for (unsigned long player = 0; player < k_game_input_player_count; player++)
		{
			if (input->player_mask & (1 << player))
			{
				long draws = 0;
				if (input->facing[player].facing_pitch > 0.0f)
				{
					draws = k_positive_pitch_draws;
				}
				else if (0.0f > input->facing[player].facing_pitch)
				{
					draws = k_negative_pitch_draws;
				}
				if (input->facing[player].facing_yaw > 0.0f)
				{
					draws |= k_positive_yaw_draws;
				}
				else
				{
					draws |= k_other_yaw_draws;
				}
				for (; draws > 0; draws--)
				{
					_random(seed, __FILE__, __LINE__);
				}
			}
		}
	}
}

// Returns true if the player count and the number of active ragdolls allow another ragdoll to start.
// The last slot is reserved for a biped hit in a lethal region of its body whose ragdoll has no delay.
// Games with more than eight players skip ragdolls altogether.
// @retail 0x138fa0
bool game_can_start_ragdoll(long lacks_ragdoll_priority)
{
	bool result = false;
	s_player_iterator iterator;
	long player_count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	// player_iterator_next takes the address of the iterator as a pointer to long.
	while (player_iterator_next((long *)&iterator))
	{
		player_count++;
	}

	if (player_count <= k_ragdoll_player_limit && g_current_game->active_ragdoll_count < k_active_ragdoll_limit)
	{
		switch (lacks_ragdoll_priority)
		{
		case _ragdoll_has_priority:
			result = true;
			break;
		case _ragdoll_lacks_priority:
			result = g_current_game->active_ragdoll_count < k_ragdoll_limit_without_priority;
			break;
		default:
			__assume(0);
		}
	}

	return result;
}

/* Wakes the level's script that d:\launch.txt names, if the file and the script exist. The name follows two
   whitespace-separated words, which are skipped, and runs up to a tab or line ending. */
// @retail 0x138f10
void game_launch_file_wake_script(void)
{
	FILE *file = fopen("d:\\launch.txt", "r");

	if (file)
	{
		char script_name[k_launch_script_buffer_size];

		if (!fscanf(file, "%*s\n%*s\n") && fgets(script_name, k_launch_script_buffer_size - 1, file))
		{
			char *end = strpbrk(script_name, "\r\n\t");
			long thread_index;

			if (end)
			{
				*end = 0;
			}
			thread_index = hs_thread_for_script_name(script_name);
			if (thread_index != NONE)
			{
				hs_thread_wake(thread_index);
			}
		}
		fclose(file);
	}
}

// The number of 32-bit words in a mask with one bit for each of count clusters, rounded up.
// Each row of the level section's cluster_visibility table has this size.
#define CLUSTER_MASK_WORDS(count) (((count) + (int)k_cluster_bit_mask) >> (int)k_cluster_word_shift)

// The pragma disables inlining from here on to match the original's code.
#pragma inline_depth(0)

// Builds the mask of clusters visible to any player or, for the local mask, any local player.
// The main menu needs a local camera and a loaded structure. A cutscene can add the scripted camera to either mask.
// @retail 0x138b30
void game_visible_clusters_get(dword *clusters, bool local_only, long unused)
{
	// Taking the address keeps the unused argument on the stack.
	long const *unused_reference = &unused;
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	memset(clusters, 0, sizeof(g_current_game->visible_clusters));
	s_current_game *game = g_current_game;
	if (game->game_mode != _game_mode_main_menu)
	{
		players_add_visible_clusters(clusters, local_only);
	}
	else
	{
		// Use the first occupied local slot for the menu camera. The view starts with s_view_setup,
		// which gives the camera location a type where s_camera_observer_view has only bytes.
		// local_player_next_inline(NONE) finds the same slot, but compiles differently here.
		long local_index = NONE;
		for (long i = 0; i < (int)k_local_player_limit; i++)
		{
			if (g_local_player_assignments->players_by_user[i] != NONE)
			{
				local_index = i;
				break;
			}
		}
		s_view_setup const *camera = 0;
		if (local_index != NONE && g_scenario_loaded_structure != NONE)
		{
			camera = (s_view_setup const *)&g_camera_observer_cameras[local_index].view;
		}
		// As in the original, this reads through a null camera if either requirement fails.
		short cluster = camera->location.cluster_index;
		if (cluster != NONE)
		{
			bitset_or(clusters,
				bsp->cluster_visibility + CLUSTER_MASK_WORDS(bsp->cluster_count) * cluster, clusters, bsp->cluster_count);
		}
	}
	if (game->includes_camera_visibility && *g_camera_scripting_enabled)
	{
		short camera_cluster = (short)camera_scripting_cluster_get();
		if (camera_cluster != NONE)
		{
			bitset_or(clusters,
				bsp->cluster_visibility + CLUSTER_MASK_WORDS(bsp->cluster_count) * camera_cluster, clusters, bsp->cluster_count);
		}
	}
}

// Updates the visible and active cluster masks and notifies subsystems of changes.
// Active clusters include visible clusters, those with awake actors and those visible from the focus.
// @retail 0x138c10
void game_clusters_update(void)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	dword old_visible[k_game_cluster_mask_words];
	dword actor_clusters[k_game_cluster_mask_words];
	dword old_active[k_game_cluster_mask_words];

	// Save both masks for the change callbacks.
	memcpy(old_visible, g_current_game->visible_clusters, sizeof(old_visible));
	memcpy(old_active, g_current_game->active_clusters, sizeof(old_active));
	game_visible_clusters_get(g_current_game->visible_clusters, false, 0);
	game_visible_clusters_get(g_current_game->locally_visible_clusters, true, 0);

	// Keep clusters with awake actors active outside the players' views.
	if (ai_build_actor_cluster_mask(actor_clusters, (short)bsp->cluster_count))
	{
		bitset_or(g_current_game->visible_clusters, actor_clusters, g_current_game->active_clusters, bsp->cluster_count);
	}
	else
	{
		memcpy(g_current_game->active_clusters, g_current_game->visible_clusters,
			CLUSTER_MASK_WORDS(bsp->cluster_count) * sizeof(dword));
	}

	// Include the view from the scripted focus.
	short cluster = game_focus_cluster_get();
	if (cluster != NONE)
	{
		dword *active = g_current_game->active_clusters;
		bitset_or(active, bsp->cluster_visibility + CLUSTER_MASK_WORDS(bsp->cluster_count) * cluster, active, bsp->cluster_count);
	}

	// Notify subsystems only about masks that changed.
	if (memcmp(old_visible, g_current_game->visible_clusters, sizeof(old_visible)))
	{
		for (dword i = 0; i < k_game_subsystem_count; i++)
		{
			if (g_game_subsystem_callback_table[i].visible_clusters_changed)
				g_game_subsystem_callback_table[i].visible_clusters_changed(
					old_visible, g_current_game->visible_clusters, bsp->cluster_count);
		}
	}
	if (memcmp(old_active, g_current_game->active_clusters, sizeof(old_active)))
	{
		for (dword i = 0; i < k_game_subsystem_count; i++)
		{
			if (g_game_subsystem_callback_table[i].active_clusters_changed)
				g_game_subsystem_callback_table[i].active_clusters_changed(
					old_active, g_current_game->active_clusters, bsp->cluster_count);
		}
	}
}
