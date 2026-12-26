// @flags /O2 /Ob1 /arch:SSE /Gr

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

/* Local listeners determine whether a sound keeps its world position and whether any camera
   is within its hearing range. */

/* a player, viewed for the unit */
struct s_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

// In first-person and follow views, sounds from the local unit or any object attached
// above or below it lose spatial positioning. The optional output identifies the first matching player.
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
			bool exists = local_player_is_active(i);
			bool own_unit_view = exists && ((1 << camera_get_view_type(i)) & k_camera_own_unit_view_mask) != 0;
			if (own_unit_view)
			{
				long unit_index = local_player_is_active(i) ?
					((s_player_view *)g_player_records->data)[g_local_player_assignments->entries[i] & 0xffff].unit_index : NONE;
				if (unit_index != NONE && (object_is_descendant_of(unit_index, object_index) ||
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

// The definition can preserve the requested spatial mode, which leaves local_player_index untouched.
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

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;

struct s_local_camera
{
	byte unknown00[0xe];
	bool active;
	byte unknown0f[0x38 - 0xf];
	point3f position;
	byte unknown44[0x48 - 0x44];
};

struct s_local_cameras
{
	byte unknown00[0x80];
	s_local_camera cameras[k_sound_listener_count];
};

static inline real distance_sq3f(point3f const *a, point3f const *b)
{
	vector3f vector;

	vector3d_from_points3d(a, b, &vector);
	return length_sq3f(&vector);
}

// An active local camera exactly on the radius is close enough to hear the sound.
// @retail 0x18d670
bool sound_has_listener_in_range(point3f const *point, real radius)
{
	bool result = false;
	real radius_squared = radius * radius;

	for (long i = 0; i < k_sound_listener_count; i++)
	{
		s_local_camera *camera = &((s_local_cameras *)g_sound_system_globals)->cameras[i];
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
