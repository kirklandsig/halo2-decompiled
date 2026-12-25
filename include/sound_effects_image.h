/* Loads the effects image into the sound processor and maps named effects to mix bins and processor
   effects. */

#ifndef SOUND_EFFECTS_IMAGE_H
#define SOUND_EFFECTS_IMAGE_H

#include "base_definitions.h"

/* Gets the mix bin an effect of the given name plays into, or NONE. */
long __fastcall sound_effect_get_mixbin(long string_handle);

dword __fastcall sound_effect_get_dsp_mask(long string_handle, long index);

/* Puts the saved settings back into the four speaker effects, 4 to 7, and marks none of them as in use. */
void __fastcall sound_effects_restore_defaults(void);

/* Puts the saved settings back into the speaker effects that sounds changed in the last frame but not in
   this one. sound_driver_end_frame calls it. */
void __fastcall sound_effects_restore_unused(void);

/* Loads the effects image into the sound processor again, after a reset of the processor or from a script. */
void __fastcall sound_effects_reload_image(void);

#endif
