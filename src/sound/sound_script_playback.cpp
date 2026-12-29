// @flags /O2 /arch:SSE /Gr
/* Sounds that scripts start: one sound several times, on an object or without a position, or a sound at an
   angle around the player's camera. For music changes see hs_looping_sound_set_alternate in hs_game_evaluators.cpp
   and looping_sound_start_or_continue in looping_sounds.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_playback.h"
#include "object_markers.h"
#include "sound_permutation_timing.h"
#include <math.h>
#include "sound_script_playback.h"
#include "sound_play_requests.h"
#include "sound_playback_lookup.h"
#include "local_cameras.h"
#include "sound_class_definitions.h"
#include "vector3d_compression.h"
#include "structure_location.h"

#define k_sound_radians_per_degree 0.017453292f

enum
{
	k_empty_marker_name = 0
};

/* Plays a sound that follows a named marker. This and the next function are inline copies of sound_play_on_marker and
   sound_play_nonspatial_with_label, to match the original's code. */
static inline long sound_play_on_object_marker(long object_index, long marker_name, s_sound_label_play const *play)
{
	s_object_marker marker;

	object_find_markers(object_index, marker_name, &marker, 1, false);
	return sound_play_node_with_label(play, object_index, marker.node_index, &marker.node_matrix.position,
		&marker.node_matrix.forward);
}

/* Plays a sound without a position. */
static inline long sound_play_unpositioned(s_sound_label_play const *play)
{
	s_sound_request request;

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatialization = _sound_spatialization_none;
	request.location.requested_spatialization = _sound_spatialization_none;
	request.location.scale = play->scale;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = sound_platform_playback_from_label(play->label);
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, play->tag_index);
}

/* Plays a sound at a fixed point of the world beside the first assigned local player's camera, if that camera is
   active. The distance is the sound's minimum distance times the camera scale. The angle runs in degrees from the
   camera's forward toward its left. The scale argument selects the lower gain, pitch and skip chance at 0 and the
   upper values at 1. With no assigned player, NONE indexes the memory before the cameras. */
// @retail 0x189b20
void sound_play_at_camera_angle(long tag_index, real angle_degrees, real scale)
{
	s_local_camera *camera = &((s_local_cameras *)g_sound_system_globals)->cameras[local_player_next_inline(NONE)];

	if (camera->active)
	{
		real radians = angle_degrees * k_sound_radians_per_degree;
		vector3f direction;
		s_sound_definition *definition = sound_definition_get(tag_index);
		real distance;
		point3f point;
		s_sound_position position;

		// The camera's forward and left axes span the circle at the sound's minimum distance.
		direction.i = (real)cos(radians);
		direction.j = (real)sin(radians);
		direction.k = 0.0f;

		if (definition->flags & _sound_definition_class_minimum_distance_flag)
			distance = sound_class_by_index(definition->sound_class_index)->minimum_distance;
		else
		{
			// The sound's own playback bounds are indexed directly to match the original's code.
			distance = g_sound_globals_definition->playback_bounds[
				definition->playback_bounds_index].minimum_distance;
		}

		// Transform the offset into a fixed point in the world.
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
		position.position.x = camera->matrix.up.i * point.z + camera->matrix.left.i * point.y +
			camera->matrix.forward.i * point.x + camera->matrix.position.x;
		position.position.y = camera->matrix.up.j * point.z + camera->matrix.left.j * point.y +
			camera->matrix.forward.j * point.x + camera->matrix.position.y;
		position.position.z = camera->matrix.up.k * point.z + camera->matrix.left.k * point.y +
			camera->matrix.forward.k * point.x + camera->matrix.position.z;
		position.compressed_forward = vector3d_compress(g_real_math_forward3d);
		position.velocity = *g_real_math_zero_vector3d;
		location_find_for_position(&position.location, &position.position);
		sound_play_at_position(&position, scale, tag_index);
	}
}

// Starts a sound count times on an object or, for object_index NONE, without a position. The empty marker name falls
// back to the object's first node.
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
				sound_play_on_object_marker(object_index, k_empty_marker_name, &play);
			else
				sound_play_unpositioned(&play);
		}
	}
}
