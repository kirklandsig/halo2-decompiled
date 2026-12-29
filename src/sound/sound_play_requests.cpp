// @flags /O2 /Ob1 /arch:SSE /Gr
/* Starts sounds at a fixed world position, on an object or without a position. Start at sound_play_request, which
   turns a request into the initial playback state. The functions below it fill in requests for it.
   The last one plays the sound of a projectile that flies past a player.
   On an object a sound follows a marker, a position and direction relative to one of the object's nodes.
   The play functions returning a long give the playing sound's index or NONE on failure. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "sound_spatialization.h"
#include "x87_round.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_records.h"
#include "object_markers.h"
#include "object_datum.h"
#include "items.h"
#include "weapons.h"
#include "sound_permutation_choice.h"
#include "local_cameras.h"
#include <math.h>
#include "sound_play_requests.h"
#include "sound_source_callbacks.h"
#include "vector3d_compression.h"
#include "sound_class_definitions.h"
#include "sound_playback_lookup.h"
#include "game_event_sounds.h"
#include "camera_modes.h"
#include "sound_definition_bounds.h"
#include "sound_permutation_timing.h"
#include "vector_magnitudes.h"
#include "port_differences.h"

enum
{
	k_ticks_past_sound_end = 10	/* added to the expected end of a sound */
};

#define k_seconds_per_millisecond 0.001f
#define k_listener_center_tolerance 0.01f

/* Returns a pointer to the object's header in g_object_headers. */
static inline s_object_header_datum *source_object_header(long object_index)
{
	return (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
}

// Returns true if the object is a weapon and its sound counts simultaneous voices by holder.
// With the weapon callbacks, weapons held by one unit count as one source for the same sound.
// This test does not check for a holder.
// @retail 0x189010
bool sound_source_is_weapon_linked(long tag_index, long object_index)
{
	bool result = false;

	// Only the low byte of the flags is read, to match the original's code.
	if (tag_index != NONE &&
		(*(byte *)&((s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->flags &
		_sound_definition_counts_voices_by_holder_flag) &&
		object_index != NONE)
	{
		if ((1 << source_object_header(object_index)->type) & k_object_weapon_flag)
		{
			result = true;
		}
	}
	return result;
}

// Sets the marker's node (NONE selects the first), node-relative position and direction.
// Only a held weapon whose sound counts voices by holder (sound_source_is_weapon_linked) supplies a holder_index.
// Otherwise it is NONE.
// The caller initializes the marker's flags. The description stores those flags as a byte.
// Playback reads the same record as an s_sound_marker with individual flag bits.
// @retail 0x1892a0
void sound_marker_initialize(short node_index, point3f const *position, vector3f const *direction,
	long tag_index, long object_index, s_sound_source_description *description)
{
	description->position = *position;
	description->direction = *direction;
	description->holder_index = NONE;
	description->node_index = node_index == NONE ? (char)0 : (char)node_index;
	// sound_marker_is_equal compares the whole marker for voice sharing, the unused bytes too.
	PORT_ONLY(description->padding[0] = description->padding[1] = 0;)
	PORT_ONLY(description->left_gain = description->right_gain = 0;)

	if (object_index != NONE && sound_source_is_weapon_linked(tag_index, object_index))
	{
		s_object_header_datum *header = source_object_header(object_index);
		if ((1 << header->type) & k_object_weapon_flag)
		{
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)header->object;
			if (weapon->item_flags & k_item_carried_flag)
			{
				long unit_index = weapon->unit_index;
				if (unit_index != NONE)
				{
					description->holder_index = unit_index;
				}
			}
		}
	}
}

// Reads shares_object_voice and extends_sound_end_times from s_sound_class_settings.
// The short view keeps this a 16-bit load. The full class also loads the next flag word.
struct s_sound_class_play_flags
{
	byte unknown00[8];
	word unknown08_0 : 1;
	word shares_object_voice : 1;
	word extends_sound_end_times : 1;
	word unknown08_3 : 13;
};
CHECK_SIZE(s_sound_class_play_flags, offsetof(s_sound_class_settings, flags));

// Starts a sound and returns its index or NONE. If both indices in the request's variant are set, they
// select a pitch range, the set of variations for one band of pitch, and one variation (permutation)
// within it. Otherwise playback chooses both.
// Classes with both shares_object_voice and extends_sound_end_times can extend latest_sound_end_time
// to a little past the expected end. For these classes, forced audibility or nonspatial output can
// also extend ducking, the time other sounds play at a lower volume.
// @retail 0x189fe0
long sound_play_request(s_sound_request const *request, long tag_index)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		s_sound_source_callbacks const *source = request->source;
		s_sound_play_state state;

		// Tell playback which optional fields it can read from this request.
		long sound_flags = request->location.spatialization ?
			_sound_flag_common | _sound_flag_positional : _sound_flag_common;
		state.flags = k_sound_play_state_common_flags;
		source ? (state.flags |= _sound_play_state_has_source_flag) :
			(state.flags &= ~_sound_play_state_has_source_flag);
		request->object_index != NONE ? (state.flags |= _sound_play_state_has_object_flag) :
			(state.flags &= ~_sound_play_state_has_object_flag);
		request->platform_playback != NONE ? (state.flags |= _sound_play_state_has_platform_playback_flag) :
			(state.flags &= ~_sound_play_state_has_platform_playback_flag);
		// A four-byte store writes sound_flags to match the original's code.
		// It also clears the two padding bytes after sound_flags.
		*(long *)&state.sound_flags = sound_flags;
		state.location = request->location;
		state.object_index = request->object_index;
		state.source = source;
		state.platform_playback = request->platform_playback;

		// A class can send a second copy of a positioned sound to the nonspatial output.
		if (TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->adds_nonspatial_output) &&
			!(sound->flags & _sound_definition_ignores_class_output_flag))
		{
			state.location.flags |= 1 << (long)_sound_location_adds_nonspatial_output_bit;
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

		// If either index of the variant is NONE, playback chooses both.
		s_sound_permutation_choice const *variant = request->variant;
		if (variant && variant->permutation_index != NONE && variant->pitch_range_index != NONE)
		{
			state.flags |= _sound_play_state_has_permutation_flag;
			// Both indices are reread through request->variant to match the original's code.
			state.pitch_range_index = request->variant->pitch_range_index;
			state.permutation_index = request->variant->permutation_index;
		}

		// sound_play_with_effect can set forces_effect_audibility. Only a sound that starts can extend ducking.
		result = sound_play_with_effect(&state, tag_index);
		if (result != NONE)
		{
			s_sound_class_play_flags *sound_class =
				(s_sound_class_play_flags *)sound_class_by_index(sound->sound_class_index);
			if (TEST_FIELD_BIT(sound_class->shares_object_voice) &&
				TEST_FIELD_BIT(sound_class->extends_sound_end_times))
			{
				long end_time = g_game_time_globals->game_time +
					real_to_long((real)g_game_time_globals->ticks_per_second *
						((real)sound->duration * k_seconds_per_millisecond)) + k_ticks_past_sound_end;

				g_object_looping_sound_globals->latest_sound_end_time =
					end_time > g_object_looping_sound_globals->latest_sound_end_time ?
					end_time : g_object_looping_sound_globals->latest_sound_end_time;
				if (TEST_FIELD_BIT(state.location.forces_effect_audibility) ||
					TEST_FIELD_BIT(state.location.adds_nonspatial_output) || !state.location.spatialization)
				{
					g_object_looping_sound_globals->ducking_end_time =
						end_time > g_object_looping_sound_globals->ducking_end_time ?
						end_time : g_object_looping_sound_globals->ducking_end_time;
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

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = scale;
	request.location.spatialization = _sound_spatialization_in_world;
	request.location.requested_spatialization = _sound_spatialization_in_world;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, tag_index);
}

// Plays a sound at a fixed place in the world with the platform playback settings (filters, oscillators and effects)
// that a label names. Ignores play->variant.
// @retail 0x189650
long sound_play_position_with_label(s_sound_position const *position, s_sound_label_play const *play)
{
	s_sound_request request;

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = play->scale;
	request.location.spatialization = _sound_spatialization_in_world;
	request.location.requested_spatialization = _sound_spatialization_in_world;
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

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatialization = _sound_spatialization_none;
	request.location.requested_spatialization = _sound_spatialization_none;
	request.location.gain = 0;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	// The tag index is read through a volatile pointer to match the original's code.
	long requested_tag_index = *(long const volatile *)&tag_index;
	request.location.scale = scale;
	request.object_index = NONE;
	request.platform_playback = NONE;
	return sound_play_request(&request, requested_tag_index);
}

extern s_sound_source_callbacks const g_sound_source_event_callback_table =
{
	NULL, NULL, NULL, NULL, game_event_sound_on_stop, NULL, NULL, NULL
};

// Plays a sound of the game event queue. When it stops, game_event_sound_on_stop lets the next one start.
// @retail 0x189710
long sound_play_queued_event(real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatialization = _sound_spatialization_none;
	request.location.requested_spatialization = _sound_spatialization_none;
	request.location.gain = 0;
	request.marker = NULL;
	request.variant = NULL;
	// The tag index is read through a volatile pointer to match the original's code.
	long requested_tag_index = *(long const volatile *)&tag_index;
	request.location.scale = scale;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.source = &g_sound_source_event_callback_table;
	return sound_play_request(&request, requested_tag_index);
}

// Plays a sound without a place, with the platform playback settings of a label. Ignores play->variant.
// @retail 0x189760
long sound_play_nonspatial_with_label(s_sound_label_play const *play)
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

// Starts a sound on an object. Returns NONE if the source cannot supply an initial location.
// In first-person or follow view, world sounds lose their position for the local player's unit
// and any object above or below it in the attachment hierarchy.
// @retail 0x189340
long sound_play_from_object(long object_index, long tag_index, long spatialization, s_sound_marker const *marker,
	s_sound_source_callbacks const *source, real scale, long platform_playback,
	s_sound_permutation_choice const *variant)
{
	s_sound_request request;

	// The location flags are cleared before and after the spatialization call to match the original's code.
	// The adjusted mode also becomes the requested mode for later source updates.
	request.location.flags = 0;
	char local_spatialization = (char)spatialization;
	sound_adjust_local_player_spatialization(object_index, &local_spatialization, NULL);
	request.location.spatialization = local_spatialization;
	request.location.requested_spatialization = local_spatialization;
	request.location.distance_mode = _sound_distance_from_point;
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

/* Each pair gives the channel gains in decibels, stored as real bits. */
struct s_sound_stereo_gains
{
	long left;
	long right;
};

/* The start of the sound mix tag: the stereo gains for a sound at the listener's left, in the middle and at the
   right. s_sound_mix_view in sound_playback.cpp has the levels that follow. */
struct s_sound_mix_stereo_gains
{
	s_sound_stereo_gains on_left;
	s_sound_stereo_gains centered;
	s_sound_stereo_gains on_right;
};

/* The part of the sound globals block that names the sound mix tag. */
struct s_sound_globals_mix_reference
{
	byte unknown00[0x14];
	long sound_mix_index;
};

// Plays a sound at a world position or without a position for the local player's unit and its attachments.
// An active first-person or follow camera allows the latter unless the definition keeps the sound positioned.
// If the globals name a sound mix, the signed distance along the listener's left axis selects a pair of its stereo
// gains.
// @retail 0x189400
long sound_play_relative_to_camera(s_sound_position const *position, long object_index, long tag_index, real scale)
{
	long local_player_slot = NONE;
	bool play_at_position = true;

	if (object_index != NONE)
	{
		char spatialization = _sound_spatialization_in_world;
		if (!(((s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->flags &
			_sound_definition_stays_positioned_flag))
		{
			sound_adjust_local_player_spatialization(object_index, &spatialization, &local_player_slot);
		}

		play_at_position = spatialization == _sound_spatialization_in_world;
		if (!play_at_position && local_player_slot != NONE)
			play_at_position = !local_camera_get(local_player_slot)->active;
	}

	if (play_at_position)
		return sound_play_at_position(position, scale, tag_index);

	// The directional callback reads the gains from the marker.
	s_sound_source_description description;

	description.flags = 0;
	sound_marker_initialize(NONE, g_real_math_origin3d, g_real_math_forward3d,
		tag_index, object_index, &description);

	s_tag_header_globals *globals = g_globals_tag;
	s_sound_globals_mix_reference *sound_globals =
		(s_sound_globals_mix_reference *)(globals->sound_globals_count ? globals->sound_globals_head : NULL);
	long sound_mix_index = sound_globals->sound_mix_index;
	if (sound_mix_index != NONE)
	{
		s_sound_mix_stereo_gains *sides =
			(s_sound_mix_stereo_gains *)g_tag_instances[sound_mix_index & k_tag_index_mask].bytes;
		s_local_camera *camera = local_camera_get(local_player_slot);
		plane3f plane;

		// The plane through the camera separates left from right. The dot product uses the position as a vector.
		plane.n = camera->left;
		plane.d = dot3f((vector3f const *)&camera->position, &plane.n);
		real distance = plane_distance_to_point(&plane, &position->position);

		if ((real)fabs(distance) <= k_listener_center_tolerance)
		{
			description.left_gain = sides->centered.left;
			description.right_gain = sides->centered.right;
		}
		else if (distance > 0.0f)
		{
			description.left_gain = sides->on_left.left;
			description.right_gain = sides->on_left.right;
		}
		else
		{
			description.left_gain = sides->on_right.left;
			description.right_gain = sides->on_right.right;
		}
		description.flags |= (long)_sound_marker_own_gains_flag;
	}
	return sound_play_from_object(object_index, tag_index, _sound_spatialization_none,
		(s_sound_marker *)&description, &g_sound_source_directional_callback_table, scale, NONE, NULL);
}

// Plays a sound that follows a node of an object. Position and direction are relative to the node.
// NONE selects the first node.
// @retail 0x189060
long sound_play_on_node(long object_index, short node_index, point3f const *position,
	vector3f const *direction, real scale, long tag_index)
{
	// Written this way to match the original's code.
	short const *node_reference = &node_index;
	s_sound_source_description description;

	description.flags = 0;
	sound_marker_initialize(*node_reference, position, direction, tag_index, object_index, &description);
	return sound_play_from_object(object_index, tag_index, _sound_spatialization_in_world,
		(s_sound_marker *)&description, sound_source_is_weapon_linked(tag_index, object_index) ?
			&g_sound_source_weapon_callback_table : &g_sound_source_object_callback_table, scale, NONE, NULL);
}

// Plays a sound that follows a node of an object, as sound_play_on_node does, with the variant and the platform
// playback settings of play. Returns NONE if the object cannot give the sound a location.
// @retail 0x1890c0
long sound_play_node_with_label(s_sound_label_play const *play, long object_index, short node_index, point3f const *position,
	vector3f const *direction)
{
	long result = NONE;
	s_sound_source_description description;
	s_sound_request request;
	char spatialization;

	description.flags = 0;
	spatialization = _sound_spatialization_in_world;
	sound_adjust_local_player_spatialization(object_index, &spatialization, NULL);
	sound_marker_initialize(node_index, position, direction, play->tag_index, object_index, &description);
	request.location.spatialization = spatialization;
	request.location.requested_spatialization = spatialization;
	request.location.spatial.location.leaf_index = NONE;
	request.location.spatial.location.cluster_index = NONE;
	request.location.spatial.location.bsp_index = g_scenario_loaded_structure;
	request.variant = play->variant;
	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.gain = 0;
	request.location.scale = play->scale;

	if (sound_source_update_object(object_index, play->tag_index, (s_sound_marker *)&description, &request.location))
	{
		request.object_index = object_index;
		request.marker = (s_sound_marker *)&description;
		request.platform_playback = sound_platform_playback_from_label(play->label);
		request.source = sound_source_is_weapon_linked(play->tag_index, object_index) ?
			&g_sound_source_weapon_callback_table : &g_sound_source_object_callback_table;
		result = sound_play_request(&request, play->tag_index);
	}
	return result;
}

// Plays a sound that follows a node of the requested object. A named marker supplies the node index
// and the position and direction relative to that node. Even when a parent or holder supplies the
// marker, the sound follows the requested object. If the marker is missing, it follows the first node.
// @retail 0x1891d0
long sound_play_on_marker(long object_index, long marker_name, s_sound_label_play const *play)
{
	s_object_marker marker;

	object_find_markers(object_index, marker_name, &marker, 1, false);
	return sound_play_node_with_label(play, object_index, marker.node_index,
		&marker.node_matrix.position, &marker.node_matrix.forward);
}

// Plays a sound using the marker's current position without following the marker.
// sound_play_relative_to_camera uses that position in the world or to choose stereo gains for the local player.
// Only the tag and scale come from play.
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

/* Plays the sound of a projectile that flies past a local player's camera.
   Returns true if it requests the sound, even if playback fails.
   The closest approach to the active camera must fall strictly inside the audible radius and on the
   segment from origin to origin plus displacement. The segment includes its start and excludes its end.
   In first-person and following views, the function skips the local player's own shots. */
// Written this way to match the original's code.
#pragma inline_depth(0)
// @retail 0x1897c0
bool sound_play_projectile_flyby(long local_player_slot, long firing_player_datum_index, long tag_index,
	s_location const *location, point3f const *origin, vector3f const *displacement)
{
	bool requested = false;
	{
		// With inlining disabled, the camera lookup is written out here to match the original's code.
		s_local_camera *camera = &((s_local_cameras *)g_sound_system_globals)->cameras[local_player_slot];

		if (!camera->active)
		{
			goto done;
		}

		// Skip the firing player's own shot in views tied to their unit.
		if ((1 << camera_get_view_type(local_player_slot)) & k_camera_own_unit_view_mask)
		{
			long local_player_datum_index = NONE;
			if (local_player_slot != NONE)
				local_player_datum_index = g_local_player_assignments->players_by_user[local_player_slot];
			if (firing_player_datum_index == local_player_datum_index)
			{
				goto done;
			}
		}

		// Project the listener onto the line of flight to find the closest point.
		real maximum_distance = sound_definition_get_audible_radius(tag_index);
		vector3f to_camera;
		vector3f perpendicular;
		vector3f projection;
		real length_squared;

		to_camera.i = camera->position.x - origin->x;
		to_camera.j = camera->position.y - origin->y;
		to_camera.k = camera->position.z - origin->z;
		length_squared = (displacement->j * displacement->j + displacement->k * displacement->k + displacement->i * displacement->i);
		if (length_squared != 0.0f)
		{
			real dot_product = displacement->k * to_camera.k;
			dot_product += displacement->i * to_camera.i;
			dot_product += displacement->j * to_camera.j;
			real path_fraction = dot_product / length_squared;

			projection.i = displacement->i * path_fraction;
			projection.j = displacement->j * path_fraction;
			projection.k = displacement->k * path_fraction;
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

		// Test the half-open segment so a flyby on a tick boundary plays just once.
		real displacement_dot_projection = (displacement->k * projection.k +
			displacement->j * projection.j + displacement->i * projection.i);
		if (displacement_dot_projection >= 0.0f &&
			(displacement->j * displacement->j + displacement->k * displacement->k + displacement->i * displacement->i) >
				displacement_dot_projection)
		{
			real distance_squared = (perpendicular.k * perpendicular.k +
				perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i);

			if (maximum_distance * maximum_distance > distance_squared)
			{
				s_sound_position position;
				vector3f forward = *displacement;
				// perpendicular points from the flight path to the camera. Negate the length to go back toward the path.
				long double distance = -sqrt((double)distance_squared);

				// The unnormalized offset puts the sound at the square of the actual distance.
				position.position.x = (real)(perpendicular.i * distance + camera->position.x);
				position.position.y = (real)(perpendicular.j * distance + camera->position.y);
				position.position.z = (real)(perpendicular.k * distance + camera->position.z);
				vector3f_normalize_get_length(&forward);
				position.compressed_forward = vector3d_compress(&forward);
				position.velocity = *g_real_math_zero_vector3d;
				position.location = *location;
				sound_play_at_position(&position, 1.0f, tag_index);
				// True means the request was made, even if playback failed.
				requested = true;
			}
		}
	}
done:
	return requested;
}
#pragma inline_depth(255)
