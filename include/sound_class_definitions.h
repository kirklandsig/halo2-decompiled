/* The globals tag names a table of sound classes. Each class sets voice limits, distance and volume
   for sounds of one kind and controls how they fade during cutscenes or other sounds. */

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

/* An ambience is a state, such as a cutscene, that lowers the volume of the sound classes. The lowering is called
   ducking. sound_set_ambience selects which ducking settings each class uses to lower its volume. */
enum e_sound_ambience
{
	_sound_ambience_cutscene,
	_sound_ambience_ducking,	/* a sound that asks for it, until ducking_end_time */
	k_sound_ambience_count
};

/* The sound classes singled out as music. g_sound_driver_category_labels_table lists the class names,
   with empty strings for unnamed classes. */
enum e_sound_class
{
	_sound_class_music = 32,
	_sound_class_cinematic_music = 38
};

/* How to handle a sound due to start before its first chunk has loaded.
   A playback request with waits_for_chunk set always waits. */
enum e_sound_class_pending_mode
{
	_sound_class_pending_stop,
	_sound_class_pending_wait
};

/* Selects how the class routes sound to speakers and effects. Each route is called a send.
   Split sends use separate front and rear levels from the mix. Direct sends can use effect
   buffers or feed the speakers directly. When k_load_keep_sounds_flag is set, sounds_after_load
   also keeps nonmusic loops with split sends playing. */
enum e_sound_class_send_mode
{
	_sound_class_send_direct,
	_sound_class_send_split
};

/* The sound classes tag points to one entry per class. sound_update_cooldowns addresses
   the same entries by byte to match the original's code. */
struct s_sound_class_settings;
struct s_sound_classes_tag
{
	byte unknown00[4];
	union
	{
		s_sound_class_settings *entries;
		byte *class_definitions;
	};
};
CHECK_SIZE(s_sound_classes_tag, 8);
CHECK_OFFSET(s_sound_classes_tag, entries, 4);

/* Each class sets how far its level drops in decibels and how long the drop lasts. Times are in seconds. */
struct s_sound_class_ducking
{
	s_decibels gain;
	real fade_in_time;
	real hold_time;
	real fade_out_time; /* When releasing the previous ambience, this divides hold_time. The fade lasts one second. */
};

/* Each entry sets the playback rules for one sound class. Voice limits apply to the same sound
   definition across all sources and separately at each source.
   Obstruction measures how much of the path from the listener to the sound is blocked.
   Occlusion measures the loss through doors. obstruction_attenuation_scale applies to both
   and to the loss along the path through portals. */
struct s_sound_class_settings
{
	short definition_voice_limit;
	short source_voice_limit;
	/* Minimum age in milliseconds before a new sound can take over a playing sound's voice.
	   Repeated attempts to start a sound can advance it to a higher stage of its rate limit.
	   A new sound at a higher stage than the playing sound can take over regardless of age. */
	long preemption_time;
	word unknown08_0 : 1;
	word shares_object_voice : 1; /* reuse a voice on the same object */
	word extends_sound_end_times : 1; /* with shares_object_voice, a started sound can move
		latest_sound_end_time and ducking_end_time later */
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
			word uses_separate_history : 1; /* keep choices in g_sound_permutation_history */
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
	real minimum_distance; /* both distances in world units */
	real maximum_distance;
	long gain_lower; /* lower and upper gain are real decibel values stored as bits */
	long gain_upper;
	s_sound_class_ducking duckings[k_sound_ambience_count];
	real doppler_scale;
	char send_mode;	/* e_sound_class_send_mode */
	byte unknown4d[3];
	real obstruction_attenuation_scale;
	real obstruction_rate; /* maximum change per second, no limit at zero or below */
	real occlusion_rate; /* maximum change per second, no limit at zero or below */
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

/* Both lookups return the settings of one sound class. They require a loaded sound classes tag and an
   index from 0 through k_sound_class_count - 1. The sound globals count is tested before the block address is read. */
static inline s_sound_class_settings *sound_class_definition_get(short index)
{
	s_sound_globals_head *header = g_globals_tag->sound_globals_present ? g_globals_tag->sound_globals_head : NULL;
	s_sound_classes_tag *table = g_tag_instances[header->sound_classes_tag_index & k_tag_index_mask].sound;

	return &table->entries[index];
}

s_sound_class_settings *sound_class_by_index(short index);

#endif
