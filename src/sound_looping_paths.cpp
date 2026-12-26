// @flags /O2 /arch:SSE /Gr
/* The sounds of the surroundings. Fades the ambient loops of the level in and out as the camera moves between
   its clusters, and tells the sound system which sound environments the listener is in or near. */

#include "base_definitions.h"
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

struct s_portal_path_bsp;
struct s_structure_bsp_planes_view;
#include "sound_mixbins.h"
enum
{
	k_maximum_heard_loops = 2,
	k_cluster_portal_size = 0x24	/* s_portal_path_portal in sound_portal_paths.cpp */
};
#define k_farthest_ambient_loop 20.0f	/* world units, for a loop without a range */

extern real g_weather_fade_current;

enum e_background_sound_flag
{
	_background_sound_has_gains_flag = 0x1,	/* else inside, portal and outside are all 1 */
	/* these take the inside gain of the next background sound with the same loop */
	_background_sound_portal_like_next_flag = 0x2,
	_background_sound_outside_like_next_flag = 0x4,
	_background_sound_follows_weather_flag = 0x8
};

/* A background sound of the level. tag is its loop, detail_tag a second loop for a listener who is inside
   its clusters. range is the distance from the portal over which the gain changes, fade_time the seconds a
   fade takes. */
struct s_loop_path_sound
{
	byte unknown00[0x24];
	long tag;
	long unknown28;
	long detail_tag;
	byte unknown30[0x44 - 0x30];
	real range;
	dword flags;	/* e_background_sound_flag */
	real inside;
	real portal;
	real outside;
	real fade_time;
	byte unknown5c[8];
};

struct s_loop_path_bsp
{
	byte unknown00[0x60];
	byte *portals;
	byte unknown64[0xd8 - 0x64];
	s_loop_path_sound *sounds;
};

/* A loop in range has two independent levels. decibels comes from the full path length, including
   travel between clusters. gain is the playback scale, blended by distance to the portal alone. */
struct s_loop_path_choice
{
	real distance;
	real inside;
	real portal;
	real outside;
	long source;
	long tag;
	long cluster;
	real gain;
	s_decibels decibels;
	bool use_alternate_tracks;
};

/* What a loop fades toward. step is the most its gains may change in this update. audible allows its detail
   sounds, and use_alternate_tracks selects its alternate tracks, as object_looping_sound_set_alternate does. priority is
   never read. */
struct s_loop_path_target
{
	long tag;
	real gain;
	real step;
	s_decibels decibels;
	long priority;
	long cluster;
	long source;
	bool audible;
	bool use_alternate_tracks;
};

/* An ambient s_looping_sound in g_object_looping_sounds. gain is its scale and decibels its
   ambient_gain_bits. source indexes the background sounds of the structure given by bsp_index. */
struct s_loop_path_datum
{
	short salt;
	byte playback_state;
	byte type;	/* e_object_looping_sound_type */
	word flags;	/* e_object_looping_sound_bit */
	short attachment_index;
	real gain;
	long tag;
	s_decibels decibels;
	char source;
	char bsp_index;
	short cluster;
};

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

PRIVATE inline real sound_inside_gain(s_loop_path_sound const *sound)
{
	if (sound->flags & _background_sound_has_gains_flag)
		return sound->inside;
	return 1.0f;
}

PRIVATE inline long loop_path_source(s_loop_path_datum const *sound)
{
	return sound->type == _object_looping_sound_ambient ? (long)sound->source : NONE;
}

PRIVATE inline real loop_path_pin(real value, real lower, real upper)
{
	return lower > value ? lower : (value > upper ? upper : value);
}

/* The three functions below are the gain conversions of sound_gain_curves.cpp, which the original has written out at
   each use. Fades take equal steps in linear gain, while the loop stores its path level in decibels. 2.3025851 is the
   natural logarithm of 10. */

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
__forceinline real loop_path_linear(s_decibels value)
{
	s_decibels pinned = loop_path_decibels(value);

	real scaled = pinned.value * 0.05f;
	real power = scaled * 2.3025851f;

	return (real)exp(power);
}

// A linear gain to decibels; 0 and less give -64.
__forceinline s_decibels loop_path_logarithmic(real gain)
{
	real value = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real decibels;

	if (gain > 0.0f)
	{
		real raw = (real)(20.0f * log10(value));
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

// The fade lasts two seconds when the absolute value of the specified time is below 0.0001 seconds.
PRIVATE inline real loop_path_fade_time(long source)
{
	s_loop_path_sound *definition = &((s_loop_path_bsp *)g_loaded_level_section)->sounds[source];
	real fade_time = 2.0f;
	if (!(fabs(definition->fade_time) < 0.0001f))
		fade_time = definition->fade_time;
	return fade_time;
}

/* Where sample lies on the way from start to end, limited to 0 to 1. When the two are nearly equal, the result is
   0 below them and 1 from there on if rising_step is set, else the other way round. The same as real_inverse_lerp_clamped, which the original has written out
   here. */
PRIVATE inline real loop_path_fraction(real start, real end, real sample, bool rising_step)
{
	real t;

	if (!(fabs(start - end) < 0.0001f))
		t = (sample - start) / (end - start);
	else
		t = (start > sample) == rising_step ? 0.0f : 1.0f;
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	return t;
}

PRIVATE inline s_loop_path_datum *loop_path_get(s_record_pool *pool, long index)
{
	return &((s_loop_path_datum *)pool->data)[index & 0xffff];
}

// Starts an ambient loop under explicit control with the supplied playback scale.
__forceinline long loop_path_start(s_record_pool *pool, long tag, real gain)
{
	long index = NONE;
	if (tag != NONE)
	{
		index = looping_sound_new_attached(tag, NONE, NONE, 0);
		if (index != NONE)
		{
			s_loop_path_datum *sound = loop_path_get(pool, index);
			word_flags_set(&sound->flags, _object_looping_sound_explicit_control_bit, true);
			sound->gain = gain;
		}
	}
	return index;
}

// Fades the nearest two distinct ambient loops toward distance-based gains and fades the rest out.
// Switches the listener's detail loop and applies any override. elapsed is in seconds.
// @retail 0x18ae80
void __stdcall sound_ambience_update_loops(s_loop_path_bsp *bsp, long listener, point3f const *point,
	long cluster, long override_tag, real elapsed)
{
	s_loop_path_targets targets;
	targets.count = 0;
	long primary = NONE;
	if (cluster != NONE)
	{
		// The nearest background sounds with different loops, with their path_decibel_bits and how far their portals are.
		long indices[k_maximum_background_sounds];
		long path_decibel_bits[k_maximum_background_sounds];
		long portals[k_maximum_background_sounds];
		long clusters[k_maximum_background_sounds];
		long count = 0;
		sound_portal_find_ambient_paths((s_portal_path_bsp *)bsp, cluster, point, k_farthest_ambient_loop,
			indices, path_decibel_bits, portals, clusters, &count);
		s_loop_path_choices choices;
		choices.count = 0;
		for (long i = 0; i < count && choices.count != k_maximum_heard_loops; i++)
		{
			long index = indices[i];
			if (index != NONE)
			{
				long tag = bsp->sounds[index].tag;
				if (tag != NONE)
				{
					bool duplicate = false;
					for (long j = 0; j < choices.count && !duplicate; j++)
						duplicate = choices.elements[j].tag == bsp->sounds[index].tag;
					if (!duplicate)
					{
						s_loop_path_sound *sound = &bsp->sounds[index];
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
							choice->distance = structure_portal_distance_to_point((s_structure_bsp_planes_view *)bsp,
								(s_bsp3d_disk *)(bsp->portals + portals[i] * k_cluster_portal_size), point);
						else
							choice->distance = 0.0f;
					}
				}
			}
		}

		// Both choices use inside path_decibel_bits if the first path belongs to the listener's cluster.
		// A later path with the first choice's tag can supply its portal distance and replacement path_decibel_bits.
		bool inside = cluster == clusters[0];
		if (count > 1 && choices.count && inside)
		{
			s_loop_path_sound *sound = &bsp->sounds[choices.elements[0].source];
			for (long i = 1; i < count; i++)
			{
				long index = indices[i];
				if (index != NONE && bsp->sounds[index].tag == choices.elements[0].tag)
				{
					choices.elements[0].distance = structure_portal_distance_to_point((s_structure_bsp_planes_view *)bsp,
						(s_bsp3d_disk *)(bsp->portals + portals[i] * k_cluster_portal_size), point);
					if ((sound->flags & _background_sound_outside_like_next_flag) || (sound->flags & _background_sound_portal_like_next_flag))
					{
						s_loop_path_sound *other = &bsp->sounds[index];
						if (sound->flags & _background_sound_outside_like_next_flag)
							choices.elements[0].outside = sound_inside_gain(other);
						if (sound->flags & _background_sound_portal_like_next_flag)
							choices.elements[0].portal = sound_inside_gain(other);
					}
					break;
				}
			}
		}

		// A smooth step from the gain at the portal to the gain at the full range, inside or outside.
		count = choices.count;
		for (long i = 0; i < count; i++)
		{
			s_loop_path_choice *choice = &choices.elements[i];
			real fraction = loop_path_fraction(0.0f, bsp->sounds[choice->source].range, choice->distance, true);
			real square = fraction * fraction;
			real blend = loop_path_pin(square * 3.0f - fraction * square * 2.0f, 0.0f, 1.0f);
			real gain = inside ? choice->inside : choice->outside;
			real portal = choice->portal;
			gain = (gain - portal) * blend + portal;
			choice->gain = gain;
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			target->tag = choice->tag;
			target->decibels = choice->decibels;
			target->gain = gain;
			target->audible = i == 0 && (!g_cutscene_globals || !g_cutscene_globals->is_playing || g_object_looping_sound_globals->allows_cutscene_loops);
			target->cluster = choice->cluster;
			target->priority = i;
			target->source = choice->source;
			target->step = elapsed / loop_path_fade_time(choice->source);
			target->use_alternate_tracks = choice->use_alternate_tracks;
		}
		if (inside && choices.count)
			primary = choices.elements[0].source;
	}
	if (override_tag != NONE)
	{
		s_loop_path_override *definition = (s_loop_path_override *)g_tag_instances[override_tag & 0xffff].data;
		for (long i = 0; i < targets.count; i++)
		{
			s_decibels gain = loop_path_logarithmic(1.0f - definition->suppression);
			targets.elements[i].decibels += gain;
		}
		if (definition->tag != NONE)
		{
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			// The override leaves step, cluster, source and use_alternate_tracks unset.
			target->tag = definition->tag;
			target->decibels = loop_path_logarithmic(definition->gain);
			target->gain = 1.0f;
			target->audible = true;
			target->priority = k_maximum_heard_loops;	/* after the two loops */
		}
	}

	// Collects the ambient loops that play already. used is filled but never read.
	dword used[2];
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
			if (candidate != NONE && loop_path_get(g_object_looping_sounds, candidate)->tag == targets.elements[i].tag)
			{
				index = candidate;
				bit_vector_set(used, j, true);
				break;
			}
		}
		if (index == NONE)
		{
			index = loop_path_start(g_object_looping_sounds, targets.elements[i].tag, targets.elements[i].gain);
			if (index != NONE)
			{
				s_loop_path_datum *started = loop_path_get(g_object_looping_sounds, index);
				started->decibels = s_decibels(k_sound_silence_dword);
			}
		}
		if (index != NONE)
		{
			s_loop_path_datum *sounds = (s_loop_path_datum *)g_object_looping_sounds->data;
			real current = loop_path_linear(sounds[index & 0xffff].decibels);
			sound_apply_limited_delta(&current, loop_path_linear(targets.elements[i].decibels) - current, targets.elements[i].step);
			sounds[index & 0xffff].decibels = loop_path_logarithmic(current);
			word_flags_set(&sounds[index & 0xffff].flags, _object_looping_sound_wanted_bit, true);
			word_flags_set(&sounds[index & 0xffff].flags, _object_looping_sound_no_details_bit, !targets.elements[i].audible);
			word_flags_set(&sounds[index & 0xffff].flags, _object_looping_sound_alternate_bit, targets.elements[i].use_alternate_tracks);
			sounds[index & 0xffff].bsp_index = (char)g_scenario_loaded_structure;
			sounds[index & 0xffff].cluster = (short)targets.elements[i].cluster;
			sound_apply_limited_delta(&sounds[index & 0xffff].gain,
				targets.elements[i].gain - sounds[index & 0xffff].gain, targets.elements[i].step);
			sounds[index & 0xffff].source = (char)targets.elements[i].source;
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
			sound_apply_limited_delta(&sound->gain, 0.0f - sound->gain, step);
			if (fabs(gain) < 0.0001f)
				loop_path_get(g_object_looping_sounds, iterator.datum_index)->flags |= 1 << _object_looping_sound_stop_requested_bit;
			else
				sound->decibels = loop_path_logarithmic(gain);
		}
	}

	// Each listener has one detail loop at most, that of the background sound the listener is inside of.
	long detail = NONE;
	if (primary != NONE)
		detail = bsp->sounds[primary].detail_tag;
	long *slot = &g_object_looping_sound_globals->indices[listener * 2];
	long index = *slot;
	if (index != NONE && loop_path_get(g_object_looping_sounds, index)->tag != detail)
	{
		word_flags_set(&loop_path_get(g_object_looping_sounds, index)->flags, _object_looping_sound_stop_requested_bit, true);
		*slot = NONE;
		index = NONE;
	}
	if (index == NONE && detail != NONE)
		g_object_looping_sound_globals->indices[listener * 2] = loop_path_start(g_object_looping_sounds, detail, 1.0f);
}

#include "local_cameras.h"
#include "local_players.h"
#include "sound_sources.h"
#include <float.h>
#include <string.h>

struct s_sound_portal_bsp;
struct s_sound_listener_rotation;

/* The directions, in radians around the listener, between which an environment is heard, and how much of it
   is heard around the listener and from above or below. */
struct s_sound_portal_angles
{
	real lower;
	real upper;
	real horizontal_scale;
	real vertical_scale;
};

/* An environment the listener is in or near. index is its tag, and transition_time the seconds in which it
   fades in or out. */
struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;
	s_sound_portal_angles angles;
};

/* The radius limits the path distance from another cluster. The fade defaults to two seconds when
   the absolute value of transition_time is below 0.0001 seconds. */
struct s_listener_environment_definition
{
	byte unknown00[0x24];
	long tag;
	real radius;
	real transition_time;
	byte unknown30[0x18];
};
struct s_listener_environment_bsp
{
	byte unknown00[0xe0];
	s_listener_environment_definition *environments;
};

// The first local user that has a player, or NONE.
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

/* The sounds of an environment tag that play when it becomes or stops being the listener's current one. */
struct s_sound_environment_cues
{
	byte unknown00[0x54];
	long enter_cue;
	byte unknown58[4];
	long exit_cue;
};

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
// elapsed is in seconds. Since tags stays at NONE, a stored environment can play its exit cue
// before it is cleared, but no enter cue plays.
// @retail 0x18bb80
void __stdcall sound_listener_update_environments(real elapsed)
{
	long tags[k_sound_listener_count];
	memset(tags, 0xff, sizeof(tags));
	s_portal_path_bsp *bsp = (s_portal_path_bsp *)g_loaded_level_section;
	for (long listener = 0; listener < k_sound_listener_count; ++listener)
	{
		if (local_player_exists(listener))
		{
			long first_listener = sound_first_listener();
			s_local_camera *camera = local_camera_get(listener);
			if (listener == first_listener)
			{
				if (camera->active && camera->cluster_index != NONE)
				{
					s_sound_environment requests[k_sound_environment_count];
					{
						long cluster = camera->cluster_index;
						point3f position = camera->position;
						sound_ambience_update_loops((s_loop_path_bsp *)bsp, listener, &position, cluster, NONE, elapsed);
						long count;
						long indices[k_sound_environment_count];
						long portals[k_sound_environment_count];
						long clusters[k_sound_environment_count];
						if (cluster != NONE)
						{
							sound_portal_find_environment_paths(bsp, cluster, &position, FLT_MAX, indices, NULL, portals, clusters, &count);
							// Fills up to two; the rest are empty.
							if (count <= 1)
							{
								for (long j = count; j < k_sound_environment_count; ++j)
								{
									indices[j] = NONE;
									portals[j] = NONE;
									clusters[j] = NONE;
								}
								count = k_sound_environment_count;
							}
							// There is no portal to the environment the listener is in; the other one's
							// serves both.
							if (portals[0] == NONE)
								portals[0] = portals[1];
						}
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
								tag = ((s_listener_environment_bsp *)bsp)->environments[index].tag;
							real transition = 2.0f;
							if (index != NONE)
							{
								s_listener_environment_definition *definition =
									&((s_listener_environment_bsp *)g_loaded_level_section)->environments[index];
								if (!(fabs(definition->transition_time) < 0.0001f))
									transition = definition->transition_time;
							}
							requests[i].transition_time = transition;
							requests[i].index = tag;
							requests[i].fade = 1.0f;
							s_sound_portal_angles angles;
							if (index != NONE)
								sound_portal_compute_angles((s_sound_listener_rotation *)camera,
									(s_sound_portal_bsp *)bsp, portals[i], &position,
									((s_listener_environment_bsp *)bsp)->environments[index].radius,
									cluster == clusters[i], &angles);
							else
							{
								angles.lower = 0.0f;
								angles.upper = 6.2831855f;	/* a full turn */
								angles.horizontal_scale = 0.0f;
								if (tag != NONE)
									angles.horizontal_scale = 1.0f;
								angles.vertical_scale = 0.0f;
							}
							requests[i].angles = angles;
						}
					}
					sound_environments_update(requests);
				}
			}
			long tag = tags[listener];
			long *current = &g_object_looping_sound_globals->indices[listener * 2 + 1];
			if (*current != tag)
			{
				if (*current != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_tag_instances[*current & 0xffff].bytes;
					if (definition->exit_cue != NONE)
						sound_environment_play_cue(definition->exit_cue);
				}
				if (tag != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_tag_instances[tag & 0xffff].bytes;
					if (definition->enter_cue != NONE)
						sound_environment_play_cue(definition->enter_cue);
				}
				*current = tag;
			}
		}
	}
}
