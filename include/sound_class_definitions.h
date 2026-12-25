/* The sound classes, which hold the settings that all sounds of a kind share, such as distances and gains.
   They are in a tag of their own, which the globals tag (g_globals_tag) names. */
#ifndef SOUND_CLASS_DEFINITIONS_H
#define SOUND_CLASS_DEFINITIONS_H

#include "base_definitions.h"
#include "globals.h"
#include "sound_mixbins.h"

struct s_sound_tag_data
{
	byte unknown00[4];
	byte *class_definitions;
};

/* How a sound class is made quieter while an ambience is set (16 bytes): by a gain in decibels that fades
   in, is held and fades out. The times are in seconds. */
struct s_sound_class_ducking
{
	s_decibels gain;
	real fade_in_time;
	real hold_time;
	real fade_out_time;
};

/* A sound class of the sound classes tag (sound_class_by_index, 0x5c bytes). The voice limits count the
   voices of one definition, in all and from one source; the preemption time is in milliseconds. There is
   one ducking for each ambience: 0 is a cutscene, 1 the time until ducking_end_time. */
struct s_sound_class_settings
{
	short definition_voice_limit;
	short source_voice_limit;
	long preemption_time;
	byte unknown08[2];
	word flags;
	short priority;
	short pending_mode;
	union
	{
		long base_reverb_gain_bits;
		real base_reverb_gain;
	};
	real nonspatial_gain;
	real minimum_distance;
	real maximum_distance;
	long gain_lower;
	long gain_upper;
	s_sound_class_ducking duckings[2];
	real doppler_scale;
	byte unknown4c[4];
	real obstruction_attenuation_scale;
	real obstruction_rate;
	real occlusion_rate;
};
CHECK_SIZE(s_sound_class_ducking, 0x10);
CHECK_SIZE(s_sound_class_settings, 0x5c);
CHECK_OFFSET(s_sound_class_settings, flags, 0xa);
CHECK_OFFSET(s_sound_class_settings, pending_mode, 0xe);
CHECK_OFFSET(s_sound_class_settings, base_reverb_gain_bits, 0x10);
CHECK_OFFSET(s_sound_class_settings, nonspatial_gain, 0x14);
CHECK_OFFSET(s_sound_class_settings, maximum_distance, 0x1c);
CHECK_OFFSET(s_sound_class_settings, duckings, 0x28);
CHECK_OFFSET(s_sound_class_settings, doppler_scale, 0x48);
CHECK_OFFSET(s_sound_class_settings, obstruction_attenuation_scale, 0x50);
CHECK_OFFSET(s_sound_class_settings, obstruction_rate, 0x54);
CHECK_OFFSET(s_sound_class_settings, occlusion_rate, 0x58);

/* This is the inline form of sound_class_by_index. The globals tag must name a sound classes tag. */
static inline s_sound_class_settings *sound_class_definition_get(short index)
{
	s_tag_header *header = g_globals_tag->header ? g_globals_tag->header_alt : NULL;
	s_sound_tag_data *table = g_tag_instances[header->datum_index & 0xffff].sound;

	return (s_sound_class_settings *)table->class_definitions + index;
}

s_sound_class_settings *sound_class_by_index(short index);

#endif
