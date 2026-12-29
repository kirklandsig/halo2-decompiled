// @flags /O2 /arch:SSE /Gr
/* Builds first person and following camera commands for the observer and supplies unit views for
   aim assistance. The following camera moves along a track around the unit or its vehicle as the
   player looks up and down. Start at camera_apply_player_look and camera_follow_update near the end. */

#include "object_kinds.h"
#include "camera_command.h"
#include "object_tag_definitions.h"
#include "player_control_gamepad_input.h"
#include "player_datum.h"
#include "bitstream_vectors.h"
#include "object_script_values.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_angles.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"
#include "unit_cameras.h"
#include "object_queries.h"
#include "unit_eye_position.h"
#include "vector_angle_and_perpendicular.h"
#include "simulation_entity_create.h"
#include "matrix4x3.h"
#include "camera_observer_motion.h"
#include "view_limits.h"
#include "vocalization_selection.h"
#include "unit_object_type.h"
#include "player_control_view.h"
#include "local_player_lookup.h"

enum
{
	_marker_vehicle_camera = 0xf0000db,
	_camera_track_default = 0,
	_camera_track_alternate = 1,
	k_camera_cubic_key_count = 4
};

#define k_camera_track_time_tolerance 0.001f
#define k_camera_fov_blend_seconds 0.18f
#define k_camera_follow_blend_seconds 0.5f
#define k_camera_look_blend_seconds 0.4f
#define k_camera_pitch_limit 1.5707964f

#define CAMERA_SEATS(definition) ((s_unit_seat_definition *)(definition)->unit.seats.address)

// Returns the camera settings of the unit's following view, for aim assistance.
// A vehicle seat supplies them if it hides the rider, allows steering or uses third person.
// Otherwise the unit supplies its own settings. The player's following camera uses
// player_control_get_camera, which takes the seat's settings whenever the unit has a seat.
// @retail 0x23c270
s_unit_definition_camera *camera_get_follow_view_settings(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_tag_instance *tags = g_tag_instances;
	s_unit_definition_camera *camera = NULL;

	if (unit->parent_index != NONE)
	{
		s_object_common_datum *vehicle = (s_object_common_datum *)object_try_get(unit->parent_index, k_object_vehicle_flag);

		if (vehicle)
		{
			s_unit_definition *definition = (s_unit_definition *)tags[vehicle->definition_index & k_tag_index_mask].bytes;
			s_unit_seat_definition *seat = &CAMERA_SEATS(definition)[unit->parent_seat_index];

			if (TEST_FIELD_BIT(seat->flags.can_steer) || TEST_FIELD_BIT(seat->flag_bits & k_seat_hide_rider) ||
				TEST_FIELD_BIT(seat->flags.uses_third_person_camera))
			{
				camera = &seat->camera_settings;
			}
		}
	}
	if (!camera)
	{
		camera = &((s_unit_definition *)tags[unit->definition_index & k_tag_index_mask].bytes)->unit.camera_settings;
	}
	return camera;
}

/* Converts a direction from vehicle coordinates to world coordinates. */
PRIVATE __forceinline void camera_direction_to_world(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	result->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	result->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	result->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

/* Converts a direction from world coordinates to vehicle coordinates. */
PRIVATE __forceinline void camera_direction_to_vehicle(transform4x3f const *matrix, vector3f *direction)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	direction->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
	direction->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
	direction->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
}

/* Builds a first person camera command that looks along forward from the unit's eye. A vehicle seat that requests
   _marker_vehicle_camera uses its position and orientation if found. Other vehicle seats derive up in vehicle
   coordinates so the view leans with the vehicle. Without a unit the command sets no view. */
// @retail 0x23bd70
void camera_build_first_person_command(long unit_index, vector3f const *forward, s_observer_command *command)
{
	command->timer = 0.f;
	command->flags = 0;
	command->offset = *g_real_math_zero_vector3d;
	command->distance = 0.f;
	command->forward = *forward;
	command->field_of_view = g_camera_default_fov;
	vector3f_get_up_for_forward(&command->forward, &command->up);
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		unit_get_eye_position(unit_index, &command->position);
		object_root_read_velocities(unit_index, &command->velocity, 0);
		long parent_index = unit->parent_index;
		if (parent_index != NONE)
		{
			s_object_common_datum *parent = (s_object_common_datum *)object_try_get(parent_index, k_object_vehicle_flag);
			if (parent)
			{
				s_unit_definition *definition = (s_unit_definition *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
				if (TEST_FIELD_BIT(CAMERA_SEATS(definition)[unit->parent_seat_index].flags.uses_camera_marker))
				{
					s_object_marker marker;
					if (object_find_markers(parent_index, _marker_vehicle_camera, &marker, 1, false))
					{
						command->position = marker.matrix.position;
						command->forward = marker.matrix.forward;
						command->up = marker.matrix.up;
					}
				}
				else
				{
					point3f position;
					transform4x3f matrix;
					object_get_world_position(parent_index, &position);
					matrix4x3_from_position_and_axes(&matrix, &position, &parent->forward, &parent->up);
					camera_direction_to_vehicle(&matrix, &command->forward);
					vector3f_get_up_for_forward(&command->forward, &command->up);
					camera_direction_to_world(&matrix, &command->forward, &command->forward);
					camera_direction_to_world(&matrix, &command->up, &command->up);
				}
			}
		}
		command->flags = k_camera_command_sets_view_flag;
	}
	camera_command_make_valid(command);
}

/* Writes the unit's eye position to position and its aim direction to forward. If the seat requests
   _marker_vehicle_camera and the vehicle has that marker, both outputs come from the marker. */
// @retail 0x23bc90
void camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	unit_get_eye_position(unit_index, position);
	*forward = unit->aim_direction;

	long parent_index = unit->parent_index;
	if (parent_index != NONE)
	{
		s_object_common_datum *vehicle = (s_object_common_datum *)object_try_get(parent_index, k_object_vehicle_flag);

		if (vehicle)
		{
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;

			if (TEST_FIELD_BIT(CAMERA_SEATS(definition)[unit->parent_seat_index].flags.uses_camera_marker))
			{
				s_object_marker marker;

				if (object_find_markers(parent_index, _marker_vehicle_camera, &marker, 1, false))
				{
					*position = marker.matrix.position;
					*forward = marker.matrix.forward;
				}
			}
		}
	}
}

/* Each key gives the camera's position as an offset and its orientation there.
   Aim assistance measures the offset from the unit's eye. The player's following camera
   measures it from the eye or the vehicle's center of mass. */
struct s_camera_track_key
{
	point3f position;
	quaternionf rotation;
};

/* A camera track, the data of the tag that a camera refers to. */
struct s_camera_track_definition
{
	dword flags;
	long count;
	s_camera_track_key *keys;
};

CHECK_SIZE(s_camera_track_key, 0x1c);
CHECK_SIZE(s_camera_track_definition, 0xc);

/* Rotates the forward vector (1, 0, 0) by the key's unit quaternion. */
PRIVATE __forceinline void camera_key_get_forward(quaternionf rotation, vector3f *direction)
{
	vector3f forward;
	forward.i = 1.f;
	forward.j = forward.k = 0.f;
	real forward_scale = rotation.w * rotation.w * 2.f - 1.f;
	real twice_dot = (rotation.j * forward.j + rotation.k * forward.k + rotation.i * forward.i) * 2.f;
	real cross_i = rotation.j * forward.k - forward.j * rotation.k;
	real cross_j = forward.i * rotation.k - rotation.i * forward.k;
	real cross_k = rotation.i * forward.j - rotation.j * forward.i;

	direction->i = cross_i * (rotation.w * 2.f) + forward.i * forward_scale + rotation.i * twice_dot;
	direction->j = rotation.j * twice_dot + cross_j * (rotation.w * 2.f) + forward_scale * forward.j;
	direction->k = forward.k * forward_scale + cross_k * (rotation.w * 2.f) + twice_dot * rotation.k;
}

/* Interpolates four directions as point3d_interpolate_cubic does for positions. The first key is at
   start and successive keys are step apart. */
PRIVATE __forceinline void camera_track_interpolate_direction(vector3f *direction, vector3f const *first, vector3f const *second,
	vector3f const *third, vector3f const *fourth, real start, real step, real time)
{
	for (long axis = 0; axis < (long)NUMBEROF(direction->n); axis++)
	{
		real x3 = fourth->n[axis];
		real x2 = third->n[axis];
		real x1 = second->n[axis];
		real x0 = first->n[axis];
		// Form successive differences for the cubic along this axis.
		x3 -= x2;
		x2 -= x1;
		x1 -= x0;
		x3 -= x2;
		x2 -= x1;
		x3 -= x2;
		direction->n[axis] = ((x3 * (time - (step * 2.f + start)) / (step * 3.f) + x2) *
			(time - (start + step)) / (step * 2.f) + x1) *
			(1.f / step) * (time - start) + x0;
	}
}

/* Returns the number of keys on the camera track. Written this way to match the original's code. */
PRIVATE __forceinline long camera_track_get_key_count(s_camera_track_definition const *track)
{
	long count = track->count;
	long const &kept = count;
	return kept;
}

/* Returns the camera's track reference at the requested index. A high index selects the last track.
   A camera without tracks gives null. */
PRIVATE __forceinline s_tag_reference *camera_track_get_reference(s_unit_definition_camera const *camera, long track)
{
	s_tag_reference *reference = NULL;
	if (camera->camera_tracks.count)
	{
		track = track > camera->camera_tracks.count - 1 ? camera->camera_tracks.count - 1 : track;
		reference = &((s_tag_reference *)camera->camera_tracks.address)[track];
	}
	return reference;
}

// Finds the camera's position and forward direction at a point on the selected track.
// Time runs from 0 at the first key to 1 at the last. Each sample interpolates four keys.
// A missing track reference falls back to the globals tag. Either output may be null for a valid track.
// If the definition is missing or has fewer than four keys, the original writes defaults to both
// outputs without checking them.
// @retail 0x23c300
void camera_track_sample(s_unit_definition_camera const *camera, real time, point3f *position,
	vector3f *direction, bool alternate)
{
	s_tag_reference *reference = camera_track_get_reference(camera, alternate ? _camera_track_alternate : _camera_track_default);
	long tag_index;
	if (!reference || (tag_index = reference->tag_index) == NONE)
		tag_index = g_globals_tag->camera_tracks->tag_index;
	s_camera_track_definition *definition = (s_camera_track_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	if (definition && camera_track_get_key_count(definition) >= k_camera_cubic_key_count &&
		definition->count >= k_camera_cubic_key_count)
	{
		short frame = (short)(time * (definition->count - 1));
		short first = frame;
		real step = 1.f / (real)(definition->count - 1);
		// The four keys include the preceding key when possible.
		while (first > 0 && (first + k_camera_cubic_key_count > definition->count || first > frame - 1))
			first--;
		if (direction)
		{
			vector3f directions[k_camera_cubic_key_count];
			for (long i = 0; i < k_camera_cubic_key_count; i++)
				camera_key_get_forward(definition->keys[first + i].rotation, &directions[i]);
			camera_track_interpolate_direction(direction, &directions[0], &directions[1], &directions[2], &directions[3],
				first * step, step, time);
		}
		if (position)
			point3d_interpolate_cubic(position, &definition->keys[first].position, &definition->keys[first + 1].position,
				&definition->keys[first + 2].position, &definition->keys[first + 3].position, first * step, step, time);
	}
	else
	{
		*direction = *g_real_math_forward3d;
		*position = g_real_math_zero_vector3d->xyz;
	}
}

// Builds the first person camera command along the unit's aim. A seat's camera marker overrides the view.
// @retail 0x23c0e0
void camera_build_unit_first_person_command(long unit_index, s_observer_command *command)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	camera_build_first_person_command(unit_index, &unit->aim_direction, command);
}

// Finds the track time for a pitch in radians. The search assumes pitch increases along the track
// and halves the time interval until its width is at most 0.001.
// The selected track must have at least four keys.
// @retail 0x23c980
real camera_track_find_pitch_time(s_unit_definition_camera const *camera, real angle, bool alternate)
{
	/* Written this way to match the original's code. */
	bool const *alternate_reference = &alternate;
	struct
	{
		real time;
		real upper;
		real lower;
	} interval;
	interval.lower = 0.f;
	interval.upper = 1.f;
	do
	{
		vector3f direction;
		interval.time = (interval.upper + interval.lower) * 0.5f;
		camera_track_sample(camera, interval.time, 0, &direction, alternate);
		if (angle > atan2(direction.k, sqrt(direction.j * direction.j + direction.i * direction.i)))
			interval.lower = interval.time;
		else
			interval.upper = interval.time;
	}
	while (interval.upper - interval.lower > k_camera_track_time_tolerance);
	return interval.time;
}

real g_camera_first_person_fov_scale = 1.f;
extern real const g_camera_first_person_fov_limit;

// The range of the field of view in first person, 1 to 110 degrees. Both are set when the game starts.
real g_first_person_camera_minimum_fov = g_math_degrees_to_radians;
real g_first_person_camera_maximum_fov = g_camera_first_person_fov_limit;

// Builds the first person camera command from the local player's view angles and zoom.
// camera_modes_update passes the address of s_camera_mode_state::state as previous_fov.
// Its first 32 bits, first_person.previous_field_of_view, hold the last field of view in radians
// so changes can blend separately.
// @retail 0x23c110
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command)
{
	long unit_index;
	s_record_pool *players = g_player_records;
	if (local_player_is_active(((s_camera_update_input *)input)->local_player_index))
	{
		long player = player_get_index(((s_camera_update_input *)input)->local_player_index);
		unit_index = ((s_player_datum *)players->data)[player & k_record_pool_index_mask].unit_index;
	}
	else
		unit_index = NONE;

	// The seat transform looks up the player again unconditionally to match the original's code.
	// camera_modes_update calls this routine only for an assigned local player.
	long player = player_get_index(((s_camera_update_input *)input)->local_player_index);
	s_view_angles *angles = &g_player_control_globals->entries[((s_camera_update_input *)input)->local_player_index].angles;
	vector3f forward;
	real horizontal = (real)cos(angles->pitch);
	s_player_datum const *current_player = &((s_player_datum *)players->data)[player & k_record_pool_index_mask];
	forward.i = horizontal * (real)cos(angles->yaw);
	forward.j = horizontal * (real)sin(angles->yaw);
	forward.k = (real)sin(angles->pitch);
	if (current_player->unit_index != NONE)
		unit_seat_transform_look_vector(current_player->unit_index, &forward);
	camera_build_first_person_command(unit_index, &forward, command);

	s_player_look_settings *settings = g_globals_tag->player_control_settings;
	point2f screen_shift = settings->screen_shift;
	command->screen_shift_x = screen_shift.x;
	command->screen_shift_y = screen_shift.y;

	// Field of view changes blend independently of the rest of the view.
	// The field of view uses a separate local pointer to the command to match the original's code.
	s_observer_command *camera = command;
	camera->field_of_view = player_control_zoomed_view_angle(((s_camera_update_input *)input)->local_player_index) *
		g_camera_first_person_fov_scale;
	camera->field_of_view = camera->field_of_view < g_first_person_camera_minimum_fov ? g_first_person_camera_minimum_fov :
		camera->field_of_view > g_first_person_camera_maximum_fov ? g_first_person_camera_maximum_fov : camera->field_of_view;
	if (*(real *)previous_fov != camera->field_of_view)
	{
		command->channel_timers[_camera_channel_field_of_view] = k_camera_fov_blend_seconds;
		command->channel_flags[_camera_channel_field_of_view] = k_camera_channel_has_own_timer_flag;
		// The field of view is copied as a dword to match the original's code.
		*(dword *)previous_fov = *(dword *)&camera->field_of_view;
	}
}

// Gets the following camera position and the unit's aim direction for aim assistance.
// The unit's pitch selects a track position and its yaw turns the offset around the eye.
// @retail 0x23ca20
void camera_get_follow_view(long unit_index, point3f *position, vector3f *aim_direction)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_definition_camera *camera = camera_get_follow_view_settings(unit_index);
	unit_get_eye_position(unit_index, position);
	*aim_direction = unit->aim_direction;
	bool alternate = false;
	s_unit_record *object = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	if (object)
		alternate = (bool)((object->state_flags >> _unit_alternate_camera_bit) & 1);
	real vertical = aim_direction->k;
	real clamped = vertical < -1.f ? -1.f : vertical > 1.f ? 1.f : vertical;
	real time = camera_track_find_pitch_time(camera, (real)asin(clamped), alternate);
	// The track supplies both an offset and a direction. This view uses only the offset.
	vector3f track_direction;
	point3f offset;
	camera_track_sample(camera, time, &offset, &track_direction, alternate);
	struct
	{
		real i, j;
	} planar;
	planar.i = aim_direction->i;
	planar.j = aim_direction->j;
	real length = (real)sqrt(planar.i * planar.i + planar.j * planar.j);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse = 1.f / length;
		planar.i *= inverse;
		planar.j *= inverse;
	}
	position->x += offset.x * planar.i - offset.y * planar.j;
	position->y += offset.x * planar.j + offset.y * planar.i;
	position->z += offset.z;
}

// Builds the following camera command from the player's view angles and the camera track.
// Pitch selects the track point that supplies the distance and offset. Target changes use the
// common blend timer. Offset and orientation can use separate timers.
// @retail 0x23cbb0
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output)
{
	s_player_control_camera target;
	s_camera_follow_mode_state *follow = (s_camera_follow_mode_state *)state;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_observer_command *command = output;

	// The view starts at the eye or vehicle center and blends across changes of unit or seat.
	player_control_get_camera(controls->local_player_index, &target);
	// Without a unit this copies an unwritten position, as in the original.
	command->position = target.position;
	command->field_of_view = g_camera_default_fov;
	command->timer = 0.f;
	command->flags = 0;
	if (follow->initialized && (target.unit_index != follow->unit_index || target.seat_index != follow->seat_index))
		command->timer = k_camera_follow_blend_seconds;
	follow->unit_index = target.unit_index;
	follow->seat_index = target.seat_index;

	if (target.camera)
	{
		// Switching between neither button and either crouch or jump (vehicle brake) blends only the offset channel.
		s_unit_record *unit = UNIT_RECORD_AT(target.unit_index);
		bool crouch_or_jump_held = (unit->input_buttons & (1 << _input_crouch_bit)) ||
			(unit->input_buttons & (1 << _input_jump_bit));
		if (crouch_or_jump_held != follow->crouch_or_jump_held)
		{
			command->channel_flags[_camera_channel_offset] = k_camera_channel_has_own_timer_flag;
			command->channel_timers[_camera_channel_offset] =
				k_camera_follow_blend_seconds > command->channel_timers[_camera_channel_offset] ?
				k_camera_follow_blend_seconds : command->channel_timers[_camera_channel_offset];
			follow->crouch_or_jump_held = crouch_or_jump_held;
		}

		// Scripts can switch tracks without changing seats.
		bool alternate = false;
		s_unit_record *object = (s_unit_record *)object_try_get(target.unit_index, k_object_unit_mask);
		if (object)
			alternate = (bool)((object->state_flags >> _unit_alternate_camera_bit) & 1);
		if (alternate != follow->alternate)
		{
			command->timer = k_camera_follow_blend_seconds > command->timer ? k_camera_follow_blend_seconds : command->timer;
			follow->alternate = alternate;
		}

		// The extra yaw and pitch last only while camera input is active.
		// camera_modes_update supplies zeroed input for these controls, including is_active.
		// The first branch therefore never runs, and both angles stay zero.
		if (controls->is_active)
		{
			follow->yaw += controls->yaw;
			follow->pitch += controls->pitch;
			command->channel_flags[_camera_channel_orientation] = k_camera_channel_has_own_timer_flag;
			command->channel_timers[_camera_channel_orientation] =
				k_camera_look_blend_seconds > command->channel_timers[_camera_channel_orientation] ?
				k_camera_look_blend_seconds : command->channel_timers[_camera_channel_orientation];
		}
		else if (follow->yaw != 0.f || follow->pitch != 0.f)
		{
			follow->pitch = 0.f;
			follow->yaw = 0.f;
		}

		// The combined player and camera pitch selects the point on the track.
		s_player_control_view *view = &g_player_control_globals->entries[controls->local_player_index];
		s_view_angles angles = view->angles;
		real total_pitch = follow->pitch + angles.pitch;
		real pitch = total_pitch < -k_camera_pitch_limit ? -k_camera_pitch_limit :
			total_pitch > k_camera_pitch_limit ? k_camera_pitch_limit : total_pitch;
		real time = camera_track_find_pitch_time(target.camera, pitch, alternate);
		vector3f track_direction;
		point3f offset;
		camera_track_sample(target.camera, time, &offset, &track_direction, alternate);

		// The observer turns the offset by yaw, then steps back along forward by distance.
		// Adding that step here recovers the track position at scale 1. Positive offset.j is right.
		real final_yaw = angles.yaw + follow->yaw;
		vector3f *forward = &command->forward;
		direction_from_angles(forward, final_yaw, pitch);
		real cosine = (real)cos(pitch);
		real sine = (real)sin(pitch);
		real distance = (real)sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
		command->distance = distance;
		command->offset.i = (cosine * distance + offset.x) * follow->camera_offset_scale;
		command->offset.j = -follow->camera_offset_scale * offset.y;
		command->offset.k = (sine * distance + offset.z) * follow->camera_offset_scale;
		object_root_read_velocities(target.unit_index, &command->velocity, 0);
		command->flags |= k_camera_command_sets_view_flag;
		vector3f_get_up_for_forward(forward, &command->up);
	}
	camera_command_make_valid(output);
	follow->initialized = true;
}
