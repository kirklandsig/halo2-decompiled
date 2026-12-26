// @flags /O2 /Ob1 /arch:SSE /Gr
/* Decides from the local players' views whether a sound keeps its world position, and tests whether any of their
   cameras is within hearing range of a point. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "camera_modes.h"
#include "object_regions.h"
#include "local_player_lookup.h"
#include "sound_spatialization.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"
#include "player_datum.h"
#include "local_cameras.h"
#include "vector_magnitudes.h"

// Takes the world position from a sound that belongs to a local player. In first-person and follow views, world
// sounds from the local unit or any object attached above or below it lose spatial positioning, which means that they
// play without a position. The optional output identifies the first matching player.
// @retail 0x18d4f0
void sound_adjust_local_player_spatialization(long object_index, char *spatialization, long *local_player_index)
{
	if (local_player_index)
	{
		*local_player_index = NONE;
	}

	if (*spatialization == _sound_spatialization_in_world)
	{
		for (long i = 0; i < k_sound_listener_count; i++)
		{
			bool player_active = local_player_is_active(i);
			bool own_unit_view = player_active && ((1 << camera_get_view_type(i)) & k_camera_own_unit_view_mask) != 0;
			if (own_unit_view)
			{
				// Keep the second activity check with the unit lookup for the original compiler.
				long unit_index = local_player_is_active(i) ?
					((s_player_datum *)g_player_records->data)[g_local_player_assignments->entries[i] & k_record_pool_index_mask].unit_index : NONE;
				if (unit_index != NONE &&
					(object_is_descendant_of(unit_index, object_index) ||
					object_is_descendant_of(object_index, unit_index)))
				{
					if (local_player_index)
					{
						*local_player_index = i;
					}
					*spatialization = _sound_spatialization_none;
					return;
				}
			}
		}
	}
}

// Gets the spatialization mode of an object's sound after accounting for the local player's view.
// The definition can preserve the requested mode, which leaves local_player_index untouched.
// @retail 0x18d4b0
char sound_get_object_spatialization_mode(long tag_index, char spatialization, long object_index, long *local_player_index)
{
	s_sound_definition *sound = sound_definition_get(tag_index);
	char result = spatialization;

	if (!(sound->flags & _sound_definition_stays_positioned_flag))
	{
		sound_adjust_local_player_spatialization(object_index, &result, local_player_index);
	}
	return result;
}

// What the range test below reads of a camera. The view starts eight bytes before each s_local_camera to match the
// original's code.
struct s_listener_range_view
{
	byte unknown00[0xe];
	bool active;
	byte unknown0f[0x38 - 0xf];
	point3f position;
	byte unknown44[0x48 - 0x44];
};
CHECK_SIZE(s_listener_range_view, sizeof(s_local_camera));

/* the sound system globals with that view of the cameras */
struct s_listener_ranges
{
	byte unknown00[0x80];
	s_listener_range_view cameras[k_sound_listener_count];
};
CHECK_LAYOUT(offsetof(s_listener_ranges, cameras) + offsetof(s_listener_range_view, active) ==
	offsetof(s_local_cameras, cameras) + offsetof(s_local_camera, active));
CHECK_LAYOUT(offsetof(s_listener_ranges, cameras) + offsetof(s_listener_range_view, position) ==
	offsetof(s_local_cameras, cameras) + offsetof(s_local_camera, position));

/* The square of the distance between two points. */
static inline real distance_sq3f(point3f const *source, point3f const *listener)
{
	vector3f vector;

	vector3d_from_points3d(source, listener, &vector);
	return length_sq3f(&vector);
}

// Tells whether an active local camera is within the radius of a point. A camera exactly on the radius counts.
// @retail 0x18d670
bool sound_has_listener_in_range(point3f const *point, real radius)
{
	bool result = false;
	real radius_squared = radius * radius;

	for (long i = 0; i < k_sound_listener_count; i++)
	{
		s_listener_range_view *camera = &((s_listener_ranges *)g_sound_system_globals)->cameras[i];
		if (camera->active)
		{
			if (radius_squared >= distance_sq3f(point, &camera->position))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}
