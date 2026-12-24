// @flags /O2 /arch:SSE /Gr
/* The cameras of a unit: the first person camera at its eye, and the following camera, which moves on a track
   around the unit or its vehicle as the player looks up and down. Both fill the command that the camera
   observer carries out (camera_observer_motion.cpp). */

#include "projection_storage.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_angles.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* A unit as its cameras see it. forward is the direction it aims in. */
struct s_camera_unit_view
{
	long tag_index;
	byte unknown04[0x10];
	long parent_index;
	byte unknown18[0x168 - 0x18];
	vector3f forward;
	byte unknown174[0x1fc - 0x174];
	short seat_index;
};

struct s_camera_object_view
{
	long tag_index;
};

/* a seat of a vehicle and the camera it gives the unit in it */
struct s_camera_seat_view
{
	dword hides_occupant : 1;
	dword flag1 : 1;
	dword is_driver : 1;
	dword flag3 : 1;
	dword uses_third_person_camera : 1;
	dword flag5 : 1;
	dword flag6 : 1;
	dword uses_camera_marker : 1;
	byte unknown04[0x60 - 4];
	byte camera[0xb0 - 0x60];
};

/* the definition of a vehicle: its seats */
struct s_camera_vehicle_tag_view
{
	byte unknown000[0x1c8];
	long seat_count;
	s_camera_seat_view *seats;
};

/* the definition of a unit: its own camera */
struct s_camera_unit_tag_view
{
	byte unknown00[0xd4];
	byte camera[4];
};

struct s_camera_object_header_view
{
	byte unknown00[8];
	s_camera_unit_view *object;
};

/* Returns the camera definition of a unit (an s_camera_track_list): that of its seat, if the seat is a
   driver's, hides the unit or uses the third person view, else the unit's own. */
// @retail 0x23c270
void *camera_get_active(long unit_index)
{
	s_camera_unit_view *unit = ((s_camera_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
	s_tag_instance *tags = g_tag_instances;
	void *camera = NULL;

	if (unit->parent_index != NONE)
	{
		s_camera_object_view *vehicle = (s_camera_object_view *)object_try_get(unit->parent_index, 2);

		if (vehicle)
		{
			s_camera_vehicle_tag_view *definition = (s_camera_vehicle_tag_view *)tags[vehicle->tag_index & 0xffff].flags;
			s_camera_seat_view *seat = &definition->seats[unit->seat_index];

			if (TEST_FIELD_BIT(seat->is_driver) || TEST_FIELD_BIT(seat->hides_occupant) || TEST_FIELD_BIT(seat->uses_third_person_camera))
			{
				camera = seat->camera;
			}
		}
	}
	if (!camera)
	{
		camera = ((s_camera_unit_tag_view *)tags[unit->tag_index & 0xffff].flags)->camera;
	}
	return camera;
}

void unit_get_eye_position(long unit_index, point3f *position);

vector3f *vector3f_get_up_for_forward(vector3f const *vector, vector3f *out);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
point3f *object_get_world_position(long object_index, point3f *result);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
struct s_observer_command;
void camera_command_make_valid(s_observer_command *command);
extern real g_camera_default_fov;

/* What a camera asks of the camera observer. Bit 0 of flags says that the command sets a view. timer is the
   time in seconds that the change to it takes. A part of the view with its _changed byte set takes a time of
   its own: constrained_timer goes with the offset from the position, input_timer with the direction. */
struct s_camera_unit_command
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
	byte unknown8c;
	bool constrained_changed;
	byte unknown8e[0x91 - 0x8e];
	bool input_changed;
	byte unknown92[0x98 - 0x92];
	real constrained_timer;
	byte unknown9c[0xa8 - 0x9c];
	real input_timer;
};

/* turns a direction from the frame of the matrix into the world */
PRIVATE __forceinline void camera_direction_to_world(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	result->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	result->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	result->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

/* turns a direction from the world into the frame of the matrix */
PRIVATE __forceinline void camera_direction_to_vehicle(transform4x3f const *matrix, vector3f *direction)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	direction->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
	direction->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
	direction->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
}

/* Fills a command with the first person view of a unit that looks along forward. If its seat says so, the
   view is that of the vehicle's camera marker (0xf0000db). In another seat the up axis is found in the frame
   of the vehicle, so that the view leans with it. Without a unit the command sets no view. */
// @retail 0x23bd70
void camera_build_first_person_command(long unit_index, vector3f const *forward, s_camera_unit_command *command)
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
		s_camera_unit_view *unit = ((s_camera_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
		unit_get_eye_position(unit_index, &command->position);
		object_root_read_velocities(unit_index, &command->velocity, 0);
		long parent_index = unit->parent_index;
		if (parent_index != NONE)
		{
			s_camera_object_view *parent = (s_camera_object_view *)object_try_get(parent_index, 2);
			if (parent)
			{
				s_camera_vehicle_tag_view *definition = (s_camera_vehicle_tag_view *)g_tag_instances[parent->tag_index & 0xffff].bytes;
				if (TEST_FIELD_BIT(definition->seats[unit->seat_index].uses_camera_marker))
				{
					s_object_marker marker;
					if (object_find_markers(parent_index, 0xf0000db, &marker, 1, false))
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
					matrix4x3_from_position_and_axes(&matrix, &position, (vector3f *)((byte *)parent + 0x70), (vector3f *)((byte *)parent + 0x7c));
					camera_direction_to_vehicle(&matrix, &command->forward);
					vector3f_get_up_for_forward(&command->forward, &command->up);
					camera_direction_to_world(&matrix, &command->forward, &command->forward);
					camera_direction_to_world(&matrix, &command->up, &command->up);
				}
			}
		}
		command->flags = 1;
	}
	camera_command_make_valid((s_observer_command *)command);
}

/* Gets the first person view of a unit: its eye and the direction it aims in, or the place and direction of
   the vehicle's camera marker (0xf0000db) if its seat says so. */
// @retail 0x23bc90
void camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward)
{
	s_camera_unit_view *unit = ((s_camera_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;

	unit_get_eye_position(unit_index, position);
	*forward = unit->forward;

	long parent_index = unit->parent_index;
	if (parent_index != NONE)
	{
		s_camera_object_view *vehicle = (s_camera_object_view *)object_try_get(parent_index, 2);

		if (vehicle)
		{
			s_camera_vehicle_tag_view *definition = (s_camera_vehicle_tag_view *)g_tag_instances[vehicle->tag_index & 0xffff].flags;

			if (TEST_FIELD_BIT(definition->seats[unit->seat_index].uses_camera_marker))
			{
				s_object_marker marker;

				if (object_find_markers(parent_index, 0xf0000db, &marker, 1, false))
				{
					*position = marker.matrix.position;
					*forward = marker.matrix.forward;
				}
			}
		}
	}
}

/* a reference to a camera track */
struct s_view_path_tag
{
	dword group;
	long index;
};

/* The camera definition of a unit or a seat: up to two tracks, of which the second one is the alternate. */
struct s_camera_track_list
{
	byte unknown00[0x14];
	long count;
	s_view_path_tag *tracks;
};

/* a point of a camera track: the place relative to the unit, and the direction the camera looks in there */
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

void point3d_interpolate_cubic(point3f *out, point3f const *p0, point3f const *p1, point3f const *p2,
	point3f const *p3, real start, real step, real time);

/* the forward vector (1, 0, 0) rotated by a key's unit quaternion */
PRIVATE __forceinline void camera_key_get_forward(quaternionf q, vector3f *out)
{
	vector3f v;
	v.i = 1.f;
	v.j = v.k = 0.f;
	real m = q.w * q.w * 2.f - 1.f;
	real d = (q.j * v.j + q.k * v.k + q.i * v.i) * 2.f;
	real cx = q.j * v.k - v.j * q.k;
	real cy = v.i * q.k - q.i * v.k;
	real cz = q.i * v.j - q.j * v.i;

	out->i = cx * (q.w * 2.f) + v.i * m + q.i * d;
	out->j = q.j * d + cy * (q.w * 2.f) + m * v.j;
	out->k = v.k * m + cz * (q.w * 2.f) + d * q.k;
}

/* The cubic curve through four directions that are step apart, the first one at start. The same calculation
   as in point3d_interpolate_cubic. */
PRIVATE __forceinline void camera_track_interpolate_direction(vector3f *out, vector3f const *p0, vector3f const *p1,
	vector3f const *p2, vector3f const *p3, real start, real step, real time)
{
	for (long i = 0; i < 3; i++)
	{
		real x3 = p3->n[i];
		real x2 = p2->n[i];
		real x1 = p1->n[i];
		real x0 = p0->n[i];
		x3 -= x2;
		x2 -= x1;
		x1 -= x0;
		x3 -= x2;
		x2 -= x1;
		x3 -= x2;
		out->n[i] = ((x3 * (time - (step * 2.f + start)) / (step * 3.f) + x2) * (time - (start + step)) / (step * 2.f) + x1) *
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

/* the reference of a camera's track, or of its last one if the index is too high; null if it has no tracks */
PRIVATE __forceinline s_view_path_tag *camera_track_get_reference(s_camera_track_list const *camera, long track)
{
	s_view_path_tag *reference = NULL;
	if (camera->count)
	{
		track = track > camera->count - 1 ? camera->count - 1 : track;
		reference = &camera->tracks[track];
	}
	return reference;
}

// Gets the position and the direction at a time from 0 to 1 on a unit's camera track, or on the track of the
// globals tag if the unit has none. The curve goes through the four keys around the time. Either output may
// be null, but not for a track of fewer than four keys: the original then writes the default to both
// unchecked.
// @retail 0x23c300
void camera_track_sample(s_camera_track_list const *camera, real time, point3f *position, vector3f *direction, bool alternate)
{
	s_view_path_tag *reference = camera_track_get_reference(camera, alternate ? 1 : 0);
	long tag_index;
	if (!reference || (tag_index = reference->index) == NONE)
		tag_index = (*(s_view_path_tag **)((byte *)g_globals_tag + 0xec))->index;
	s_camera_track_definition *definition = (s_camera_track_definition *)g_tag_instances[tag_index & 0xffff].bytes;
	if (definition && camera_track_get_key_count(definition) >= 4 && definition->count >= 4)
	{
		short frame = (short)(time * (definition->count - 1));
		short first = frame;
		real step = 1.f / (real)(definition->count - 1);
		while (first > 0 && (first + 4 > definition->count || first > frame - 1))
			first--;
		if (direction)
		{
			vector3f directions[4];
			for (long i = 0; i < 4; i++)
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

struct s_observer_command;

// Fills a command with the first person view of a unit, in the direction that it aims in.
// @retail 0x23c0e0
void camera_build_unit_view_command(long object_index, s_observer_command *command)
{
    s_camera_unit_view *unit = ((s_camera_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    camera_build_first_person_command(object_index, &unit->forward, (s_camera_unit_command *)command);
}

// Finds the time on a camera track at which the camera looks up or down by the given angle in radians. The
// search halves the track until it is within 0.001, and expects the pitch to rise along the track.
// @retail 0x23c980
real camera_track_find_pitch_time(s_camera_track_list const *camera, real angle, bool alternate)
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
    } while (interval.upper - interval.lower > 0.001f);
    return interval.time;
}

bool unit_seat_transform_look_vector(long unit_index, vector3f *vector);
real player_control_zoomed_view_angle(long player_index);
real g_camera_first_person_fov_scale = 1.f;
extern real const g_math_degrees_to_radians, g_camera_first_person_fov_limit;

// The range of the field of view in first person, 1 to 110 degrees. Both are set when the game starts.
real g_camera_minimum_field_of_view = g_math_degrees_to_radians;
real g_camera_maximum_field_of_view = g_camera_first_person_fov_limit;

/* a player, with the unit it controls */
struct s_camera_player_unit_view
{
    byte unknown00[0x2c];
    long unit_index;
    byte unknown30[0x21c - 0x30];
};

bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);

// The update of the first person camera. The direction comes from the player's view angles, which are
// relative to the seat for a unit in one. state holds the last field of view, and a change of it blends over
// 0.18 seconds. input starts with the index of the local player. The two reals at 0x1c of the command shift
// the view on the screen.
// @retail 0x23c110
void __stdcall camera_apply_player_look(void *state, void *input, s_observer_command *command)
{
    long unit_index;
    s_record_pool *players = g_player_records;
    if (local_player_is_active(*(long *)input))
    {
        long player = player_get_index(*(long *)input);
        unit_index = ((s_camera_player_unit_view *)players->data)[player & 0xffff].unit_index;
    }
    else
        unit_index = NONE;
    long player = player_get_index(*(long *)input);
    s_view_angles *angles = &g_player_control_globals->entries[*(long *)input].angles;
    vector3f forward;
    real horizontal = (real)cos(angles->pitch);
    s_camera_player_unit_view const *current_player = &((s_camera_player_unit_view *)players->data)[player & 0xffff];
    forward.i = horizontal * (real)cos(angles->yaw);
    forward.j = horizontal * (real)sin(angles->yaw);
    forward.k = (real)sin(angles->pitch);
    if (current_player->unit_index != NONE)
        unit_seat_transform_look_vector(current_player->unit_index, &forward);
    camera_build_first_person_command(unit_index, &forward, (s_camera_unit_command *)command);
    byte *settings = *(byte **)((byte *)g_globals_tag + 0xf4);
    real_bounds limits = *(real_bounds *)(settings + 0x18);
    *(real *)((byte *)command + 0x1c) = limits.lo;
    *(real *)((byte *)command + 0x20) = limits.hi;
    s_camera_unit_command *camera = (s_camera_unit_command *)command;
    camera->field_of_view = player_control_zoomed_view_angle(*(long *)input) * g_camera_first_person_fov_scale;
    camera->field_of_view = camera->field_of_view < g_camera_minimum_field_of_view ? g_camera_minimum_field_of_view :
        camera->field_of_view > g_camera_maximum_field_of_view ? g_camera_maximum_field_of_view : camera->field_of_view;
    if (*(real *)state != camera->field_of_view)
    {
        *(real *)((byte *)command + 0xa4) = 0.18f;
        *((byte *)command + 0x90) = 1;
        *(dword *)state = *(dword *)&camera->field_of_view;
    }
}

// Gets the following view of a unit: the point of its camera track that goes with its pitch, turned with it
// and added to its eye, and the direction it aims in. Bit 17 of the unit's state flags picks the alternate
// track.
// @retail 0x23ca20
void camera_get_follow_view(long unit_index, point3f *position, vector3f *forward)
{
    s_camera_unit_view *unit = ((s_camera_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
    s_camera_track_list *camera = (s_camera_track_list *)camera_get_active(unit_index);
    unit_get_eye_position(unit_index, position);
    *forward = unit->forward;
    bool alternate = false;
    byte *object = (byte *)object_try_get(unit_index, 3);
    if (object)
        alternate = (bool)((*(dword *)(object + 0x134) >> 17) & 1);
    real vertical = forward->k;
    real clamped = vertical < -1.f ? -1.f : vertical > 1.f ? 1.f : vertical;
    real time = camera_track_find_pitch_time(camera, (real)asin(clamped), alternate);
    vector3f direction;
    point3f offset;
    camera_track_sample(camera, time, &offset, &direction, alternate);
    struct { real i, j; } planar;
    planar.i = forward->i;
    planar.j = forward->j;
    real length = (real)sqrt(planar.i * planar.i + planar.j * planar.j);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse = 1.f / length;
        planar.i *= inverse;
        planar.j *= inverse;
    }
    position->x += offset.x * planar.i - offset.y * planar.j;
    position->y += offset.x * planar.j + offset.y * planar.i;
    position->z += offset.z;
}

/* What a player looks from, as player_control_get_camera finds it: the unit or, in a seat, the vehicle, the
   seat, the camera definition and the point to look from. */
struct s_player_control_camera
{
    long unit_index;
    short seat_index;
    byte unknown06[2];
    void *camera;
    point3f position;
};
void player_control_get_camera(long player_index, s_player_control_camera *camera);

/* What the following camera keeps between updates: the unit, seat and track it showed last, and the yaw and
   pitch that the input has added to the player's own. */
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

/* the input of a camera: the local player, whether it turns the camera, and by how much in radians */
struct s_camera_follow_input
{
    long user;
    bool active;
    byte unknown05[7];
    real yaw;
    real pitch;
};

// The update of the following camera. The pitch of the view picks the point on the camera track. The command
// gets the distance of that point from the unit, and an offset with which the camera stands at the point at
// that distance. A new unit, seat or track blends over half a second. constrained is set while one of the
// first two control bits of the unit is; when it changes, the offset blends over at least half a second.
// @retail 0x23cbb0
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output)
{
    s_player_control_camera camera;
    s_camera_follow_mode_state *values = (s_camera_follow_mode_state *)state;
    s_camera_follow_input *controls = (s_camera_follow_input *)input;
    s_camera_unit_command *command = (s_camera_unit_command *)output;
    player_control_get_camera(controls->user, &camera);
    command->position = camera.position;
    command->field_of_view = g_camera_default_fov;
    command->timer = 0.f;
    command->flags = 0;
    if (values->initialized && (camera.unit_index != values->unit_index || camera.seat_index != values->seat_index))
        command->timer = 0.5f;
    values->unit_index = camera.unit_index;
    values->seat_index = camera.seat_index;
    if (camera.camera)
    {
        byte *unit = (byte *)((s_camera_object_header_view *)g_object_headers->data)[camera.unit_index & 0xffff].object;
        bool constrained = (*(dword *)(unit + 0x148) & 1) || (*(dword *)(unit + 0x148) & 2);
        if (constrained != values->constrained)
        {
            command->constrained_changed = true;
            command->constrained_timer = 0.5f > command->constrained_timer ? 0.5f : command->constrained_timer;
            values->constrained = constrained;
        }
        bool alternate = false;
        byte *object = (byte *)object_try_get(camera.unit_index, 3);
        if (object)
            alternate = (bool)((*(dword *)(object + 0x134) >> 17) & 1);
        if (alternate != values->alternate)
        {
            command->timer = 0.5f > command->timer ? 0.5f : command->timer;
            values->alternate = alternate;
        }
        if (controls->active)
        {
            values->yaw += controls->yaw;
            values->pitch += controls->pitch;
            command->input_changed = true;
            command->input_timer = 0.4f > command->input_timer ? 0.4f : command->input_timer;
        }
        else if (values->yaw != 0.f || values->pitch != 0.f)
        {
            values->pitch = 0.f;
            values->yaw = 0.f;
        }
        s_player_control_view *view = &g_player_control_globals->entries[controls->user];
        s_view_angles angles = view->angles;
        real total_pitch = values->pitch + angles.pitch;
        real pitch = total_pitch < -1.57079637f ? -1.57079637f : total_pitch > 1.57079637f ? 1.57079637f : total_pitch;
        real time = camera_track_find_pitch_time((s_camera_track_list *)camera.camera, pitch, alternate);
        vector3f direction;
        point3f offset;
        camera_track_sample((s_camera_track_list *)camera.camera, time, &offset, &direction, alternate);
        real final_yaw = angles.yaw + values->yaw;
        vector3f *forward = &command->forward;
        direction_from_angles(forward, final_yaw, pitch);
        real cosine = (real)cos(pitch);
        real sine = (real)sin(pitch);
        real distance = (real)sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
        command->distance = distance;
        command->offset.i = (cosine * distance + offset.x) * values->scale;
        command->offset.j = -values->scale * offset.y;
        command->offset.k = (sine * distance + offset.z) * values->scale;
        object_root_read_velocities(camera.unit_index, &command->velocity, 0);
        command->flags |= 1;
        vector3f_get_up_for_forward(forward, &command->up);
    }
    camera_command_make_valid(output);
    values->initialized = true;
}
