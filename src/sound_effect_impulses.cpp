// @flags /O2 /Gr
/* Finds the impulse of a sound effect in the tags: a curve for the impulse buffers of the sound driver. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_effect_impulses.h"

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

void *sound_get_platform_playback(long tag_index, long handle);
long sound_effect_get_mixbin(long string_handle);

struct s_tag_block_view
{
	long count;
	void *address;
	long unused;
};

/* a curve with which a template replaces the one of the definition */
struct s_sound_impulse_function
{
	long unknown00;
	long size;
	long unknown08;
	long address;
};

/* an entry of the effect definition: the string handle of an effect's name and the default curve */
struct s_sound_impulse_entry
{
	long name;
	long size;
	long unknown08;
	long address;
};

struct s_sound_impulse_override
{
	byte unknown00[8];
	long count;
	s_sound_impulse_function *functions;
};

struct s_sound_impulse_definition
{
	byte unknown00[0xc];
	long count;
	s_sound_impulse_entry *entries;
};

/* how a sound uses an effect definition */
struct s_sound_effect_template
{
	byte unknown00[4];
	long impulse_tag_index;
	byte unknown08[0x20 - 8];
	long override_count;
	s_sound_impulse_override *overrides;
};

/* the settings a sound is played with, as sound_get_platform_playback returns them */
struct s_sound_effect_view
{
	byte unknown00[0x2c];
	long count;
	s_sound_effect_template *effect_template;
};

// Finds the mix bin and the curve for a sound played with the given settings; a curve in the template comes
// before the one of the definition. Without an impulse, mixbin and identifier are NONE and data is NULL. The
// caller sets the index of the impulse buffer.
// @retail 0x222930
void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters)
{
	parameters->mixbin = NONE;
	parameters->data = NULL;
	parameters->identifier = NONE;

	s_sound_effect_view *effect = (s_sound_effect_view *)sound_get_platform_playback(tag_index, handle);
	/* true if there is at least one template; written this way to match the original's code */
	if (effect && PIN(0, 0, effect->count - 1) == 0)
	{
		s_sound_effect_template *effect_template = effect->effect_template;

		if (effect_template && effect_template->impulse_tag_index != NONE)
		{
			s_sound_impulse_definition *definition = (s_sound_impulse_definition *)g_tag_instances[effect_template->impulse_tag_index & 0xffff].bytes;

			if (definition->count > 0)
			{
				s_sound_impulse_entry *entry = definition->entries;

				parameters->mixbin = (short)sound_effect_get_mixbin(entry->name);
				if (effect_template->override_count > 0 && effect_template->overrides->count > 0)
				{
					s_sound_impulse_function *function = effect_template->overrides->functions;

					parameters->data_size = function->address;
					parameters->data = (s_tag_data const *)&function->size;
				}
				if (!parameters->data)
				{
					parameters->data_size = entry->address;
					parameters->data = (s_tag_data const *)&entry->size;
				}
				parameters->identifier = (long)parameters->data;
			}
		}
	}
}
