// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scripts control one active instance of a looping sound by tag. Object sounds also use
   the local players' cameras to decide whether to play and where the sound comes from. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"

bool looping_sound_has_detached_track(long tag_index);

/* In each 0x18-byte entry of g_object_looping_sounds, state identifies the kind of source. */
struct s_looping_sound_datum
{
	short salt;
	byte unknown02;
	byte state;
	word flag0 : 1;
	word is_stop_requested : 1;
	word uses_timed_fade : 1;
	word uses_fast_fade : 1;
	word flag4 : 1;
	word is_active_for_tag : 1;
	word flag6 : 1;
	word flag7 : 1;
	word unknown04 : 8;
	byte unknown06[6];
	long tag_index;
	byte unknown10[8];
};

long __stdcall looping_sound_find_by_tag(long tag_index);

static inline s_looping_sound_datum *looping_sound_get(long index)
{
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (index & 0xffff);
}

/* Clear bit 5 on the previous instance. Set it on the replacement only if the tag matches.
   Passing NONE for looping_sound_index leaves the previous instance unmarked. */
// @retail 0x18d290
void looping_sound_set_active_instance(long tag_index, long looping_sound_index)
{
	long index = looping_sound_find_by_tag(tag_index);

	if (index != NONE)
	{
		s_looping_sound_datum *looping_sound = looping_sound_get(index);
		if (looping_sound->tag_index == tag_index)
		{
			looping_sound->is_active_for_tag = false;
		}
	}
	if (looping_sound_index != NONE)
	{
		s_looping_sound_datum *looping_sound = looping_sound_get(looping_sound_index);
		if (looping_sound->tag_index == tag_index)
		{
			looping_sound->is_active_for_tag = true;
		}
	}
}

// Mode 0 leaves the fade flags unchanged. Mode 1 requests the configured fade, which takes
// precedence over the 0.01-second fade requested by mode 2. With neither flag the track ends
// normally. The second lookup clears any second active mark without stopping that loop.
// @retail 0x18d2e0
void looping_sound_stop_with_mode(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long index = looping_sound_find_by_tag(tag_index);
		if (index != NONE)
		{
			s_looping_sound_datum *looping_sound = looping_sound_get(index);
			looping_sound->is_active_for_tag = false;
			looping_sound_get(index)->is_stop_requested = true;

			long other_index = looping_sound_find_by_tag(tag_index);
			if (other_index != NONE)
			{
				s_looping_sound_datum *other = looping_sound_get(other_index);
				if (other->tag_index == tag_index)
				{
					other->is_active_for_tag = false;
				}
			}

			switch (mode)
			{
			case 1:
				looping_sound->uses_timed_fade = true;
				break;
			case 2:
				looping_sound->uses_fast_fade = true;
				break;
			}
		}
	}
}

// Ambient sources (0) and detached sources (4) trigger a timed fade of the tag's active
// instance if any track calls for detached playback.
// @retail 0x18d3d0
void looping_sound_fade_detached_sources(void)
{
	s_record_pool *array = g_object_looping_sounds;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_looping_sound_datum *looping_sound = (s_looping_sound_datum *)array->data + (datum & 0xffff);

		if (looping_sound->state == 0 || looping_sound->state == 4)
		{
			long tag_index = looping_sound->tag_index;
			if (looping_sound_has_detached_track(tag_index))
			{
				looping_sound_stop_with_mode(tag_index, 1);
			}
		}

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
}

/* Each 0x21c-byte player record identifies the unit to check for attached sounds. */
struct s_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

long camera_get_view_type(long index);
bool object_is_descendant_of(long ancestor_index, long object_index);

bool local_player_is_active(long local_player_index);

// In first-person and follow views, sounds from the local unit or any object attached
// above or below it lose spatial positioning. The optional output identifies the first matching player.
// @retail 0x18d4f0
void sound_adjust_local_player_spatialization(long object_index, char *audible, long *local_player_index)
{
	if (local_player_index)
	{
		*local_player_index = NONE;
	}

	if (*audible == 1)
	{
		for (long i = 0; i < 4; i++)
		{
			bool exists = local_player_is_active(i);
			bool split = exists && ((1 << camera_get_view_type(i)) & 3) != 0;
			if (split)
			{
				long unit_index = local_player_is_active(i) ? ((s_player_view *)g_player_records->data)[g_local_player_assignments->entries[i] & 0xffff].unit_index : NONE;
				if (unit_index != NONE && (object_is_descendant_of(unit_index, object_index) || object_is_descendant_of(object_index, unit_index)))
				{
					if (local_player_index)
					{
						*local_player_index = i;
					}
					*audible = 0;
					return;
				}
			}
		}
	}
}

struct s_sound_definition_flags
{
	byte flags;
};

// Bit 2 on the sound tag preserves the requested spatial mode and leaves local_player_index untouched.
// @retail 0x18d4b0
char sound_get_object_spatialization_mode(long tag_index, char audible, long object_index, long *local_player_index)
{
	s_sound_definition_flags *sound = (s_sound_definition_flags *)g_tag_instances[tag_index & 0xffff].bytes;
	char result = audible;

	if (!(sound->flags & 4))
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
	s_local_camera cameras[4];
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

	for (long i = 0; i < 4; i++)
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

struct s_globals_sound_view
{
	byte unknown00[0x54];
	real loop_fade_time;
};

struct s_tag_header_alt_view
{
	byte unknown00[0x14];
	long sound_globals_tag_index;
};

struct s_tag_header_globals_alt_view
{
	byte unknown00[0xc0];
	void *header;
	s_tag_header_alt_view *header_alt;
};

// A timed stop uses the sound globals tag's fade duration in seconds, or four seconds for NONE.
// @retail 0x18d6e0
real looping_sound_get_fade_duration(void)
{
	real result = 4.0f;
	s_tag_header_globals_alt_view *globals = (s_tag_header_globals_alt_view *)g_globals_tag;
	s_tag_header_alt_view *header = globals->header ? globals->header_alt : NULL;
	long tag_index = header->sound_globals_tag_index;

	if (tag_index != NONE)
	{
		result = ((s_globals_sound_view *)g_tag_instances[tag_index & 0xffff].bytes)->loop_fade_time;
	}
	return result;
}
