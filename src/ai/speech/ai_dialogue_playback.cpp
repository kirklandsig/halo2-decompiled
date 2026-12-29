// @flags /O2 /arch:SSE /Gr
// Scripts can play a line in an actor's voice or use its first variant on an object.

#include "ai_globals_definition.h"
#include "string_handles.h"
#include "tag_links.h"
#include "unit_dialogue_state.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "hs_game_evaluators.h"
#include "ai_dialogue_playback.h"
#include "sound_impulse_playback.h"

// A line can have a different sound and playback label for each voice. dialogue_name names the voice,
// as it does in the unit's dialogue tag (s_dialogue_definition_sounds).
// The label selects the filters, oscillators and effects the sound device applies.
struct s_vocalization_variant
{
	long dialogue_name;
	long unknown04;
	long sound_index;
	long playback_label;
};

// A line that scripts ask for by name, with a variant for each voice that has recorded it.
struct s_vocalization
{
	long line_name;
	long variant_count;
	s_vocalization_variant *variants;
	long default_playback_label;
};

// The scenario's dialogue tag, which lists the lines.
struct s_ai_dialogue_globals
{
	long vocalization_count;
	s_vocalization *vocalizations;
};

CHECK_SIZE(s_vocalization_variant, 0x10);
CHECK_SIZE(s_vocalization, 0x10);

// Replaces the playback label with the supplied label. Zero and NONE keep the previous choice.
inline void override_playback_label(long *playback_label, long override_label)
{
	if (override_label != _string_id_none && override_label != NONE)
		*playback_label = override_label;
}

// Returns true if it submits the named line for playback in the voice of the actor's unit.
// The first matching voice must have a sound. The duration rounded to ticks sets the
// script's wait or extends the actor's fire delay as needed.
// A variant label takes precedence over the unit, line and global labels, in that order.
// @retail 0x291ea0
bool ai_dialogue_play_actor_line(long line_name, long actor_index, long script_index, real *duration_seconds)
{
	s_loaded_scenario *scenario = g_scenario;
	bool result = false;

	if (duration_seconds)
		*duration_seconds = 0.0f;

	// Search only the scenario's first dialogue tag.
	if (scenario->ai_dialogue_globals_count > 0)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long unit_index = actor->unit_index;
		if (unit_index != NONE)
		{
			long globals_index = scenario->dialogue_tag_references[0].tag_index;
			if (globals_index != NONE)
			{
				s_tag_instance *tags = g_tag_instances;
				s_ai_dialogue_globals *globals =
					(s_ai_dialogue_globals *)tags[globals_index & k_tag_index_mask].bytes;
				for (short line_index = 0; line_index < globals->vocalization_count; line_index++)
				{
					s_vocalization *vocalization = &globals->vocalizations[line_index];
					if (vocalization->line_name == line_name)
					{
						// Start with the line's label or the default from the AI globals.
						s_tag_header_globals *globals_tag = g_globals_tag;
						long default_playback_label = _string_id_none;
						if (globals_tag && globals_tag->ai_globals_count > 0)
						{
							/* Written this way to match the original's code. */
							s_ai_globals_definition *ai_globals = globals_tag->ai_globals;
							s_ai_globals_definition *&settings = ai_globals;
							default_playback_label = settings->default_playback_label;
						}

						long playback_label = NONE;
						override_playback_label(&playback_label, vocalization->default_playback_label);
						if (playback_label == NONE || playback_label == _string_id_none)
							playback_label = default_playback_label;

						// The unit can override the label. Its dialogue tag selects the voice.
						s_unit_record *unit = UNIT_RECORD_AT(actor->unit_index);
						s_unit_dialogue_state *dialogue = (s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset);
						if (dialogue->tag_index == NONE)
							break;

						long unit_playback_label = dialogue->playback_label;
						s_dialogue_definition_sounds *definition =
							(s_dialogue_definition_sounds *)tags[dialogue->tag_index & k_tag_index_mask].bytes;
						override_playback_label(&playback_label, unit_playback_label);
						if (playback_label == NONE || playback_label == _string_id_none)
							playback_label = unit_playback_label;

						// Stop at the first matching voice, even if it has no sound.
						for (short variant_index = 0; variant_index < vocalization->variant_count; variant_index++)
						{
							s_vocalization_variant *variant = &vocalization->variants[variant_index];
							if (variant->dialogue_name == definition->dialogue_name)
							{
								if (variant->sound_index == NONE)
									break;

								/* Written this way to match the original's code. The second applies the same label
								   again. */
								override_playback_label(&playback_label, variant->playback_label);
								override_playback_label(&playback_label, variant->playback_label);

								// Give the caller the same duration used for the wait.
								real seconds = ai_play_sound_and_wait(actor_index, script_index, playback_label,
									variant->sound_index, 1.0f, 1.0f);
								if (duration_seconds)
									*duration_seconds = seconds;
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

// Returns true if it submits the first variant of the named line for playback on the object.
// The voice does not matter. Playback can still fail and return zero seconds,
// including when the sound index is NONE.
// @retail 0x292080
bool ai_dialogue_play_object_line(long object_index, long line_name, real *duration_seconds)
{
	s_loaded_scenario *scenario = g_scenario;
	bool result = false;

	if (duration_seconds)
		*duration_seconds = 0.0f;
	if (scenario->ai_dialogue_globals_count > 0)
	{
		long globals_index = scenario->dialogue_tag_references[0].tag_index;
		if (globals_index != NONE)
		{
			s_ai_dialogue_globals *globals =
				(s_ai_dialogue_globals *)g_tag_instances[globals_index & k_tag_index_mask].bytes;
			for (short line_index = 0; line_index < globals->vocalization_count; line_index++)
			{
				s_vocalization *vocalization = &globals->vocalizations[line_index];
				if (vocalization->line_name == line_name)
				{
					long playback_label = vocalization->default_playback_label;
					if (vocalization->variant_count > 0)
					{
						s_vocalization_variant *variant = &vocalization->variants[0];
						if (variant->playback_label != _string_id_none && variant->playback_label != NONE)
							playback_label = variant->playback_label;
						sound_impulse_slot_play_permutation(variant->sound_index, object_index, 1.0f,
							g_sound_source_default_gain, g_sound_source_default_gain, playback_label, (long)duration_seconds);
						result = true;
					}
					break;
				}
			}
		}
	}
	return result;
}
