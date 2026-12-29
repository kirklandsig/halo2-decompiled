// @flags /O2 /arch:SSE /Gr
// Starts and ends the AI's group assault and has actors call out both. Start at ai_assault_update.
// The whole map shares one assault. While it is active, actors with a target can run the behavior in
// actor_behavior_group_assault.cpp, which also reports their sightings in was_target_seen.
// actor_release_and_unlink counts the casualties that start it.

#include "ai_assault.h"
#include "character_tag_accessors.h"
#include "tag_links.h"
#include "props.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "actor_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_actor_traversal.h"
#include <float.h>
#include <string.h>
#include "ai.h"
#include "unit_animation_control.h"

enum
{
	k_assault_tick_limit = 5000,
	k_assault_casualty_threshold = 3,
	k_unassigned_speaker_byte = 0xff,
	k_assault_dialogue_priority = 0xe,
	k_assault_end_fallback_line = 0x10, /* indices in the global dialogue table */
	k_assault_start_fallback_line = 0x11,
	_assault_limit_on_sighting = 0,
	_assault_limit_unseen = 1,
	_assault_limit_duration = 2
};

#define k_assault_casualty_timeout_seconds 10.0f
#define k_assault_callout_range 25.0f
#define k_assault_callout_bonus 24.0f
#define k_assault_callout_delay_span_seconds 1.3f
#define k_assault_callout_minimum_seconds 0.2f

// Resets the assault at the start of a map, leaving unseen_ticks and was_target_seen untouched.
// @retail 0x295970
void ai_assault_reset(void)
{
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	state->phase = _assault_waiting;
	state->phase_ticks = 0;
	state->casualty_count = 0;
	state->eligible_actor_count = 0;
	state->last_casualty_time = NONE;
	long speaker = 0;
	do
	{
		state->speaker_delay_ticks[speaker] = 0;
		state->speaker_actor_indices[speaker] = NONE;
		speaker++;
	}
	while (speaker < k_assault_speaker_count);
}

void ai_assault_schedule_dialogue(bool ending_assault);

#define ASSAULT_STATE ((s_ai_assault_state *)g_ai_assault_state)

// Starts and ends the group assault and requests its callouts.
// Three counted casualties start the assault. Only actors with the character's assault bit set count.
// A gap of more than ten seconds since the last casualty clears the count.
// The AI globals tag limits the assault's duration and how long its members can lose sight of their targets.
// Reads the shared state at each use so the compiler reloads it across dialogue calls.
// @retail 0x2959c0
void ai_assault_update()
{
	s_tag_header_globals *settings = g_globals_tag;
	long game_time = g_game_time_globals->game_time;

	if (settings->ai_globals_count > 0 && settings->ai_globals->timing_block_count > 0)
	{
		real *limits = settings->ai_globals->time_limits;

		ASSAULT_STATE->phase_ticks++;
		if (ASSAULT_STATE->phase_ticks > k_assault_tick_limit)
			ASSAULT_STATE->phase_ticks = k_assault_tick_limit;

		// A long gap after the latest casualty breaks the run.
		if (ASSAULT_STATE->last_casualty_time != NONE)
		{
			long casualty_timeout_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_assault_casualty_timeout_seconds);

			if (game_time - ASSAULT_STATE->last_casualty_time > casualty_timeout_ticks)
			{
				ASSAULT_STATE->last_casualty_time = NONE;
				ASSAULT_STATE->casualty_count = 0;
			}
		}

		// Deliver calls due in the current phase before a phase change can replace them.
		for (short speaker = 0; speaker < k_assault_speaker_count; speaker++)
		{
			if (ASSAULT_STATE->speaker_delay_ticks[speaker] > 0 && --ASSAULT_STATE->speaker_delay_ticks[speaker] == 0)
			{
				s_actor_view *actor = actor_get(ASSAULT_STATE->speaker_actor_indices[speaker]);

				if (actor->unit_index != NONE)
				{
					if (ASSAULT_STATE->phase == _assault_waiting)
						unit_dialogue_submit_fallback_then_entry(k_assault_end_fallback_line, NONE,
							actor->unit_index, k_assault_dialogue_priority, NULL);
					else
						unit_dialogue_submit_fallback_then_entry(k_assault_start_fallback_line, NONE,
							actor->unit_index, k_assault_dialogue_priority, NULL);
				}
			}
		}

		// On a new sighting, check the length of the preceding gap before clearing it.
		short next_phase;
		switch (ASSAULT_STATE->phase)
		{
		case _assault_waiting:
			if (ASSAULT_STATE->casualty_count < k_assault_casualty_threshold)
				break;
			next_phase = _assault_active;
			ai_assault_schedule_dialogue(false);
			goto reset;
		case _assault_active:
			if (ASSAULT_STATE->phase_ticks >
					real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_duration]) ||
				ASSAULT_STATE->unseen_ticks >
					real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_unseen]) ||
				(ASSAULT_STATE->was_target_seen &&
					ASSAULT_STATE->unseen_ticks >
						real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_on_sighting])))
			{
				next_phase = _assault_waiting;
				ai_assault_schedule_dialogue(true);
reset:
				ASSAULT_STATE->phase = next_phase;
				ASSAULT_STATE->phase_ticks = 0;
				ASSAULT_STATE->casualty_count = 0;
				ASSAULT_STATE->unseen_ticks = 0;
			}
			break;
		}

		// A perceived or just-lost target from any member resets the timer.
		if (ASSAULT_STATE->was_target_seen)
			ASSAULT_STATE->unseen_ticks = 0;
		else
		{
			ASSAULT_STATE->unseen_ticks++;
			if (ASSAULT_STATE->unseen_ticks > k_assault_tick_limit)
				ASSAULT_STATE->unseen_ticks = k_assault_tick_limit;
		}
		ASSAULT_STATE->was_target_seen = false;
	}
}

#undef ASSAULT_STATE

// The flags of the character's general settings (s_actor_creation_definition), with the assault bit
// as a field of its own. The bit controls both casualty counting and eligibility to speak.
struct s_ai_assault_flags
{
	dword other0 : _character_assault_bit;
	dword assault_eligible : 1;
	dword other4 : 28;
};

// Returns the character flags that determine whether this actor can speak an assault line
// and count as an assault casualty. Returns NULL if neither the character nor its parents
// supply general settings.
// As in actor_create, stop at the first character with general settings, even if its assault bit is clear.
// Keep the parent walk inline here so the speaker loop reads the eligibility bit directly.
__forceinline s_ai_assault_flags *ai_assault_get_character_flags(long actor_index)
{
	long index = actor_get(actor_index)->character_index;
	while (index != NONE)
	{
		s_character_definition *definition = (s_character_definition *)g_tag_instances[index & k_tag_index_mask].bytes;
		if (definition->general_settings.count > 0)
			return (s_ai_assault_flags *)definition->general_settings.address;
		index = definition->parent_index;
	}
	return NULL;
}

// Returns the first speaker slot tied at the cutoff, or NONE if no score matches.
__forceinline short ai_assault_find_score(real const *scores, real cutoff)
{
	for (short speaker = 0; speaker < k_assault_speaker_count; speaker++)
	{
		if (scores[speaker] == cutoff)
			return speaker;
	}
	return NONE;
}

// Picks eligible actors to announce the start or end of the assault and staggers their calls.
// Favors nearby targets. At the end of the assault, targets within range that are outside the
// perceived and just-lost states earn a bonus.
// Filling the actor indices with 0xff gives every unassigned speaker slot the index NONE.
// @retail 0x295bd0
void ai_assault_schedule_dialogue(bool ending_assault)
{
	short speaker_count = 0;
	real cutoff = 0.0f;
	real scores[k_assault_speaker_count];
	memset(scores, 0, sizeof(scores));
	long actor_indices[k_assault_speaker_count];
	memset(actor_indices, k_unassigned_speaker_byte, sizeof(actor_indices));

	// Only active actors with an eligible character and a unit can speak.
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		s_ai_assault_flags *flags = ai_assault_get_character_flags(iterator.actor_index);
		if (!flags)
			continue;
		bool enabled = (bool)flags->assault_eligible;
		// Written this way to match the original's code.
		volatile bool eligibility_copy = enabled;
		if (enabled && actor->unit_index != NONE)
		{
			real score = 0.0f;
			long prop_ref_index = actor->current_target_prop_ref_index;
			if (prop_ref_index != NONE)
			{
				// The prop reference holds this actor's distance to the target and its current awareness of it.
				s_prop_node_view *prop = prop_node_get(prop_ref_index);
				if (prop->distance < k_assault_callout_range)
				{
					if (ending_assault && (prop->state < _prop_perceived || prop->state > _prop_just_lost))
						score = k_assault_callout_bonus;
					score += k_assault_callout_range - prop->distance;
				}
			}

			// Fill empty slots first, then replace the first speaker at the cutoff.
			if (score > cutoff)
			{
				short slot;
				if (speaker_count < k_assault_speaker_count)
					slot = speaker_count;
				else
					slot = ai_assault_find_score(scores, cutoff);
				if (slot != NONE)
				{
					actor_indices[slot] = iterator.actor_index;
					scores[slot] = score;
					if (speaker_count < k_assault_speaker_count)
						speaker_count++;
					if (speaker_count >= k_assault_speaker_count)
					{
						cutoff = FLT_MAX;
						real const *current = scores;
						long remaining = k_assault_speaker_count;
						do
						{
							if (cutoff > *current)
								// The new score becomes the cutoff even if a lower score remains.
								cutoff = score;
							current++;
						}
						while (--remaining);
					}
				}
			}
		}
	}

	// Cancel the previous phase's calls, then stagger the new speakers.
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	long speaker = 0;
	do
	{
		state->speaker_delay_ticks[speaker] = 0;
		state->speaker_actor_indices[speaker] = NONE;
		speaker++;
	}
	while (speaker < k_assault_speaker_count);
	if (speaker_count > 0)
	{
		s_game_time_globals *clock = g_game_time_globals;
		dword *seed = &g_random_seeds->deterministic_seed;
		for (short slot = 0; slot < speaker_count; slot++)
		{
			*seed = k_random_multiplier * *seed + k_random_increment;
			real delay_seconds = (real)(*seed >> k_random_result_shift) * k_slot_random_scale;
			delay_seconds *= k_assault_callout_delay_span_seconds;
			delay_seconds += k_assault_callout_minimum_seconds;
			state->speaker_delay_ticks[slot] = (short)real_to_long(delay_seconds * clock->ticks_per_second);
			state->speaker_actor_indices[slot] = actor_indices[slot];
		}
	}
}
