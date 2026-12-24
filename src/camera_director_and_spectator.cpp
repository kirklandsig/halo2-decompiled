// @flags /O2 /arch:SSE /Gr
/* Two cameras: the director, which flies freely, circles the player or follows a script, and the spectator,
   which watches a dead player or somebody else. The file also holds the drawing of particle sprites (their
   shader pass, constants and quads), the texture for movie frames and a test for held gamepad buttons. */

#include "shader_cache.h"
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

__declspec(noinline) long bitmap_compute_total_size(short width, short height, short depth, short format, short alignment, long mipmap_count);

/* the texture format of the graphics device for each bitmap format, -1 where there is none */
PRIVATE const dword g_bink_frame_format_table[24] =
{
	31, 19, 27, 32, -1, -1, 17, -1, 16, 29, 30, 18,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 23, 23
};

typedef void *(__stdcall *texture_allocate_proc)(long size, long alignment);

// Allocates the memory of a movie frame, a multiple of 128 bytes, and fills in the texture header for it.
// Returns the header, or NULL when there is no header or no memory.
// @retail 0x23e340
D3DTexture *bink_create_frame_texture(long width, long height, short format,
	texture_allocate_proc allocate, long *size, void **data, D3DTexture *header)
{
	long bytes = bitmap_compute_total_size((short)width, (short)height, 1, format, 0x40, 0);
	long aligned = (-bytes & 0x7f) + bytes;
	D3DTexture *result = header;
	void *buffer = allocate(aligned, 0x80);
	if (header && buffer)
	{
		dword texture_format = g_bink_frame_format_table[format];
		header->Lock = 0;
		header->Size = (((((dword)width * 4) >> 6) - 1) << 24) | ((height - 1) << 12) | (width - 1);
		header->Format = (texture_format << 8) | 0x10029;
		header->Data = (dword)buffer & 0x0fffffff;
		header->Common = 0x40001;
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

/* where a camera is and which way it faces */
struct s_view_point
{
	point3f position;
	real yaw;
	real pitch;
};

/* the yaw and pitch that face along a direction */
static __forceinline void view_face_direction(s_view_point *view, vector3f const *direction)
{
	view->yaw = (real)atan2(direction->j, direction->i);
	view->pitch = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

struct s_view_state : s_view_point
{
	real roll;
	real field_of_view;
};

/* The views kept when the director changes cameras: state is the last free view and output the last orbit
   view, which is there when valid is set. */
struct s_view_globals
{
	s_view_state state;
	dword unknown1c;
	s_view_state output;
	byte valid;
};

struct s_player
{
	short identifier;
	byte unknown02[0x2a];
	long unit_index;
	byte last_object_index[0x90];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

struct s_object
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x14];
	short cluster_index;
};

void __stdcall camera_orbit_on_enter(s_view_state *state);
bool push_buffer_reserve(dword **out, long count);

s_view_globals g_camera_orbit_saved_views;

/* the view that the director showed last (0x54 bytes) */
struct s_director_camera
{
	point3f position;
	byte unknown0c[0x20 - 0xc];
	vector3f forward;
	vector3f up;
	real field_of_view;
	byte unknown3c[0x54 - 0x3c];
};

s_director_camera g_camera_director_last_view;
byte g_camera_free_snap_frames_remaining;
byte g_camera_director_start_initialized;
/* where the director starts, kept up to date with its last view */
s_view_point g_camera_director_start_pose;
short g_camera_director_mode;
byte g_camera_director_snap_ticks = 2;
extern real g_camera_default_fov;
extern point3f *g_camera_director_primary_state;
byte g_effect_sprite_constants_stale;
long g_effect_sprite_direction_slot = NONE, g_effect_sprite_blend_slot = NONE, g_effect_sprite_primary_uv_slot = NONE, g_effect_sprite_position_slot = NONE, g_effect_sprite_size_angle_slot = NONE, g_effect_sprite_quad_bounds_slot = NONE, g_effect_sprite_secondary_uv_slot = NONE, g_effect_sprite_color_slot = NONE;
byte g_effect_sprite_draw_enabled = 1;

void __stdcall camera_free_on_update(void *a, void *b, void *c);
void __stdcall camera_orbit_on_update(void *a, void *b, void *c);
void __stdcall camera_orbit_on_exit(s_view_state *state);

/* Mode 0 flies freely and mode 1 circles the player. Only orbit mode has callbacks to save the view
   on exit (set_state) and restore it on entry (report_state). The mode stays at 0 in this file. */
typedef void (__stdcall *camera_update_proc)(void *, void *, void *);
typedef void (__stdcall *camera_state_proc)(s_view_state *);

struct s_camera_state_procs
{
	camera_state_proc set_state;
	camera_state_proc report_state;
};

camera_update_proc const g_camera_director_update_table[2] =
{
	camera_free_on_update,
	camera_orbit_on_update
};

s_camera_state_procs const g_camera_director_state_table[2] =
{
	{ 0, 0 },
	{ camera_orbit_on_exit, camera_orbit_on_enter }
};

struct s_camera_start_location
{
	point3f position;
	real yaw;
};

struct s_camera_scenario_starts
{
	byte unknown00[0x100];
	long count;
	s_camera_start_location *points;
};

// Starts the director at the place where it was last or, the first time, at the first start location of the
// scenario. The view of the first local user becomes the one that is kept relative to an object: temporary is
// the index of the local user.
// @retail 0x23cea0
void camera_director_initialize(s_view_state *state, long temporary)
{
	if (!g_camera_director_start_initialized)
	{
		s_camera_scenario_starts *scenario = (s_camera_scenario_starts *)g_scenario;
		if (scenario->count && scenario->points)
		{
			s_camera_start_location const *start = scenario->points;
			g_camera_director_start_pose.position = start->position;
			g_camera_director_start_pose.yaw = start->yaw;
		}
		else
			memset(&g_camera_director_start_pose, 0, sizeof(g_camera_director_start_pose));
	}
	g_camera_director_start_initialized = 1;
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
	if (!temporary)
		g_camera_director_primary_state = (point3f *)state;
	if (g_camera_director_mode)
		g_camera_director_state_table[g_camera_director_mode].report_state(state);
	g_camera_free_snap_frames_remaining = g_camera_director_snap_ticks;
	memset(&g_camera_director_last_view, 0, sizeof(g_camera_director_last_view));
	g_camera_director_last_view.forward = *g_real_math_forward3d;
	g_camera_director_last_view.up = *g_real_math_up3d;
}

/* the object the camera keeps its point relative to (camera_free_and_orbit.cpp) */
extern long g_camera_free_reference_object;
void camera_free_set_reference_object(long object_index);

extern byte g_camera_director_scripting_enabled;
struct s_observer_command;
void __stdcall camera_scripting_on_director_update(long user_index, long unused, s_observer_command *command);

// With scripting enabled and input byte 4 clear, the director copies camera 0 after the script runs.
// It assumes a structure is loaded and dereferences start even if it is null. Active input restores
// the saved position and facing to the primary view and requests an immediate cut with flag mask 9.
// @retail 0x23d090
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command)
{
	if (g_camera_director_scripting_enabled)
	{
		if (!((byte *)input)[4])
		{
			camera_scripting_on_director_update(0, (long)input, command);
			s_director_camera const *start = 0;
			if (g_scenario_loaded_structure != NONE)
				start = (s_director_camera const *)&g_camera_observer_cameras[0].state;
			g_camera_director_last_view = *start;
			goto finished;
		}
		s_view_state *kept = (s_view_state *)g_camera_director_primary_state;
		kept->position = g_camera_director_last_view.position;
		view_face_direction(kept, &g_camera_director_last_view.forward);
		camera_free_set_reference_object(g_camera_free_reference_object);
		if (g_camera_director_mode)
			g_camera_director_state_table[g_camera_director_mode].report_state(kept);
	}
	g_camera_director_update_table[g_camera_director_mode](state, input, command);
	if (g_camera_director_scripting_enabled)
	{
		dword flags = *(dword *)command | 9;
		*(real *)((byte *)command + 0x88) = 0.f;
		*(dword *)command = flags;
	}
	g_camera_director_last_view.position = *(point3f *)state;
	g_camera_director_last_view.forward = *(vector3f *)((byte *)command + 0x2c);
	g_camera_director_last_view.up = *(vector3f *)((byte *)command + 0x38);
	g_camera_director_last_view.field_of_view = *(real *)((byte *)command + 0x28);
finished:
	g_camera_director_start_pose.position = g_camera_director_last_view.position;
	view_face_direction(&g_camera_director_start_pose, &g_camera_director_last_view.forward);
}

#define PLAYER(array, index) ((s_player *)((array)->data + sizeof(s_player) * (index)))

PRIVATE __forceinline bool camera_spectator_is_multiplayer(void)
{
	return g_current_game_options->state == 2;
}

PRIVATE __forceinline s_player *camera_spectator_get_player(long player_index)
{
	return PLAYER(g_player_records, player_index & 0xffff);
}

/* Keeps the orbit view for the next time and puts the free camera where the director looked from last. */
// @retail 0x23d8e0
void __stdcall camera_orbit_on_exit(s_view_state *state)
{
	s_view_globals *globals = &g_camera_orbit_saved_views;

	globals->output = *state;
	globals->valid = true;
	state->position = g_camera_director_last_view.position;
	view_face_direction(state, &g_camera_director_last_view.forward);
	camera_free_set_reference_object(g_camera_free_reference_object);
}

// Keeps the free view and returns to the last orbit view. Without one, the camera starts one unit from the
// player with the facing it has. In an orbit view position.y is the distance.
// @retail 0x23d970
void __stdcall camera_orbit_on_enter(s_view_state *state)
{
	g_camera_orbit_saved_views.state = *state;
	if (g_camera_orbit_saved_views.valid)
	{
		*state = g_camera_orbit_saved_views.output;
		return;
	}

	state->position.x = 0.f;
	state->position.y = 1.f;
	state->position.z = 0.f;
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
			if (bits[*index >> 5] & (1 << (*index & 0x1f)))
				return true;
			++*index;
		} while (*index < limit);
	}
	return false;
}

PRIVATE __forceinline s_player *camera_spectator_next_player_record(s_record_pool *players, long *index, long *datum)
{
	if (!camera_spectator_has_next_slot(players, index) || *index == NONE)
		return NULL;
	s_player *player = (s_player *)(g_player_records->data + players->size * *index);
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
	s_player *player;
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
		s_player *player = (s_player *)(players->data + players->size * index);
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
// multiplayer the spectator uses it when no player has a unit to watch.
// @retail 0x23dd30
long camera_spectator_find_scenery(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	long result = NONE;

	state.iterator.signature = 0x86868686;
	state.iterator.type_mask = 0x40;
	state.iterator.flags = 0;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		if (state.object->parent_index == NONE && state.object->cluster_index != NONE)
			result = state.iterator.object_index;
	}
	return result;
}

/* The state of the spectator camera. timer is the time left of the move to a new target and delay the time
   until the next target, in seconds. reset counts camera updates after the fall flag appears.
   At the tick count for 0.33 seconds, locked_position takes the previous camera position. */
struct s_observer_state
{
	point3f position;
	byte locked_position[0x18 - 0xc];
	real yaw;
	real pitch;
	real distance;
	real field_of_view;
	real timer;
	long player_index;
	long target_player_index;
	long target_unit_index;
	real delay;
	byte reset;
	char local_index;
};

void camera_spectator_advance_target(s_observer_state *observer);

PRIVATE inline real camera_spectator_random_range(real minimum, real maximum)
{
	real random = random_next_real(&g_random_seeds->seed, 0, 0);
	return minimum + (maximum - minimum) * random;
}

// Starts at the local camera and aims 27 to 63 degrees down, with a desired distance of 2 to 6 units.
// Watches the player's current or last unit. A non-NONE target suppresses the usual 3-second delay
// countdown (15 in multiplayer) until another target search resets it. It does not select a unit.
// @retail 0x23da00
void camera_spectator_initialize(s_observer_state *observer, long local_index, long target)
{
	point3f const *position = 0;
	if (local_index != NONE && g_scenario_loaded_structure != NONE)
		position = &g_camera_observer_cameras[local_index].state.position;
	observer->position = *position;
	observer->field_of_view = g_camera_default_fov;
	observer->distance = camera_spectator_random_range(2.f, 6.f);
	observer->yaw = camera_spectator_random_range(0.f, 6.2831855f);
	observer->pitch = (real)(-(double)camera_spectator_random_range(0.47123894f, 1.0995574f));
	observer->timer = 3.f;
	real delay = 3.f;
	if (target != NONE)
		delay = 3.402823466e+38f;
	else if (camera_spectator_is_multiplayer())
		delay = 15.f;
	observer->delay = delay;
	long player_index = NONE;
	if (local_index != NONE)
		player_index = g_local_player_assignments->entries[local_index];
	observer->player_index = player_index;
	observer->target_player_index = player_index;
	observer->target_unit_index = NONE;
	observer->reset = 0;
	observer->local_index = (char)local_index;
	if (player_index != NONE)
	{
		s_player *player = camera_spectator_get_player(player_index);
		if (player->unit_index != NONE)
			observer->target_unit_index = player->unit_index;
		else if (*(long *)player->last_object_index != NONE)
			observer->target_unit_index = *(long *)player->last_object_index;
		else
			camera_spectator_advance_target(observer);
	}
}

struct s_game_options_flags_view
{
	byte unknown00[0x184];
	byte teams_enabled : 1;
};

PRIVATE inline bool camera_spectator_is_team_game(s_game_options_view *options)
{
	bool result = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = TEST_FIELD_BIT(((s_game_options_flags_view *)options)->teams_enabled);
	return result;
}

// Goes on to the next player. Only teammates are watched in a team game and, outside multiplayer, when the
// player has any. A new target starts a move of three seconds.
// @retail 0x23dda0
void camera_spectator_advance_target(s_observer_state *observer)
{
	s_game_options_view *options = g_current_game_options;
	long unit_index = NONE;
	bool same_team;

	if (options->state == 2)
	{
		same_team = camera_spectator_is_team_game(options);
	}
	else
	{
		same_team = camera_spectator_has_teammate(observer->player_index);
	}

	observer->target_player_index = camera_spectator_find_next_player(observer->player_index, observer->target_player_index, same_team);
	if (observer->target_player_index != NONE)
		unit_index = camera_spectator_get_player(observer->target_player_index)->unit_index;

	real delay = 3.f;
	if (unit_index != observer->target_unit_index && unit_index != NONE)
	{
		observer->timer = delay;
		observer->target_unit_index = unit_index;
		observer->reset = false;
	}
	if (options->state == 2)
		delay = 15.f;
	observer->delay = delay;
}

s_object *object_try_get(long object_index, dword type_mask);
__declspec(noinline) s_player_state *camera_observer_player_get_view_state(long index);
real vector3f_normalize_get_length(vector3f *vector);
vector3f *vector3f_get_up_for_forward(vector3f const *vector, vector3f *out);
void camera_command_make_valid(s_observer_command *command);
void vector3f_cross_product(vector3f const *a, vector3f const *b, vector3f *result);

/* The view that a camera asks for: it looks along forward at position from the given distance. timer is the
   length of the move there in seconds, and modes and timers do the same for single parts of the view. */
struct s_camera_spectator_command
{
	dword flags;
	point3f position;
	vector3f offset;
	byte unknown1c[8];
	real distance;
	real field_of_view;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown50[0x88 - 0x50];
	real timer;
	byte modes[8];
	real timers[6];
};

struct s_camera_spectator_input
{
	byte unknown00[8];
	real dt;
};

PRIVATE __forceinline void camera_spectator_get_forward(s_observer_state const *observer, vector3f *direction)
{
#if GAME_BUILD
	double cosine = cos(observer->pitch); /* The PC keeps the original precision here. */
	direction->i = (real)(cos(observer->yaw) * cosine);
	direction->j = (real)(sin(observer->yaw) * cosine);
#else
	real cosine = (real)cos(observer->pitch);
	direction->i = (real)cos(observer->yaw) * cosine;
	direction->j = (real)sin(observer->yaw) * cosine;
#endif
	direction->k = (real)sin(observer->pitch);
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

PRIVATE __forceinline void camera_spectator_set_command_flag(s_camera_spectator_command *command, long bit)
{
	command->flags |= (1u << bit);
}

PRIVATE __forceinline void camera_spectator_set_channel(s_camera_spectator_command *command, long channel, byte mode, real timer)
{
	switch (channel)
	{
	case 0: command->timers[0] = timer; command->modes[0] = mode; break;
	case 1: command->timers[1] = timer; command->modes[1] = mode; break;
	case 2: command->timers[2] = timer; command->modes[2] = mode; break;
	case 3: command->timers[3] = timer; command->modes[3] = mode; break;
	case 4: command->timers[4] = timer; command->modes[4] = mode; break;
	case 5: command->timers[5] = timer; command->modes[5] = mode; break;
	}
}

PRIVATE __forceinline bool camera_game_time_is_paused(void)
{
	return g_game_time_globals->active && g_game_time_globals->is_paused;
}

PRIVATE __forceinline dword camera_spectator_target_is_biped(byte const *object)
{
	return (1u << object[0xaa]) & 1u;
}

PRIVATE __forceinline bool camera_target_has_fall_flag(byte const *object)
{
	return (bool)(((dword)*(word *)(object + 0x348) >> 15) & 1);
}

PRIVATE __forceinline point3f const *camera_spectator_get_root_position(long object_index)
{
	return &object_node_matrix(object_get(object_index), 0)->position;
}

PRIVATE inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_camera_observer_state_view *player = &g_camera_observer_cameras[local_index];
		result = &player->state;
	}
	return result;
}

PRIVATE __forceinline vector3f camera_spectator_get_previous_up(long local_index)
{
	return *(vector3f *)((byte *)local_player_state(local_index) + 0x2c);
}

PRIVATE __forceinline s_object *camera_spectator_get_target_object(long object_index)
{
	return object_try_get(object_index, -1);
}

// Starts a move half a unit from the target. Once the fall counter reaches its limit, the camera
// looks at the target from the previous view position. The delay expires even while paused, but only
// button 0 can advance then. It works when the delay is over a second below the usual starting value.
// @retail 0x23de50
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output)
{
	s_observer_state *observer = (s_observer_state *)state;
	s_camera_spectator_input *controls = (s_camera_spectator_input *)input;
	s_camera_spectator_command *command = (s_camera_spectator_command *)output;
	bool advance = false;
	if (observer->target_unit_index != NONE && !camera_spectator_get_target_object(observer->target_unit_index))
		observer->target_unit_index = NONE;
	if (observer->target_unit_index == NONE)
	{
		camera_spectator_advance_target(observer);
		if (observer->target_unit_index == NONE)
		{
			if (camera_spectator_is_multiplayer())
				camera_spectator_advance_target(observer);
			else
				observer->target_unit_index = camera_spectator_find_scenery();
		}
	}
	if (observer->target_unit_index != NONE)
	{
		byte *object = (byte *)camera_spectator_get_target_object(observer->target_unit_index);
		if (object)
		{
			command->position = *camera_spectator_get_root_position(observer->target_unit_index);
			if (camera_spectator_target_is_biped(object))
			{
				if (camera_target_has_fall_flag(object) || observer->reset > 0)
				{
					long maximum = real_to_long((real)(g_game_time_globals->ticks_per_second * 0.33f));
					if (observer->reset < maximum)
						observer->reset++;
				}
				if (observer->reset == real_to_long((real)(g_game_time_globals->ticks_per_second * 0.33f)))
					*(point3f *)observer->locked_position = camera_observer_player_get_view_state(observer->local_index)->position;
			}
		}
		else
		{
			observer->reset = 0;
			command->position = observer->position;
		}
	}
	else
		command->position = observer->position;
	if (observer->reset == real_to_long((real)(g_game_time_globals->ticks_per_second * 0.33f)))
	{
		vector3f previous_up = camera_spectator_get_previous_up(observer->local_index);
		vector3f direction;
		vector3d_from_points3d((point3f *)observer->locked_position, &command->position, &direction);
		command->distance = vector3f_normalize_get_length(&direction);
		command->forward = direction;
		vector3f right;
		cross3f(&previous_up, &command->forward, &right);
		camera_spectator_cross_product(&command->forward, &right, &command->up);
		vector3f_normalize_get_length(&command->up);
		command->field_of_view = observer->field_of_view;
		command->offset = *g_real_math_zero_vector3d;
		command->velocity = *g_real_math_zero_vector3d;
		command->flags = 0;
		camera_spectator_set_command_flag(command, 0);
		camera_spectator_set_command_flag(command, 3);
		camera_spectator_set_command_flag(command, 4);
		command->timer = 0.f;
	}
	else
	{
		command->distance = observer->distance;
		camera_spectator_get_forward(observer, &command->forward);
		vector3f_get_up_for_forward(&command->forward, &command->up);
		command->field_of_view = observer->field_of_view;
		command->offset = *g_real_math_zero_vector3d;
		command->velocity = *g_real_math_zero_vector3d;
		command->flags = 0;
		camera_spectator_set_command_flag(command, 0);
		command->timer = 0.f > observer->timer ? 0.f : observer->timer;
	}
	camera_spectator_set_channel(command, 0, 3, 0.f);
	if (observer->timer == 3.f)
	{
		command->distance = 0.5f;
		camera_spectator_set_channel(command, 3, 3, 0.f);
	}
	observer->timer -= controls->dt;
	observer->delay = 0.f > observer->delay - controls->dt ? 0.f : observer->delay - controls->dt;
	if (observer->player_index != NONE)
	{
		s_player *player = camera_spectator_get_player(observer->player_index);
		if (*(long *)((byte *)player + 0x24) != NONE)
		{
			short slot = (short)*(long *)((byte *)player + 0x24);
			s_input_state *gamepad = camera_get_gamepad_state(slot);
			if (gamepad && gamepad->values[0] == 1)
			{
				real delay = 3.f;
				if (camera_spectator_is_multiplayer())
					delay = 15.f;
				if (delay > observer->delay + 1.f)
					advance = true;
			}
		}
	}
	if ((0.f == observer->delay && !camera_game_time_is_paused()) || advance)
		camera_spectator_advance_target(observer);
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
bool input_is_button_down(long index)
{
	bool result = false;

	for (long i = 0; i != NONE; i = next_index(i, 3))
	{
		short slot = (short)i;
		s_input_state *state = camera_get_gamepad_state(slot);
		if (state && state->values[index])
			result = true;
	}
	return result;
}

// Refreshes the sprite vertex shader constants when marked stale. They hold the sine and
// cosine of 16 angles from 0 to 360 degrees, each with the difference to the next, from which the shader
// works out the rotation of a sprite, and the rotation of the view.
// @retail 0x23e460
void effect_sprite_upload_shader_constants(void)
{
	if (g_effect_sprite_constants_stale)
	{
		real constants[22][4] =
		{
			{ 53.f, 15.f, 0.f, 0.15915494f },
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
			{ (real)sin(6.2831855f), (real)cos(6.2831855f), 0.f, 0.f },
			{ g_frame_storage.rotation[0], g_frame_storage.rotation[3], g_frame_storage.rotation[6], 0.f },
			{ g_frame_storage.rotation[1], g_frame_storage.rotation[4], g_frame_storage.rotation[7], 0.f },
			{ g_frame_storage.rotation[2], g_frame_storage.rotation[5], g_frame_storage.rotation[8], 0.f },
			{ 1.f, 0.f, 0.99f, 42.f },
			{ 2.f, 3.051851e-05f, 1.f, 42.f }
		};

		for (long i = 1; i < 17; i++)
		{
			long next = (i == 16) ? 1 : i + 1;
			constants[i][2] = constants[next][0] - constants[i][0];
			constants[i][3] = constants[next][1] - constants[i][1];
		}

		D3DDevice_SetVertexShaderConstant(52, constants, 22);
		g_effect_sprite_constants_stale = 0;
	}
}

/* The call stays separate to match the original's code. */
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

struct s_shader_cache;
void shader_pass_set(long tag, long first, long second, long third, long fourth, real scale);
void texture_stages_apply(void);
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void vertex_streams_reset(void *state);
void __stdcall vertex_shader_apply(void *state);
void vertex_format_select_immediate(long format);

byte g_particle_sprite_pass_active;
byte g_effect_sprite_immediate_format_enabled = 1;

/* Sets up one shader pass of a particle tag for drawing its sprites, with the matrix that places them.
   Returns false when the pass has no vertex shader for the variant. */
// @retail 0x23ea80
bool particle_sprite_bind_shader_pass(long tag, transform4x3f const *matrix, long variant, long stage, long pass)
{
	bool result = false;
	dword kind = ((dword *)g_tag_instances)[(short)tag * 4];
	long const *reference;
	if (kind == 0x5052544d || kind == 0x70727433)
		reference = particle_get_tag_interface(tag)->particle_get_material_parameters();
	else
		reference = *(long const **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
	byte *groups = *(byte **)(g_tag_instances[*reference & 0xffff].bytes + 0x5c);
	long first = **(word **)(groups + 4) & 0x1ff;
	long second = (*(word **)(groups + 0xc))[first + stage] & 0x1ff;
	long shader_tag = *(long *)(*(byte **)(groups + 0x14) + (second + pass) * 10 + 4);
	byte *shader = *(byte **)(*(byte **)(g_tag_instances[shader_tag & 0xffff].bytes + 0x20) + 4);
	g_particle_sprite_pass_active = 1;
	g_render_state_cache[_render_state_stipple_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	real constants[12];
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
	D3DDevice_SetVertexShaderConstant(78, constants, 3);
	shader_pass_set(tag, 0, stage, pass, 0, 10000.0f);
	texture_stages_apply();
	long entry = variant + 7;
	long binding_tag = *(long *)(shader + 0x100);
	result = binding_tag != NONE &&
		(dword)entry < *(dword *)(g_tag_instances[binding_tag & 0xffff].bytes + 4) &&
		(dword)(*(long *)(*(byte **)(g_tag_instances[binding_tag & 0xffff].bytes + 8) + entry * 0x1c + 0xc) >> 4) > 0;
	if (result)
	{
		{
			vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, binding_tag, entry);
			if (g_effect_sprite_draw_enabled && g_effect_sprite_immediate_format_enabled)
				vertex_format_select_immediate(43);
			else
			{
				vertex_streams_reset(g_shader_storage.binding_cache);
				*(byte const **)(g_shader_storage.binding_cache + 0x8c) = g_vertex_stream_descriptor_table[42];
				if (*(byte const **)(g_shader_storage.binding_cache + 0xcc) != g_vertex_stream_descriptor_table[42])
					g_shader_storage.binding_cache[0x20c] = 1;
				vertex_shader_apply(g_shader_storage.binding_cache);
			}
			vertex_shader_apply(g_shader_storage.binding_cache);
			effect_sprite_upload_shader_constants();
			effect_sprite_set_attribute_slots();
		}
	}
	return result;
}

/* These functions write to the push buffer of the graphics device: values for a vertex input, and the start
   and the end of a list of vertices. */
static inline void push_vertex_data4f(dword *&push, long slot, real a, real b, real c, real d)
{
	push[0] = D3DPUSH_ENCODE(0x1a00 + slot * 16, 4);
	((real *)push)[1] = a;
	((real *)push)[2] = b;
	((real *)push)[3] = c;
	((real *)push)[4] = d;
	push += 5;
}

static inline void push_vertex_data2f(dword *&push, long slot, real a, real b)
{
	push[0] = D3DPUSH_ENCODE(0x1880 + slot * 8, 2);
	((real *)push)[1] = a;
	((real *)push)[2] = b;
	push += 3;
}

static inline void push_vertex_data4ub(dword *&push, long slot, dword value)
{
	push[0] = D3DPUSH_ENCODE(0x1940 + slot * 4, 1);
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

// Draws one sprite. a is its position, b its direction, c its size and d its rotation. e is the blend between
// two frames of the animation, whose texture coordinates are f and h, and g is the offset and size of the
// quad. The attributes hold for all four vertices, which only give the corners.
// @retail 0x23ed30
void effect_sprite_draw_quad(point3f *a, point3f *b, real c, real d, dword color, real e, real *f, real *h, real *g)
{
	dword *push;

	if (g_effect_sprite_draw_enabled && push_buffer_reserve(&push, 0x2e))
	{
		push_vertex_data4f(push, g_effect_sprite_direction_slot, b->x, b->y, b->z, 1.f);
		push_vertex_data2f(push, g_effect_sprite_blend_slot, e, 0.f);
		push_vertex_data4f(push, g_effect_sprite_position_slot, a->x, a->y, a->z, 1.f);
		push_vertex_data2f(push, g_effect_sprite_size_angle_slot, c, d);
		push_vertex_data4ub(push, g_effect_sprite_color_slot, color);
		push_vertex_data4f(push, g_effect_sprite_primary_uv_slot, f[0], f[1], f[2], f[3]);
		push_vertex_data4f(push, g_effect_sprite_quad_bounds_slot, g[0], g[1], g[2], g[3]);
		push_vertex_data4f(push, g_effect_sprite_secondary_uv_slot, h[0], h[1], h[2], h[3]);
		push_begin(push, 8, 8);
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
