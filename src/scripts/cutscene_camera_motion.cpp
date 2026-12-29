// @flags /O2 /arch:SSE /Gr
/* Scripts place the camera at a scenario point, pan between points, play an animation or look through
   a unit's eyes. This file starts the first three modes and turns all four into commands for the camera
   observer. The observer moves the camera toward the commanded view over the specified blend time.
   camera_velocity_profile_new works out how a pan speeds up and slows down.
   The camera's cluster is the part of the level used to decide what it can see. This file finds it
   and requests resources for camera points and animation frames.
   Camera animations have 30 frames a second, and scripts give the time of a move in ticks of the same length.
   camera_scripting_view.cpp supplies the first-person unit and field of view controls.
   Start at camera_scripting_on_director_update, at the end. */

#include "object_kinds.h"
#include "projection_storage.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "animation_graph_lookups.h"
#include "game_time_conversion.h"
#include "animation_state.h"
#include "unit_animation_access.h"

#include "cutscene_camera_motion.h"
#include "cutscene_points.h"
#include "camera_lifecycle.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "vector_angle_and_perpendicular.h"
#include "euler_vector_conversion.h"
#include "vector_magnitudes.h"
#include "object_queries.h"
#include "unit_script_functions.h"
#include "camera_scripting_view.h"
#include "view_projection_and_weather.h"
#include "camera_modes.h"
#include "object_datum.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "camera_command.h"
#include "resource_requests.h"
#include "x87_round.h"
#include "camera_observer_motion.h"
#include "structure_cluster_portals.h"
#include "structure_cluster_lookup.h"
#include "structure_location.h"
#include "unit_cameras.h"
#include "view_limits.h"
#include "quaternion_and_segment_math.h"
#include "cutscene_state.h"
#include "value_limits.h"

#define k_camera_pan_minimum_twice_distance 0.001f
#define k_camera_point_initial_step_seconds 0.0001f

#include "slot_handler.h"

enum
{
	_camera_point_yaw = 0,
	_camera_point_pitch = 1,
	_camera_point_roll = 2
};

// Rounds a duration in seconds to the nearest game tick at the current tick rate.
static inline long camera_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

// Computes the cross product a x b, all of it before the first store. This order matches the original's code.
static inline void camera_cross3f(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = b->k * a->j - b->j * a->k;

	out->i = i;
	out->j = j;
	out->k = k;
}

// Builds a camera pan speed profile from times in seconds and start and end rates relative to peak speed.
// Supply nonnegative ramp times whose rounded tick counts fit together within the rounded duration.
// The function does not check these limits.
// Rates in the profile are fractions of the pan per game tick. Too few ticks or too little travel
// at unit peak speed returns false and leaves the profile invalid.
// @retail 0x16bd10
bool camera_velocity_profile_new(s_camera_velocity_profile *profile, real total_seconds, real acceleration_seconds,
	real deceleration_seconds, real start_rate, real end_rate)
{
	bool result = false;
	short total_ticks = (short)camera_seconds_to_ticks_round(total_seconds);
	short acceleration_ticks = (short)camera_seconds_to_ticks_round(acceleration_seconds);
	short deceleration_ticks = (short)camera_seconds_to_ticks_round(deceleration_seconds);

	profile->valid = false;
	if (total_ticks > 0)
	{
		real ramp_down_span = (real)deceleration_ticks;
		real ramp_up_span = (real)acceleration_ticks;

		// Twice the distance that the pan would cover at a peak rate of 1 per tick. A ramp averages halfway
		// between the peak and its start or end rate. From here on end_rate holds the end rate minus the peak.
		end_rate -= 1.0f;
		real twice_unscaled_distance = (start_rate - 1.0f) * ramp_up_span + (real)(total_ticks * 2) + ramp_down_span * end_rate;

		if (twice_unscaled_distance > k_camera_pan_minimum_twice_distance)
		{
			real peak_rate = 2.0f / twice_unscaled_distance;

			profile->peak_rate = peak_rate;
			profile->start_rate = peak_rate * start_rate;
			if (acceleration_ticks > 0)
			{
				profile->acceleration = (peak_rate - profile->start_rate) / (ramp_up_span * 2.0f);
			}
			else
			{
				profile->acceleration = 0.0f;
			}
			if (deceleration_ticks > 0)
			{
				profile->deceleration = peak_rate * end_rate / (ramp_down_span * 2.0f);
			}
			else
			{
				profile->deceleration = 0.0f;
			}
			result = true;
			profile->acceleration_ticks = acceleration_ticks;
			profile->deceleration_ticks = deceleration_ticks;
			profile->total_ticks = total_ticks;
			profile->valid = result;
		}
	}

	return result;
}

// Returns the fraction of the pan completed after the given number of game ticks, clamped to 0 through 1.
// Each stretch adds ticks * rate + ticks^2 * acceleration. The stored accelerations are already halved.
// An invalid profile counts as finished.
// @retail 0x16be50
real camera_velocity_profile_evaluate(s_camera_velocity_profile const *profile, long ticks)
{
	real result = 1.0f;

	if (profile->valid)
	{
		vector3f rates;
		vector3f accelerations;
		long acceleration_ticks;
		long hold_ticks;
		long deceleration_ticks;
		real ramp_up_time, hold_time, ramp_down_time;

		rates.i = profile->start_rate;
		rates.j = profile->peak_rate;
		rates.k = profile->peak_rate;
		accelerations.i = profile->acceleration;
		accelerations.j = 0.0f;
		accelerations.k = profile->deceleration;

		acceleration_ticks = PIN(ticks, 0, profile->acceleration_ticks);
		ramp_up_time = (real)acceleration_ticks;
		hold_ticks = PIN(ticks - profile->acceleration_ticks, 0,
			profile->total_ticks - profile->deceleration_ticks - profile->acceleration_ticks);
		hold_time = (real)hold_ticks;
		deceleration_ticks = PIN(ticks - (profile->total_ticks - profile->deceleration_ticks), 0,
			profile->deceleration_ticks);
		ramp_down_time = (real)deceleration_ticks;
		{
			vector3f times = { ramp_up_time, hold_time, ramp_down_time };
			vector3f squares = { ramp_up_time * ramp_up_time, hold_time * hold_time, ramp_down_time * ramp_down_time };
			result = dot3f(&squares, &accelerations) + dot3f(&times, &rates);
		}
		if (0.0f > result)
		{
			result = 0.0f;
		}
		else if (result > 1.0f)
		{
			result = 1.0f;
		}
	}

	return result;
}

// Starts the named camera animation at 30 frames per second if found.
// A unit supplies the clock only if it has a scripted base animation at the start. Otherwise game time does,
// even if the unit starts such an animation later.
// An optional cutscene flag places and orients the path.
// @retail 0x16bf70
void camera_scripting_start_animation(long animation_graph_index, long animation_name, long unit_index, short cutscene_flag_index)
{
	if (animation_graph_index != NONE)
	{
		s_animation_state state;

		state.initialize(animation_graph_index, NONE, true);
		c_animation_in_graph id = graph_tag_get(state.graph_tag_index)->animation_by_name(animation_name);
		if (id.index != NONE)
		{
			s_animation *animation = animation_graph_resolve_and_request(graph_tag_get(state.graph_tag_index), id);

			if (animation)
			{
				s_camera_scripting_storage *camera = g_camera_scripting_globals;

				camera->mode = _camera_scripting_mode_animation;
				camera->has_new_command = true;
				short frame_count = animation->frame_count;
				camera->animation.cutscene_flag_index = cutscene_flag_index;
				camera->animation.graph_tag_index = animation_graph_index;
				camera->animation.animation_name = animation_name;
				camera->animation.start_time = g_game_time_globals->game_time;
				camera->ticks = camera_seconds_to_ticks_round(
					((real)frame_count - 1.0f) * (1.0f / k_animation_frames_per_second));
				if (unit_index != NONE && object_try_get(unit_index, k_object_unit_mask) &&
					unit_has_scripted_base_animation(unit_index))
				{
					camera->object_index = unit_index;
				}
				else
				{
					camera->object_index = NONE;
				}
			}
		}
		state.channels_clear_partial();
	}
}

// Requests resources for the clusters visible from a cutscene camera point.
// @retail 0x16c0b0
void camera_scripting_point_request_resources(short camera_point_index)
{
	s_loaded_scenario *scenario = g_scenario;

	if (camera_point_index >= 0 && camera_point_index < scenario->camera_point_count)
	{
		s_cutscene_camera_point *point = &scenario->camera_points[camera_point_index];
		transform4x3f matrix;

		matrix4x3_from_euler_angles(point->orientation[_camera_point_yaw], point->orientation[_camera_point_pitch],
			point->orientation[_camera_point_roll], &matrix);
		matrix.position = point->position;
		camera_request_visible_resources(&matrix);
	}
}

// Moves the camera to a cutscene point over a time in thirtieths of a second.
// The point's type determines how it follows an object. Updates at once with a tiny time step.
// @retail 0x16c2f0
void camera_scripting_set_point(short camera_point_index, short ticks, long object_index)
{
	s_loaded_scenario *scenario = g_scenario;

	if (camera_point_index >= 0 && camera_point_index < scenario->camera_point_count)
	{
		s_cutscene_camera_point *point = &scenario->camera_points[camera_point_index];
		s_camera_scripting_storage *camera = g_camera_scripting_globals;
		real seconds;

		camera->mode = _camera_scripting_mode_point;
		camera->has_new_command = true;
		seconds = (real)ticks * k_seconds_per_script_tick;
		long point_type = point->type;
		s_camera_point_state *state = &camera->point;
		camera->point.type = (short)point_type;
		state->point_index = camera_point_index;
		camera->position = point->position;
		// The three angles are yaw, pitch and roll in the order the vector helper expects.
		angles_get_forward_and_up((vector3f const *)point->orientation, &camera->forward, &camera->up);
		camera->ticks = camera_seconds_to_ticks_round(seconds);
		if (object_index != NONE)
		{
			transform4x3f matrix;

			point_type = camera->point.type;
			// For movement alone or sideways movement, the position is an offset.
			// It turns once at placement. Sideways mode then follows only motion along the saved right axis.
			switch (point_type)
			{
			case _camera_point_moves_and_turns:
				break;
			case _camera_point_moves:
				object_get_root_matrix(object_index, &matrix);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->forward, &camera->forward);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->up, &camera->up);
				matrix4x3_turn_and_scale_vector(&matrix, (vector3f *)&camera->position, (vector3f *)&camera->position);
				break;
			case _camera_point_stays:
				object_get_root_matrix(object_index, &matrix);
				transform4x3f_apply_point(&matrix, &camera->position, &camera->position);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->forward, &camera->forward);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->up, &camera->up);
				object_index = NONE;
				break;
			case _camera_point_moves_sideways:
				object_get_root_matrix(object_index, &matrix);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->forward, &camera->forward);
				matrix4x3_turn_and_scale_vector(&matrix, &camera->up, &camera->up);
				matrix4x3_turn_and_scale_vector(&matrix, (vector3f *)&camera->position, (vector3f *)&camera->position);
			{
				/* The next vector after initial_object_position is camera->point.right.
				   The pointer step matches the original's code. */
				vector3f *initial_object_position = &camera->point.initial_object_position;
				vector3f *right;

				initial_object_position->xyz = matrix.position;
				right = initial_object_position + 1;
				vector3f const *up = &camera->up;
				vector3f const *forward = &camera->forward;
				camera_cross3f(forward, up, right);
				vector3f_normalize_get_length(right);
			}
				break;
			default:
				__assume(0);
			}
		}
		camera->object_index = object_index;
		camera_modes_update(0);
		// A small step lets the observer advance as soon as it accepts the command.
		camera_observer_update_all(k_camera_point_initial_step_seconds);
	}
}

// Pans at constant speed from the last stored point to another. A pan does not change camera->ticks,
// the time left for a point transition or animation.
// Times are in thirtieths of a second. Positive ticks require a valid destination.
// Zero or negative ticks pass straight to point mode.
// @retail 0x16c4f0
void camera_scripting_pan_to_point(short camera_point_index, short ticks)
{
	if (ticks > 0)
	{
		s_cutscene_camera_point *point = &g_scenario->camera_points[camera_point_index];
		s_camera_scripting_storage *camera = g_camera_scripting_globals;
		s_camera_pan_state *pan;
		transform4x3f matrix;
		matrix3x3 rotation;

		camera->mode = _camera_scripting_mode_pan;
		camera->has_new_command = true;
		pan = &camera->pan;
		pan->position = point->position;
		matrix4x3_from_euler_angles(point->orientation[_camera_point_yaw], point->orientation[_camera_point_pitch],
			point->orientation[_camera_point_roll], &matrix);
		rotation.forward = matrix.forward;
		rotation.up = matrix.up;
		rotation.left = matrix.left;
		quaternion_from_matrix3x3(&rotation, &pan->rotation);
		pan->start_time = g_game_time_globals->game_time;
		camera_velocity_profile_new(&pan->profile, (real)ticks * k_seconds_per_script_tick, 0.0f, 0.0f, 1.0f, 1.0f);
	}
	else
	{
		camera_scripting_set_point(camera_point_index, ticks, NONE);
	}
}

// Pans from one camera point to another. The speed changes evenly from start_rate to the peak, holds there, then
// changes evenly to end_rate. Both rates are relative to peak speed. All times are in thirtieths of a second.
// The camera first cuts to the first point, which clears camera->ticks, the time left for a point or animation.
// If that point is invalid, the stored view and camera->ticks stay as they are.
// If the speed profile is invalid, positive ticks retry with constant speed. If that profile also fails,
// the pan counts as finished. Positive ticks require a valid target.
// Zero or negative ticks pass to point mode at the target. An invalid target then leaves an invalid pan.
// @retail 0x16c5f0
void camera_scripting_pan_between_points(short camera_point_index, short target_point_index, short ticks, short acceleration_ticks,
	real start_rate, short deceleration_ticks, real end_rate)
{
	s_camera_scripting_storage *camera;

	camera_scripting_set_point(camera_point_index, 0, NONE);
	camera = g_camera_scripting_globals;
	/* Written this way to match the original's code. */
	*(volatile short *)&camera->mode = _camera_scripting_mode_pan;
	*(volatile bool *)&camera->has_new_command = true;
	if (camera_velocity_profile_new(&camera->pan.profile, (real)ticks * k_seconds_per_script_tick,
		(real)acceleration_ticks * k_seconds_per_script_tick,
		(real)deceleration_ticks * k_seconds_per_script_tick, start_rate, end_rate))
	{
		s_cutscene_camera_point *point = &g_scenario->camera_points[target_point_index];
		transform4x3f matrix;

		camera->mode = _camera_scripting_mode_pan;
		camera->has_new_command = true;
		s_camera_pan_state *pan = &camera->pan;

		pan->position = point->position;
		matrix4x3_from_euler_angles(point->orientation[_camera_point_yaw], point->orientation[_camera_point_pitch],
			point->orientation[_camera_point_roll], &matrix);
		quaternion_from_matrix3x3(&matrix.rotation, &pan->rotation);
		pan->start_time = g_game_time_globals->game_time;
	}
	else
	{
		camera_scripting_pan_to_point(target_point_index, ticks);
	}
}

// Returns the data of a tag, a resource of the map such as an object's definition or model.
static inline void *camera_tag_get(long tag_index)
{
	return g_tag_instances[tag_index & k_tag_index_mask].bytes;
}

// Requests resources visible at a camera animation frame, counted at 30 frames per second.
// The optional object transform applies first, followed by the optional cutscene flag transform.
// @retail 0x16c110
void camera_scripting_frame_request_resources(long animation_graph_index, long animation_name, long object_index, short cutscene_flag_index,
	long frame)
{
	if (animation_graph_index != NONE)
	{
		s_animation_state state;

		state.initialize(animation_graph_index, NONE, true);
		c_animation_in_graph animation_id = graph_tag_get(state.graph_tag_index)->animation_by_name(animation_name);
		if (animation_id.index != NONE)
		{
			transform4x3f matrix;
			transform4x3f transform;

			/* Read through a pointer to match the original's code. */
			long const *object_index_reference = &object_index;

			state.animation_matrix_get(animation_id, (real)frame * (1.0f / k_animation_frames_per_second), 0, &matrix);
			if (*object_index_reference != NONE)
			{
				s_object_common_datum *object = OBJECT_DATUM_AT(*object_index_reference);
				s_object_definition *object_definition = (s_object_definition *)camera_tag_get(object->definition_index);
				s_model_tag_view *model = (s_model_tag_view *)camera_tag_get(object_definition->model_tag_index);
				s_render_model_tag_view *render_model = (s_render_model_tag_view *)camera_tag_get(model->render_model_index);
				s_render_model_node *nodes = render_model->nodes;

				// The first node's matrix and the inverse of its model pose place the camera on the object.
				matrix4x3_concatenate((transform4x3f *)((byte *)object + object->node_matrices_offset),
					&nodes->inverse, &transform);
				matrix4x3_concatenate(&transform, &matrix, &matrix);
			}
			if (cutscene_flag_index != NONE)
			{
				s_cutscene_flag *flag = &g_scenario->cutscene_flags[cutscene_flag_index];
				vector3f forward;
				vector3f up;

				forward.i = (real)cos(flag->yaw) * (real)cos(flag->pitch);
				forward.j = (real)sin(flag->yaw) * (real)cos(flag->pitch);
				forward.k = (real)sin(flag->pitch);
				vector3f_get_up_for_forward(&forward, &up);
				matrix4x3_from_position_and_axes(&transform, &flag->position, &forward, &up);
				matrix4x3_concatenate(&transform, &matrix, &matrix);
			}
			camera_request_visible_resources(&matrix);
		}
		state.channels_clear_partial();
	}
}

// Returns how many seconds a unit is into its base animation, or zero for an empty channel.
static inline real camera_unit_animation_seconds(c_animation_channel const *unit_animation)
{
	real result = 0.0f;

	if (unit_animation->graph_tag_index != NONE && unit_animation->animation_id.index != NONE)
	{
		result = unit_animation->frame_position * (1.0f / k_animation_frames_per_second);
	}
	return result;
}

// Returns true and writes the camera matrix and sample time in seconds if the animation exists.
// Otherwise leaves both outputs unchanged. An out-of-bounds position becomes the origin
// before the optional cutscene flag transform applies.
// @retail 0x16cfa0
bool camera_scripting_animation_matrix_get(transform4x3f *matrix, real *seconds_out)
{
	bool result = false;
	s_camera_animation_state *camera_animation = &g_camera_scripting_globals->animation;
	s_animation_state state;

	state.initialize(camera_animation->graph_tag_index, NONE, true);
	c_animation_in_graph animation_id = graph_tag_get(state.graph_tag_index)->animation_by_name(camera_animation->animation_name);
	if (animation_id.index != NONE)
	{
		long unit_index;
		real seconds;
		transform4x3f animation_matrix;

		animation_graph_resolve_and_request(graph_tag_get(state.graph_tag_index), animation_id);
		unit_index = g_camera_scripting_globals->object_index;
		// Any scripted animation on the unit's base channel supplies the clock, even if it changes.
		if (unit_index != NONE && object_try_get(unit_index, k_object_unit_mask) &&
			unit_has_scripted_base_animation(unit_index))
		{
			s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
			c_animation_channel *unit_animation = &UNIT_ANIMATION_STATE(unit)->channels[_animation_channel_base];

			seconds = camera_unit_animation_seconds(unit_animation);
		}
		else
		{
			seconds = (real)(g_game_time_globals->game_time - camera_animation->start_time) * g_game_time_globals->seconds_per_tick;
		}
		*seconds_out = seconds;
		state.animation_matrix_get(animation_id, seconds, 0, &animation_matrix);
		if (!point3f_is_in_world_bounds(&animation_matrix.position))
		{
			animation_matrix.position = *g_real_math_origin3d;
		}
		// The cutscene flag turns the path and places it in the level.
		if (camera_animation->cutscene_flag_index != NONE)
		{
			s_cutscene_flag *flag = &g_scenario->cutscene_flags[camera_animation->cutscene_flag_index];
			vector3f forward;
			vector3f up;
			transform4x3f flag_matrix;

			forward.i = (real)cos(flag->yaw) * (real)cos(flag->pitch);
			forward.j = (real)sin(flag->yaw) * (real)cos(flag->pitch);
			forward.k = (real)sin(flag->pitch);
			vector3f_get_up_for_forward(&forward, &up);
			matrix4x3_from_position_and_axes(&flag_matrix, &flag->position, &forward, &up);
			matrix4x3_concatenate(&flag_matrix, &animation_matrix, &animation_matrix);
		}
		*matrix = animation_matrix;
		result = true;
	}
	state.channels_clear_partial();

	return result;
}

// Returns the cluster containing the point, or NONE outside the level.
static __forceinline long camera_cluster_from_point(point3f *point)
{
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, point);
	long result;

	if (leaf_index != NONE)
	{
		result = g_loaded_level_section->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Returns the scripted camera's cluster for visibility checks, or NONE if none is found.
// Point mode uses the stored position without the live object transform. A pan uses its destination.
// Animation and first-person modes use the view before blending and camera effects.
// @retail 0x16cee0
long camera_scripting_cluster_get(void)
{
	long mode = g_camera_scripting_globals->mode;
	s_camera_scripting_storage *camera = g_camera_scripting_globals;
	long result = NONE;

	switch (mode)
	{
	case _camera_scripting_mode_point:
		result = camera_cluster_from_point(&camera->position);
		break;
	case _camera_scripting_mode_pan:
		result = camera_cluster_from_point(&camera->pan.position);
		break;
	case _camera_scripting_mode_animation:
		{
			transform4x3f matrix;
			real seconds;

			if (camera_scripting_animation_matrix_get(&matrix, &seconds))
			{
				result = structure_leaf_cluster_get(bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &matrix.position));
			}
		}
		break;
	case _camera_scripting_mode_first_person:
		{
			long object_index = camera_scripting_get_first_person_unit();

			if (object_index != NONE)
			{
				point3f position;
				vector3f forward;

				camera_get_first_person_view(object_index, &position, &forward);
				result = structure_leaf_cluster_get(bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &position));
			}
		}
		break;
	}
	return result;
}

// Converts game ticks to seconds at the current tick rate.
PRIVATE inline real game_ticks_to_seconds(long ticks)
{
	real seconds = (real)ticks * g_game_time_globals->seconds_per_tick;

	return seconds;
}

// Builds the observer command for the scripted view. If a point still follows an object and that
// object is missing, the command leaves the view unset. The same applies to a missing first-person
// unit or named animation. Point transitions divide the blend time by game speed and use zero time
// at zero speed. Only a playing cutscene can override the default field of view.
// @retail 0x16c840
void __stdcall camera_scripting_on_director_update(
	long unused_camera_state, long unused_camera_input, s_observer_command *command)
{
	real time_scale = g_game_time_globals->scale;
	s_camera_scripting_storage *camera;
	real field_of_view;

	/* Reset the common blend timer. Point mode can supply a new time even during a pause.
	   A pause suspends blending and countdown. First-person mode clears both flags if it finds the unit. */
	command->flags = k_camera_command_resets_blend_flag;
	if (g_game_time_globals->active && g_game_time_globals->is_paused)
	{
		command->flags = k_camera_command_resets_blend_flag | k_camera_command_holds_blend_flag;
	}
	else
	{
		command->flags = k_camera_command_resets_blend_flag;
	}

	/* The view, by the mode. */
	camera = g_camera_scripting_globals;
	switch (camera->mode)
	{
	case _camera_scripting_mode_point:
		{
			long object_index = camera->object_index;

			if (object_index != NONE)
			{
				if (!object_try_get(object_index, NONE))
				{
					break;
				}
				// The point type decides which movements the camera follows.
				object_get_root_matrix(object_index, &command->object_matrix);
				switch (camera->point.type)
				{
				case _camera_point_moves_sideways:
					{
						plane3f plane;
						real length_squared;
						real t;

						command->object_matrix.forward = *g_real_math_forward3d;
						command->object_matrix.up = *g_real_math_up3d;
						command->object_matrix.left = *g_real_math_left3d;
						// Project the object's displacement since placement onto the saved sideways axis.
						plane.n = camera->point.right;
						plane.d = dot3f((vector3f *)&command->object_matrix.position, &plane.n);
						length_squared = dot3f(&plane.n, &camera->point.right);
						if (length_squared != 0.0f)
						{
							t = 0.0f - plane_distance_to_point(&plane, &camera->point.initial_object_position.xyz) / length_squared;
						}
						else
						{
							t = 0.0f;
						}
						vector3f_add_scaled(&camera->point.initial_object_position, &camera->point.right, t,
							(vector3f *)&command->object_matrix.position);
					}
					break;
				case _camera_point_moves:
					command->object_matrix.forward = *g_real_math_forward3d;
					command->object_matrix.up = *g_real_math_up3d;
					command->object_matrix.left = *g_real_math_left3d;
					break;
				}
				command->flags |= k_camera_command_uses_object_matrix_flag;
			}
			// Slower game speeds stretch the blend time in seconds. Zero speed gives zero time.
			command->timer = time_scale != 0.0f ? game_ticks_to_seconds(camera->ticks) / time_scale : 0.0f;
			command->forward = camera->forward;
			command->up = camera->up;
			if (camera->object_index != NONE)
			{
				real yaw = (real)atan2(command->forward.j, command->forward.i);
				real distance = dot3f((vector3f *)&camera->position, &command->forward);
				real sine;
				real cosine;
				vector3f offset;

				if (distance > 0.0f)
				{
					distance = 0.0f;
				}
				command->position = *g_real_math_origin3d;
				command->distance = 0.0f - distance;
				/* Turn the view about a pivot, the point on the line of sight nearest the origin of object_matrix.
				   If that point is behind the camera, the pivot is the camera position. distance is zero or negative
				   here. The offset, measured along the yaw, leads from the camera position to the pivot. The observer
				   then steps back along the view. At the requested pose a full step normally cancels the offset.
				   Near vertical, the observer can shrink the horizontal offset. A wall or distance limit can
				   shorten the step. Keep this order to match the original's code. */
				offset.i = 0.0f - command->forward.i * distance;
				offset.j = 0.0f - command->forward.j * distance;
				sine = (real)sin(yaw);
				real scaled_k = command->forward.k * distance;
				offset.k = 0.0f - scaled_k;
				cosine = (real)cos(yaw);
				command->offset.i = cosine * offset.i + sine * offset.j;
				command->offset.j = sine * offset.i - cosine * offset.j;
				command->offset.k = offset.k;
				command->object_index = camera->object_index;
			}
			else
			{
				command->object_index = NONE;
			}
			command->position = camera->position;
			command->flags |= k_camera_command_sets_view_flag;
		}
		break;
	case _camera_scripting_mode_pan:
		{
			// The same fraction controls both travel and turn during a pan.
			real t = camera_velocity_profile_evaluate(&camera->pan.profile, g_game_time_globals->game_time - camera->pan.start_time);
			quaternionf rotation;

			command->timer = 0.0f;
			t = PIN(t, 0.0f, 1.0f);
			{
				matrix3x3 matrix;

				quaternion_from_matrix3x3(matrix3x3_from_axes(&matrix, &camera->forward, &camera->up), &rotation);
			}
			quaternion_blend_spherical(&rotation, &camera->pan.rotation, &rotation, t);
			quaternion_unit_or_identity(&rotation);
			transform4x3f transform;

			matrix3x3_from_quaternion(&transform.rotation, &rotation);
			command->forward = transform.forward;
			command->up = transform.up;
			real fraction = PIN(t, 0.0f, 1.0f);
			camera = g_camera_scripting_globals;
			point3f *position = &command->position;
			position->x = camera->position.x * (1.0f - fraction) + camera->pan.position.x * fraction;
			position->y = camera->position.y * (1.0f - fraction) + camera->pan.position.y * fraction;
			position->z = camera->position.z * (1.0f - fraction) + camera->pan.position.z * fraction;
			command->flags |= k_camera_command_sets_view_flag;
		}
		break;
	case _camera_scripting_mode_animation:
		{
			// Follow the animated path even through walls.
			transform4x3f matrix;
			real seconds;

			if (camera_scripting_animation_matrix_get(&matrix, &seconds))
			{
				command->forward = matrix.forward;
				command->up = matrix.up;
				command->position = matrix.position;
				command->distance = 0.0f;
				command->timer = 0.0f;
				command->flags |= k_camera_command_sets_view_flag | k_camera_command_resets_blend_flag | k_camera_command_ignores_walls_flag;
				command->object_index = NONE;
			}
		}
		break;
	case _camera_scripting_mode_first_person:
		{
			// A vehicle seat can override the unit's view.
			long object_index = camera_scripting_get_first_person_unit();

			if (object_index != NONE)
			{
				camera_build_unit_first_person_command(object_index, command);
			}
		}
		break;
	}

	/* Blend to a nonzero scripted field of view during a cutscene. Otherwise use the default. */
	camera = g_camera_scripting_globals;
	field_of_view = g_camera_default_fov;
	camera->has_new_command = false;
	if (cutscene_is_playing() && camera->field_of_view.target != 0.0f)
	{
		if (camera->field_of_view.time >= camera->field_of_view.duration)
		{
			field_of_view = camera->field_of_view.target;
		}
		else
		{
			real t = camera->field_of_view.time / camera->field_of_view.duration;

			t = PIN(t, 0.0f, 1.0f);
			real start = camera->field_of_view.start;

			field_of_view = (camera->field_of_view.target - start) * t + start;
		}
	}
	command->field_of_view = field_of_view;
	command->channel_flags[_camera_channel_field_of_view] = k_camera_channel_has_own_timer_flag | k_camera_channel_resets_blend_flag;
	command->channel_timers[_camera_channel_field_of_view] = 0.0f;
	camera_command_make_valid(command);
}
