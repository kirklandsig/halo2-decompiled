// @flags /O2 /Ob1 /arch:SSE /Gr
/* Starts sounds: at a place in the world, on a node or marker of an object, or without a place. Each function
   fills in a request, which sound_play_request turns into the state that the sound system starts from. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_records.h"
#include "object_markers.h"
#include "local_cameras.h"
#include <math.h>

long sound_impulse_slot_acquire(long tag_index);
real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);
void object_dispatch_sound_started(long object_index, long tag_index, long sound_index);
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;

struct s_sound_tag_flags
{
	byte flags;
};

/* An object that makes a sound. For a weapon, bit 0 of item_flags means that the unit unit_index holds it. */
struct s_source_object
{
	byte unknown00[0x12c];
	byte item_flags;
	byte unknown12d[0x154 - 0x12d];
	long unit_index;
};

struct s_source_object_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_source_object *object;
};

/* A sound marker (s_sound_marker) as it is built here. With bit 1 of flags the sound goes to the left and
   right channels at left_gain and right_gain, decibels as the bits of a real, instead of being placed in
   space. */
struct s_sound_source_description
{
	char node_index;
	byte flags;
	byte unknown02[2];
	point3f position;
	vector3f direction;
	long left_gain;
	long right_gain;
	long holder_index;
};

static inline s_source_object_header *source_object_header(long object_index)
{
	return (s_source_object_header *)g_object_headers->data + (object_index & 0xffff);
}

// Tells whether the object is a weapon and the sound's flag 0x40 ties the sound to the unit that holds it.
// @retail 0x189010
bool sound_source_is_weapon_linked(long tag_index, long object_index)
{
	bool result = false;

	if (tag_index != NONE && (((s_sound_tag_flags *)g_tag_instances[tag_index & 0xffff].bytes)->flags & 0x40) && object_index != NONE)
	{
		if ((1 << source_object_header(object_index)->type) & 4)
		{
			result = true;
		}
	}
	return result;
}

dword vector3d_compress(vector3f const *vector);
struct s_sound_label_play;
long sound_play_node_with_label(s_sound_label_play const *play, long object_index, short value, point3f const *position, vector3f const *direction);
long sound_play_relative_to_camera(s_sound_position const *position, long object_index, long tag_index, real scale);

// Fills in all of the description but its flags and gains. value is the node, where NONE means the first, and
// position and direction are relative to it. holder_index becomes the unit that holds the weapon, or NONE.
// @retail 0x1892a0
void sound_marker_initialize(short value, point3f const *position, vector3f const *direction, long tag_index, long object_index, s_sound_source_description *description)
{
	description->position = *position;
	description->direction = *direction;
	description->holder_index = NONE;
	description->node_index = value == NONE ? (char)0 : (char)value;
#if GAME_BUILD
	/* nobody sets these. A new sound shares the voice of one on the same place of the same object when the two markers are
	   the same byte for byte (sound_marker_is_equal), so what the stack held here would decide it. In the console's code
	   that was the same from one such sound to the next, and they shared */
	description->unknown02[0] = description->unknown02[1] = 0;
	description->left_gain = description->right_gain = 0;
#endif

	if (object_index != NONE && sound_source_is_weapon_linked(tag_index, object_index))
	{
		s_source_object_header *header = source_object_header(object_index);
		if ((1 << header->type) & 4)
		{
			s_source_object *object = header->object;
			if (object->item_flags & 1)
			{
				long value154 = object->unit_index;
				if (value154 != NONE)
				{
					description->holder_index = value154;
				}
			}
		}
	}
}

/* The flags of a sound class. */
struct s_sound_class_play_flags
{
	byte unknown00[8];
	word flag0 : 1;
	word shares_object_voice : 1;
	word extends_ambience_timers : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
	word unknown0a : 7;
	word adds_nonspatial_output : 1;
	word : 8;
};

/* A sound's definition; duration is in milliseconds. */
struct s_sound_play_tag
{
	word flags;
	char class_index;
	byte unknown03[0x10 - 3];
	long duration;
};

struct s_unknown_5c;
s_unknown_5c *sound_class_by_index(short index);
long sound_platform_playback_from_label(long label);
void sound_adjust_local_player_spatialization(long object_index, char *audible, long *local_player_index);

// Starts a sound from a request and returns its index, or NONE. The variant, if given, is the pitch range
// and the permutation to play. If the sound class extends the ambience timers, latest_sound_end_time moves
// to 10 ticks after the sound's end, and so does ducking_end_time for a sound that is heard everywhere.
// @retail 0x189fe0
long sound_play_request(s_sound_request const *request, long tag_index)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		s_sound_play_tag *sound = (s_sound_play_tag *)g_tag_instances[tag_index & 0xffff].bytes;
		s_sound_source_callbacks const *source = request->source;
		s_sound_play_state state;
		long priority = request->location.audible ? 3 : 1;
		state.flags = 5;
		source ? (state.flags |= 0x20) : (state.flags &= ~0x20);
		request->object_index != NONE ? (state.flags |= 8) : (state.flags &= ~8);
		request->platform_playback != NONE ? (state.flags |= 0x100) : (state.flags &= ~0x100);
		// This writes the padding after priority too. Written this way to match the original's code.
		*(long *)&state.priority = priority;
		state.location = request->location;
		state.object_index = request->object_index;
		state.source = source;
		state.platform_playback = request->platform_playback;

		if (TEST_FIELD_BIT(((s_sound_class_play_flags *)sound_class_by_index(sound->class_index))->adds_nonspatial_output) && !(sound->flags & 0x100))
		{
			state.location.flags |= 0x800;
		}

		if (request->marker)
		{
			state.marker = *request->marker;
			state.source_data_size = sizeof(s_sound_marker);
		}
		else
		{
			state.source_data_size = 0;
		}

		char const *variant = request->variant;
		if (variant && variant[1] != NONE && variant[0] != NONE)
		{
			state.flags |= 0x400;
			state.variant0 = request->variant[0];
			state.variant1 = request->variant[1];
		}

		result = sound_play_with_effect(&state, tag_index);
		if (result != NONE)
		{
			s_sound_class_play_flags *sound_class = (s_sound_class_play_flags *)sound_class_by_index(sound->class_index);
			if (TEST_FIELD_BIT(sound_class->shares_object_voice) && TEST_FIELD_BIT(sound_class->extends_ambience_timers))
			{
				long end_time = g_game_time_globals->game_time + real_to_long((real)g_game_time_globals->ticks_per_second * ((real)sound->duration * 0.001f)) + 10;

				g_object_looping_sound_globals->latest_sound_end_time = end_time > g_object_looping_sound_globals->latest_sound_end_time ? end_time : g_object_looping_sound_globals->latest_sound_end_time;
				if (TEST_FIELD_BIT(state.location.forces_effect_audibility) || TEST_FIELD_BIT(state.location.adds_nonspatial_output) || !state.location.audible)
				{
					g_object_looping_sound_globals->ducking_end_time = end_time > g_object_looping_sound_globals->ducking_end_time ? end_time : g_object_looping_sound_globals->ducking_end_time;
				}
			}
		}
	}
	return result;
}

// Plays a sound at a fixed place in the world.
// @retail 0x1895f0
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = scale;
	request.location.audible = 1;
	request.location.requested_audible = 1;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, tag_index);
}

/* A sound to play. label is the name of its platform playback settings, and variant, which may be NULL, its
   pitch range and permutation. */
struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

// Plays a sound at a fixed place in the world with the platform playback settings of a label. Ignores
// variant.
// @retail 0x189650
long sound_play_position_with_label(s_sound_position const *position, s_sound_label_play const *play)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = play->scale;
	request.location.audible = 1;
	request.location.requested_audible = 1;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = sound_platform_playback_from_label(play->label);
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, play->tag_index);
}

// Plays a sound that has no place in the world.
// @retail 0x1896c0
long sound_play_nonspatial(real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.audible = 0;
	request.location.requested_audible = 0;
	request.location.gain = 0;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	// Written this way to match the original's code.
	long requested_tag_index = *(long const volatile *)&tag_index;
	request.location.scale = scale;
	request.object_index = NONE;
	request.platform_playback = NONE;
	return sound_play_request(&request, requested_tag_index);
}

void __stdcall game_event_sound_on_stop(long a, long b, long c);
extern s_sound_source_callbacks const g_sound_source_event_callback_table = { NULL, NULL, NULL, NULL, game_event_sound_on_stop, NULL, NULL, NULL };

// Plays a sound of the game event queue. When it stops, game_event_sound_on_stop lets the next one start.
// @retail 0x189710
long sound_play_queued_event(real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.audible = 0;
	request.location.requested_audible = 0;
	request.location.gain = 0;
	request.marker = NULL;
	request.variant = NULL;
	// Written this way to match the original's code.
	long requested_tag_index = *(long const volatile *)&tag_index;
	request.location.scale = scale;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.source = &g_sound_source_event_callback_table;
	return sound_play_request(&request, requested_tag_index);
}

// Plays a sound without a place, with the platform playback settings of a label. Ignores variant.
// @retail 0x189760
long sound_play_nonspatial_with_label(s_sound_label_play const *play)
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

// Plays a sound that follows an object. The source's update function gives the first place; if it fails,
// nothing plays and the result is NONE. audible is 1 for a sound in space, which becomes 0, a sound without
// a place, when the object belongs to a local player in first person or following view.
// @retail 0x189340
long sound_play_from_object(long object_index, long tag_index, long audible, s_sound_marker const *marker, s_sound_source_callbacks const *source, real scale, long platform_playback, char const *variant)
{
	s_sound_request request;

	request.location.flags = 0;
	char local_audible = (char)audible;
	sound_adjust_local_player_spatialization(object_index, &local_audible, NULL);
	request.location.audible = local_audible;
	request.location.requested_audible = local_audible;
	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.gain = 0;
	request.location.spatial.location.leaf_index = NONE;
	request.location.spatial.location.cluster_index = NONE;
	request.location.spatial.location.bsp_index = g_scenario_loaded_structure;
	request.location.scale = scale;
	request.variant = variant;

	if (source->update(object_index, tag_index, marker, &request.location))
	{
		request.platform_playback = platform_playback;
		request.object_index = object_index;
		request.marker = marker;
		request.source = source;
		return sound_play_request(&request, tag_index);
	}
	return NONE;
}

void sound_marker_initialize(short value, point3f const *position, vector3f const *direction, long tag_index, long object_index, s_sound_source_description *description);
extern point3f *g_real_math_origin3d;
extern s_sound_source_callbacks const g_sound_source_directional_callback_table;

/* The gains of the left and right channel for a sound in front of, beside and behind the camera. */
struct s_sound_globals_side_view
{
	long front[2];
	long side[2];
	long back[2];
};

struct s_tag_header_alt_sound_view
{
	byte unknown00[0x14];
	long sound_globals_tag_index;
};

struct s_tag_header_globals_sound_view
{
	byte unknown00[0xc0];
	void *header;
	s_tag_header_alt_sound_view *header_alt;
};

struct s_local_camera_view
{
	byte unknown00[0x18];
	vector3f forward;
	byte unknown24[0x30 - 0x24];
	point3f position;
};

// Plays a sound of an object at a place in the world. If the object belongs to a local player in first
// person or following view, the sound goes straight to the speakers instead, with the gains for its side of
// the camera. Flag 4 of the sound turns that off. Beside means within 0.01 world units of the plane through
// the camera.
// @retail 0x189400
long sound_play_relative_to_camera(s_sound_position const *position, long object_index, long tag_index, real scale)
{
	long local_player_index = NONE;
	bool play_at_position = true;

	if (object_index != NONE)
	{
		char audible = 1;
		if (!(((s_sound_play_tag *)g_tag_instances[tag_index & 0xffff].bytes)->flags & 4))
		{
			sound_adjust_local_player_spatialization(object_index, &audible, &local_player_index);
		}

		play_at_position = audible == 1;
		if (!play_at_position && local_player_index != NONE)
			play_at_position = !local_camera_get(local_player_index)->active;
	}

	if (play_at_position)
		return sound_play_at_position(position, scale, tag_index);

	s_sound_source_description description;

	description.flags = 0;
	sound_marker_initialize(NONE, g_real_math_origin3d, (vector3f *)g_real_math_forward3d, tag_index, object_index, &description);

	s_tag_header_globals_sound_view *globals = (s_tag_header_globals_sound_view *)g_globals_tag;
	s_tag_header_alt_sound_view *header = globals->header ? globals->header_alt : NULL;
	long sound_globals_tag_index = header->sound_globals_tag_index;
	if (sound_globals_tag_index != NONE)
	{
		s_sound_globals_side_view *sides = (s_sound_globals_side_view *)g_tag_instances[sound_globals_tag_index & 0xffff].bytes;
		s_local_camera_view *camera = (s_local_camera_view *)local_camera_get(local_player_index);
		plane3f plane;

		plane.n = camera->forward;
		plane.d = dot3f((vector3f const *)&camera->position, &plane.n);
		real distance = plane_distance_to_point(&plane, &position->position);

		if ((real)fabs(distance) <= 0.01f)
		{
			description.left_gain = sides->side[0];
			description.right_gain = sides->side[1];
		}
		else if (distance > 0.0f)
		{
			description.left_gain = sides->front[0];
			description.right_gain = sides->front[1];
		}
		else
		{
			description.left_gain = sides->back[0];
			description.right_gain = sides->back[1];
		}
		description.flags |= 2;
	}
	return sound_play_from_object(object_index, tag_index, 0, (s_sound_marker *)&description, &g_sound_source_directional_callback_table, scale, NONE, NULL);
}

extern s_sound_source_callbacks const g_sound_source_object_callback_table;
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table;

// Plays a sound that follows a node of an object. value is the node, where NONE means the first, and
// position and direction are relative to it.
// @retail 0x189060
long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction, real scale, long tag_index)
{
	// Written this way to match the original's code.
	short const *node_reference = &value;
	s_sound_source_description description;

	description.flags = 0;
	sound_marker_initialize(*node_reference, position, direction, tag_index, object_index, &description);
	return sound_play_from_object(object_index, tag_index, 1, (s_sound_marker *)&description, sound_source_is_weapon_linked(tag_index, object_index) ? &g_sound_source_weapon_callback_table : &g_sound_source_object_callback_table, scale, NONE, NULL);
}

// The same as sound_play_on_node, with the variant and the platform playback settings of play.
// @retail 0x1890c0
long sound_play_node_with_label(s_sound_label_play const *play, long object_index, short value, point3f const *position, vector3f const *direction)
{
	long result = NONE;
	s_sound_source_description description;
	s_sound_request request;
	char audible;

	description.flags = 0;
	audible = 1;
	sound_adjust_local_player_spatialization(object_index, &audible, NULL);
	sound_marker_initialize(value, position, direction, play->tag_index, object_index, &description);
	request.location.audible = audible;
	request.location.requested_audible = audible;
	request.location.spatial.location.leaf_index = NONE;
	request.location.spatial.location.cluster_index = NONE;
	request.location.spatial.location.bsp_index = g_scenario_loaded_structure;
	request.variant = play->variant;
	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.gain = 0;
	request.location.scale = play->scale;

	if (sound_source_update_object(object_index, play->tag_index, (s_sound_marker *)&description, &request.location))
	{
		request.object_index = object_index;
		request.marker = (s_sound_marker *)&description;
		request.platform_playback = sound_platform_playback_from_label(play->label);
		request.source = sound_source_is_weapon_linked(play->tag_index, object_index) ? &g_sound_source_weapon_callback_table : &g_sound_source_object_callback_table;
		result = sound_play_request(&request, play->tag_index);
	}
	return result;
}

// Plays a sound that follows a marker of an object, or the object's first node if it has no such marker.
// @retail 0x1891d0
long sound_play_on_marker(long object_index, long marker_name, s_sound_label_play const *play)
{
	s_object_marker marker;

	object_find_markers(object_index, marker_name, &marker, 1, false);
	return sound_play_node_with_label(play, object_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward);
}

// Plays a sound where a marker of an object is now; it does not follow the marker. Of play only the sound
// and the scale are used.
// @retail 0x189210
long sound_play_at_marker_position(long object_index, s_sound_label_play const *play, long marker_name)
{
	s_object_marker marker;
	s_sound_position position;

	object_find_markers(object_index, marker_name, &marker, 1, false);
	position.position = marker.matrix.position;
	position.compressed_forward = vector3d_compress(&marker.matrix.forward);
	position.velocity = *g_real_math_zero_vector3d;
	object_get_root_location(object_index, &position.location);
	return sound_play_relative_to_camera(&position, object_index, play->tag_index, play->scale);
}

long camera_get_view_type(long local_player_index);
real sound_definition_get_audible_radius(long definition_index);
real vector3f_normalize_get_length(vector3f *vector);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

// Written this way to match the original's code.
#pragma inline_depth(0)
/* Plays the sound of a projectile that flies past a local player's camera; true if it played. origin and
   direction are the projectile's movement in this tick, which must pass the point nearest to the camera
   within the sound's maximum distance. unit_index is the player who fired: in first person and following
   view players do not hear their own shots. The offset from the camera is multiplied by the distance
   without being made a unit vector first, so the sound plays at the square of the true distance, as in the
   original. */
// @retail 0x1897c0
bool sound_play_projectile_flyby(long local_player_index, long unit_index, long tag_index, s_location const *location, point3f const *origin, vector3f const *direction)
{
	bool is_started = false;
	{
		s_local_camera *camera = &((s_local_cameras *)g_sound_system_globals)->cameras[local_player_index];

		if (!camera->active)
		{
			goto done;
		}

		if ((1 << camera_get_view_type(local_player_index)) & 3)
		{
			long player_unit_index = NONE;
			if (local_player_index != NONE)
				player_unit_index = g_local_player_assignments->entries[local_player_index];
			if (unit_index == player_unit_index)
			{
				goto done;
			}
		}

		real maximum_distance = sound_definition_get_audible_radius(tag_index);
		vector3f to_camera;
		vector3f perpendicular;
		vector3f projection;
		real length_squared;

		to_camera.i = camera->position.x - origin->x;
		to_camera.j = camera->position.y - origin->y;
		to_camera.k = camera->position.z - origin->z;
		length_squared = (direction->j * direction->j + direction->k * direction->k + direction->i * direction->i);
		if (length_squared != 0.0f)
		{
			real dot_product = direction->k * to_camera.k;
			dot_product += direction->i * to_camera.i;
			dot_product += direction->j * to_camera.j;
			real t = dot_product / length_squared;

			projection.i = direction->i * t;
			projection.j = direction->j * t;
			projection.k = direction->k * t;
			perpendicular.i = to_camera.i - projection.i;
			perpendicular.j = to_camera.j - projection.j;
			perpendicular.k = to_camera.k - projection.k;
		}
		else
		{
			perpendicular = to_camera;
			projection.i = 0.0f;
			projection.j = 0.0f;
			projection.k = 0.0f;
		}

		real along = (direction->k * projection.k + direction->j * projection.j + direction->i * projection.i);
		if (along >= 0.0f && (direction->j * direction->j + direction->k * direction->k + direction->i * direction->i) > along)
		{
			real distance_squared = (perpendicular.k * perpendicular.k + perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i);

			if (maximum_distance * maximum_distance > distance_squared)
			{
				s_sound_position position;
				vector3f forward = *direction;
				// A long double to match the original's code.
				long double distance = -sqrt((double)distance_squared);

				position.position.x = (real)(perpendicular.i * distance + camera->position.x);
				position.position.y = (real)(perpendicular.j * distance + camera->position.y);
				position.position.z = (real)(perpendicular.k * distance + camera->position.z);
				vector3f_normalize_get_length(&forward);
				position.compressed_forward = vector3d_compress(&forward);
				position.velocity = *g_real_math_zero_vector3d;
				position.location = *location;
				sound_play_at_position(&position, 1.0f, tag_index);
				is_started = true;
			}
		}
	}
done:
	return is_started;
}
#pragma inline_depth(255)
