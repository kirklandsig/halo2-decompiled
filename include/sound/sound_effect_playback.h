/* Up to 16 effects can play extra sounds and loops alongside a sound or on their own. */

#ifndef SOUND_EFFECT_PLAYBACK_H
#define SOUND_EFFECT_PLAYBACK_H

#include "base_definitions.h"
#include "layout_checks.h"

/* What an effect does with its entries (sound_effect_play_entries). */
enum e_sound_effect_mode
{
	_sound_effect_starts,
	_sound_effect_goes_on,
	_sound_effect_ends
};

/* What an effect belongs to. */
enum e_sound_effect_type
{
	_sound_effect_standalone,	/* nothing; it has a scale and no position */
	_sound_effect_of_sound,	/* the sound sound_index */
	_sound_effect_of_looping_sound	/* the looping sound of an object; no code here starts one */
};

enum
{
	_sound_effect_pending_deletion_bit = 0,
	_sound_effect_unmanaged_bit = 3,
	_sound_effect_stopped_bit = 4,
	// For source_stop_flags, the two-bit field that covers is_unmanaged and is_stopped. Stopping a track sets
	// both bits in one store.
	k_sound_effect_source_stopped = 3
};

struct s_sound_companion_event_group;

// An effect that plays extra sounds and loops, its companions. The controller (c_looping_sound_control) keeps
// them in step. A sound's source is the set of callbacks that keeps its location up to date
// (s_sound_source_callbacks). An effect attached to a sound takes the place of that source and passes requests on
// to the original one. An unmanaged effect no longer asks the original source for updates. A standalone effect
// carries a scale in place of a sound index. The effect is marked stopped before its end entries play.
struct s_sound_effect
{
	short salt;
	byte unknown02;
	char type;	/* e_sound_effect_type */
	union
	{
		struct
		{
			byte flags;
			byte unknown05;
		};
		struct
		{
			word is_pending_deletion : 1;
			word was_interrupted : 1;	/* includes detaching the effect while its sound continues */
			word : 1;
			word is_unmanaged : 1;
			word is_stopped : 1;
			word : 11;
		};
		struct
		{
			word : 3;
			word source_stop_flags : 2;
			word : 11;
		};
	};
	short sound_flags;	/* e_sound_flag passed on to companion sounds and loops */
	long controller_index;	/* NONE uses the fallback controller */
	union
	{
		long sound_index;
		real scale;
	};
	s_sound_companion_event_group *definition;
};
CHECK_SIZE(s_sound_effect, 0x14);
CHECK_OFFSET(s_sound_effect, flags, 4);
CHECK_OFFSET(s_sound_effect, scale, 0xc);

/* Start the first companion group without a parent sound or position.
   The playback handle must work without a sound tag. A handle that selects a sound's own settings
   requires that tag. The entries inherit scale and sound_flags. Return the effect index, or NONE
   if the first group is missing or empty or the effect pool is full. */
long __fastcall sound_effect_start_standalone(long platform_playback, real scale, short sound_flags);

/* Starts the end sounds and sends the final requests to companion loops.
   Loops that follow their parent use its playback state. Other loops get an end request.
   The next sound_effects_update deletes the effect. */
void __fastcall sound_effect_stop(long effect_index);

/* Deletes effects marked for removal and continues the others. An effect attached to a sound asks the original
   source first. If the source refuses, the effect becomes unmanaged and no longer asks it. It still continues
   in that frame, unless the sound loops or its class stops sounds without a source. Then it skips the frame.
   Effects attached to looping sounds get no updates here. */
void __fastcall sound_effects_update(void);

/* Reserves the effect pool in static memory and returns true when it is ready for use.
   The caller must ensure there is enough room. The allocator does not check. */
bool __fastcall sound_effects_initialize(void);

/* Deletes all effects at once, without telling their entries to end. */
void __fastcall sound_effects_delete_all(void);

/* Use e_sound_effect_mode to start, continue or end the entries at the current location.
   One-shot sounds play only at the start or end, according to their flags. */
void __stdcall sound_effect_play_entries(long effect_index, long mode);

#endif
