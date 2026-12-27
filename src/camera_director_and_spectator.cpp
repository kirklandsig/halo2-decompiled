// @flags /O2 /arch:SSE /Gr
/* Builds views for the director and spectator cameras. Start at camera_director_on_update and
   camera_spectator_on_update. The spectator watches a dead player or another target.
   The game never selects director control in camera_modes.cpp. The director can fly freely
   or follow a script. Its own camera mode stays set to free flight, so it never selects orbit. */

#include "angles.h"
#include "object_kinds.h"
#include "player_datum.h"
#include "unit_record.h"
#include "projection_storage.h"

#include "base_definitions.h"
#include "vector_angles.h"
#include "vector_products.h"
#include <xtl.h>
#include <math.h>
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "object_iterator.h"
#include "object_regions.h"
#include "effects.h"
#include "slot_handler.h"

#include "record_pool.h"
#include "view_limits.h"
#include "camera_free_and_orbit.h"
#include "camera_modes.h"
#include "camera_command.h"
#include "camera_director_and_spectator.h"
#include "game_loop.h"
#include "cutscene_camera_motion.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "vector_angle_and_perpendicular.h"
#include "camera_observer_motion.h"
#include "character_physics_walking.h"

/* Gives a view the yaw and pitch that face along a direction. */
static __forceinline void view_face_direction(s_camera_view_point *view, vector3f const *direction)
{
	view->yaw = (real)atan2(direction->j, direction->i);
	view->pitch = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

/* The views kept when the director changes cameras */
struct s_camera_saved_views
{
	s_camera_director_state free_view;
	dword unused_between_views;
	s_camera_director_state orbit_view;
	byte has_orbit_view;
};

void __stdcall camera_orbit_on_enter(s_camera_director_state *state);

s_camera_saved_views g_camera_orbit_saved_views;

/* The director's last position, forward and up vectors and field of view, or the observer's view
   during scripting. */
s_view_setup g_camera_director_last_view;
/* Free camera updates left before blending resumes. g_camera_director_snap_frames supplies the initial count. */
byte g_camera_free_snap_frames_remaining;
byte g_camera_director_start_initialized;
/* where the director starts, kept up to date with its last view */
s_camera_view_point g_camera_director_start_pose;
short g_camera_director_mode;
byte g_camera_director_snap_frames = 2;

void __stdcall camera_orbit_on_exit(s_camera_director_state *state);

/* What the director's camera does (g_camera_director_mode). Nothing in the game's code sets another mode than the
   first, so the camera flies freely. */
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
// scenario. Without a start location it uses the origin. For user zero it shares the position field
// with camera_free_set_reference_object.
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
		g_camera_director_primary_state = &state->position;
	if (g_camera_director_mode)
		g_camera_director_state_table[g_camera_director_mode].on_enter(state);
	g_camera_free_snap_frames_remaining = g_camera_director_snap_frames;
	memset(&g_camera_director_last_view, 0, sizeof(g_camera_director_last_view));
	g_camera_director_last_view.forward = *g_real_math_forward3d;
	g_camera_director_last_view.up = *g_real_math_up3d;
}

/* the object the camera keeps its point relative to (camera_free_and_orbit.cpp) */
extern long g_camera_free_reference_object;

// Builds the director's next command from the free, orbit or scripted camera. The observer
// (camera_observer_motion.cpp) turns such commands into the view on the screen. With scripting enabled and no active
// input, the director remembers the observer's last view for user zero. This requires a loaded level part.
// Active input during scripting copies that view's position and facing to user zero's director and requests a cut.
// @retail 0x23d090
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command)
{
	if (g_camera_director_scripting_enabled)
	{
		if (!((s_camera_update_input *)input)->is_active)
		{
			camera_scripting_on_director_update(0, (long)input, command);
			// The observer stores the view setup at the start of its larger view record.
			s_view_setup const *view = 0;
			if (g_scenario_loaded_structure != NONE)
				view = (s_view_setup const *)&g_camera_observer_cameras[0].view;
			// The observer applies this frame's command after the director runs.
			g_camera_director_last_view = *view;
			goto finished;
		}
		// The free camera shares the position at the start of user zero's director state.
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

// Returns true for a multiplayer match.
PRIVATE __forceinline bool camera_spectator_is_multiplayer(void)
{
	return g_current_game->game_type == _game_state_multiplayer;
}

// Returns the player in the slot named by the low half of the index. The identifier goes unchecked.
PRIVATE __forceinline s_player_datum *camera_spectator_get_player(long player_index)
{
	return PLAYER(g_player_records, player_index & k_record_pool_index_mask);
}

// Keeps the orbit view for the next time and copies the director's saved position and facing to the free camera.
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

/* Advances index to the next occupied slot and returns true if it finds one.
   Returns false at the end of the pool. */
PRIVATE __forceinline bool camera_spectator_has_next_slot(s_record_pool *players, long *index)
{
	++*index;
	if (*index >= 0 && *index < players->high_water_index)
	{
		long limit = players->high_water_index;
		dword *bits = players->bitmap;
		do
		{
			if (bits[*index >> k_record_pool_word_shift] & (1 << (*index & k_record_pool_bit_mask)))
				return true;
			++*index;
		} while (*index < limit);
	}
	return false;
}

/* Returns the next player of the pool, or NULL at the end. index receives the pool slot.
   full_player_index combines that slot with the player's identifier in the high half. */
PRIVATE __forceinline s_player_datum *camera_spectator_next_player_record(
	s_record_pool *players, long *index, long *full_player_index)
{
	if (!camera_spectator_has_next_slot(players, index) || *index == NONE)
		return NULL;
	s_player_datum *player = (s_player_datum *)(g_player_records->data + players->size * *index);
	*full_player_index = (player->identifier << k_record_pool_salt_shift) | *index;
	return player;
}

// Tells whether the player has a teammate in the game. A teammate counts even without a unit to watch.
// @retail 0x23dba0
bool camera_spectator_has_teammate(long player_index)
{
	s_record_pool *players = g_player_records;
	long team = PLAYER(players, player_index & k_record_pool_index_mask)->team;
	long index = NONE;
	bool result = false;

	long full_player_index;
	s_player_datum *player;
	while ((player = camera_spectator_next_player_record(players, &index, &full_player_index)) != NULL)
	{
		if (full_player_index != player_index && player->team == team)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Returns the full index of the next player to watch, or last_index if nobody qualifies. Skips player_index,
// who is the watcher, players without units and, if same_team is set, opponents. The first eligible player is the
// fallback. The first later one whose pool slot, the low 16 bits of the index, lies above that of last_index is
// taken instead. The fallback's own slot is not compared.
// @retail 0x23dc40
long camera_spectator_find_next_player(long player_index, long last_index, bool same_team)
{
	s_record_pool *players = g_player_records;
	long team;

	if (same_team)
		team = PLAYER(players, player_index & k_record_pool_index_mask)->team;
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
		long full_player_index = (player->identifier << k_record_pool_salt_shift) | index;
		if (full_player_index != player_index && player->unit_index != NONE && (!same_team || player->team == team))
		{
			if (result == NONE)
				result = full_player_index;
			else if ((full_player_index & k_record_pool_index_mask) > (last_index & k_record_pool_index_mask))
			{
				result = full_player_index;
				break;
			}
		}
	}

	if (result == NONE)
		result = last_index;
	return result;
}

// Returns the last scenery object that is attached to nothing and lies in a cluster (a region of the level),
// or NONE. Outside multiplayer the spectator uses it when the search for a unit to watch fails.
// @retail 0x23dd30
long camera_spectator_find_scenery(void)
{
	struct
	{
		s_object *object; // The iterator returns this view. The common object record also has the cluster.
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
		if (state.object->parent_index == NONE &&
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

// Picks a distance or angle between the two limits.
PRIVATE inline real camera_spectator_random_range(real minimum, real maximum)
{
	real random = random_next_real(&g_random_seeds->seed, 0, 0);
	return minimum + (maximum - minimum) * random;
}

// Starts the spectator at the local camera and picks its distance, yaw and pitch at random.
// It tries the watcher's current unit, then the previous unit. If the watcher has neither, it starts
// a target search. If suppress_auto_advance differs from NONE, neither the timeout nor a press of A
// changes the target until the next search. That search can happen during initialization.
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
	spectator->yaw = camera_spectator_random_range(0.f, k_radians_per_turn);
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

// Returns true when a multiplayer engine is present and the variant enables teams.
PRIVATE inline bool camera_spectator_is_team_game(s_current_game *options)
{
	bool result = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = TEST_FIELD_BIT(options->variant_flags.teams_enabled);
	return result;
}

// Searches for the next player to watch and restarts the timer even if the search fails.
// The search admits only teammates in a team game and, outside multiplayer, when the watcher has any.
// The camera blends to a different unit if it finds one. Otherwise it keeps the current target.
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

// Returns the local player's last view, or NULL if the index is NONE or no level part is loaded.
// The original makes a separate call to look up the player's view here.
__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long index);

/* The bit of s_biped_record::biped_flags for a fatal fall or a kill volume. */
enum { _biped_fatal_fall_checked_bit = 15 };

// Converts the spectator's yaw and pitch to the direction of the view.
PRIVATE __forceinline void camera_spectator_get_forward(s_camera_spectator_state const *spectator, vector3f *direction)
{
	real cosine = (real)cos(spectator->pitch);
	direction->i = (real)cos(spectator->yaw) * cosine;
	direction->j = (real)sin(spectator->yaw) * cosine;
	direction->k = (real)sin(spectator->pitch);
}

// Computes the cross product of a and b. The result can share storage with either input.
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

// Sets one command flag by bit number.
PRIVATE __forceinline void camera_spectator_set_command_flag(s_observer_command *command, long bit)
{
	command->flags |= (1u << bit);
}

/* Sets the blend flags and timer for one part of the view, such as position or distance.
   Each such part is a channel in e_camera_channel. */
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

// Returns true while the active game clock is paused.
PRIVATE __forceinline bool camera_game_time_is_paused(void)
{
	return g_game_time_globals->active && g_game_time_globals->is_paused;
}

// Returns the biped type mask for a biped and zero for any other object.
PRIVATE __forceinline dword camera_spectator_target_is_biped(s_object_common_datum const *object)
{
	return (1u << object->object_type) & (dword)k_object_biped_flag;
}

// Returns true if the biped has the flag for a fatal fall or a kill volume.
// The caller must first identify the object as a biped.
PRIVATE __forceinline bool camera_target_has_fall_flag(s_object_common_datum const *object)
{
	return (bool)(((dword)((s_biped_record const *)object)->biped_flags >> _biped_fatal_fall_checked_bit) & 1);
}

// Returns the position of the target's root node.
PRIVATE __forceinline point3f const *camera_spectator_get_root_position(long object_index)
{
	return &object_node_matrix(object_get(object_index), 0)->position;
}

/* Returns the last view, or NULL without a local user or a loaded structure. */
PRIVATE inline s_camera_observer_view *camera_spectator_get_observer_view(long local_index)
{
	s_camera_observer_view *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_camera_observer_state_view *observer = &g_camera_observer_cameras[local_index];
		result = &observer->view;
	}
	return result;
}

// Returns the previous up vector. The local user and a loaded level are required.
PRIVATE __forceinline vector3f camera_spectator_get_previous_up(long local_index)
{
	return camera_spectator_get_observer_view(local_index)->up;
}

// Returns the target if it still exists, accepting every object type.
PRIVATE __forceinline s_object *camera_spectator_get_target_object(long object_index)
{
	return object_try_get(object_index, NONE);
}

// Builds the spectator's view from a distance and decides when to change targets.
// The fall counter starts when the biped's fatal fall or kill volume flag is set.
// Once it reaches its limit, the camera looks at the target from the saved fall position.
// Each update that still finds a biped saves the previous camera position there.
// The target timer keeps running while the game is paused. During a pause only the A button
// can skip a target that is still there.
// @retail 0x23de50
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output)
{
	s_camera_spectator_state *spectator = (s_camera_spectator_state *)state;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_observer_command *command = output;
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
		// The common record gives the object type needed for the fall check.
		s_object_common_datum const *object =
			(s_object_common_datum const *)camera_spectator_get_target_object(spectator->target_object_index);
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
			s_input_state *gamepad = input_current_buttons_and_sticks_inlined(slot);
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
