// @flags /O2 /arch:SSE /Gr
/* Sounds that scripts start: one sound several times, on an object or without a position, or a sound at an
   angle around the player's camera. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_records.h"
#include "object_markers.h"
#include "sound_permutation_timing.h"
#include <math.h>

struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

long sound_play_node_with_label(s_sound_label_play const *play, long object_index, short value, point3f const *position, vector3f const *direction);
long sound_play_request(s_sound_request const *request, long tag_index);
long sound_platform_playback_from_label(long label);

/* This function and the next are sound_play_on_marker and sound_play_nonspatial_with_label again, inlined to
   match the original's code. */
static inline long sound_play_on_object_marker(long object_index, long marker_name, s_sound_label_play const *play)
{
	s_object_marker marker;

	object_find_markers(object_index, marker_name, &marker, 1, false);
	return sound_play_node_with_label(play, object_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward);
}

static inline long sound_play_unpositioned(s_sound_label_play const *play)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.audible = 0;
	request.location.requested_audible = 0;
	request.location.scale = play->scale;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = sound_platform_playback_from_label(play->label);
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, play->tag_index);
}

/* a local player's camera (s_local_camera in local_cameras.h) with its matrix */
struct s_local_camera_matrix_view
{
	byte unknown00[6];
	bool active;
	byte unknown07;
	transform4x3f matrix;
	byte unknown3c[0x48 - 0x3c];
};

struct s_local_cameras_matrix_view
{
	byte unknown00[0x88];
	s_local_camera_matrix_view cameras[4];
};

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;

struct s_sound_class_distance_view
{
	real minimum_distance;
	byte unknown04[0x38 - 4];
};

struct s_sound_globals_class_distance_view
{
	byte unknown00[4];
	s_sound_class_distance_view *classes;
};

struct s_sound_promotion_distance_view
{
	byte unknown00[0x18];
	real minimum_distance;
};

struct s_unknown_5c;
s_unknown_5c *sound_class_by_index(short index);
dword vector3d_compress(vector3f const *vector);
void location_find_for_position(s_location *location, point3f const *point);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

static inline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Places a sound at its minimum distance in the first local camera's coordinates, then applies the
   camera's scale and rotation. The angle is in degrees from forward toward the left. Without a local
   player it reads the record before the first camera, as the original does. */
// @retail 0x189b20
void sound_play_at_camera_angle(long tag_index, real angle, real scale)
{
	s_local_camera_matrix_view *camera = &((s_local_cameras_matrix_view *)g_sound_system_globals)->cameras[local_player_first_index()];

	if (camera->active)
	{
		real radians = angle * 0.017453292f;
		vector3f direction;
		s_sound_definition *definition = sound_definition_get(tag_index);
		real distance;
		point3f point;
		s_sound_position position;

		direction.i = (real)cos(radians);
		direction.j = (real)sin(radians);
		direction.k = 0.0f;

		/* Flag 0x400 selects the sound class distance instead of the one in the sound globals. */
		if (definition->flags & 0x400)
			distance = ((s_sound_promotion_distance_view *)sound_class_by_index(definition->promotion_index))->minimum_distance;
		else
			distance = ((s_sound_globals_class_distance_view *)g_sound_globals_definition)->classes[definition->class_index].minimum_distance;

		real camera_scale = camera->matrix.scale;
		point.x = distance * direction.i;
		point.y = distance * direction.j;
		point.z = distance * direction.k;
		if (camera_scale != 1.0f)
		{
			point.x *= camera_scale;
			point.y *= camera_scale;
			point.z *= camera_scale;
		}
		position.position.x = camera->matrix.up.i * point.z + camera->matrix.left.i * point.y + camera->matrix.forward.i * point.x + camera->matrix.position.x;
		position.position.y = camera->matrix.up.j * point.z + camera->matrix.left.j * point.y + camera->matrix.forward.j * point.x + camera->matrix.position.y;
		position.position.z = camera->matrix.up.k * point.z + camera->matrix.left.k * point.y + camera->matrix.forward.k * point.x + camera->matrix.position.z;
		position.compressed_forward = vector3d_compress(g_real_math_forward3d);
		position.velocity = *g_real_math_zero_vector3d;
		location_find_for_position(&position.location, &position.position);
		sound_play_at_position(&position, scale, tag_index);
	}
}

// Starts a sound count times at once, on the object's marker with the name 0, or without a position when
// object_index is NONE.
// @retail 0x189a50
void sound_play_multiple(long tag_index, long object_index, real scale, long count)
{
	if (count)
	{
		s_sound_label_play play;

		play.label = NONE;
		play.tag_index = tag_index;
		play.scale = scale;
		play.variant = NULL;
		for (; count; count--)
		{
			if (object_index != NONE)
				sound_play_on_object_marker(object_index, 0, &play);
			else
				sound_play_unpositioned(&play);
		}
	}
}
