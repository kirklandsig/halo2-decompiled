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

/* The variant supplies a sound and the label that selects its platform playback. */
struct s_vocalization_variant
{
	long dialogue_name;
	long unknown04;
	long sound_index;
	long playback_label;
};

/* A line and its default playback label in the AI dialogue globals. */
struct s_vocalization
{
	long line_name;
	long variant_count;
	s_vocalization_variant *variants;
	long default_playback_label;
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

/* The dialogue state of a unit, dialogue_offset bytes into the unit. */
struct s_unit_dialogue_view
{
	long dialogue_definition_index;
	long unknown04;
	long playback_label;
};

/* the dialogue definition tag of a unit */
struct s_dialogue_definition_view
{
	byte unknown00[0x14];
	long dialogue_name;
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
inline void dialogue_name_override(long *playback_label, long value)
{
	if (value != 0 && value != NONE)
		*playback_label = value;
}

#define AI_DIALOGUE_TAG_GET(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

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
					if (vocalization->line_name == line_name)
					{
						s_globals_tag_dialogue_view *globals_tag = (s_globals_tag_dialogue_view *)g_globals_tag;
						long default_playback_label = 0;
						if (globals_tag && globals_tag->count > 0)
						{
							/* Written this way to match the original's code. */
							byte *elements = globals_tag->elements;
							byte *&element = elements;
							default_playback_label = *(long *)(element + 0x68);
						}

						long playback_label = NONE;
						dialogue_name_override(&playback_label, vocalization->default_playback_label);
						if (playback_label == NONE || playback_label == 0)
							playback_label = default_playback_label;

						s_ai_dialogue_speaker_unit *unit = ((s_ai_dialogue_object_header *)g_object_headers->data)[actor->unit_index & 0xffff].object;
						s_unit_dialogue_view *dialogue = (s_unit_dialogue_view *)((byte *)unit + unit->dialogue_offset);
						if (dialogue->dialogue_definition_index == NONE)
							break;

						long unit_playback_label = dialogue->playback_label;
						s_dialogue_definition_view *definition = (s_dialogue_definition_view *)tags[dialogue->dialogue_definition_index & 0xffff].bytes;
						dialogue_name_override(&playback_label, unit_playback_label);
						if (playback_label == NONE || playback_label == 0)
							playback_label = unit_playback_label;

						for (short j = 0; j < vocalization->variant_count; j++)
						{
							s_vocalization_variant *variant = &vocalization->variants[j];
							if (variant->dialogue_name == definition->dialogue_name)
							{
								if (variant->sound_index == NONE)
									break;
								/* Written this way to match the original's code. */
								dialogue_name_override(&playback_label, variant->playback_label);
								dialogue_name_override(&playback_label, variant->playback_label);

								real seconds = ai_play_sound_and_wait(actor_index, script_index, playback_label, variant->sound_index, 1.0f, 1.0f);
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
			s_ai_dialogue_globals *globals = AI_DIALOGUE_TAG_GET(s_ai_dialogue_globals, globals_index);
			for (short i = 0; i < globals->vocalization_count; i++)
			{
				s_vocalization *vocalization = &globals->vocalizations[i];
				if (vocalization->line_name == line_name)
				{
					long playback_label = vocalization->default_playback_label;
					if (vocalization->variant_count > 0)
					{
						s_vocalization_variant *variant = &vocalization->variants[0];
						if (variant->playback_label != 0 && variant->playback_label != NONE)
							playback_label = variant->playback_label;
						sound_impulse_slot_play_permutation(variant->sound_index, object_index, 1.0f, g_sound_source_default_gain, g_sound_source_default_gain, playback_label, (long)duration);
						result = true;
					}
					break;
				}
			}
		}
	}
	return result;
}
