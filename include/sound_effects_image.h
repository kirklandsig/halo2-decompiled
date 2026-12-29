/* Loads the effects image and maps named sound components to processor effects and mix bins.
   The image is the program that the sound processor runs. It contains numbered effects.
   The driver restores the saved speaker settings when sounds stop using them. */

#ifndef SOUND_EFFECTS_IMAGE_H
#define SOUND_EFFECTS_IMAGE_H

#include "base_definitions.h"

/* The names of the components of sound effects, as string handles. The constants say what the driver does with each
   component. */
enum e_sound_effect_component
{
	_sound_effect_component_extra_voice = 0x1300012d,	/* _image_effect_extra_voice, through a mix bin of its own */
	_sound_effect_component_unsupported = 0xd00012e,	/* no image effect has it */
	_sound_effect_component_impulse = 0x14000135,	/* the mix bin of the impulse buffers */
	_sound_effect_component_front_speakers = 0x18000136,
	_sound_effect_component_rear_speakers = 0x17000137,
	_sound_effect_component_speakers = 0x11000138,	/* the four speakers, each with data of its own */
	_sound_effect_component_mixbin_27 = 0x1600013c,	/* four components that only choose a mix bin */
	_sound_effect_component_mixbin_28 = 0x1600013d,
	_sound_effect_component_mixbin_29 = 0x1600013e,
	_sound_effect_component_mixbin_30 = 0x1600013f
};

/* The effects of the sound processor that the image holds. */
enum e_image_effect
{
	_image_effect_extra_voice = 1,	/* the only one for which the driver adds a voice (sound_driver_voice_new) */
	_image_effect_front_left = 4,
	_image_effect_front_right,
	_image_effect_rear_left,
	_image_effect_rear_right,
	_image_effect_second_reverb,
	_image_effect_first_reverb,
	_image_effect_crosstalk,
	k_first_voice_image_effect = 11,	/* the first of four for the voice engine (network_voice.h) */
	k_image_effect_count = 15
};

/* The flags of a block of effect data (s_effect_data_header). */
enum e_sound_effect_data_flag
{
	_sound_effect_data_whole_effect_flag = 0x1,	/* a description of the effect, not a part of its memory */
	_sound_effect_data_skipped_flag = 0x2
};

/* Gets the mix bin that an effect component of the given name plays into, or NONE. */
long __fastcall sound_effect_get_mixbin(long string_handle);

/* Returns the mask of the processor effects that a component uses, bit n for effect n, or zero for no match.
   A speaker_index of NONE selects the whole component. Only the four-speaker component accepts an individual
   speaker from 0 to 3. */
dword __fastcall sound_effect_get_dsp_mask(long string_handle, long speaker_index);

/* Puts the saved settings back into the four speaker effects and marks none of them as in use. */
void __fastcall sound_effects_restore_defaults(void);

/* Restore the saved settings of speaker effects used last frame and unused this frame.
   Run this at frame end. An effect counts as used even when its settings already match. */
void __fastcall sound_effects_restore_unused(void);

/* Reloads the effects image after a processor reset or from a script. Does nothing if the section of the game
   file with the image fails to load. If the voice chat globals and the voice engine are both initialized, the engine is shut down
   before the download. voice_start_engine follows every download attempt. */
void __fastcall sound_effects_reload_image(void);

#endif
