/* A sound can follow a marker on an object, stay in the world or play relative to the listener.
   Start with s_sound_request, which starts a sound, and with the s_sound_source_location in it, which says where and
   how the sound plays. s_sound_marker is the place on an object that a sound follows: a node, and a position and
   direction relative to it. s_sound_source_description, s_sound_marker_gains_view and
   s_sound_marker_holder_view are other layouts of the same marker, each for a few functions.
   The functions in s_sound_source_callbacks keep the location up to date and can move a unit's animation in time with
   the sound. */

#ifndef SOUND_SOURCES_H
#define SOUND_SOURCES_H

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "sound_definition_records.h"

/* Where a sound plays (spatialization in s_sound_source_location). */
enum e_sound_spatialization
{
	_sound_spatialization_none,	/* without a position */
	_sound_spatialization_in_world,
	_sound_spatialization_relative_to_listener
};

/* The shape of a sound's source (distance_mode in s_sound_source_location). */
enum e_sound_distance_mode
{
	_sound_distance_from_point,
	_sound_distance_from_column	/* horizontal distance only, out of range below the base or above the top */
};

/* The flags of a sound marker. */
enum e_sound_marker_flag
{
	_sound_marker_definition_placement_flag = 0x1,	/* s_sound_spatialization_settings of the definition */
	_sound_marker_own_gains_flag = 0x2	/* without a position, at left_gain and right_gain */
};

/* Location flags and the bit numbers used to test individual settings. */
enum e_sound_location_flag
{
	_sound_location_overrides_maximum_distance_bit = 3,
	_sound_location_forces_audibility_bit = 8,
	_sound_location_inverts_gain_bit = 9,
	_sound_location_adds_nonspatial_output_bit = 11,
	_sound_location_attenuates_across_portals_bit = 12,
	_sound_location_ambient_flag = 0x1,
	_sound_location_has_no_position_flag = 0x2,
	_sound_location_overrides_minimum_distance_flag = 0x4,
	_sound_location_overrides_maximum_distance_flag = 1 << _sound_location_overrides_maximum_distance_bit,
	_sound_location_overrides_inner_cone_angle_flag = 0x10,
	_sound_location_overrides_outer_cone_angle_flag = 0x20,
	_sound_location_overrides_outer_cone_gain_flag = 0x40,
	_sound_location_unread_flag = 0x400	/* set for impulses without an object or angle and the active loop of a tag */
};

/* Sound and device lookups read the tag group and data pointer from the map's g_tag_instances. */
struct s_tag_instance_view
{
	dword group_tag;
	long datum_index;	/* full tag index, NONE for an empty slot */
	byte *data;
	byte unknown0c[4];
};
CHECK_SIZE(s_tag_instance_view, sizeof(s_tag_instance));
CHECK_OFFSET(s_tag_instance_view, datum_index, 0x4);
CHECK_OFFSET(s_tag_instance_view, data, 0x8);

/* The place on an object that a sound follows. sound_play_request copies the marker into the playing sound.
   Position and forward are relative to the object node.
   The two stereo gains hold the bits of real values in decibels. */
struct s_sound_marker
{
	byte node_index;	/* 0xff falls back to the first node */
	byte uses_definition_placement : 1;	/* e_sound_marker_flag */
	byte uses_own_gains : 1;
	byte unknown01 : 6;
	byte padding[2];
	point3f position;
	vector3f forward;
	long left_gain;
	long right_gain;
	long holder_index;	/* unit carrying the linked weapon, otherwise NONE */
};
CHECK_SIZE(s_sound_marker, 0x28);

/* sound_marker_initialize writes a marker through this layout, with the flags as one byte. */
struct s_sound_source_description
{
	char node_index;
	byte flags;	/* e_sound_marker_flag */
	byte padding[2];
	point3f position;
	vector3f direction;
	long left_gain;
	long right_gain;
	long holder_index;
};
CHECK_SIZE(s_sound_source_description, sizeof(s_sound_marker));
CHECK_OFFSET(s_sound_source_description, holder_index, 0x24);

/* A marker view that exposes the node index, flags and stereo gains.
   sound_source_on_spatialization reads the flags and gains.
   The left and right gains have the same representation as in s_sound_marker. */
struct s_sound_marker_gains_view
{
	byte node_index;
	byte flags;	/* e_sound_marker_flag */
	byte unknown02[0x1a];
	long left_gain;
	long right_gain;
};
CHECK_OFFSET(s_sound_marker_gains_view, left_gain, offsetof(s_sound_marker, left_gain));

/* A marker with only its holder visible. The weapon callback compares the holders in two markers when counting voices
   per source. */
struct s_sound_marker_holder_view
{
	byte unknown00[0x24];
	long holder_index;	/* NONE never counts as a shared holder */
};
CHECK_OFFSET(s_sound_marker_holder_view, holder_index, offsetof(s_sound_marker, holder_index));

/* The part of a voice's mix that marker callbacks can change. All gains are in decibels.
   The two stereo gains are stored as real bits. */
struct s_sound_spatialization_view
{
	dword flags;	/* e_sound_output_flag */
	real voice_gain;	/* positioned output */
	real nonspatial_gain;	/* output without a position */
	long left_gain;
	long right_gain;
};

/* The source location carries the position, direction and motion used by the listener. */
struct s_sound_position
{
	point3f position;	/* world coordinates or an offset from the listener */
	dword compressed_forward;	/* vector3d_compress */
	vector3f velocity;	/* world units per second */
	s_location location;
};
CHECK_SIZE(s_sound_position, 0x24);

/* The height of a column source, and the distances and cone that replace the usual ones of a sound. Each distance and
   cone value counts only if its override flag is set in the location (e_sound_location_flag).
   Sound scenery supplies these overrides for its loop. A sound effect can set the two distances.
   Distances are in world units. The cone angles pack zero through pi radians into unsigned values from 0
   through 65535. */
struct s_sound_spatial_overrides
{
	long height;	/* column height above the source, stored as real bits */
	real minimum_distance;
	real maximum_distance;
	short inner_cone_angle;
	short outer_cone_angle;
	union
	{
		long outer_cone_gain_bits;
		real outer_cone_gain;	/* decibels */
	};
};
CHECK_SIZE(s_sound_spatial_overrides, 0x14);
CHECK_OFFSET(s_sound_spatial_overrides, minimum_distance, 4);
CHECK_OFFSET(s_sound_spatial_overrides, maximum_distance, 8);
CHECK_OFFSET(s_sound_spatial_overrides, inner_cone_angle, 0xc);
CHECK_OFFSET(s_sound_spatial_overrides, outer_cone_angle, 0xe);
CHECK_OFFSET(s_sound_spatial_overrides, outer_cone_gain, 0x10);

/* Where and how a sound plays. The request and the playing sound each keep a location. An object update can change the
   requested mode to nonspatial playback for the local player's own unit. */
struct s_sound_source_location
{
	union
	{
		struct
		{
			word is_ambient : 1;	/* reaches a listener from any cluster, with no test for walls between */
			word has_no_position : 1;	/* an impact or effect has ended */
			word override_minimum_distance : 1;
			word override_maximum_distance : 1;
			word override_inner_cone_angle : 1;
			word override_outer_cone_angle : 1;
			word override_outer_cone_gain : 1;
			word ignores_obstruction : 1;
			word forces_effect_audibility : 1;
			word inverts_gain : 1;	/* use one minus the combined distance and cone gain */
			word unknown00_10 : 1;	/* _sound_location_unread_flag */
			word adds_nonspatial_output : 1;
			word attenuates_across_portals : 1;
			word unknown00_13 : 3;
		};
		struct
		{
			word flags;	/* e_sound_location_flag */
			byte distance_mode;	/* e_sound_distance_mode */
			char spatialization : 4;	/* e_sound_spatialization */
			char requested_spatialization : 4;	/* mode before the object update */
		};
	};
	real scale;	/* zero selects the lower playback values, one the upper */
	dword gain;	/* decibels stored as real bits */
	s_sound_position spatial;
	s_sound_spatial_overrides spatial_overrides;
};
CHECK_SIZE(s_sound_source_location, 0x44);
CHECK_OFFSET(s_sound_source_location, spatial, 0xc);
CHECK_OFFSET(s_sound_source_location, spatial_overrides, 0x30);

/* Each source kind supplies a table of callbacks. A voice streams sound data to the device.
   Several playing sounds can share a voice. The comparison callbacks below help decide which ones.
   A loop passes its own index in object_index and uses the marker storage for track links or a
   detail offset. Unused callbacks are NULL. */
struct s_sound_source_callbacks
{
	/* Update the location and return true if playback can use it. A successful update can leave it unchanged.
	   False marks the source as lost during playback. A loop can also return false while its controller
	   holds back playback. */
	bool (__stdcall *update)(long object_index, long tag_index, s_sound_marker const *marker,
		s_sound_source_location *location);

	/* on_voice_start tells the source that the sound gets or keeps a voice.
	   on_voice_update tells the source which variation of the sound is playing and how far
	   playback has advanced. It supplies the permutation address and the playback time
	   in seconds as real bits. */
	void (__stdcall *on_voice_start)(long object_index, long tag_index, long sound_index, long marker_address);
	void (__stdcall *on_voice_update)(long object_index, long marker_address, long tag_index,
		long pitch_range_index, long permutation_address, long playback_time_bits);

	/* Return true to keep the changes to the voice's mix. */
	bool (__stdcall *spatialize)(long object_index, long tag_index, s_sound_marker_gains_view const *marker,
		s_sound_spatialization_view *spatialization);

	/* stop receives an e_sound_stop_reason. detach releases an effect as its sound fades out. */
	void (__stdcall *stop)(long object_index, long sound_index, long reason);
	void (__stdcall *detach)(long object_index, long sound_index);

	/* compare returns true if the markers allow two sounds to share a voice.
	   same_source returns true if two objects count as one source for voice limits. */
	bool (__stdcall *compare)(void const *left_marker, void const *second_marker);
	bool (__stdcall *same_source)(long first_object_index, s_sound_marker_holder_view const *first,
		long second_object_index, s_sound_marker_holder_view const *second);
};

/* Callers give sound_play_request the starting location and optional settings for one sound. */
struct s_sound_request
{
	s_sound_source_location location;
	long platform_playback;	/* NONE uses the sound tag's settings */
	long object_index;	/* NONE for an unattached sound */
	s_sound_source_callbacks const *source;	/* NULL for no callbacks */
	s_sound_marker const *marker;	/* NULL if the source needs no marker */
	s_sound_permutation_choice const *variant;	/* the recording to play, ignored if NULL or either index is NONE */
};

/* The pool of playing and pending sounds, one s_sound_playback per slot. */
extern s_record_pool *g_sound_sources;

/* Returns the settings that override the usual placement of a sound, or NULL if its playback bounds override neither
   the angle nor an output gain. */
static inline s_sound_spatialization_settings *sound_bounds_get_spatialization(s_sound_playback_bounds *playback_bounds)
{
	return (playback_bounds->spatialization.flags & k_sound_placement_flags) ?
		&playback_bounds->spatialization : NULL;
}

/* Updates the sound's location and returns true if it has no object or the object update succeeds.
   Follows the object first. If that fails, returns false without applying the placement angle.
   An angle in radians from forward toward the left makes the sound ambient and puts it one unit from the listener.
   With neither an object nor an angle, returns true and leaves the location unchanged. */
bool __stdcall sound_source_update_directional(long object_index, long tag_index,
	s_sound_marker const *marker, s_sound_source_location *location);

/* Returns true when it places the sound at its object marker in world space and updates velocity, cluster and
   spatialization.
   A scripted unit uses the marker's location. A door can use the cluster on the first player's side.
   Returns false if the object is missing, it or an ancestor is hidden or pending deletion, the root has no cluster, or
   the body is depleted and the sound class stops on death. */
bool __stdcall sound_source_update_object(long object_index, long tag_index,
	s_sound_marker const *marker, s_sound_source_location *location);

/* Requests the animation data for a unit's sound, without waiting, if the sound class shares voices on the object.
   This callback ignores sound_index and marker_address. */
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long sound_index, long marker_address);

/* Keeps a unit's animation in time with its sound. For a nonzero permutation address, applies the curves at
   playback_time_bits (seconds as real bits) if the class shares voices and the sound allows animation.
   The marker is unused. */
void __stdcall sound_source_on_voice_update(long object_index, long marker_address, long tag_index,
	long pitch_range_index, long permutation_address, long playback_time_bits);

#endif
