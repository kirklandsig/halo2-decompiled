// @flags /O2 /Gr
/* Finds the impulse of a sound effect in the tags: a curve for the impulse buffers of the sound driver. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_effect_impulses.h"
#include "sound_playback_lookup.h"
#include "sound_effects_image.h"
#include "sound_playback.h"

/* A curve with which a template replaces the definition's curve. The driver evaluates it from
   size as s_tag_data and ignores the following word. */
struct s_sound_impulse_function
{
	long unknown00;
	long size;
	byte *address;
	long trailing_word;
};

/* size and address form the curve's s_tag_data. trailing_word is copied to the field of that name in the
   impulse parameters, but the driver ignores it. */
struct s_sound_impulse_entry
{
	long name;
	long size;
	byte *address;
	long trailing_word;
};
CHECK_OFFSET(s_sound_impulse_entry, size, 4);
CHECK_OFFSET(s_sound_impulse_entry, trailing_word, 0xc);

struct s_sound_impulse_override
{
	byte unknown00[8];
	long function_count;
	s_sound_impulse_function *functions;
};

struct s_sound_impulse_definition
{
	byte unknown00[0xc];
	long entry_count;
	s_sound_impulse_entry *entries;
};

struct s_sound_impulse_template
{
	byte unknown00[4];
	long impulse_tag_index;
	byte unknown08[0x20 - 8];
	long override_count;
	s_sound_impulse_override *overrides;
};

// Gets the mix bin and curve for a sound effect's impulse from the first entry of the first template's definition.
// The first function of the first override can replace the curve. Its address identifies the curve to the driver.
// Without an entry, mixbin and identifier are NONE and data is NULL. The caller supplies the buffer index.
// @retail 0x222930
void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters)
{
	parameters->mixbin = NONE;
	parameters->data = NULL;
	parameters->identifier = NONE;

	s_sound_platform_playback_settings *playback = (s_sound_platform_playback_settings *)
		sound_get_platform_playback(tag_index, handle);
	/* Clamping index zero leaves it unchanged only when there is at least one template. */
	if (playback && CLAMP_TO_RANGE(0, 0, playback->template_count - 1) == 0)
	{
		s_sound_impulse_template *effect_template = playback->templates;

		if (effect_template && effect_template->impulse_tag_index != NONE)
		{
			s_sound_impulse_definition *definition = (s_sound_impulse_definition *)
				g_tag_instances[effect_template->impulse_tag_index & 0xffff].bytes;

			if (definition->entry_count > 0)
			{
				s_sound_impulse_entry *entry = definition->entries;

				parameters->mixbin = (short)sound_effect_get_mixbin(entry->name);
				if (effect_template->override_count > 0 && effect_template->overrides->function_count > 0)
				{
					s_sound_impulse_function *function = effect_template->overrides->functions;

					parameters->trailing_word = function->trailing_word;
					parameters->data = (s_tag_data const *)&function->size;
				}

				// A missing override leaves the definition's curve in force.
				if (!parameters->data)
				{
					parameters->trailing_word = entry->trailing_word;
					parameters->data = (s_tag_data const *)&entry->size;
				}
				parameters->identifier = (long)parameters->data;
			}
		}
	}
}
