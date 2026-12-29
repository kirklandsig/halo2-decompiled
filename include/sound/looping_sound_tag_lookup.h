/* Several sources can play the same looping sound. Scripts select one instance by its tag. */

#ifndef LOOPING_SOUND_TAG_LOOKUP_H
#define LOOPING_SOUND_TAG_LOOKUP_H

#include "base_definitions.h"
#include "layout_checks.h"

/* One slot in g_object_looping_sounds. Scripts address the marked slot by tag. The source type selects
   the meaning of the last two four-byte fields. s_loop_path_datum in sound_looping_paths.cpp
   reads ambient_gain_bits as s_decibels. sound_effect_play_entries reads the playback state as char.
   See e_object_looping_sound_bit in object_looping_sound_playback.h for the flags. Under explicit control
   a stop request ends playback. Otherwise an object function controls playback. */
struct s_looping_sound_datum
{
	short salt;
	byte playback_state;  /* e_object_looping_sound_state */
	char type;  /* e_object_looping_sound_type */
	union
	{
		word flags;
		struct
		{
			byte loop_flags;
			byte audibility_flags;
		};
		struct
		{
			word uses_explicit_control : 1;
			word is_stop_requested : 1;
			word uses_timed_fade : 1;
			word uses_fast_fade : 1;
			word plays_alternate : 1;
			word is_active_for_tag : 1;
			word detached_in_cutscene : 1;
			word suppresses_detail_sounds : 1;
			word was_audible : 1;
			word wanted : 1;  /* The current ambient sound update still needs this loop. */
			word : 6;
		};
	};
	short attachment_index;  /* Selects the object's attachment marker. NONE uses the default marker. */
	real scale;  /* Playback scale under explicit control. Scripts can adjust it from 0 to 1. */
	long tag_index;
	union
	{
		long source_index;  /* Object, impact or effect. */
		long ambient_gain_bits;  /* Gain in decibels stored as the bits of a real. */
		long end_tick;  /* Detached loop, or NONE for no time limit. */
	};
	union
	{
		long function_name;  /* Object function that controls the loop. */
		struct
		{
			char ambient_source_index;  /* Background sound in this BSP, or NONE for no background sound. */
			char bsp_index;
			short cluster_index;  /* NONE disables attenuation through portals. */
		};
	};
};
CHECK_SIZE(s_looping_sound_datum, 0x18);
CHECK_OFFSET(s_looping_sound_datum, flags, 4);
CHECK_OFFSET(s_looping_sound_datum, audibility_flags, 5);
CHECK_OFFSET(s_looping_sound_datum, bsp_index, 0x15);
CHECK_OFFSET(s_looping_sound_datum, attachment_index, 6);
CHECK_OFFSET(s_looping_sound_datum, scale, 8);
CHECK_OFFSET(s_looping_sound_datum, tag_index, 0xc);
CHECK_OFFSET(s_looping_sound_datum, source_index, 0x10);
CHECK_OFFSET(s_looping_sound_datum, function_name, 0x14);

/* Return the first marked instance in pool order, or NONE if the tag has no active instance. */
long __stdcall looping_sound_find_by_tag(long tag_index);

#endif
