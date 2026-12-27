// @flags /O2 /arch:SSE /Gr
/* The sounds of the surroundings. Fades the ambient loops of the level in and out as the camera moves between
   its clusters (regions of the level), and tells the sound system which sound environments (reverbs)
   the listener is in or near.
   Start at sound_listener_update_environments, at the end. It follows the camera of the first local player and
   calls sound_ambience_update_loops for the loops. */

#include "base_definitions.h"
#include "angles.h"
#include "sound_playback.h"
#include "globals.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "data_iterator.h"
#include <math.h>
#include "sound_looping_paths.h"
#include "sound_portal_paths.h"
#include "structure_cluster_portals.h"
#include "hs_game_evaluators.h"
#include "cutscene_state.h"
#include "object_looping_sound_playback.h"
#include "sound_portal_angles.h"
#include "sound_play_requests.h"
#include "sound_mixbins.h"
#include "structure_geometry.h"
#include "local_cameras.h"
#include "local_players.h"
#include "sound_sources.h"
#include <float.h>
#include <string.h>

enum
{
	k_maximum_heard_loops = 2,
	k_ambient_indices_per_listener = 2,	/* detail loop, then environment tag */
	k_listener_environment_slot = 1
};

#define k_default_ambient_fade_seconds 2.0f
#define k_ambient_fade_time_epsilon 0.0001f
#define k_decibels_per_decade 20.0f
#define k_decades_per_decibel 0.05f
#define k_natural_log_of_ten 2.3025851f
#define k_silent_gain_threshold 0.0001f
#define k_ambient_fallback_range 20.0f	/* world units, used only if the sound definition is missing */

extern real g_weather_fade_current;

/* One of the nearest loops. A portal joins two clusters. The loop has two independent levels.
   decibels comes from the full path length, including travel between clusters. The playback scale
   blends the portal gain toward the inside or outside gain as the distance to the portal grows from zero
   to the sound's range. Weather can change all three gains. */
struct s_loop_path_choice
{
	real portal_distance;
	real inside;
	real portal;
	real outside;
	long source;
	long tag;
	long cluster;
	real scale;
	s_decibels decibels;
	bool use_alternate_tracks;
};

/* What a loop fades toward. step limits changes to scale and linear gain in this update.
   allow_details lets the loop play its own occasional sounds. The listener's separate detail loop
   comes from the background sound's detail_tag. use_alternate_tracks selects alternate tracks,
   as object_looping_sound_set_alternate does. Nothing reads selection_order. The override comes last. */
struct s_loop_path_target
{
	long tag;
	real scale;
	real step;
	s_decibels decibels;
	long selection_order;
	long cluster;
	long source;
	bool allow_details;
	bool use_alternate_tracks;
};

/* Ambient loops use s_decibels for the gain that s_looping_sound_datum in
   looping_sound_tag_lookup.h holds as ambient_gain_bits. */
struct s_loop_path_datum
{
	short salt;
	byte playback_state;
	byte type;	/* e_object_looping_sound_type */
	word flags;	/* e_object_looping_sound_bit */
	short attachment_index;
	real scale;
	long tag_index;
	s_decibels decibels;
	char ambient_source_index;
	char bsp_index; /* level section (structure BSP) containing the cluster */
	short cluster_index;
};
CHECK_SIZE(s_loop_path_datum, 0x18);

/* A sound that takes over from the background: suppression, from 0 to 1, lowers the other loops, and tag is a
   loop of its own at a linear gain. No caller of sound_ambience_update_loops gives one. */
struct s_loop_path_override
{
	byte unknown00[0x3c];
	long tag;
	byte unknown40[8];
	real suppression;
	real gain;
};

struct s_loop_path_choices
{
	long count;
	s_loop_path_choice elements[k_maximum_heard_loops];
};

struct s_loop_path_targets
{
	long count;
	s_loop_path_target elements[k_maximum_heard_loops + 1];	/* and that of the override */
};

struct s_loop_path_existing
{
	long count;
	long elements[k_maximum_background_sounds];
};

// The gain of a background sound inside its own clusters, 1 if it sets no gains.
PRIVATE inline real sound_inside_gain(s_loop_path_sound const *sound)
{
	if (sound->flags & _background_sound_has_gains_flag)
		return sound->inside;
	return 1.0f;
}

// Returns the index of the loop's background sound in the level, or NONE if it has none.
// Nonambient loops and the listener's separate detail loop give NONE.
PRIVATE inline long loop_path_source(s_loop_path_datum const *sound)
{
	return sound->type == _object_looping_sound_ambient ? (long)sound->ambient_source_index : NONE;
}

// Limits the blend to the interval from lower to upper.
PRIVATE inline real loop_path_pin(real blend, real lower, real upper)
{
	return lower > blend ? lower : (blend > upper ? upper : blend);
}

/* The three functions below are the gain conversions of sound_gain_curves.cpp, which the original has written out at
   each use. Fades take equal steps in linear gain, while the loop stores its path level in decibels. */
// Limits a level to the range from -64 to 0 decibels.
__forceinline s_decibels loop_path_decibels(s_decibels decibels)
{
	s_decibels result;

	if (decibels < g_sound_silence_db)
		result = s_decibels(k_sound_silence_dword);
	else if (decibels > s_decibels(0.0f))
		result = s_decibels(0ul);
	else
		result = decibels;
	return result;
}

// Decibels to a linear gain.
__forceinline real loop_path_linear(s_decibels decibels)
{
	s_decibels pinned = loop_path_decibels(decibels);

	real scaled = pinned.value * k_decades_per_decibel;
	real power = scaled * k_natural_log_of_ten;

	return (real)exp(power);
}

// A linear gain to decibels; 0 and less give -64.
__forceinline s_decibels loop_path_logarithmic(real gain)
{
	real clamped_gain = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real decibels;

	if (gain > 0.0f)
	{
		real raw = (real)(k_decibels_per_decade * log10(clamped_gain));
		if (!(s_decibels(raw) < g_sound_silence_db))
			decibels = s_decibels(raw) > s_decibels(0.0f) ? 0.0f : raw;
		else
			decibels = g_sound_silence_db.value;
	}
	else
	{
		decibels = g_sound_silence_db.value;
	}

	return loop_path_decibels(s_decibels(decibels));
}

// Returns how many seconds a full fade of a background sound takes. A nearly zero time selects the default fade.
PRIVATE inline real loop_path_fade_time(long source)
{
	s_loop_path_sound *definition = &g_loaded_level_section->background_sounds[source];
	real fade_time = k_default_ambient_fade_seconds;
	if (!(fabs(definition->fade_time) < k_ambient_fade_time_epsilon))
		fade_time = definition->fade_time;
	return fade_time;
}

// Returns the fraction of the way from start to end at position, limited to 0 through 1.
// A nearly empty interval becomes a step at start. If increasing is true, the result is 0 below start
// and 1 at or above it. Otherwise the two results are reversed.
// This is real_inverse_lerp_clamped (clamped_inverse_lerp.h), written out to match the original's code.
PRIVATE inline real loop_path_fraction(real start, real end, real position, bool increasing)
{
	real fraction;

	if (!(fabs(start - end) < k_minimum_interpolation_range))
		fraction = (position - start) / (end - start);
	else
		fraction = (start > position) == increasing ? 0.0f : 1.0f;
	if (fraction < 0.0f)
		fraction = 0.0f;
	else if (fraction > 1.0f)
		fraction = 1.0f;
	return fraction;
}

// Returns the loop record for an ambient or detail sound.
PRIVATE inline s_loop_path_datum *loop_path_get(s_record_pool *pool, long index)
{
	return &((s_loop_path_datum *)pool->data)[index & k_record_pool_index_mask];
}

// Starts an ambient loop under explicit control with the supplied playback scale and returns its index.
// Returns NONE if the tag is NONE or the loop cannot be allocated.
__forceinline long loop_path_start(s_record_pool *pool, long tag, real scale)
{
	long index = NONE;
	if (tag != NONE)
	{
		index = looping_sound_new_attached(tag, NONE, NONE, 0);
		if (index != NONE)
		{
			s_loop_path_datum *sound = loop_path_get(pool, index);
			word_flags_set(&sound->flags, _object_looping_sound_explicit_control_bit, true);
			sound->scale = scale;
		}
	}
	return index;
}

// Fades the nearest two distinct ambient loops toward distance-based gains and fades the rest out.
// A cluster is a region of the level. For a sound from another cluster, the path length includes travel
// between clusters and the distance to the portal. For a sound in the listener's cluster, the path length
// is zero. In both cases the playback scale uses the distance to the portal alone.
// Also switches the listener's separate detail loop. An override with its own loop leaves target fields unset.
// elapsed is in seconds.
// @retail 0x18ae80
void __stdcall sound_ambience_update_loops(s_structure_bsp_tag *bsp, long listener, point3f const *point,
	long cluster, long override_tag, real elapsed)
{
	s_loop_path_targets targets;
	targets.count = 0;
	long primary_sound = NONE;
	if (cluster != NONE)
	{
		// The background sounds in earshot, nearest first, with their gains, portals and clusters. Several can name
		// the same loop.
		long indices[k_maximum_background_sounds];
		long path_decibel_bits[k_maximum_background_sounds];
		long portals[k_maximum_background_sounds];
		long clusters[k_maximum_background_sounds];
		long count = 0;
		sound_portal_find_ambient_paths(bsp, cluster, point, k_ambient_fallback_range,
			indices, path_decibel_bits, portals, clusters, &count);
		// The nearest two different loops are chosen. The shortest path to each supplies its initial gains.
		s_loop_path_choices choices;
		choices.count = 0;
		for (long i = 0; i < count && choices.count != k_maximum_heard_loops; i++)
		{
			long index = indices[i];
			if (index != NONE)
			{
				long tag = bsp->background_sounds[index].tag;
				if (tag != NONE)
				{
					bool duplicate = false;
					for (long j = 0; j < choices.count && !duplicate; j++)
						duplicate = choices.elements[j].tag == bsp->background_sounds[index].tag;
					if (!duplicate)
					{
						s_loop_path_sound *sound = &bsp->background_sounds[index];
						choices.count++;
						s_loop_path_choice *choice = &choices.elements[choices.count - 1];
						choice->tag = tag;
						choice->source = index;
						choice->decibels = s_decibels((dword)path_decibel_bits[i]);
						choice->cluster = clusters[i];
						if (sound->flags & _background_sound_has_gains_flag)
						{
							choice->inside = sound->inside;
							choice->portal = sound->portal;
							choice->outside = sound->outside;
						}
						else
						{
							choice->inside = 1.0f;
							choice->portal = 1.0f;
							choice->outside = 1.0f;
						}
						// Weather can fade all three gains and switch tracks.
						if (sound->flags & _background_sound_follows_weather_flag)
						{
							real scale = g_weather_fade_current;
							choice->inside *= scale;
							choice->use_alternate_tracks = g_weather_stopped == 0;
							choice->portal *= scale;
							choice->outside *= scale;
						}
						else
							choice->use_alternate_tracks = false;
						if (portals[i] != NONE)
							choice->portal_distance = structure_portal_distance_to_point(bsp,
								&bsp->portals[portals[i]], point);
						else
							choice->portal_distance = 0.0f;
					}
				}
			}
		}

		// If the first path belongs to the listener's cluster, both choices blend from their portal gains
		// toward their inside gains. Otherwise both blend toward their outside gains.
		// When the first path is local, the next path with the first choice's tag supplies its portal distance.
		// Its inside gain can replace the first choice's portal gain or outside gain, or both.
		// The outside gain written here has no effect because the blend uses the inside gain in this case.
		// The original reads clusters[0] even when count is zero and the path search leaves that slot unset.
		bool inside = cluster == clusters[0];
		if (count > 1 && choices.count && inside)
		{
			s_loop_path_sound *sound = &bsp->background_sounds[choices.elements[0].source];
			for (long i = 1; i < count; i++)
			{
				long index = indices[i];
				if (index != NONE && bsp->background_sounds[index].tag == choices.elements[0].tag)
				{
					choices.elements[0].portal_distance = structure_portal_distance_to_point(bsp,
						&bsp->portals[portals[i]], point);
					if ((sound->flags & _background_sound_outside_like_next_flag) || (sound->flags & _background_sound_portal_like_next_flag))
					{
						s_loop_path_sound *other = &bsp->background_sounds[index];
						if (sound->flags & _background_sound_outside_like_next_flag)
							choices.elements[0].outside = sound_inside_gain(other);
						if (sound->flags & _background_sound_portal_like_next_flag)
							choices.elements[0].portal = sound_inside_gain(other);
					}
					break;
				}
			}
		}

		// A smooth step from the portal scale to the scale at full range, inside or outside.
		count = choices.count;
		for (long i = 0; i < count; i++)
		{
			s_loop_path_choice *choice = &choices.elements[i];
			real fraction = loop_path_fraction(0.0f, bsp->background_sounds[choice->source].range, choice->portal_distance, true);
			real square = fraction * fraction;
			real blend = loop_path_pin(square * 3.0f - fraction * square * 2.0f, 0.0f, 1.0f);
			real scale = inside ? choice->inside : choice->outside;
			real portal = choice->portal;
			scale = (scale - portal) * blend + portal;
			choice->scale = scale;
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			target->tag = choice->tag;
			target->decibels = choice->decibels;
			target->scale = scale;
			target->allow_details = i == 0 && (!g_cutscene_globals ||
				!g_cutscene_globals->is_playing || g_object_looping_sound_globals->allows_cutscene_loop_details);
			target->cluster = choice->cluster;
			target->selection_order = i;
			target->source = choice->source;
			target->step = elapsed / loop_path_fade_time(choice->source);
			target->use_alternate_tracks = choice->use_alternate_tracks;
		}
		if (inside && choices.count)
			primary_sound = choices.elements[0].source;
	}

	// Suppress the background by the override amount and add its own loop last.
	if (override_tag != NONE)
	{
		s_loop_path_override *definition = (s_loop_path_override *)g_tag_instances[override_tag & k_tag_index_mask].bytes;
		for (long i = 0; i < targets.count; i++)
		{
			s_decibels gain = loop_path_logarithmic(1.0f - definition->suppression);
			targets.elements[i].decibels += gain;
		}
		if (definition->tag != NONE)
		{
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			// As in the original, step, cluster, source and use_alternate_tracks are not set here.
			target->tag = definition->tag;
			target->decibels = loop_path_logarithmic(definition->gain);
			target->scale = 1.0f;
			target->allow_details = true;
			target->selection_order = k_maximum_heard_loops;
		}
	}

	// Collects the ambient loops that play already. used is filled but never read.
	dword used[k_background_sound_mask_words];
	s_loop_path_existing existing;
	existing.count = 0;
	memset(used, 0, sizeof(used));
	s_data_datum_iterator iterator;
	iterator.data = g_object_looping_sounds;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_loop_path_datum *existing_sound = (s_loop_path_datum *)iterator.datum;
		if (loop_path_source(existing_sound) != NONE)
		{
			word_flags_set(&existing_sound->flags, _object_looping_sound_wanted_bit, false);
			long slot = existing.count++;
			existing.elements[slot] = iterator.datum_index;
		}
	}

	// Moves each wanted loop toward its target; one that does not play yet starts from silence.
	for (long i = 0; i < targets.count; i++)
	{
		long index = NONE;
		for (long j = 0; j < existing.count; j++)
		{
			long candidate = existing.elements[j];
			if (candidate != NONE && loop_path_get(g_object_looping_sounds, candidate)->tag_index == targets.elements[i].tag)
			{
				index = candidate;
				bit_vector_set(used, j, true);
				break;
			}
		}
		if (index == NONE)
		{
			index = loop_path_start(g_object_looping_sounds, targets.elements[i].tag, targets.elements[i].scale);
			if (index != NONE)
			{
				s_loop_path_datum *started = loop_path_get(g_object_looping_sounds, index);
				started->decibels = s_decibels(k_sound_silence_dword);
			}
		}
		if (index != NONE)
		{
			s_loop_path_datum *sounds = (s_loop_path_datum *)g_object_looping_sounds->data;
			real current = loop_path_linear(sounds[index & k_record_pool_index_mask].decibels);
			sound_apply_limited_delta(&current, loop_path_linear(targets.elements[i].decibels) - current, targets.elements[i].step);
			sounds[index & k_record_pool_index_mask].decibels = loop_path_logarithmic(current);
			word_flags_set(&sounds[index & k_record_pool_index_mask].flags, _object_looping_sound_wanted_bit, true);
			word_flags_set(&sounds[index & k_record_pool_index_mask].flags, _object_looping_sound_no_details_bit, !targets.elements[i].allow_details);
			word_flags_set(&sounds[index & k_record_pool_index_mask].flags, _object_looping_sound_alternate_bit,
				targets.elements[i].use_alternate_tracks);
			sounds[index & k_record_pool_index_mask].bsp_index = (char)g_scenario_loaded_structure;
			sounds[index & k_record_pool_index_mask].cluster_index = (short)targets.elements[i].cluster;
			sound_apply_limited_delta(&sounds[index & k_record_pool_index_mask].scale,
				targets.elements[i].scale - sounds[index & k_record_pool_index_mask].scale, targets.elements[i].step);
			sounds[index & k_record_pool_index_mask].ambient_source_index = (char)targets.elements[i].source;
		}
	}

	// Ambient loops that are not wanted fade out and are asked to stop once they are silent.
	iterator.data = g_object_looping_sounds;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_loop_path_datum *sound = (s_loop_path_datum *)iterator.datum;
		long source = loop_path_source(sound);
		if (source != NONE && !(bool)(((dword)sound->flags >> _object_looping_sound_wanted_bit) & 1))
		{
			real step = elapsed / loop_path_fade_time(source);
			real gain = loop_path_linear(sound->decibels);
			real delta = 0.0f - gain;
			sound_apply_limited_delta(&gain, delta, step);
			sound_apply_limited_delta(&sound->scale, 0.0f - sound->scale, step);
			if (fabs(gain) < k_silent_gain_threshold)
				loop_path_get(g_object_looping_sounds, iterator.datum_index)->flags |=
					(long)(1 << _object_looping_sound_stop_requested_bit);
			else
				sound->decibels = loop_path_logarithmic(gain);
		}
	}

	// Each listener has one detail loop slot, for the first chosen sound when the first path is local.
	long detail = NONE;
	if (primary_sound != NONE)
		detail = bsp->background_sounds[primary_sound].detail_tag;
	long *slot = &g_object_looping_sound_globals->indices[listener * k_ambient_indices_per_listener];
	long index = *slot;
	if (index != NONE && loop_path_get(g_object_looping_sounds, index)->tag_index != detail)
	{
		word_flags_set(&loop_path_get(g_object_looping_sounds, index)->flags, _object_looping_sound_stop_requested_bit, true);
		*slot = NONE;
		index = NONE;
	}
	if (index == NONE && detail != NONE)
		g_object_looping_sound_globals->indices[listener * k_ambient_indices_per_listener] = loop_path_start(g_object_looping_sounds, detail, 1.0f);
}

// Returns the first local slot with a player assigned, or NONE if all slots are empty.
// This is a separate helper to match the original's code.
PRIVATE inline long sound_first_listener()
{
	long first = NONE;
	for (long i = 0; i < k_sound_listener_count; ++i)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			first = i;
			break;
		}
	}
	return first;
}

/* The part of an environment tag that names a sound for entering the environment and one for leaving it. Neither
   ever plays, as sound_listener_update_environments stores no tag for them. */
struct s_sound_environment_cues
{
	byte unknown00[0x54];
	long enter_cue;
	byte unknown58[4];
	long exit_cue;
};

// Plays an entry or exit sound once, without a position.
PRIVATE __forceinline void sound_environment_play_cue(long tag)
{
	s_sound_request request;
	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatialization = _sound_spatialization_none;
	request.location.requested_spatialization = _sound_spatialization_none;
	request.location.scale = 1.0f;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	sound_play_request(&request, tag);
}

// Updates ambient loops and up to two environments from the first local player's active camera.
// elapsed is in seconds.
// @retail 0x18bb80
void __stdcall sound_listener_update_environments(real elapsed)
{
	// The new environment tag of each listener, for the entry and exit sounds. They start as NONE and stay so.
	long tags[k_sound_listener_count];
	memset(tags, 0xff, sizeof(tags));
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	for (long listener = 0; listener < k_sound_listener_count; ++listener)
	{
		if (local_player_exists(listener))
		{
			long first_listener = sound_first_listener();
			s_local_camera *camera = local_camera_get(listener);

			// Only the first assigned player sets the ambient mix, even if another camera is active.
			if (listener == first_listener)
			{
				if (camera->active && camera->cluster_index != NONE)
				{
					s_sound_environment requests[k_sound_environment_count];
					{
						long cluster = camera->cluster_index;
						point3f position = camera->position;
						sound_ambience_update_loops(bsp, listener, &position, cluster, NONE, elapsed);
						long count;
						// Find the two nearest environments and the portals that lead to them.
						long indices[k_sound_environment_count];
						long portals[k_sound_environment_count];
						long clusters[k_sound_environment_count];
						if (cluster != NONE)
						{
							sound_portal_find_environment_paths(bsp, cluster, &position, FLT_MAX, indices, NULL, portals, clusters, &count);
							// The mixer always receives a pair, even when one or both slots are empty.
							if (count <= (long)k_sound_environment_count - 1)
							{
								for (long j = count; j < k_sound_environment_count; ++j)
								{
									indices[j] = NONE;
									portals[j] = NONE;
									clusters[j] = NONE;
								}
								count = k_sound_environment_count;
							}
							// Without a portal on the first path, both arcs use the one of the second path, if it has any.
							if (portals[0] == NONE)
								portals[0] = portals[1];
						}

						// Set the fade time and the arc each environment covers around the camera.
						// Inside the environment, the arc faces away from the portal. Outside, it faces the portal.
						// An empty slot covers the full circle with zero gain.
						long i = 0;
						do
						{
							requests[i].index = NONE;
							++i;
						} while (i < k_sound_environment_count);
						for (i = 0; i < count; ++i)
						{
							long index = indices[i];
							long tag = NONE;
							if (index != NONE)
								tag = bsp->sound_environments[index].tag;
							real transition = k_default_ambient_fade_seconds;
							if (index != NONE)
							{
								s_listener_environment_definition *definition =
									&g_loaded_level_section->sound_environments[index];
								if (!(fabs(definition->transition_time) < k_ambient_fade_time_epsilon))
									transition = definition->transition_time;
							}
							requests[i].transition_time = transition;
							requests[i].index = tag;
							requests[i].fade = 1.0f;
							s_sound_portal_angles angles;
							// The listener view starts at the camera base. Its rotation is camera->matrix.rotation
							// at offset 0xc. The helper adds that offset itself.
							if (index != NONE)
								sound_portal_compute_angles((s_sound_listener_rotation *)camera,
									bsp,
									portals[i], &position,
									bsp->sound_environments[index].radius,
									cluster == clusters[i], &angles);
							else
							{
								angles.lower_azimuth = 0.0f;
								angles.upper_azimuth = k_radians_per_turn;
								angles.scale = 0.0f;
								// Unreachable in the original. A missing index leaves tag at NONE.
								if (tag != NONE)
									angles.scale = 1.0f;
								angles.offset = 0.0f;
							}
							requests[i].angles = angles;
						}
					}
					sound_environments_update(requests);
				}
			}

			// Plays the exit sound of the previous environment and the entry sound of the new one. As tags stay
			// NONE and the stored tags start as NONE, nothing changes here and neither sound ever plays.
			long tag = tags[listener];
			long *current = &g_object_looping_sound_globals->indices[
				listener * k_ambient_indices_per_listener + k_listener_environment_slot];
			if (*current != tag)
			{
				if (*current != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_tag_instances[*current & k_tag_index_mask].bytes;
					if (definition->exit_cue != NONE)
						sound_environment_play_cue(definition->exit_cue);
				}
				if (tag != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_tag_instances[tag & k_tag_index_mask].bytes;
					if (definition->enter_cue != NONE)
						sound_environment_play_cue(definition->enter_cue);
				}
				*current = tag;
			}
		}
	}
}
