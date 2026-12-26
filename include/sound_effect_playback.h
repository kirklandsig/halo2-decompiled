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
	// The two-bit field starts at is_unmanaged. Stopping a track sets both bits in one store.
	k_sound_effect_source_stopped = 3
};

struct s_sound_companion_event_group;

// The controller keeps companion sounds in step. A standalone effect carries a scale in place of a sound index.
// An unmanaged effect no longer asks the original source for updates. A stopped effect has sent its end requests.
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
			word was_interrupted : 1;	/* its sound stopped before the end */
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
	short sound_flags;
	long controller_index;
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

/* Starts the effect of a platform playback on its own, without a sound and without a position. The result
   is NONE if the playback has no effect or no effect is free. */
long __fastcall sound_effect_start_standalone(long platform_playback, real scale, short sound_flags);

/* Tells the entries of an effect to end. The next sound_effects_update deletes the effect. */
void __fastcall sound_effect_stop(long effect_index);

/* Delete stopped effects marked for removal. Continue active standalone effects and those whose
   sound source still updates. Looping sounds handle their own effects. */
void __fastcall sound_effects_update(void);

/* Reserve the effect pool in static memory. Return false if allocation fails. */
bool __fastcall sound_effects_initialize(void);

/* Deletes all effects at once, without telling their entries to end. */
void __fastcall sound_effects_delete_all(void);

/* Use e_sound_effect_mode to start, continue or end the entries at the current location.
   One-shot sounds play only at the start or end, according to their flags. */
void __stdcall sound_effect_play_entries(long effect_index, long mode);

#endif
