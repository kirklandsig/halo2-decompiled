// @flags /O2 /arch:SSE /Gr
/* Plays lines of scripted dialogue. A script names a line; the ai dialogue globals of the scenario give the
   sound for it, which is spoken by an actor in the voice of its unit or played on an object. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "hs_game_evaluators.h"
#include "ai_dialogue_playback.h"
#include "sound_impulse_playback.h"

/* The sound of a line for speakers of one dialogue definition (0x10 bytes). name is a playback label, which
   sound_platform_playback_from_label turns into the way the sound is played. */
struct s_vocalization_variant
{
	long dialogue_name;
	long unknown04;
	long sound_index;
	long name;
};

/* a line in the ai dialogue globals (0x10 bytes) with its variants; default_name is a playback label */
struct s_vocalization
{
	long name;
	long variant_count;
	s_vocalization_variant *variants;
	long default_name;
};

/* the ai dialogue globals tag */
struct s_ai_dialogue_globals
{
	long vocalization_count;
	s_vocalization *vocalizations;
};

struct s_tag_reference_view
{
	long group_tag;
	long index;
};

/* the part of g_scenario that refers to the ai dialogue globals */
struct s_scenario_ai_dialogue_view
{
	byte unknown000[0x3b0];
	long ai_dialogue_globals_count;
	s_tag_reference_view *dialogue_tag_references;
};

/* the part of g_globals_tag with the default playback label, at +0x68 of the first element */
struct s_globals_tag_dialogue_view
{
	byte unknown00[0xc8];
	long count;
	byte *elements;
};

/* The dialogue state of a unit, dialogue_offset bytes into the unit. name is its playback label. */
struct s_unit_dialogue_view
{
	long dialogue_definition_index;
	long unknown04;
	long name;
};

/* the dialogue definition tag of a unit */
struct s_dialogue_definition_view
{
	byte unknown00[0x14];
	long name;
};

struct s_ai_dialogue_speaker_unit
{
	byte unknown000[0x342];
	short dialogue_offset;
};

struct s_ai_dialogue_object_header
{
	byte unknown00[8];
	s_ai_dialogue_speaker_unit *object;
};

/* replaces the playback label if the value is one at all (neither 0 nor NONE) */
inline void dialogue_name_override(long *name, long value)
{
	if (value != 0 && value != NONE)
		*name = value;
}

#define TAG_GET_291EA0(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

// Returns true if the first variant matching the unit's dialogue definition has a sound.
// The command script waits for the line. With script_index NONE the actor holds fire for that long.
// duration receives seconds. Playback labels take precedence in order of variant, unit, line and globals.
// @retail 0x291ea0
bool ai_dialogue_play_actor_line(long line_name, long actor_index, long script_index, real *duration)
{
	s_scenario_ai_dialogue_view *scenario = (s_scenario_ai_dialogue_view *)g_scenario;
	bool result = false;

	if (duration)
		*duration = 0.0f;
	if (scenario->ai_dialogue_globals_count > 0)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long unit_index = actor->unit_index;
		if (unit_index != NONE)
		{
			long globals_index = scenario->dialogue_tag_references[0].index;
			if (globals_index != NONE)
			{
				s_tag_instance *tags = g_tag_instances;
				s_ai_dialogue_globals *globals = (s_ai_dialogue_globals *)tags[globals_index & 0xffff].bytes;
				for (short i = 0; i < globals->vocalization_count; i++)
				{
					s_vocalization *vocalization = &globals->vocalizations[i];
					if (vocalization->name == line_name)
					{
						s_globals_tag_dialogue_view *globals_tag = (s_globals_tag_dialogue_view *)g_globals_tag;
						long default_name = 0;
						if (globals_tag && globals_tag->count > 0)
						{
							/* Written this way to match the original's code. */
							byte *elements = globals_tag->elements;
							byte *&element = elements;
							default_name = *(long *)(element + 0x68);
						}

						long name = NONE;
						dialogue_name_override(&name, vocalization->default_name);
						if (name == NONE || name == 0)
							name = default_name;

						s_ai_dialogue_speaker_unit *unit = ((s_ai_dialogue_object_header *)g_object_headers->data)[actor->unit_index & 0xffff].object;
						s_unit_dialogue_view *dialogue = (s_unit_dialogue_view *)((byte *)unit + unit->dialogue_offset);
						if (dialogue->dialogue_definition_index == NONE)
							break;

						long unit_name = dialogue->name;
						s_dialogue_definition_view *definition = (s_dialogue_definition_view *)tags[dialogue->dialogue_definition_index & 0xffff].bytes;
						dialogue_name_override(&name, unit_name);
						if (name == NONE || name == 0)
							name = unit_name;

						for (short j = 0; j < vocalization->variant_count; j++)
						{
							s_vocalization_variant *variant = &vocalization->variants[j];
							if (variant->dialogue_name == definition->name)
							{
								if (variant->sound_index == NONE)
									break;
								/* Written this way to match the original's code. */
								dialogue_name_override(&name, variant->name);
								dialogue_name_override(&name, variant->name);

								real seconds = ai_play_sound_and_wait(actor_index, script_index, name, variant->sound_index, 1.0f, 1.0f);
								if (duration)
									*duration = seconds;
								result = true;
								break;
							}
						}
						break;
					}
				}
			}
		}
	}
	return result;
}

// Plays a line on an object, always in its first variant, and returns whether there was one. duration gets
// the seconds it lasts.
// @retail 0x292080
bool ai_dialogue_play_object_line(long object_index, long line_name, real *duration)
{
	s_scenario_ai_dialogue_view *scenario = (s_scenario_ai_dialogue_view *)g_scenario;
	bool result = false;

	if (duration)
		*duration = 0.0f;
	if (scenario->ai_dialogue_globals_count > 0)
	{
		long globals_index = scenario->dialogue_tag_references[0].index;
		if (globals_index != NONE)
		{
			s_ai_dialogue_globals *globals = TAG_GET_291EA0(s_ai_dialogue_globals, globals_index);
			for (short i = 0; i < globals->vocalization_count; i++)
			{
				s_vocalization *vocalization = &globals->vocalizations[i];
				if (vocalization->name == line_name)
				{
					long name = vocalization->default_name;
					if (vocalization->variant_count > 0)
					{
						s_vocalization_variant *variant = &vocalization->variants[0];
						if (variant->name != 0 && variant->name != NONE)
							name = variant->name;
						sound_impulse_slot_play_permutation(variant->sound_index, object_index, 1.0f, g_sound_source_default_gain, g_sound_source_default_gain, name, (long)duration);
						result = true;
					}
					break;
				}
			}
		}
	}
	return result;
}
