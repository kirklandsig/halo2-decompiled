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

struct s_looping_sound_source
{
	byte unknown00[0xc];
	long definition_index;
	byte unknown10[0xbc - 0x10];
};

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

/* How a sound is placed. Flag 1 puts them at an angle around the listener, in radians; the
   other two replace the gains, in decibels, of the outputs with and without a position. */
struct s_sound_spatialization_settings
{
	union
	{
		byte flags;
		struct
		{
			dword bit0 : 1;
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

/* A sound marker, as the callback for the gains reads it. Flag 1 applies the spatialization in the playback
   bounds, and flag 2 plays the sound without a position, with the marker's left and right gains. */
struct s_sound_source_view
{
	byte unknown00;
	byte flags;
	byte unknown02[0x1a];
	long left_gain;
	long right_gain;
};

/* The gains of a playing sound, in decibels: voice_gain with a position, nonspatial_gain without. Flags 1 and
   2 turn on the output without and the one with a position. */
struct s_sound_spatialization_view
{
	dword flags;
	real voice_gain;
	real nonspatial_gain;
	long left_gain;
	long right_gain;
};

static inline s_sound_spatialization_settings *sound_bounds_get_spatialization(s_sound_bounds_spatialization_view *sound_class)
{
	return (sound_class->spatialization.flags & 7) ? &sound_class->spatialization : NULL;
}

/* A marker places a sound relative to an object node and records its stereo gains and weapon holder. */
struct s_sound_marker
{
	byte node_index;
	byte flag0 : 1;
	byte flag1 : 1;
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

/* Where a sound plays, as the update callbacks fill it in. audible is the spatialization mode: 0 without a
   position, 1 at a position in the world, 2 at a position relative to the listener; requested_audible is the
   mode that was asked for. gain is in decibels, as float bits. */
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
			word flag4 : 1;
			word flag5 : 1;
			word flag6 : 1;
			word flag7 : 1;
			word forces_effect_audibility : 1;
			word flag9 : 1;
			word flag10 : 1;
			word adds_nonspatial_output : 1;
			word unknown0c : 4; /* Bit 12 enables attenuation across portals. */
		};
		struct
		{
			word flags;
			byte distance_mode;
			char audible : 4;
			char requested_audible : 4;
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
   has a voice, on_voice_start receives its index (a) and marker address (b). On voice updates, on_voice_update receives
   the permutation address and the playback time in seconds as float bits in scale.
   A true result from spatialize tells the caller to keep the returned settings. stop runs when the
   sound stops and detach when it is released to fade out. compare tests markers for voice sharing.
   same_source groups objects when applying voice limits. */
struct s_sound_source_callbacks
{
	bool (__stdcall *update)(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location);
	void (__stdcall *on_voice_start)(long object_index, long tag_index, long a, long b);
	void (__stdcall *on_voice_update)(long object_index, long unused, long tag_index, long set_index, long permutation, long scale);
	bool (__stdcall *spatialize)(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization);
	void (__stdcall *stop)(long object_index, long source_index, long reason);
	void (__stdcall *detach)(long object_index, long source_index);
	bool (__stdcall *compare)(void const *a, void const *b);
	bool (__stdcall *same_source)(long a, s_sound_source_state const *state_a, long b, s_sound_source_state const *state_b);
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
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long a, long b);
void __stdcall sound_source_on_voice_update(long object_index, long unused, long tag_index, long set_index, long permutation, long scale);

#endif
