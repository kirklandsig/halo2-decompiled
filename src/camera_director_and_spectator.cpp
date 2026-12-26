// @flags /O2 /arch:SSE /Gr
/* Two cameras: the director, which flies freely, circles the player or follows a script, and the spectator,
   which watches a dead player or somebody else. Start at camera_director_on_update and camera_spectator_on_update.
   The file also holds the drawing of particle sprites, the texture for movie frames and a test for held gamepad
   buttons. */

#include "tag_groups.h"
#include "object_kinds.h"
#include "shader_cache.h"
#include "geometry_materials.h"
#include "shader_pass_records.h"
#include "player_datum.h"
#include "unit_record.h"
#include "render_state_cache.h"
#include "projection_storage.h"

#include "base_definitions.h"
#include "vector_angles.h"
#include "vector_products.h"
#include "frame_storage.h"
#include <xtl.h>
#include <math.h>
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "object_iterator.h"
#include "effects.h"
#include "slot_handler.h"

#include "record_pool.h"
#include "push_buffer_reserve.h"
#include "view_limits.h"
#include "camera_free_and_orbit.h"
#include "camera_modes.h"
#include "camera_command.h"
#include "camera_director_and_spectator.h"
#include "game_loop.h"
#include "cutscene_camera_motion.h"
#include "object_queries.h"
#include "render_light_setup.h"
#include "vector_angle_and_perpendicular.h"
#include "camera_observer_motion.h"
#include "character_physics_walking.h"
#include "render_device.h"
#include "render_targets.h"
#include "bitmap_layout.h"

__declspec(noinline) long bitmap_compute_total_size(
	short width, short height, short depth, short format, short alignment, long mipmap_count);

/* The graphics device's format for each bitmap format, for textures whose rows lie one after the other. -1 where
   there is none. */
PRIVATE const dword g_bink_frame_format_table[24] =
{
	31, 19, 27, 32, -1, -1, 17, -1, 16, 29, 30, 18,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 23, 23
};

typedef void *(__stdcall *texture_allocate_proc)(long size, long alignment);

enum
{
	k_movie_frame_row_alignment = 0x40,
	k_movie_frame_memory_alignment = 0x80
};

enum
{
	k_texture_address_mask = 0x0fffffff
};

// Allocates the memory of a movie frame, a multiple of 128 bytes, and fills in the texture header for it. The header
// takes the rows to be 32-bit pixels. Returns NULL without memory or a header, but allocates even without a header.
// @retail 0x23e340
D3DTexture *bink_create_frame_texture(long width, long height, short format,
	texture_allocate_proc allocate, long *size, void **data, D3DTexture *header)
{
	long bytes = bitmap_compute_total_size((short)width, (short)height, 1, format, k_movie_frame_row_alignment, 0);
	long aligned = (-bytes & (k_movie_frame_memory_alignment - 1)) + bytes;
	D3DTexture *result = header;
	void *buffer = allocate(aligned, k_movie_frame_memory_alignment);
	if (header && buffer)
	{
		dword texture_format = g_bink_frame_format_table[format];
		header->Lock = 0;
		/* the length of a row in units of 64 bytes, the height and the width, each less one */
		header->Size = (((((dword)width * 4) >> 6) - 1) << 24) | ((height - 1) << 12) | (width - 1);
		header->Format = (texture_format << 8) | (dword)k_texture_format_linear_base;
		header->Data = (dword)buffer & (dword)k_texture_address_mask;
		header->Common = k_texture_header_common;
	}
	else
	{
		buffer = 0;
		result = 0;
	}
	*size = aligned;
	*data = buffer;
	return result;
}

/* the yaw and pitch that face along a direction */
static __forceinline void view_face_direction(s_camera_view_point *view, vector3f const *direction)
{
	view->yaw = (real)atan2(direction->j, direction->i);
	view->pitch = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

/* The views kept when the director changes cameras */
struct s_camera_saved_views
{
	s_camera_director_state free_view;
	dword unknown1c;
	s_camera_director_state orbit_view;
	byte has_orbit_view;
};

void __stdcall camera_orbit_on_enter(s_camera_director_state *state);

s_camera_saved_views g_camera_orbit_saved_views;

/* the last director state and view angles, or the observer's view during scripting */
s_view_setup g_camera_director_last_view;
/* Free camera updates left before blending resumes. g_camera_director_snap_frames supplies the initial count. */
byte g_camera_free_snap_frames_remaining;
byte g_camera_director_start_initialized;
/* where the director starts, kept up to date with its last view */
s_camera_view_point g_camera_director_start_pose;
short g_camera_director_mode;
byte g_camera_director_snap_frames = 2;
/* set by a new frame: the constants of the sprites' vertex shader must be sent again */
byte g_effect_sprite_constants_stale;
/* the vertex inputs of the attributes of a sprite (effect_sprite_set_attribute_slots) */
long g_effect_sprite_direction_slot = NONE,
	g_effect_sprite_blend_slot = NONE,
	g_effect_sprite_primary_uv_slot = NONE,
	g_effect_sprite_position_slot = NONE,
	g_effect_sprite_size_angle_slot = NONE,
	g_effect_sprite_quad_bounds_slot = NONE,
	g_effect_sprite_secondary_uv_slot = NONE,
	g_effect_sprite_color_slot = NONE;
byte g_effect_sprite_draw_enabled = 1;

void __stdcall camera_orbit_on_exit(s_camera_director_state *state);

/* What the director's camera does (g_camera_director_mode), which stays at the first in this file. */
enum
{
	_camera_director_mode_free = 0,
	_camera_director_mode_orbit,
	k_camera_director_mode_count
};

typedef void (__stdcall *camera_update_proc)(void *, void *, void *);
typedef void (__stdcall *camera_state_proc)(s_camera_director_state *);

struct s_camera_state_procs
{
	camera_state_proc on_leave;
	camera_state_proc on_enter;
};

camera_update_proc const g_camera_director_update_table[k_camera_director_mode_count] =
{
	camera_free_on_update,
	camera_orbit_on_update
};

/* Only the orbit camera has callbacks, which save the view on exit and restore it on entry. */
s_camera_state_procs const g_camera_director_state_table[k_camera_director_mode_count] =
{
	{ 0, 0 },
	{ camera_orbit_on_exit, camera_orbit_on_enter }
};

// Starts the director at the place where it was last or, the first time, at the first start location of the
// scenario. For local user zero it saves the state pointer that camera_free_set_reference_object uses.
// @retail 0x23cea0
void camera_director_initialize(s_camera_director_state *state, long local_user_index)
{
	if (!g_camera_director_start_initialized)
	{
		s_loaded_scenario *scenario = g_scenario;
		if (scenario->starting_location_count && scenario->starting_locations)
		{
			s_scenario_starting_location const *start = scenario->starting_locations;
			g_camera_director_start_pose.position = start->position;
			g_camera_director_start_pose.yaw = start->yaw;
		}
		else
			memset(&g_camera_director_start_pose, 0, sizeof(g_camera_director_start_pose));
	}
	g_camera_director_start_initialized = true;
	vector3f forward;
	direction_from_angles(&forward, g_camera_director_start_pose.yaw, g_camera_director_start_pose.pitch);
	state->position.y = 0.f;
	state->position.x = 0.f;
	state->yaw = 0.f;
	state->pitch = 0.f;
	state->roll = 0.f;
	state->field_of_view = g_camera_default_fov;
	state->position = g_camera_director_start_pose.position;
	view_face_direction(state, &forward);
	if (!local_user_index)
		g_camera_director_primary_state = (point3f *)state;
	if (g_camera_director_mode)
		g_camera_director_state_table[g_camera_director_mode].on_enter(state);
	g_camera_free_snap_frames_remaining = g_camera_director_snap_frames;
	memset(&g_camera_director_last_view, 0, sizeof(g_camera_director_last_view));
	g_camera_director_last_view.forward = *g_real_math_forward3d;
	g_camera_director_last_view.up = *g_real_math_up3d;
}

/* the object the camera keeps its point relative to (camera_free_and_orbit.cpp) */
extern long g_camera_free_reference_object;

// Gets the director's next command from the free, orbit or scripted camera. With scripting enabled and no active
// input, the director remembers the observer's last view for user zero. This requires a loaded level part.
// Active input during scripting restores user zero's director state from that view and requests a cut.
// @retail 0x23d090
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command)
{
	if (g_camera_director_scripting_enabled)
	{
		if (!((s_camera_update_input *)input)->is_active)
		{
			camera_scripting_on_director_update(0, (long)input, command);
			s_view_setup const *view = 0;
			if (g_scenario_loaded_structure != NONE)
				view = (s_view_setup const *)&g_camera_observer_cameras[0].view;
			// The observer applies this frame's command after the director runs.
			g_camera_director_last_view = *view;
			goto finished;
		}
		s_camera_director_state *kept = (s_camera_director_state *)g_camera_director_primary_state;
		kept->position = g_camera_director_last_view.position;
		view_face_direction(kept, &g_camera_director_last_view.forward);
		camera_free_set_reference_object(g_camera_free_reference_object);
		if (g_camera_director_mode)
			g_camera_director_state_table[g_camera_director_mode].on_enter(kept);
	}
	g_camera_director_update_table[g_camera_director_mode](state, input, command);
	if (g_camera_director_scripting_enabled)
	{
		dword flags = command->flags | (k_camera_command_sets_view_flag | k_camera_command_resets_blend_flag);
		command->timer = 0.f;
		command->flags = flags;
	}
	g_camera_director_last_view.position = ((s_camera_director_state *)state)->position;
	g_camera_director_last_view.forward = command->forward;
	g_camera_director_last_view.up = command->up;
	g_camera_director_last_view.field_of_view = command->field_of_view;
finished:
	g_camera_director_start_pose.position = g_camera_director_last_view.position;
	view_face_direction(&g_camera_director_start_pose, &g_camera_director_last_view.forward);
}

#define PLAYER(array, index) ((s_player_datum *)((array)->data + sizeof(s_player_datum) * (index)))

PRIVATE __forceinline bool camera_spectator_is_multiplayer(void)
{
	return g_current_game->game_type == _game_state_multiplayer;
}

PRIVATE __forceinline s_player_datum *camera_spectator_get_player(long player_index)
{
	return PLAYER(g_player_records, player_index & 0xffff);
}

/* Keeps the orbit view for the next time and copies the director's saved position and facing to the free camera. */
// @retail 0x23d8e0
void __stdcall camera_orbit_on_exit(s_camera_director_state *state)
{
	s_camera_saved_views *views = &g_camera_orbit_saved_views;

	views->orbit_view = *state;
	views->has_orbit_view = true;
	state->position = g_camera_director_last_view.position;
	view_face_direction(state, &g_camera_director_last_view.forward);
	camera_free_set_reference_object(g_camera_free_reference_object);
}

// Keeps the free view and returns to the last orbit view. Without one, the camera starts one unit from the
// player with the director's last saved facing.
// @retail 0x23d970
void __stdcall camera_orbit_on_enter(s_camera_director_state *state)
{
	g_camera_orbit_saved_views.free_view = *state;
	if (g_camera_orbit_saved_views.has_orbit_view)
	{
		*state = g_camera_orbit_saved_views.orbit_view;
		return;
	}

	state->unused_x = 0.f;
	state->distance = 1.f;
	state->unused_z = 0.f;
	view_face_direction(state, &g_camera_director_last_view.forward);
}

/* Advances index to the next occupied slot and returns false at the end of the pool. */
PRIVATE __forceinline bool camera_spectator_has_next_slot(s_record_pool *players, long *index)
{
	++*index;
	if (*index >= 0 && *index < players->high_water_index)
	{
		long limit = players->high_water_index;
		dword *bits = players->bitmap;
		do
		{
			if (bits[*index >> 5] & (1 << (*index & 31)))
				return true;
			++*index;
		} while (*index < limit);
	}
	return false;
}

/* The next player of the pool, with the index in the pool and the datum index, or NULL at the end. */
PRIVATE __forceinline s_player_datum *camera_spectator_next_player_record(
	s_record_pool *players, long *index, long *datum)
{
	if (!camera_spectator_has_next_slot(players, index) || *index == NONE)
		return NULL;
	s_player_datum *player = (s_player_datum *)(g_player_records->data + players->size * *index);
	*datum = (player->identifier << 16) | *index;
	return player;
}

// A teammate counts even if that player has no unit to watch.
// @retail 0x23dba0
bool camera_spectator_has_teammate(long player_index)
{
	s_record_pool *players = g_player_records;
	long team = PLAYER(players, player_index & 0xffff)->team;
	long index = NONE;
	bool result = false;

	long datum;
	s_player_datum *player;
	while ((player = camera_spectator_next_player_record(players, &index, &datum)) != NULL)
	{
		if (datum != player_index && player->team == team)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Skips player_index, players without units and, if same_team is set, opponents. The first eligible
// player is the fallback. Only later candidates are tested for a slot above the low 16 bits of last_index.
// If nobody qualifies, the spectator keeps last_index.
// @retail 0x23dc40
long camera_spectator_find_next_player(long player_index, long last_index, bool same_team)
{
	s_record_pool *players = g_player_records;
	long team;

	if (same_team)
		team = PLAYER(players, player_index & 0xffff)->team;
	else
		team = NONE;
	long result = NONE;
	long index = NONE;

	for (;;)
	{
		if (!camera_spectator_has_next_slot(players, &index))
			break;
		if (index == NONE)
			break;
		s_player_datum *player = (s_player_datum *)(players->data + players->size * index);
		long datum = (player->identifier << 16) | index;
		if (datum != player_index && player->unit_index != NONE && (!same_team || player->team == team))
		{
			if (result == NONE)
				result = datum;
			else if ((datum & 0xffff) > (last_index & 0xffff))
			{
				result = datum;
				break;
			}
		}
	}

	if (result == NONE)
		result = last_index;
	return result;
}

// Returns the last scenery object that is attached to nothing and lies in a cluster, or NONE. Outside
// multiplayer the spectator uses it when the search for a unit to watch fails.
// @retail 0x23dd30
long camera_spectator_find_scenery(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	long result = NONE;

	state.iterator.signature = k_object_iterator_signature;
	state.iterator.type_mask = k_object_scenery_flag;
	state.iterator.flags = 0;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		if (((s_object_common_datum *)state.object)->parent_index == NONE &&
			((s_object_common_datum *)state.object)->location.cluster_index != NONE)
			result = state.iterator.object_index;
	}
	return result;
}

/* A new target is shown for so long before the spectator goes to the next one. */
#define k_spectator_seconds_per_target 3.f
#define k_spectator_multiplayer_seconds_per_target 15.f

/* A new press of A can skip once the time left is over a second below the usual time per target. */
#define k_spectator_skip_wait_seconds 1.f

/* This much time left prevents both automatic advance and a skip with A. */
#define k_spectator_never k_real_max

#define k_two_pi_radians 6.2831855f

/* The move to a new target takes this long and starts this far from it. */
#define k_spectator_blend_seconds 3.f
#define k_spectator_start_distance 0.5f

/* Converted to game ticks, but counted in camera updates from the first sign of a fatal fall. */
#define k_spectator_fall_seconds 0.33f

/* The spectator aims 27 to 63 degrees down. Its chosen distance after the blend is 2 to 6 units. */
#define k_spectator_least_pitch 0.47123894f
#define k_spectator_greatest_pitch 1.0995574f
#define k_spectator_least_distance 2.f
#define k_spectator_greatest_distance 6.f

void camera_spectator_advance_target(s_camera_spectator_state *spectator);

PRIVATE inline real camera_spectator_random_range(real minimum, real maximum)
{
	real random = random_next_real(&g_random_seeds->seed, 0, 0);
	return minimum + (maximum - minimum) * random;
}

// Starts the spectator where the local camera is, and picks at random from where it looks at its target. A value
// other than NONE disables both the timeout and a skip with A until the next search.
// @retail 0x23da00
void camera_spectator_initialize(s_camera_spectator_state *spectator, long local_index, long suppress_auto_advance)
{
	point3f const *position = 0;
	if (local_index != NONE && g_scenario_loaded_structure != NONE)
		position = &g_camera_observer_cameras[local_index].view.position;
	// A missing local index or unloaded structure leaves position null here, as in the original.
	spectator->position = *position;
	spectator->field_of_view = g_camera_default_fov;
	spectator->distance = camera_spectator_random_range(k_spectator_least_distance, k_spectator_greatest_distance);
	spectator->yaw = camera_spectator_random_range(0.f, k_two_pi_radians);
	spectator->pitch =
		(real)(-(double)camera_spectator_random_range(k_spectator_least_pitch, k_spectator_greatest_pitch));
	spectator->blend_seconds = k_spectator_blend_seconds;
	real delay = k_spectator_seconds_per_target;
	if (suppress_auto_advance != NONE)
		delay = k_spectator_never;
	else if (camera_spectator_is_multiplayer())
		delay = k_spectator_multiplayer_seconds_per_target;
	spectator->target_seconds = delay;
	long player_index = NONE;
	if (local_index != NONE)
		player_index = g_local_player_assignments->entries[local_index];
	spectator->player_index = player_index;
	spectator->target_player_index = player_index;
	spectator->target_object_index = NONE;
	spectator->fall_updates = 0;
	spectator->local_index = (char)local_index;
	if (player_index != NONE)
	{
		s_player_datum *player = camera_spectator_get_player(player_index);
		if (player->unit_index != NONE)
			spectator->target_object_index = player->unit_index;
		else if (player->previous_unit_index != NONE)
			spectator->target_object_index = player->previous_unit_index;
		else
			camera_spectator_advance_target(spectator);
	}
}

/* The rules of the game as the spectator reads them */
struct s_game_options_flags_view
{
	byte unknown00[0x184];
	byte teams_enabled : 1;
};

PRIVATE inline bool camera_spectator_is_team_game(s_current_game *options)
{
	bool result = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = TEST_FIELD_BIT(((s_game_options_flags_view *)options)->teams_enabled);
	return result;
}

// Goes on to the next player. Only teammates are watched in a team game and, outside multiplayer, when the
// player has any. The move to a new target takes some time.
// @retail 0x23dda0
void camera_spectator_advance_target(s_camera_spectator_state *spectator)
{
	s_current_game *options = g_current_game;
	long unit_index = NONE;
	bool same_team;

	if (options->game_type == _game_state_multiplayer)
	{
		same_team = camera_spectator_is_team_game(options);
	}
	else
	{
		same_team = camera_spectator_has_teammate(spectator->player_index);
	}

	spectator->target_player_index =
		camera_spectator_find_next_player(spectator->player_index, spectator->target_player_index, same_team);
	if (spectator->target_player_index != NONE)
		unit_index = camera_spectator_get_player(spectator->target_player_index)->unit_index;

	real delay = k_spectator_seconds_per_target;
	if (unit_index != spectator->target_object_index && unit_index != NONE)
	{
		// The normal target delay doubles as the blend time, even in multiplayer.
		spectator->blend_seconds = delay;
		spectator->target_object_index = unit_index;
		spectator->fall_updates = 0;
	}
	if (options->game_type == _game_state_multiplayer)
		delay = k_spectator_multiplayer_seconds_per_target;
	spectator->target_seconds = delay;
}

__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long index);

/* The bit of s_biped_record::biped_flags for a fatal fall or a kill volume. */
enum { _biped_fatal_fall_checked_bit = 15 };

PRIVATE __forceinline void camera_spectator_get_forward(s_camera_spectator_state const *spectator, vector3f *direction)
{
#if GAME_BUILD
	double cosine = cos(spectator->pitch); /* The PC keeps the original precision here. */
	direction->i = (real)(cos(spectator->yaw) * cosine);
	direction->j = (real)(sin(spectator->yaw) * cosine);
#else
	real cosine = (real)cos(spectator->pitch);
	direction->i = (real)cos(spectator->yaw) * cosine;
	direction->j = (real)sin(spectator->yaw) * cosine;
#endif
	direction->k = (real)sin(spectator->pitch);
}

PRIVATE __forceinline void camera_spectator_cross_product(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j;
	k -= a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;
	result->i = i;
	result->j = j;
	result->k = k;
}

PRIVATE __forceinline s_input_state *camera_get_gamepad_state(short slot)
{
	s_input_state *result = NULL;
	if (g_input_globals.gamepads[slot])
	{
		if (g_input_globals.suppressed)
			result = &g_input_globals.suppressed_gamepad_state;
		else
			result = &g_input_globals.gamepad_states[slot];
	}
	return result;
}

PRIVATE __forceinline void camera_spectator_set_command_flag(s_observer_command *command, long bit)
{
	command->flags |= (1u << bit);
}

/* Gives a channel of the camera (e_camera_channel) a time of its own. */
PRIVATE __forceinline void camera_spectator_set_channel(
	s_observer_command *command, long channel, byte flags, real timer)
{
	switch (channel)
	{
	case _camera_channel_position:
		command->channel_timers[_camera_channel_position] = timer;
		command->channel_flags[_camera_channel_position] = flags;
		break;
	case _camera_channel_offset:
		command->channel_timers[_camera_channel_offset] = timer;
		command->channel_flags[_camera_channel_offset] = flags;
		break;
	case _camera_channel_screen_shift:
		command->channel_timers[_camera_channel_screen_shift] = timer;
		command->channel_flags[_camera_channel_screen_shift] = flags;
		break;
	case _camera_channel_distance:
		command->channel_timers[_camera_channel_distance] = timer;
		command->channel_flags[_camera_channel_distance] = flags;
		break;
	case _camera_channel_field_of_view:
		command->channel_timers[_camera_channel_field_of_view] = timer;
		command->channel_flags[_camera_channel_field_of_view] = flags;
		break;
	case _camera_channel_orientation:
		command->channel_timers[_camera_channel_orientation] = timer;
		command->channel_flags[_camera_channel_orientation] = flags;
		break;
	}
}

PRIVATE __forceinline bool camera_game_time_is_paused(void)
{
	return g_game_time_globals->active && g_game_time_globals->is_paused;
}

PRIVATE __forceinline dword camera_spectator_target_is_biped(byte const *object)
{
	return (1u << ((s_object_common_datum const *)object)->object_type) & (dword)k_object_biped_flag;
}

PRIVATE __forceinline bool camera_target_has_fall_flag(byte const *object)
{
	return (bool)(((dword)((s_biped_record *)object)->biped_flags >> _biped_fatal_fall_checked_bit) & 1);
}

PRIVATE __forceinline point3f const *camera_spectator_get_root_position(long object_index)
{
	return &object_node_matrix(object_get(object_index), 0)->position;
}

PRIVATE inline s_camera_observer_view *local_player_state(long local_index)
{
	s_camera_observer_view *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_camera_observer_state_view *player = &g_camera_observer_cameras[local_index];
		result = &player->view;
	}
	return result;
}

PRIVATE __forceinline vector3f camera_spectator_get_previous_up(long local_index)
{
	return *(vector3f *)((byte *)local_player_state(local_index) + offsetof(s_view_setup, up));
}

PRIVATE __forceinline s_object *camera_spectator_get_target_object(long object_index)
{
	return object_try_get(object_index, NONE);
}

// Shows a target from a distance and moves on to the next one after a while. Once a falling target has fallen
// for long enough, the camera stays where it is and looks after it. The delay expires even while the game is
// paused, but only the A button can skip a target that is still there.
// @retail 0x23de50
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output)
{
	s_camera_spectator_state *spectator = (s_camera_spectator_state *)state;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_observer_command *command = (s_observer_command *)output;
	bool advance = false;

	/* The target. Outside multiplayer the spectator looks for scenery if it finds no unit. */
	if (spectator->target_object_index != NONE && !camera_spectator_get_target_object(spectator->target_object_index))
		spectator->target_object_index = NONE;
	if (spectator->target_object_index == NONE)
	{
		camera_spectator_advance_target(spectator);
		if (spectator->target_object_index == NONE)
		{
			if (camera_spectator_is_multiplayer())
				camera_spectator_advance_target(spectator);
			else
				spectator->target_object_index = camera_spectator_find_scenery();
		}
	}

	/* Where the target is, and how many updates have passed since the fall flag was seen. */
	if (spectator->target_object_index != NONE)
	{
		byte *object = (byte *)camera_spectator_get_target_object(spectator->target_object_index);
		if (object)
		{
			command->position = *camera_spectator_get_root_position(spectator->target_object_index);
			if (camera_spectator_target_is_biped(object))
			{
				if (camera_target_has_fall_flag(object) || spectator->fall_updates > 0)
				{
					long maximum = real_to_long(
						(real)(g_game_time_globals->ticks_per_second * k_spectator_fall_seconds));
					if (spectator->fall_updates < maximum)
						spectator->fall_updates++;
				}
				if (spectator->fall_updates ==
					real_to_long((real)(g_game_time_globals->ticks_per_second * k_spectator_fall_seconds)))
					spectator->fall_position = camera_observer_player_get_view_state(spectator->local_index)->position;
			}
		}
		else
		{
			spectator->fall_updates = 0;
			command->position = spectator->position;
		}
	}
	else
		command->position = spectator->position;

	/* The view: from the last place after a fall, or else from the spectator's angles. */
	if (spectator->fall_updates == real_to_long((real)(g_game_time_globals->ticks_per_second * k_spectator_fall_seconds)))
	{
		vector3f previous_up = camera_spectator_get_previous_up(spectator->local_index);
		vector3f direction;
		vector3d_from_points3d(&spectator->fall_position, &command->position, &direction);
		command->distance = vector3f_normalize_get_length(&direction);
		command->forward = direction;
		vector3f left;
		cross3f(&previous_up, &command->forward, &left);
		camera_spectator_cross_product(&command->forward, &left, &command->up);
		vector3f_normalize_get_length(&command->up);
		command->field_of_view = spectator->field_of_view;
		command->offset = *g_real_math_zero_vector3d;
		command->velocity = *g_real_math_zero_vector3d;
		command->flags = 0;
		camera_spectator_set_command_flag(command, _camera_command_sets_view_bit);
		camera_spectator_set_command_flag(command, _camera_command_resets_blend_bit);
		camera_spectator_set_command_flag(command, _camera_command_ignores_walls_bit);
		command->timer = 0.f;
	}
	else
	{
		command->distance = spectator->distance;
		camera_spectator_get_forward(spectator, &command->forward);
		vector3f_get_up_for_forward(&command->forward, &command->up);
		command->field_of_view = spectator->field_of_view;
		command->offset = *g_real_math_zero_vector3d;
		command->velocity = *g_real_math_zero_vector3d;
		command->flags = 0;
		camera_spectator_set_command_flag(command, _camera_command_sets_view_bit);
		command->timer = 0.f > spectator->blend_seconds ? 0.f : spectator->blend_seconds;
	}

	/* Cut to the target's position. Start close to a new target and blend back to the chosen distance. */
	camera_spectator_set_channel(command, _camera_channel_position,
		k_camera_channel_has_own_timer_flag | k_camera_channel_resets_blend_flag, 0.f);
	if (spectator->blend_seconds == k_spectator_blend_seconds)
	{
		command->distance = k_spectator_start_distance;
		camera_spectator_set_channel(command, _camera_channel_distance,
			k_camera_channel_has_own_timer_flag | k_camera_channel_resets_blend_flag, 0.f);
	}

	/* Move on when the time is up or the player asks for it. */
	spectator->blend_seconds -= controls->elapsed_seconds;
	spectator->target_seconds = 0.f > spectator->target_seconds - controls->elapsed_seconds ? 0.f :
		spectator->target_seconds - controls->elapsed_seconds;
	if (spectator->player_index != NONE)
	{
		s_player_datum *player = camera_spectator_get_player(spectator->player_index);
		if (player->controller_index != NONE)
		{
			short slot = (short)player->controller_index;
			s_input_state *gamepad = camera_get_gamepad_state(slot);
			/* the frames for which the button has been down: this is the first */
			if (gamepad && gamepad->values[_gamepad_button_a] == 1)
			{
				real delay = k_spectator_seconds_per_target;
				if (camera_spectator_is_multiplayer())
					delay = k_spectator_multiplayer_seconds_per_target;
				if (delay > spectator->target_seconds + k_spectator_skip_wait_seconds)
					advance = true;
			}
		}
	}
	if ((0.f == spectator->target_seconds && !camera_game_time_is_paused()) || advance)
		camera_spectator_advance_target(spectator);
	camera_command_make_valid(output);
}

static inline long next_index(long index, long maximum)
{
	long result = NONE;
	if (index >= 0 && index < maximum)
		result = index + 1;
	return result;
}

// Tells whether a button is held down on any of the four gamepads.
// @retail 0x23e400
bool input_is_button_down(long button_index)
{
	bool result = false;

	for (long i = 0; i != NONE; i = next_index(i, k_maximum_gamepads - 1))
	{
		short slot = (short)i;
		s_input_state *state = camera_get_gamepad_state(slot);
		if (state && state->values[button_index])
			result = true;
	}
	return result;
}

/* The vertex shader of the sprites takes its constants from this register on: how to find an angle in the table,
   then the table of angles, the rotation of the view in three rows, and two rows of numbers for the program. */
enum
{
	k_sprite_constants_register = 52,
	k_sprite_angle_row = 1,
	k_sprite_angle_count = 16,
	k_sprite_constant_row_count = 22
};

#define k_one_over_two_pi 0.15915494f
#define k_one_over_greatest_short 3.051851e-05f

// Refreshes the sprite vertex shader constants when marked stale. They hold the sine and cosine of an angle
// every 24 degrees from 0 to 360, each with the difference to the next, from which the shader works out the
// rotation of a sprite, and the rotation of the view.
// @retail 0x23e460
void effect_sprite_upload_shader_constants(void)
{
	if (g_effect_sprite_constants_stale)
	{
		real constants[k_sprite_constant_row_count][4] =
		{
			/* the register of the first angle, and the steps between the angles */
			{ 53.f, 15.f, 0.f, k_one_over_two_pi },
			{ (real)sin(0.f), (real)cos(0.f), 0.f, 0.f },
			{ (real)sin(0.41887903f), (real)cos(0.41887903f), 0.f, 0.f },
			{ (real)sin(0.83775806f), (real)cos(0.83775806f), 0.f, 0.f },
			{ (real)sin(1.2566371f), (real)cos(1.2566371f), 0.f, 0.f },
			{ (real)sin(1.6755161f), (real)cos(1.6755161f), 0.f, 0.f },
			{ (real)sin(2.0943952f), (real)cos(2.0943952f), 0.f, 0.f },
			{ (real)sin(2.5132742f), (real)cos(2.5132742f), 0.f, 0.f },
			{ (real)sin(2.9321532f), (real)cos(2.9321532f), 0.f, 0.f },
			{ (real)sin(3.3510323f), (real)cos(3.3510323f), 0.f, 0.f },
			{ (real)sin(3.7699113f), (real)cos(3.7699113f), 0.f, 0.f },
			{ (real)sin(4.1887903f), (real)cos(4.1887903f), 0.f, 0.f },
			{ (real)sin(4.6076694f), (real)cos(4.6076694f), 0.f, 0.f },
			{ (real)sin(5.0265484f), (real)cos(5.0265484f), 0.f, 0.f },
			{ (real)sin(5.4454274f), (real)cos(5.4454274f), 0.f, 0.f },
			{ (real)sin(5.8643064f), (real)cos(5.8643064f), 0.f, 0.f },
			{ (real)sin(k_two_pi_radians), (real)cos(k_two_pi_radians), 0.f, 0.f },
			{ g_frame_storage.rotation[0], g_frame_storage.rotation[3], g_frame_storage.rotation[6], 0.f },
			{ g_frame_storage.rotation[1], g_frame_storage.rotation[4], g_frame_storage.rotation[7], 0.f },
			{ g_frame_storage.rotation[2], g_frame_storage.rotation[5], g_frame_storage.rotation[8], 0.f },
			{ 1.f, 0.f, 0.99f, 42.f },
			{ 2.f, k_one_over_greatest_short, 1.f, 42.f }
		};

		for (long i = k_sprite_angle_row; i < k_sprite_angle_row + k_sprite_angle_count; i++)
		{
			long next = (i == k_sprite_angle_count) ? k_sprite_angle_row : i + 1;
			constants[i][2] = constants[next][0] - constants[i][0];
			constants[i][3] = constants[next][1] - constants[i][1];
		}

		D3DDevice_SetVertexShaderConstant(k_sprite_constants_register, constants, k_sprite_constant_row_count);
		g_effect_sprite_constants_stale = false;
	}
}

/* The original calls this function and does not put it in line. */
__declspec(noinline) void effect_sprite_set_attribute_slots(void);

// Sets the vertex inputs that the attributes of sprites and beams go to.
// @retail 0x23ecd0
void effect_sprite_set_attribute_slots(void)
{
	g_effect_sprite_direction_slot = 1;
	g_effect_sprite_blend_slot = 2;
	g_effect_sprite_primary_uv_slot = 3;
	g_effect_sprite_position_slot = 4;
	g_effect_sprite_size_angle_slot = 5;
	g_effect_sprite_quad_bounds_slot = 6;
	g_effect_sprite_secondary_uv_slot = 7;
	g_effect_sprite_color_slot = 8;
}

/* set when binding a sprite pass, even if the vertex shader is missing */
byte g_particle_sprite_pass_active;
byte g_effect_sprite_immediate_format_enabled = 1;

/* The first entry of a range in the tables of a shader, in the low nine bits of its word */
#define SHADER_RANGE_FIRST(range) ((range) & 0x1ff)

enum
{
	/* rows of g_vertex_stream_descriptor_table: how the inputs of a sprite's vertices come */
	k_sprite_vertex_layout = 42,
	k_sprite_immediate_vertex_layout = 43,

	/* where a vertex shader has the matrix that places what it draws, one row for each axis of the world */
	k_placement_matrix_register = 78,
	k_placement_matrix_row_count = 3
};

/* The scale on the screen at which a material has all of its detail */
#define k_shader_scale_for_full_detail 10000.0f

/* Sets up one shader pass of a particle tag for drawing its sprites, with the matrix that places them.
   Returns false when the variant lacks a vertex shader, leaving the sprite pass marked active. */
// @retail 0x23ea80
bool particle_sprite_bind_shader_pass(long tag, transform4x3f const *matrix, long variant, long stage, long pass)
{
	bool result = false;
	dword kind = ((dword *)g_tag_instances)[(short)tag * 4];
	long const *reference;
	if (kind == _tag_code_particle_model || kind == _tag_code_particle)
		reference = particle_get_tag_interface(tag)->shader_reference();
	else
		reference = &((s_material_shader *)g_tag_instances[tag & 0xffff].bytes)->data->template_index;
	s_shader_pass_tables *tables = ((s_material_shader_template *)g_tag_instances[*reference & 0xffff].bytes)->tables;
	long first_stage = SHADER_RANGE_FIRST(tables->groups->stage_range);
	long first_pass = SHADER_RANGE_FIRST(tables->stage_ranges[first_stage + stage]);
	long shader_tag = ((s_shader_pass_entry const *)((byte *)tables->passes +
		(first_pass + pass) * (long)sizeof(s_shader_pass_entry)))->pass_tag;
	/* the first variant of the pass */
	s_shader_pass_program_view *shader =
		((s_shader_pass_tag *)g_tag_instances[shader_tag & 0xffff].bytes)->definition->variants;
	g_particle_sprite_pass_active = true;
	g_render_state_cache[_render_state_stipple_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);

	/* the matrix */
	real constants[k_placement_matrix_row_count * 4];
	constants[0] = matrix->forward.i;
	constants[1] = matrix->left.i;
	constants[2] = matrix->up.i;
	constants[3] = matrix->position.x;
	constants[4] = matrix->forward.j;
	constants[5] = matrix->left.j;
	constants[6] = matrix->up.j;
	constants[7] = matrix->position.y;
	constants[8] = matrix->forward.k;
	constants[9] = matrix->left.k;
	constants[10] = matrix->up.k;
	constants[11] = matrix->position.z;
	D3DDevice_SetVertexShaderConstant(k_placement_matrix_register, constants, k_placement_matrix_row_count);
	shader_pass_set(tag, 0, stage, pass, 0, k_shader_scale_for_full_detail);
	texture_stages_apply();

	/* the vertex shader, if it has a program for the variant */
	long entry = variant + _vertex_shader_variant_quad;
	long vertex_shader_tag = shader->program;
	result = vertex_shader_tag != NONE &&
		(dword)entry < ((s_shader_tag *)g_tag_instances[vertex_shader_tag & 0xffff].bytes)->entry_count &&
		(dword)(((s_shader_tag *)g_tag_instances[vertex_shader_tag & 0xffff].bytes)->entries[entry].byte_count >> 4) > 0;
	if (result)
	{
		vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, vertex_shader_tag, entry);
		if (g_effect_sprite_draw_enabled && g_effect_sprite_immediate_format_enabled)
			vertex_format_select_immediate(k_sprite_immediate_vertex_layout);
		else
		{
			s_shader_cache *cache = (s_shader_cache *)g_shader_storage.binding_cache;
			vertex_streams_reset(g_shader_storage.binding_cache);
			cache->wanted[0] = g_vertex_stream_descriptor_table[k_sprite_vertex_layout];
			if (cache->current[0] != g_vertex_stream_descriptor_table[k_sprite_vertex_layout])
				cache->descriptors_changed = true;
			vertex_shader_apply(g_shader_storage.binding_cache);
		}
		vertex_shader_apply(g_shader_storage.binding_cache);
		effect_sprite_upload_shader_constants();
		effect_sprite_set_attribute_slots();
	}
	return result;
}

/* The device's commands that set a vertex input, for input 0. Those of the others follow. */
enum
{
	k_push_two_reals = 0x1880,
	k_push_four_bytes = 0x1940,
	k_push_four_reals = 0x1a00
};

/* These functions write to the push buffer of the graphics device: values for a vertex input (the reals x, y, z
   and w), and the start and the end of a list of vertices. */
static inline void push_vertex_data4f(dword *&push, long slot, real x, real y, real z, real w)
{
	push[0] = D3DPUSH_ENCODE(k_push_four_reals + slot * 16, 4);
	((real *)push)[1] = x;
	((real *)push)[2] = y;
	((real *)push)[3] = z;
	((real *)push)[4] = w;
	push += 5;
}

static inline void push_vertex_data2f(dword *&push, long slot, real x, real y)
{
	push[0] = D3DPUSH_ENCODE(k_push_two_reals + slot * 8, 2);
	((real *)push)[1] = x;
	((real *)push)[2] = y;
	push += 3;
}

static inline void push_vertex_data4ub(dword *&push, long slot, dword value)
{
	push[0] = D3DPUSH_ENCODE(k_push_four_bytes + slot * 4, 1);
	push[1] = value;
	push += 2;
}

static inline void push_begin(dword *&push, dword primitive, dword count)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = primitive;
	push[2] = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY, count) | D3DPUSH_NOINCREMENT_FLAG;
	push += 3;
}

static inline void push_end(dword *&push)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	push += 2;
}

/* what effect_sprite_draw_quad writes: five inputs of four numbers, two of two, a color and the list of corners */
enum { k_sprite_quad_dword_count = 5 * 5 + 2 * 3 + 2 + 13 };

// Draws one sprite. Its four corners share all attributes, among them two sets of texture coordinates, one for
// each of two frames, and frame_blend between them.
// @retail 0x23ed30
void effect_sprite_draw_quad(point3f const *position, vector3f const *direction, real size, real angle, dword color,
	real frame_blend, real *primary_texture_bounds, real *secondary_texture_bounds, real *quad_bounds)
{
	dword *push;

	if (g_effect_sprite_draw_enabled && push_buffer_reserve(&push, k_sprite_quad_dword_count))
	{
		push_vertex_data4f(push, g_effect_sprite_direction_slot, direction->i, direction->j, direction->k, 1.f);
		push_vertex_data2f(push, g_effect_sprite_blend_slot, frame_blend, 0.f);
		push_vertex_data4f(push, g_effect_sprite_position_slot, position->x, position->y, position->z, 1.f);
		push_vertex_data2f(push, g_effect_sprite_size_angle_slot, size, angle);
		push_vertex_data4ub(push, g_effect_sprite_color_slot, color);
		push_vertex_data4f(push, g_effect_sprite_primary_uv_slot, primary_texture_bounds[0],
			primary_texture_bounds[1], primary_texture_bounds[2], primary_texture_bounds[3]);
		push_vertex_data4f(push, g_effect_sprite_quad_bounds_slot, quad_bounds[0],
			quad_bounds[1], quad_bounds[2], quad_bounds[3]);
		push_vertex_data4f(push, g_effect_sprite_secondary_uv_slot, secondary_texture_bounds[0],
			secondary_texture_bounds[1], secondary_texture_bounds[2], secondary_texture_bounds[3]);

		/* the corners, each as a pair of shorts from 0 to 1 and an unused word */
		push_begin(push, D3DPT_QUADLIST, 8);
		*push++ = 0;
		*push++ = 0;
		*push++ = 1;
		*push++ = 0;
		*push++ = 0x10001;
		*push++ = 0;
		*push++ = 0x10000;
		*push++ = 0;
		push_end(push);
		D3DDevice_EndPush(push);
	}
}
