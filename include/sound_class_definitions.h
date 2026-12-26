/* The sound classes, which hold the settings that all sounds of a kind share, such as distances and gains.
   They are in a tag of their own, which the globals tag (g_globals_tag) names. */
#ifndef SOUND_CLASS_DEFINITIONS_H
#define SOUND_CLASS_DEFINITIONS_H

#include "base_definitions.h"
#include "globals.h"
#include "sound_mixbins.h"

enum
{
	k_sound_class_count = 54,
	/* in flags of s_sound_class_settings */
	_sound_class_uses_separate_history_bit = 5,
	_sound_class_fades_linearly_flag = 0x400
};

struct s_sound_tag_data
{
	byte unknown00[4];
	byte *class_definitions;
};

/* What makes the sound classes quieter (sound_set_ambience), and which of their duckings says how. */
enum e_sound_ambience
{
	_sound_ambience_cutscene,
	_sound_ambience_ducking,	/* a sound that asks for it, until ducking_end_time */
	k_sound_ambience_count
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

/* The sound classes that the code picks out. g_sound_driver_category_labels_table has the names of all. */
enum e_sound_class
{
	_sound_class_music = 32,
	_sound_class_cinematic_music = 38
};

/* What a sound does whose first chunk is not loaded when it is due. */
enum e_sound_class_pending_mode
{
	_sound_class_pending_stop,
	_sound_class_pending_wait
};

/* Which of the levels of the sound mix the effect sends of a class use. The looping sounds of a class with split
   levels also go on when a saved game is loaded (sounds_after_load). */
enum e_sound_class_send_mode
{
	_sound_class_send_direct,
	_sound_class_send_split
};

/* A sound class of the sound classes tag (sound_class_by_index, 0x5c bytes). The voice limits count the
   voices of one definition, in all and from one source; the preemption time is in milliseconds. There is
   one ducking for each ambience.
   shares_object_voice: a new sound takes the voice of another such sound of the same object.
   plays_through_pause: the streams go on while the sound system is paused.
   uses_separate_history: the choices of permutations are kept in g_sound_permutation_history. */
struct s_sound_class_settings
{
	short definition_voice_limit;
	short source_voice_limit;
	long preemption_time;
	word unknown08_0 : 1;
	word shares_object_voice : 1;
	word extends_ambience_timers : 1;
	word stops_without_source : 1;
	word unknown08_4 : 12;
	union
	{
		word flags;
		struct
		{
			word plays_through_pause : 1;
			word uses_direct_speaker_bins : 1;
			word ignores_obstruction : 1;
			word uses_equal_front_levels : 1;
			word unknown0a_4 : 1;
			word uses_separate_history : 1;
			word skips_collision_traces : 1;
			word adds_nonspatial_output : 1;
			word unknown0a_8 : 1;
			word uses_unity_send_gain : 1;
			word fades_linearly : 1;
			word stops_on_source_death : 1;
			word unknown0a_12 : 4;
		};
	};
	short priority;
	short pending_mode;	/* e_sound_class_pending_mode */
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
	s_sound_class_ducking duckings[k_sound_ambience_count];
	real doppler_scale;
	char send_mode;	/* e_sound_class_send_mode */
	byte unknown4d[3];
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
