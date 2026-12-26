// @flags /O2 /arch:SSE /Gr
/* Builds camera commands for the observer in camera_observer_motion.cpp. The first person camera
   starts at the unit's eye. The following camera moves along a track around the unit or its vehicle
   as the player looks up and down. */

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
	_unit_alternate_camera_bit = 17,
	_camera_track_default = 0,
	_camera_track_alternate = 1,
	k_camera_cubic_key_count = 4
};

#define k_camera_track_time_tolerance 0.001f
#define k_camera_fov_blend_seconds 0.18f
#define k_camera_follow_blend_seconds 0.5f
#define k_camera_look_blend_seconds 0.4f
#define k_camera_pitch_limit 1.57079637f

#define CAMERA_SEATS(definition) ((s_unit_seat_definition *)(definition)->unit.seats.address)

// Uses a vehicle seat's camera when it hides the rider, steers or uses third person.
// Otherwise the unit supplies its own camera.
// @retail 0x23c270
s_unit_definition_camera *camera_get_active(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_tag_instance *tags = g_tag_instances;
	s_unit_definition_camera *camera = NULL;

	if (unit->parent_index != NONE)
	{
		s_object_common_datum *vehicle = (s_object_common_datum *)object_try_get(unit->parent_index, k_object_vehicle_flag);

		if (vehicle)
		{
			s_unit_definition *definition = (s_unit_definition *)tags[vehicle->definition_index & 0xffff].bytes;
			s_unit_seat_definition *seat = &CAMERA_SEATS(definition)[unit->parent_seat_index];

			if (TEST_FIELD_BIT(seat->flags.can_steer) || TEST_FIELD_BIT(seat->flag_bits & k_seat_hide_rider) ||
				TEST_FIELD_BIT(seat->flags.uses_vehicle_center))
			{
				camera = &seat->camera_settings;
			}
		}
	}
	if (!camera)
	{
		camera = &((s_unit_definition *)tags[unit->definition_index & 0xffff].bytes)->unit.camera_settings;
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

/* Looks along forward from the unit's eye. A vehicle seat that requests _marker_vehicle_camera uses
   its position and orientation if found. Other vehicle seats derive up in vehicle coordinates so the
   view leans with the vehicle. Without a unit the command sets no view. */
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
				s_unit_definition *definition = (s_unit_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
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

/* Returns the unit's eye position and aim direction unless its seat requests _marker_vehicle_camera
   and the vehicle has that marker. In that case both come from the marker. */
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
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;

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

struct s_view_path_tag
{
	dword group;
	long index;
};

CHECK_SIZE(s_view_path_tag, 0x8);

/* Each key gives the camera's position relative to the unit and its orientation there. */
struct s_camera_track_key
{
	point3f position;
	quaternionf rotation;
};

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

/* Written this way to match the original's code. */
PRIVATE __forceinline long camera_track_get_key_count(s_camera_track_definition const *track)
{
	long count = track->count;
	long const &kept = count;
	return kept;
}

/* Returns the last track if the index is too high, or null if the camera has no tracks. */
PRIVATE __forceinline s_view_path_tag *camera_track_get_reference(s_unit_definition_camera const *camera, long track)
{
	s_view_path_tag *reference = NULL;
	if (camera->camera_tracks.count)
	{
		track = track > camera->camera_tracks.count - 1 ? camera->camera_tracks.count - 1 : track;
		reference = &((s_view_path_tag *)camera->camera_tracks.address)[track];
	}
	return reference;
}

// Interpolates four keys at a time from 0 to 1. A missing track reference falls back to the globals tag.
// Either output may be null for a valid track. If the definition is missing or has fewer than four keys,
// the original writes defaults to both outputs without checking them.
// @retail 0x23c300
void camera_track_sample(s_unit_definition_camera const *camera, real time, point3f *position,
	vector3f *direction, bool alternate)
{
	s_view_path_tag *reference = camera_track_get_reference(camera, alternate ? _camera_track_alternate : _camera_track_default);
	long tag_index;
	if (!reference || (tag_index = reference->index) == NONE)
		tag_index = g_globals_tag->camera_tracks->index;
	s_camera_track_definition *definition = (s_camera_track_definition *)g_tag_instances[tag_index & 0xffff].bytes;
	if (definition && camera_track_get_key_count(definition) >= k_camera_cubic_key_count &&
		definition->count >= k_camera_cubic_key_count)
	{
		short frame = (short)(time * (definition->count - 1));
		short first = frame;
		real step = 1.f / (real)(definition->count - 1);
		// Include the preceding key when possible and keep all four keys on the track.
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
		*(vector3f *)position = *g_real_math_zero_vector3d;
	}
}

// Uses the unit's aim for the first person command unless a seat marker overrides it.
// @retail 0x23c0e0
void camera_build_unit_view_command(long object_index, s_observer_command *command)
{
	s_unit_record *unit = UNIT_RECORD_AT(object_index);
	camera_build_first_person_command(object_index, &unit->aim_direction, command);
}

// Finds the track time for a pitch in radians. The search assumes pitch increases along the track
// and halves the time interval until its width is at most 0.001.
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
real g_camera_minimum_field_of_view = g_math_degrees_to_radians;
real g_camera_maximum_field_of_view = g_camera_first_person_fov_limit;

// The first word of first-person state remembers the last field of view.
// @retail 0x23c110
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command)
{
	long unit_index;
	s_record_pool *players = g_player_records;
	if (local_player_is_active(((s_camera_update_input *)input)->local_player_index))
	{
		long player = player_get_index(((s_camera_update_input *)input)->local_player_index);
		unit_index = ((s_player_datum *)players->data)[player & 0xffff].unit_index;
	}
	else
		unit_index = NONE;

	// Keep the second lookup unconditionally for the seat transform to match the original's code.
	// camera_modes_update calls this routine only for an assigned local player.
	long player = player_get_index(((s_camera_update_input *)input)->local_player_index);
	s_view_angles *angles = &g_player_control_globals->entries[((s_camera_update_input *)input)->local_player_index].angles;
	vector3f forward;
	real horizontal = (real)cos(angles->pitch);
	s_player_datum const *current_player = &((s_player_datum *)players->data)[player & 0xffff];
	forward.i = horizontal * (real)cos(angles->yaw);
	forward.j = horizontal * (real)sin(angles->yaw);
	forward.k = (real)sin(angles->pitch);
	if (current_player->unit_index != NONE)
		unit_seat_transform_look_vector(current_player->unit_index, &forward);
	camera_build_first_person_command(unit_index, &forward, command);

	s_player_look_settings *settings = (s_player_look_settings *)g_globals_tag->player_control;
	point2f screen_shift = settings->screen_shift;
	command->screen_shift_x = screen_shift.x;
	command->screen_shift_y = screen_shift.y;

	// Field of view changes blend independently of the rest of the view.
	// The field of view uses a separate local pointer to the command to match the original's code.
	s_observer_command *camera = command;
	camera->field_of_view = player_control_zoomed_view_angle(((s_camera_update_input *)input)->local_player_index) *
		g_camera_first_person_fov_scale;
	camera->field_of_view = camera->field_of_view < g_camera_minimum_field_of_view ? g_camera_minimum_field_of_view :
		camera->field_of_view > g_camera_maximum_field_of_view ? g_camera_maximum_field_of_view : camera->field_of_view;
	if (*(real *)previous_fov != camera->field_of_view)
	{
		command->channel_timers[_camera_channel_field_of_view] = k_camera_fov_blend_seconds;
		command->channel_flags[_camera_channel_field_of_view] = k_camera_channel_has_own_timer_flag;
		// The field of view is copied as a dword to match the original's code.
		*(dword *)previous_fov = *(dword *)&camera->field_of_view;
	}
}

// The unit's pitch selects a track position and its yaw turns the offset around the eye.
// The returned direction is still the unit's aim. Aim assistance uses this view.
// @retail 0x23ca20
void camera_get_follow_view(long unit_index, point3f *position, vector3f *forward)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_definition_camera *camera = camera_get_active(unit_index);
	unit_get_eye_position(unit_index, position);
	*forward = unit->aim_direction;
	bool alternate = false;
	s_unit_record *object = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	if (object)
		alternate = (bool)((object->state_flags >> _unit_alternate_camera_bit) & 1);
	real vertical = forward->k;
	real clamped = vertical < -1.f ? -1.f : vertical > 1.f ? 1.f : vertical;
	real time = camera_track_find_pitch_time(camera, (real)asin(clamped), alternate);
	vector3f direction;
	point3f offset;
	camera_track_sample(camera, time, &offset, &direction, alternate);
	struct
	{
		real i, j;
	} planar;
	planar.i = forward->i;
	planar.j = forward->j;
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

/* player_control_get_camera supplies the unit or its seat's parent, the seat index and camera,
   and the eye position or vehicle center from which to measure the camera offset. */
struct s_player_control_camera
{
	long unit_index;
	short seat_index;
	byte unknown06[2];
	void *camera;
	point3f position;
};

/* The following camera remembers the previous unit, seat and track choice. It adds the accumulated
   yaw and pitch to the player's view angles while camera input is active. */
struct s_camera_follow_mode_state
{
	bool initialized;
	byte unknown01;
	bool constrained;
	byte unknown03;
	bool alternate;
	byte unknown05[3];
	long unit_index;
	short seat_index;
	byte unknown0e[2];
	real yaw;
	real pitch;
	real scale;
};

CHECK_SIZE(s_player_control_camera, 0x18);
CHECK_OFFSET(s_camera_follow_mode_state, unit_index, 0x8);
CHECK_OFFSET(s_camera_follow_mode_state, yaw, 0x10);
CHECK_SIZE(s_camera_follow_mode_state, 0x1c);

// The follow camera blends changes to its target, offset and orientation on separate timers.
// @retail 0x23cbb0
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output)
{
	s_player_control_camera target;
	s_camera_follow_mode_state *follow = (s_camera_follow_mode_state *)state;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_observer_command *command = output;

	// Start at the eye or vehicle center and blend a change of unit or seat.
	player_control_get_camera(controls->local_player_index, &target);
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
		// Toggling crouch or jump (vehicle brake) blends only the offset channel.
		s_unit_record *unit = UNIT_RECORD_AT(target.unit_index);
		bool constrained = (unit->input_button_bits & (1 << _input_crouch_bit)) ||
			(unit->input_button_bits & (1 << _input_jump_bit));
		if (constrained != follow->constrained)
		{
			command->channel_flags[_camera_channel_offset] = k_camera_channel_has_own_timer_flag;
			command->channel_timers[_camera_channel_offset] =
				k_camera_follow_blend_seconds > command->channel_timers[_camera_channel_offset] ?
				k_camera_follow_blend_seconds : command->channel_timers[_camera_channel_offset];
			follow->constrained = constrained;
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
		// camera_modes_update supplies zeroed input for these controls.
		if (*(bool *)&controls->is_active)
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

		// Match the track pitch to the combined player and camera angles.
		s_player_control_view *view = &g_player_control_globals->entries[controls->local_player_index];
		s_view_angles angles = view->angles;
		real total_pitch = follow->pitch + angles.pitch;
		real pitch = total_pitch < -k_camera_pitch_limit ? -k_camera_pitch_limit :
			total_pitch > k_camera_pitch_limit ? k_camera_pitch_limit : total_pitch;
		real time = camera_track_find_pitch_time((s_unit_definition_camera *)target.camera, pitch, alternate);
		vector3f direction;
		point3f offset;
		camera_track_sample((s_unit_definition_camera *)target.camera, time, &offset, &direction, alternate);

		// The observer turns the offset by yaw, then steps back along forward by distance.
		// Add that step here to recover the track position at scale 1. Positive offset.j is right.
		real final_yaw = angles.yaw + follow->yaw;
		vector3f *forward = &command->forward;
		direction_from_angles(forward, final_yaw, pitch);
		real cosine = (real)cos(pitch);
		real sine = (real)sin(pitch);
		real distance = (real)sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
		command->distance = distance;
		command->offset.i = (cosine * distance + offset.x) * follow->scale;
		command->offset.j = -follow->scale * offset.y;
		command->offset.k = (sine * distance + offset.z) * follow->scale;
		object_root_read_velocities(target.unit_index, &command->velocity, 0);
		command->flags |= k_camera_command_sets_view_flag;
		vector3f_get_up_for_forward(forward, &command->up);
	}
	camera_command_make_valid(output);
	follow->initialized = true;
}
