// @flags /O2 /arch:SSE /Gr
/* The update of the running game: the frames, the ticks in them and the order of the subsystems in a tick.
   Also questions about the options of the game, the countdowns to a revert and to the end of a game, and
   the masks of the map's clusters that are visible or active. game_finish is in
   progress_on_game_finish.cpp. */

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

bool game_loop_running();

/* ---- the update ---- */

/* The length of the last frame that was not empty, in seconds. */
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

/* Updates once in a frame, after its ticks, what does not wait for ticks: contrails, decals, looping
   sounds, effects and the like. Sets the graphics device up again if its settings have changed. seconds is
   the time that passed in the game, 0 if none did. */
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

/* Whether the main loop has a request waiting that must stop the ticks. */
bool main_has_pending_request(void);
void game_loop_tick(void);

/* Runs the ticks of a frame. A request to the main loop stops them early; the time of the ticks that did
   not run is then taken off elapsed_seconds. */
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

/* Updates every subsystem for a tick, in a fixed order: input, AI and scripts come before the physics. */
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

/* Passes the update of the tick on to the other machines. Returns whether the game ran in this tick. */
static __forceinline bool game_loop_tick_end(s_simulation_block_data *block)
{
	simulation_distribute_tick_update((byte *)block);
	return block->bytes[0] != 0;
}

/* Runs one tick: gets its update (input and changes of players), applies it, updates the subsystems and
   moves the game time on. The first byte after the number of the tick is 0 while the game does not run;
   then only the update itself is applied. The floating-point unit is set as in game_map_begin. */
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

/* Whether this is a cooperative campaign. */
// @retail 0x138820
bool game_has_two_players()
{
	return g_current_game_options->state == _game_state_campaign && g_current_game_options->is_cooperative;
}

/* Whether the game runs over the network (modes 2 to 5). */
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

/* Whether this machine is a network client that leaves the outcome of events to the host (mode 4). The
   switch is written this way to match the original's code. */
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

/* Whether this machine decides the outcome of events: every machine but a client in mode 4. */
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

/* Whether a dead player may come back while a teammate lives. Not on legendary (3), and not in a campaign
   with modifier 11 on. */
// @retail 0x1388a0
bool game_allows_cooperative_respawn()
{
	s_game_options_view *options = g_current_game_options;
	long state = options->state;
	return !(state == _game_state_campaign && g_campaign_modifiers_active[11]) && game_options_difficulty(options) != 3;
}

/* Starts or stops the countdown of five seconds to a return to the last checkpoint (main_perform_revert).
   Does nothing if the countdown is already in that state. */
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

/* Starts the countdown of seven seconds to the end of a multiplayer game, once. */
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

/* Whether the countdown to the end of the game has started and run out. */
// @retail 0x138a10
bool game_finish_countdown_done()
{
	return g_current_game_options->finish_countdown_started && g_current_game_options->finish_ticks_left == 0;
}

void sound_classes_fade_on_finish(void);

/* Counts down to the end of the game by a tick. With two seconds left, the sounds begin to fade out. */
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

/* Runs the countdown to a revert in a campaign: while all players are dead, or in a cooperative game in
   which the dead cannot come back, while any player is. At zero it asks the main loop to revert. */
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

/* Focuses the game on the cluster that holds a camera point of the scenario. NONE, or a point outside the
   map, ends the focus. */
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

/* Returns the cluster that the game focuses on, or NONE. For an object it is that of its outermost parent;
   the focus ends when the object is gone. */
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

/* Makes the random numbers of a campaign depend on the players: draws 4 to 10 of them for each player with
   input. How many depends on the signs of the yaw and pitch that the player faces. */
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

/* Limits how many fallen bodies move at once: with more than 8 players none may start. Else a body of type
   0 may start while fewer than three move, and one of type 1 while fewer than two do. */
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

/* Starts the script whose name is on the third line of d:\launch.txt, if there is such a file and script. */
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

void players_add_visible_clusters(dword *bits, bool local_only);
void bitset_or(dword const *a, dword const *b, dword *destination, long bit_count);
long camera_scripting_cluster_get(void);

/* No inlining from here on, to match the original's code. */
#pragma inline_depth(0)

/* Fills a mask of 16 dwords with the clusters that the players, or only the local ones, can see. On the
   main menu it is what the camera of the first local player sees; without a local player or a loaded map
   the original reads through a null pointer there. In a cutscene the clusters that the scripted camera sees
   are added. */
// @retail 0x138b30
void game_visible_clusters_get(dword *clusters, bool local_only, long unused)
{
	/* written this way to match the original's code */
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

bool ai_build_actor_cluster_mask(dword *mask, short count);

/* Finds out which clusters of the map are visible and which are active, and tells every subsystem about a
   change with the old and the new mask. Active are the visible clusters, those with actors, and those seen
   from the cluster that the game focuses on. */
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
