// @flags /O2 /arch:SSE /Gr
/* GAME_LOOP.CPP: the game's update (one frame, the ticks it runs, and one tick
   that updates every subsystem in turn), queries on the game options
   (g_current_game_options), the revert and finish countdowns, the cluster masks the game
   keeps for the subsystems, and the d:\launch.txt script launch.
   game_finish (0x1388e0) is in progress_on_game_finish.cpp: see there why */

#include "base_definitions.h"
#include "x87_round.h"
#include "device_setup_storage.h"
#include "real_math_types.h"
#include "main_globals.h"
#include "globals.h"
#include "hud_messages.h"
#include "simulation_view_records.h"
#include "game_subsystem_callbacks.h"
#include "object_queries.h"
#include "game_loop.h"
#include <float.h>
#include <stdio.h>
#include <string.h>

/* 0x138800 (game_loop_status.cpp): whether a game is in progress */
bool game_loop_running();

/* ---- the update ---- */

/* the seconds of the last frame the game updated */
real g_game_loop_frame_seconds;
extern double g_render_time;
void contrails_advance_frame(real seconds);
void decals_frame_update(void);
void __stdcall object_widgets_update_frame(long seconds_bits);
void __stdcall game_looping_sounds_update(real seconds);
void particle_direction_cells_update(void);
void scenario_ramps_update(real seconds);
void frame_buffers_release(void);
bool render_device_configure(s_render_device_settings const *settings);
bool frame_buffers_create(void);
void __stdcall camera_tumbling_axes_update(real seconds);
void effects_advance_frame(real seconds);

/* updates the game for a frame of the given seconds, and resets the device
   when its configuration changed */
// @retail 0x137ed0
void game_loop_frame_update(real seconds)
{
	if (seconds > 0.0f)
	{
		contrails_advance_frame(seconds);
		decals_frame_update();
		object_widgets_update_frame(*(long *)&seconds);
		game_looping_sounds_update(seconds);
		particle_direction_cells_update();
		scenario_ramps_update(seconds);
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

/* main_has_pending_request (main_requests.cpp): whether the main loop has an event pending
   that must stop the ticks */
bool main_has_pending_request(void);
void game_loop_tick(void);

/* runs up to tick_count ticks; when an event stops them early, takes the
   ticks not run off the elapsed seconds */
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
			real seconds_left = *elapsed_seconds - (tick_count - ticks_run) * g_game_time_globals->rate;
			*elapsed_seconds = seconds_left > 0.0f ? seconds_left : 0.0f;
		}
	}
}

struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;

void simulation_get_next_tick_update(s_simulation_block_data *block);
void __stdcall simulation_apply_tick_update(byte *block);
void simulation_distribute_tick_update(byte *block);
void __stdcall players_update_spawns_and_actions(byte const *input);
void game_random_seed_stir(s_game_input_view const *input);
void ai_run_tick();
void recorded_animation_update(void);
void sound_update_cooldowns(void);
void game_engine_tick_gameplay();
void game_results_update(void);
void hs_scheduler_update(void);
void game_clusters_update(void);
void objects_run_tick_updates();
void havok_world_step();
void objects_update_after_physics();
void objects_finish_tick();
void impacts_update(void);
void effects_advance_tick(void);
void lights_advance_tick();
void game_engine_update_round_transitions();
void players_late_update(void);
void game_allegiances_update(void);
void game_revert_countdown_update();
void game_finish_countdown_update();
void checkpoint_sequence_update(void);
void cutscene_update(void);
void animation_cache_update(void);
void player_betrayal_limits_update(void);
void first_person_users_tick_all(void);
void camera_effects_update(void);
void hud_tick_all_players(void);
void resource_loading_start_requested_waits(void);

static __forceinline void game_loop_tick_update(s_simulation_block_data *block)
{
	players_update_spawns_and_actions((byte const *)block);
	game_random_seed_stir((s_game_input_view const *)block);
	ai_run_tick();
	recorded_animation_update();
	sound_update_cooldowns();
	game_engine_tick_gameplay();
	game_results_update();
	hs_scheduler_update();
	game_clusters_update();
	objects_run_tick_updates();
	havok_world_step();
	objects_update_after_physics();
	objects_finish_tick();
	impacts_update();
	effects_advance_tick();
	lights_advance_tick();
	game_engine_update_round_transitions();
	players_late_update();
	game_allegiances_update();
	game_revert_countdown_update();
	game_finish_countdown_update();
	checkpoint_sequence_update();
	cutscene_update();
	animation_cache_update();
	player_betrayal_limits_update();
	first_person_users_tick_all();
	camera_effects_update();
	hud_tick_all_players();
	resource_loading_start_requested_waits();
	s_game_loop_tick_timer *timer = (s_game_loop_tick_timer *)g_camera_scripting_globals;
	timer->ticks_left = timer->ticks_left - 1 < 0 ? 0 : timer->ticks_left - 1;
	timer->elapsed_seconds += g_game_time_globals->rate;
}

static __forceinline bool game_loop_tick_end(s_simulation_block_data *block)
{
	simulation_distribute_tick_update((byte *)block);
	return block->bytes[0] != 0;
}

/* one game tick: reads the next input block, then updates every subsystem
   in turn and advances the game time.
   "standard" stops LTCG assuming an 8-aligned entry: it gives retail's frame
   (0x4048) and late ebx/esi saves, and keeps simulation_world_set_catching_up, 0x137f70 and objects_finish_tick
   matching */
// @retail 0x137fe0 standard
void game_loop_tick(void)
{
	s_simulation_block_data block;
	_control87(0x9001f, 0xfffff);
	simulation_get_next_tick_update(&block);
	simulation_apply_tick_update((byte *)&block);
	if (block.bytes[0])
		game_loop_tick_update(&block);
	if (game_loop_tick_end(&block))
		g_game_time_globals->game_time++;
}

/* ---- the game options ---- */


void game_state_rollback_done();

/* whether a campaign is running with the options' flag at +0x134 */
// @retail 0x138820
bool game_has_two_players()
{
	return g_current_game_options->state == _game_state_campaign && g_current_game_options->is_cooperative;
}

/* whether the options' mode is 2 to 5 */
// @retail 0x138840
bool game_mode_uses_network()
{
	bool result = false;
	long mode = g_current_game_options->mode;
	if (mode >= 2 && mode <= 5)
	{
		result = true;
	}
	return result;
}

/* whether the options' mode is 4 (the copy retail expands in weapon_barrel_create_projectiles compares the
   widened mode, which the switch keeps) */
// @retail 0x138880
bool game_is_distributed_client()
{
	bool result = false;
	long mode = g_current_game_options->mode;
	switch (mode)
	{
	case 4:
		result = true;
		break;
	}
	return result;
}

/* whether the options' mode is not 4 */
// @retail 0x138860
bool game_decides_own_outcomes()
{
	return !game_is_distributed_client();
}

static inline bool game_mode_campaign_active()
{
	return g_current_game_options->state == _game_state_campaign;
}

static inline short game_active_difficulty()
{
	short difficulty = 0;
	if (game_mode_campaign_active())
	{
		difficulty = g_current_game_options->difficulty;
	}
	return difficulty;
}

/* false in a campaign while g_campaign_modifiers_active[11] is set, or at difficulty 3 */
// @retail 0x1388a0
bool game_allows_cooperative_respawn()
{
	s_game_options_view *options = g_current_game_options;
	long state = options->state;
	return !(state == _game_state_campaign && g_campaign_modifiers_active[11]) && game_options_difficulty(options) != 3;
}

/* starts or stops the countdown that reverts the game to its saved state
   (main_globals.unknown6f, which the main loop's 12ba30 handles) */
// @retail 0x138960
void game_revert_countdown_set(bool start)
{
	if (start)
	{
		if (!g_current_game_options->is_reverting)
		{
			g_current_game_options->is_reverting = true;
			g_current_game_options->revert_ticks_left = real_to_long(g_game_time_globals->ticks_per_second * k_game_revert_countdown_seconds);
			game_state_rollback_done();
		}
	}
	else if (g_current_game_options->is_reverting)
	{
		g_current_game_options->is_reverting = false;
	}
}

/* starts the countdown that finishes the game */
// @retail 0x1389c0
void game_finish_countdown_start()
{
	s_game_options_view *options = g_current_game_options;
	if (!options->finish_countdown_started)
	{
		options->finish_countdown_started = true;
		options->finish_ticks_left = real_to_long(g_game_time_globals->ticks_per_second * k_game_finish_countdown_seconds);
		options->finish_sound_faded = false;
	}
}

/* whether the finish countdown has run out */
// @retail 0x138a10
bool game_finish_countdown_done()
{
	return g_current_game_options->finish_countdown_started && g_current_game_options->finish_ticks_left == 0;
}

/* sound_classes_fade_on_finish (object_looping_sound_lifecycle.cpp): fades the ambient sound classes out */
void sound_classes_fade_on_finish(void);

/* counts the finish countdown down a tick, fading the sound out for its
   last two seconds */
// @retail 0x138eb0
void game_finish_countdown_update()
{
	s_game_options_view *options = g_current_game_options;
	if (options->finish_countdown_started && options->finish_ticks_left > 0)
	{
		options->finish_ticks_left--;
		if (!options->finish_sound_faded && k_game_finish_sound_fade_seconds >= options->finish_ticks_left * g_game_time_globals->rate)
		{
			sound_classes_fade_on_finish();
			g_current_game_options->finish_sound_faded = true;
		}
	}
}

/* in a campaign, runs the revert countdown while the players globals ask
   for it and counts it down a tick; at zero, asks the main loop to revert */
// @retail 0x138e40
void game_revert_countdown_update()
{
	s_game_options_view *options = g_current_game_options;
	if (options->state == _game_state_campaign && options->mode != 4)
	{
		bool start;
		if (options->is_cooperative && !game_allows_cooperative_respawn())
		{
			start = ((s_game_players_view *)g_local_player_assignments)->revert_requested_flag134;
		}
		else
		{
			start = ((s_game_players_view *)g_local_player_assignments)->revert_requested;
		}
		game_revert_countdown_set(start);

		if (options->is_reverting)
		{
			if (options->revert_ticks_left > 0)
			{
				options->revert_ticks_left--;
			}
			if (options->revert_ticks_left == 0)
			{
				main_globals.revert_pending = true;
			}
		}
	}
}

/* ---- the cluster the game focuses on ---- */

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_root(long object_index);
void location_find_for_position(s_location *location, point3f const *point);

/* focuses the game on the cluster holding the scenario point, or on nothing */
// @retail 0x138a40
void game_focus_point_set(short point_index)
{
	if (point_index == NONE)
	{
		g_current_game_options->focus_type = _game_focus_none;
		return;
	}

	s_location location;
	location_find_for_position(&location, &((s_scenario_points_view *)g_scenario)->points[point_index].position);
	if (location.cluster_index == NONE)
	{
		g_current_game_options->focus_type = _game_focus_none;
	}
	else
	{
		g_current_game_options->focus_type = _game_focus_cluster;
		g_current_game_options->focus_cluster_index = location.cluster_index;
	}
}

/* the cluster the game focuses on: the focus object's or the focus
   cluster, or NONE */
// @retail 0x138ab0
short game_focus_cluster_get()
{
	short result = NONE;
	s_game_options_view *options = g_current_game_options;
	switch (options->focus_type)
	{
	case _game_focus_object:
		if (object_try_get(options->focus_object_index, NONE))
		{
			long object_index = object_get_root(g_current_game_options->focus_object_index);
			s_object_location_view *object = ((s_object_header_location_view *)g_object_headers->data)[object_index & 0xffff].object;
			if (TEST_FIELD_BIT(object->has_location) && object->location.cluster_index != NONE)
				result = object->location.cluster_index;
		}
		else
			options->focus_type = _game_focus_none;
		break;
	case _game_focus_cluster:
		result = options->focus_cluster_index;
		break;
	}
	return result;
}

/* stirs the game's random seed with the input's sticks */
// @retail 0x138db0
void game_random_seed_stir(s_game_input_view const *input)
{
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == _game_state_campaign)
	{
		dword *seed = &g_random_seeds->deterministic_seed;
		for (unsigned long i = 0; i < 16; i++)
		{
			if (input->controller_mask & (1 << i))
			{
				long count = 0;
				if (input->controllers[i].y > 0.0f)
				{
					count = 1;
				}
				else if (0.0f > input->controllers[i].y)
				{
					count = 2;
				}
				if (input->controllers[i].x > 0.0f)
				{
					count |= 4;
				}
				else
				{
					count |= 8;
				}
				for (; count > 0; count--)
				{
					_random(seed, __FILE__, __LINE__);
				}
			}
		}
	}
}
bool player_iterator_next(long *iterator);

/* with at most 8 players and the options' value at +0x1130 under 3, true
   for type 0, and for type 1 when that value is under 2 */
// @retail 0x138fa0
bool game_can_start_ragdoll(long type)
{
	bool result = false;
	struct
	{
		byte *datum;
		s_record_pool *data;
		long datum_index;
		long index;
	} iterator;
	long count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		count++;
	}

	if (count <= 8 && g_current_game_options->active_ragdoll_count < 3)
	{
		switch (type)
		{
		case 0:
			result = true;
			break;
		case 1:
			result = g_current_game_options->active_ragdoll_count < 2;
			break;
		default:
			__assume(0);
		}
	}

	return result;
}
long __stdcall hs_thread_for_script_name(char const *name);
void __stdcall hs_thread_wake(long index);

/* reads the script name on the third line of d:\launch.txt and wakes that
   script's thread */
// @retail 0x138f10
void game_launch_file_wake_script(void)
{
	FILE *file = fopen("d:\\launch.txt", "r");

	if (file)
	{
		char name[256];

		if (!fscanf(file, "%*s\n%*s\n") && fgets(name, 255, file))
		{
			char *end = strpbrk(name, "\r\n\t");
			long index;

			if (end)
			{
				*end = 0;
			}
			index = hs_thread_for_script_name(name);
			if (index != NONE)
			{
				hs_thread_wake(index);
			}
		}
		fclose(file);
	}
}

/* ---- the cluster masks ---- */

/* players_add_visible_clusters (player_interaction.cpp): ors the clusters the players (or only the
   local players) see into the mask */
void players_add_visible_clusters(dword *bits, bool local_only);
/* 0x13e3e0 (bitset.cpp): destination = a | b, over bit_count bits */
void bitset_or(dword const *a, dword const *b, dword *destination, long bit_count);
long camera_scripting_cluster_get(void);

/* both cluster mask functions match only with inline_depth(0) (without it
   0x138b30 inlines its callees and grows from 224 to 257 bytes) */
#pragma inline_depth(0)
/* the clusters the players (or only the local players) see; on the main
   menu the clusters the first local player's view sees; plus those the
   scripted camera's cluster sees */
// @retail 0x138b30
void game_visible_clusters_get(dword *clusters, bool local_only, long unused)
{
	/* taking the address of the unused third argument keeps retail's
	   code; without it both functions differ */
	long const *unused_reference = &unused;
	s_game_cluster_bsp *bsp = (s_game_cluster_bsp *)g_loaded_level_section;
	memset(clusters, 0, 0x40);
	s_game_options_view *options = g_current_game_options;
	if (options->state != _game_loop_state_main_menu)
	{
		players_add_visible_clusters(clusters, local_only);
	}
	else
	{
		long local_index = NONE;
		for (long i = 0; i < 4; i++)
		{
			if (g_local_player_assignments->entries[i] != NONE)
			{
				local_index = i;
				break;
			}
		}
		s_game_local_player_location const *player = 0;
		if (local_index != NONE && g_scenario_loaded_structure != NONE)
		{
			player = (s_game_local_player_location const *)&g_camera_observer_cameras[local_index].state;
		}
		short cluster = player->location.cluster_index;
		if (cluster != NONE)
		{
			bitset_or(clusters,
				bsp->cluster_visibility + ((bsp->cluster_count + 31) >> 5) * cluster, clusters, bsp->cluster_count);
		}
	}
	if (options->includes_camera_visibility && *g_camera_scripting_enabled)
	{
		short camera_cluster = (short)camera_scripting_cluster_get();
		if (camera_cluster != NONE)
		{
			bitset_or(clusters,
				bsp->cluster_visibility + ((bsp->cluster_count + 31) >> 5) * camera_cluster, clusters, bsp->cluster_count);
		}
	}
}

/* ai_build_actor_cluster_mask (ai.cpp): the actors' clusters */
bool ai_build_actor_cluster_mask(dword *mask, short count);

/* recomputes the game options' cluster masks and tells each subsystem
   (g_game_subsystem_callback_table) whose mask changed */
// @retail 0x138c10
void game_clusters_update(void)
{
	s_game_cluster_bsp *bsp = (s_game_cluster_bsp *)g_loaded_level_section;
	dword old_visible[16];
	dword actor_clusters[16];
	dword old_active[16];
	memcpy(old_visible, g_current_game_options->visible_clusters, sizeof(old_visible));
	memcpy(old_active, g_current_game_options->active_clusters, sizeof(old_active));
	game_visible_clusters_get(g_current_game_options->visible_clusters, false, 0);
	game_visible_clusters_get(g_current_game_options->locally_visible_clusters, true, 0);
	if (ai_build_actor_cluster_mask(actor_clusters, (short)bsp->cluster_count))
	{
		bitset_or(g_current_game_options->visible_clusters, actor_clusters, g_current_game_options->active_clusters, bsp->cluster_count);
	}
	else
	{
		memcpy(g_current_game_options->active_clusters, g_current_game_options->visible_clusters, ((bsp->cluster_count + 31) >> 5) * sizeof(dword));
	}
	short cluster = game_focus_cluster_get();
	if (cluster != NONE)
	{
		dword *active = g_current_game_options->active_clusters;
		bitset_or(active, bsp->cluster_visibility + ((bsp->cluster_count + 31) >> 5) * cluster, active, bsp->cluster_count);
	}
	if (memcmp(old_visible, g_current_game_options->visible_clusters, sizeof(old_visible)))
	{
		for (dword i = 0; i < 68; i++)
		{
			if (g_game_subsystem_callback_table[i].visible_clusters_changed)
				g_game_subsystem_callback_table[i].visible_clusters_changed(old_visible, g_current_game_options->visible_clusters, bsp->cluster_count);
		}
	}
	if (memcmp(old_active, g_current_game_options->active_clusters, sizeof(old_active)))
	{
		for (dword i = 0; i < 68; i++)
		{
			if (g_game_subsystem_callback_table[i].active_clusters_changed)
				g_game_subsystem_callback_table[i].active_clusters_changed(old_active, g_current_game_options->active_clusters, bsp->cluster_count);
		}
	}
}
