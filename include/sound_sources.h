/* The types that describe where a sound comes from: its marker on an object, its location in the world, the
   request that starts it, and the callbacks through which a playing sound follows its source. */
#ifndef SOUND_SOURCES_H
#define SOUND_SOURCES_H

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"

struct s_object;

extern s_record_pool *g_sound_sources;

struct s_tag_instance_view
{
	dword group_tag;
	byte unknown04[4];
	byte *data;
	byte unknown0c[4];
};

struct s_sound_tag
{
	byte unknown00[6];
	short playback_bounds_index;
};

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
	_sound_distance_from_column	/* as high as the location says, above its position */
};

/* What the playback bounds of a definition say about the place of its sounds. */
enum e_sound_placement_flag
{
	_sound_placement_angle_flag = 0x1,	/* at an angle around the listener */
	_sound_placement_voice_gain_flag = 0x2,
	_sound_placement_nonspatial_gain_flag = 0x4,
	k_sound_placement_flags = 0x7
};

/* How a sound is placed: at an angle in radians, and with other gains, in decibels, for the outputs with and
   without a position. */
struct s_sound_spatialization_settings
{
	union
	{
		byte flags;
		struct
		{
			dword uses_angle : 1;
			dword overrides_voice_gain : 1;
			dword overrides_nonspatial_gain : 1;
		} bits;
	};
	real angle;
	real voice_gain;
	real nonspatial_gain;
};

struct s_sound_bounds_spatialization_view
{
	byte unknown00[0x28];
	s_sound_spatialization_settings spatialization;
	byte unknown38[0x38 - 0x38];
};

struct s_sound_globals_view
{
	byte unknown00[4];
	s_sound_bounds_spatialization_view *playback_bounds;
};

/* The flags of a sound marker. */
enum e_sound_marker_flag
{
	_sound_marker_definition_placement_flag = 0x1,	/* s_sound_spatialization_settings of the definition */
	_sound_marker_own_gains_flag = 0x2	/* without a position, at left_gain and right_gain */
};

/* A sound marker, as the callback for the gains reads it. */
struct s_sound_source_view
{
	byte unknown00;
	byte flags;	/* e_sound_marker_flag */
	byte unknown02[0x1a];
	long left_gain;
	long right_gain;
};

/* The gains of a playing sound, in decibels: voice_gain with a position, nonspatial_gain without. */
struct s_sound_spatialization_view
{
	dword flags;	/* e_sound_output_flag */
	real voice_gain;
	real nonspatial_gain;
	long left_gain;
	long right_gain;
};

static inline s_sound_spatialization_settings *sound_bounds_get_spatialization(s_sound_bounds_spatialization_view *sound_class)
{
	return (sound_class->spatialization.flags & k_sound_placement_flags) ? &sound_class->spatialization : NULL;
}

/* A marker places a sound relative to an object node and records its stereo gains and weapon holder. */
struct s_sound_marker
{
	byte node_index;
	byte uses_definition_placement : 1;	/* e_sound_marker_flag */
	byte uses_own_gains : 1;
	byte unknown01 : 6;
	byte unknown02[2];
	point3f position;
	vector3f forward;
	long left_gain;
	long right_gain;
	long holder_index;
};

/* where in the world a sound plays */
struct s_sound_position
{
	point3f position;
	dword compressed_forward;
	vector3f velocity;
	s_location location;
};

struct s_looping_source_tail
{
	long height;
	real minimum_distance;
	real maximum_distance;
	short inner_cone_angle;
	short outer_cone_angle;
	union
	{
		long outer_cone_gain_bits;
		real outer_cone_gain;
	};
};
CHECK_SIZE(s_looping_source_tail, 0x14);
CHECK_OFFSET(s_looping_source_tail, minimum_distance, 4);
CHECK_OFFSET(s_looping_source_tail, maximum_distance, 8);
CHECK_OFFSET(s_looping_source_tail, inner_cone_angle, 0xc);
CHECK_OFFSET(s_looping_source_tail, outer_cone_angle, 0xe);
CHECK_OFFSET(s_looping_source_tail, outer_cone_gain, 0x10);

/* The flags of a location, by their number where the code tests them so. */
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
	_sound_location_overrides_maximum_distance_flag = 0x8,
	_sound_location_overrides_inner_cone_angle_flag = 0x10,
	_sound_location_overrides_outer_cone_angle_flag = 0x20,
	_sound_location_overrides_outer_cone_gain_flag = 0x40,
	_sound_location_unread_flag = 0x400	/* set for impulse sounds and for the active loop of a tag */
};

/* Where a sound plays, as the update callbacks fill it in. requested_spatialization is the mode that was
   asked for; a sound of the local player's own unit can get another one. gain is in decibels, as float bits.
   has_no_position: there is nothing left to follow. inverts_gain: the sound is loudest where it would be
   silent. */
struct s_sound_source_location
{
	union
	{
		struct
		{
			word is_ambient : 1;
			word has_no_position : 1;
			word override_minimum_distance : 1;
			word override_maximum_distance : 1;
			word override_inner_cone_angle : 1;
			word override_outer_cone_angle : 1;
			word override_outer_cone_gain : 1;
			word ignores_obstruction : 1;
			word forces_effect_audibility : 1;
			word inverts_gain : 1;
			word unknown00_10 : 1;
			word adds_nonspatial_output : 1;
			word attenuates_across_portals : 1;
			word unknown00_13 : 3;
		};
		struct
		{
			word flags;
			byte distance_mode;	/* e_sound_distance_mode */
			char spatialization : 4;	/* e_sound_spatialization */
			char requested_spatialization : 4;
		};
	};
	real scale;
	dword gain;
	s_sound_position spatial;
	s_looping_source_tail spatial_overrides;
};
CHECK_SIZE(s_sound_source_location, 0x44);
CHECK_OFFSET(s_sound_source_location, spatial, 0xc);
CHECK_OFFSET(s_sound_source_location, spatial_overrides, 0x30);

/* a sound marker, as the callback for weapons reads it */
struct s_sound_source_state
{
	byte unknown00[0x24];
	long holder_index;
};

/* All callbacks are optional. update supplies the location and can reject the source. While the sound
   has a voice, on_voice_start receives the sound index and marker address. on_voice_update receives
   the current permutation address and the playback time in seconds as float bits.
   A true result from spatialize tells the caller to keep the returned settings. stop runs when the
   sound stops and detach when it is released to fade out. compare tests markers for voice sharing.
   same_source groups objects when applying voice limits. */
struct s_sound_source_callbacks
{
	bool (__stdcall *update)(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location);
	void (__stdcall *on_voice_start)(long object_index, long tag_index, long sound_index, long marker_address);
	void (__stdcall *on_voice_update)(long object_index, long source_data, long tag_index, long pitch_range_index,
		long permutation_address, long playback_time_bits);
	bool (__stdcall *spatialize)(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization);
	void (__stdcall *stop)(long object_index, long source_index, long reason);
	void (__stdcall *detach)(long object_index, long source_index);
	bool (__stdcall *compare)(void const *first_marker, void const *second_marker);
	bool (__stdcall *same_source)(long first_object_index, s_sound_source_state const *first,
		long second_object_index, s_sound_source_state const *second);
};

/* what a sound is started from */
struct s_sound_request
{
	s_sound_source_location location;
	long platform_playback;
	long object_index;
	s_sound_source_callbacks const *source;
	s_sound_marker const *marker;
	char const *variant;
};

bool __stdcall sound_source_update_directional(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location);
bool __stdcall sound_source_update_object(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location);
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long sound_index, long marker_address);
void __stdcall sound_source_on_voice_update(long object_index, long source_data, long tag_index, long pitch_range_index,
	long permutation_address, long playback_time_bits);

#endif
