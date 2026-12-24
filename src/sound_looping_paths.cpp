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

struct s_portal_path_bsp;
struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;
void __stdcall sound_portal_find_ambient_paths(s_portal_path_bsp *bsp, long cluster, point3f const *point,
	real range, long *indices, long *gains, long *portals, long *clusters, long *count);
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);
#include "sound_mixbins.h"
extern real g_weather_fade_current;
extern long g_weather_stopped;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

/* A background sound of the level. tag is its loop, detail_tag a second loop for a listener who is inside
   its clusters. Bit 0 of flags: the gains inside, portal and outside are set, else all three are 1. Bits 1
   and 2: the gain at the portal (1) or outside (2) is the inside gain of the next background sound with the
   same loop. Bit 3: the gains follow the weather. range is the distance from the portal over which the gain
   changes, fade_time the seconds a fade takes. */
struct s_loop_path_sound
{
	byte field_0[0x24];
	long tag;
	long field_28;
	long detail_tag;
	byte field_30[0x44 - 0x30];
	real range;
	dword flags;
	real inside;
	real portal;
	real outside;
	real fade_time;
	byte field_5c[8];
};

struct s_loop_path_bsp
{
	byte field_0[0x60];
	byte *portals;
	byte field_64[0xd8 - 0x64];
	s_loop_path_sound *sounds;
};

/* A loop that is near enough to be heard. distance is how far the listener is from the portal to it, and
   decibels its gain by the length of the way there. */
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
	bool muted;
};

/* What a loop fades toward. step is the most its gains may change in this update. audible allows its detail
   sounds, and muted selects its alternate tracks, as object_looping_sound_set_alternate does. priority is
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
	bool muted;
};

/* A looping sound in g_object_looping_sounds, as this file reads it. Bits of flags: 0 the gain is set from
   outside, 1 it is asked to stop, 4 alternate tracks, 7 no detail sounds, 9 wanted by the current update.
   source is the index of the background sound, and listener holds the index of the loaded structure. */
struct s_loop_path_datum
{
	short salt;
	byte state;
	byte type;
	word flags;
	short field_6;
	real gain;
	long tag;
	s_decibels decibels;
	char source;
	char listener;
	short cluster;
};

/* A sound that takes over from the background: suppression, from 0 to 1, lowers the other loops, and tag is a
   loop of its own at a linear gain. No caller of sound_ambience_update_loops gives one. */
struct s_loop_path_override
{
	byte field_0[0x3c];
	long tag;
	byte field_40[8];
	real suppression;
	real gain;
};

long looping_sound_new_attached(long tag_index, long object_index, short marker_index, long value);

struct s_loop_path_choices
{
	long count;
	s_loop_path_choice elements[2];
};

struct s_loop_path_targets
{
	long count;
	s_loop_path_target elements[3];
};

struct s_loop_path_existing
{
	long count;
	long elements[64];
};

PRIVATE inline real sound_inside_gain(s_loop_path_sound const *sound)
{
	if (sound->flags & 1)
		return sound->inside;
	return 1.0f;
}

PRIVATE inline long loop_path_source(s_loop_path_datum const *sound)
{
	return sound->type == 0 ? (long)sound->source : NONE;
}

PRIVATE inline real loop_path_pin(real value, real lower, real upper)
{
	return lower > value ? lower : (value > upper ? upper : value);
}

/* The three functions below are the gain conversions of sound_gain_curves.cpp, which the original has written
   out at each use. 0xc2800000 is -64.0f, and 2.3025851 is the natural logarithm of 10. */

// Limits a level to the range from -64 to 0 decibels.
__forceinline s_decibels loop_path_decibels(s_decibels decibels)
{
	s_decibels result;

	if (decibels < g_sound_silence_db)
		result = s_decibels(0xc2800000ul);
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

/* Where c lies on the way from a to b, limited to 0 to 1. When a and b are nearly equal, the result is 0 if
   (a > c) equals flag, else 1. The same as real_inverse_lerp_clamped, which the original has written out
   here. */
PRIVATE inline real loop_path_fraction(real a, real b, real c, bool flag)
{
	real t;

	if (!(fabs(a - b) < 0.0001f))
		t = (c - a) / (b - a);
	else
		t = (a > c) == flag ? 0.0f : 1.0f;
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

// Starts a loop on no object at a linear gain.
__forceinline long loop_path_start(s_record_pool *pool, long tag, real gain)
{
	long index = NONE;
	if (tag != NONE)
	{
		index = looping_sound_new_attached(tag, NONE, NONE, 0);
		if (index != NONE)
		{
			s_loop_path_datum *sound = loop_path_get(pool, index);
			word_flags_set(&sound->flags, 0, true);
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
		long indices[64], gains[64], portals[64], clusters[64];
		long count = 0;
		sound_portal_find_ambient_paths((s_portal_path_bsp *)bsp, cluster, point, 20.0f, indices, gains, portals, clusters, &count);
		s_loop_path_choices choices;
		choices.count = 0;
		for (long i = 0; i < count && choices.count != 2; i++)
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
						choice->decibels = s_decibels((dword)gains[i]);
						choice->cluster = clusters[i];
						if (sound->flags & 1)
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
						if (sound->flags & 8)
						{
							real scale = g_weather_fade_current;
							choice->inside *= scale;
							choice->muted = g_weather_stopped == 0;
							choice->portal *= scale;
							choice->outside *= scale;
						}
						else choice->muted = false;
						if (portals[i] != NONE)
							choice->distance = structure_portal_distance_to_point((s_structure_bsp_planes_view *)bsp,
								(s_bsp3d_disk *)(bsp->portals + portals[i] * 0x24), point);
						else choice->distance = 0.0f;
					}
				}
			}
		}

		// Both choices use inside gains if the first path belongs to the listener's cluster.
		// A later path with the first choice's tag can supply its portal distance and replacement gains.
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
						(s_bsp3d_disk *)(bsp->portals + portals[i] * 0x24), point);
					if ((sound->flags & 4) || (sound->flags & 2))
					{
						s_loop_path_sound *other = &bsp->sounds[index];
						if (sound->flags & 4) choices.elements[0].outside = sound_inside_gain(other);
						if (sound->flags & 2) choices.elements[0].portal = sound_inside_gain(other);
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
			target->audible = i == 0 && (!g_cutscene_globals || !((byte *)g_cutscene_globals)[5] || g_object_looping_sound_globals->allows_cutscene_loops);
			target->cluster = choice->cluster;
			target->priority = i;
			target->source = choice->source;
			target->step = elapsed / loop_path_fade_time(choice->source);
			target->muted = choice->muted;
		}
		if (inside && choices.count) primary = choices.elements[0].source;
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
			// As in the original, step, cluster, source and muted are not set here.
			target->tag = definition->tag;
			target->decibels = loop_path_logarithmic(definition->gain);
			target->gain = 1.0f;
			target->audible = true;
			target->priority = 2;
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
			word_flags_set(&existing_sound->flags, 9, false);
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
				started->decibels = s_decibels(0xc2800000ul);
			}
		}
		if (index != NONE)
		{
			s_loop_path_datum *sounds = (s_loop_path_datum *)g_object_looping_sounds->data;
			real current = loop_path_linear(sounds[index & 0xffff].decibels);
			sound_apply_limited_delta(&current, loop_path_linear(targets.elements[i].decibels) - current, targets.elements[i].step);
			sounds[index & 0xffff].decibels = loop_path_logarithmic(current);
			word_flags_set(&sounds[index & 0xffff].flags, 9, true);
			word_flags_set(&sounds[index & 0xffff].flags, 7, !targets.elements[i].audible);
			word_flags_set(&sounds[index & 0xffff].flags, 4, targets.elements[i].muted);
			sounds[index & 0xffff].listener = (char)g_scenario_loaded_structure;
			sounds[index & 0xffff].cluster = (short)targets.elements[i].cluster;
			sound_apply_limited_delta(&sounds[index & 0xffff].gain, targets.elements[i].gain - sounds[index & 0xffff].gain, targets.elements[i].step);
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
		if (source != NONE && !(bool)(((dword)sound->flags >> 9) & 1))
		{
			real step = elapsed / loop_path_fade_time(source);
			real gain = loop_path_linear(sound->decibels);
			real delta = 0.0f - gain;
			sound_apply_limited_delta(&gain, delta, step);
			sound_apply_limited_delta(&sound->gain, 0.0f - sound->gain, step);
			if (fabs(gain) < 0.0001f) loop_path_get(g_object_looping_sounds, iterator.datum_index)->flags |= 2;
			else sound->decibels = loop_path_logarithmic(gain);
		}
	}

	// Each listener has one detail loop at most, that of the background sound the listener is inside of.
	long detail = NONE;
	if (primary != NONE) detail = bsp->sounds[primary].detail_tag;
	long *slot = &g_object_looping_sound_globals->indices[listener * 2];
	long index = *slot;
	if (index != NONE && loop_path_get(g_object_looping_sounds, index)->tag != detail)
	{
		word_flags_set(&loop_path_get(g_object_looping_sounds, index)->flags, 1, true);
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
void sound_portal_compute_angles(s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index, point3f const *point, real radius, bool reverse, s_sound_portal_angles *angles);
void __stdcall sound_portal_find_environment_paths(s_portal_path_bsp *bsp, long cluster_index, point3f const *point,
	real maximum_range, long *indices, long *gains, long *portals, long *clusters, long *count);

/* An environment the listener is in or near. index is its tag, and transition_time the seconds in which it
   fades in or out. */
struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;
	s_sound_portal_angles angles;
};
void sound_environments_update(s_sound_environment const *requests);
long sound_play_request(s_sound_request const *request, long tag_index);

/* The radius limits the path distance from another cluster. The fade defaults to two seconds when
   the absolute value of transition_time is below 0.0001 seconds. */
struct s_listener_environment_definition
{
	byte field_0[0x24];
	long tag;
	real radius;
	real transition_time;
	byte field_30[0x18];
};
struct s_listener_environment_bsp
{
	byte field_0[0xe0];
	s_listener_environment_definition *environments;
};

// The first local user that has a player, or NONE.
PRIVATE inline long sound_first_listener()
{
	long first = NONE;
	for (long i = 0; i < 4; ++i)
		if (g_local_player_assignments->entries[i] != NONE) { first = i; break; }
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
	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.audible = 0;
	request.location.requested_audible = 0;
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
	long tags[4];
	memset(tags, 0xff, sizeof(tags));
	s_portal_path_bsp *bsp = (s_portal_path_bsp *)g_loaded_level_section;
	for (long listener = 0; listener < 4; ++listener)
	{
		if (local_player_exists(listener))
		{
			long first_listener = sound_first_listener();
			s_local_camera *camera = local_camera_get(listener);
			if (listener == first_listener)
			{
				if (camera->active && camera->index != NONE)
				{
					s_sound_environment requests[2];
					{
						long cluster = camera->index;
						point3f position = camera->position;
						sound_ambience_update_loops((s_loop_path_bsp *)bsp, listener, &position, cluster, NONE, elapsed);
						long count;
						long indices[2], portals[2], clusters[2];
						if (cluster != NONE)
						{
							sound_portal_find_environment_paths(bsp, cluster, &position, FLT_MAX, indices, NULL, portals, clusters, &count);
							// Fills up to two; the rest are empty.
							if (count <= 1)
							{
								for (long j = count; j < 2; ++j)
								{
									indices[j] = NONE;
									portals[j] = NONE;
									clusters[j] = NONE;
								}
								count = 2;
							}
							// There is no portal to the environment the listener is in; the other one's
							// serves both.
							if (portals[0] == NONE) portals[0] = portals[1];
						}
						long i = 0;
						do { requests[i].index = NONE; ++i; } while (i < 2);
						for (i = 0; i < count; ++i)
						{
							long index = indices[i];
							long tag = NONE;
							if (index != NONE)
								tag = ((s_listener_environment_bsp *)bsp)->environments[index].tag;
							real transition = 2.0f;
							if (index != NONE)
							{
								s_listener_environment_definition *definition = &((s_listener_environment_bsp *)g_loaded_level_section)->environments[index];
								if (!(fabs(definition->transition_time) < 0.0001f))
									transition = definition->transition_time;
							}
							requests[i].transition_time = transition;
							requests[i].index = tag;
							requests[i].fade = 1.0f;
							s_sound_portal_angles angles;
							if (index != NONE)
								sound_portal_compute_angles((s_sound_listener_rotation *)camera, (s_sound_portal_bsp *)bsp, portals[i], &position, ((s_listener_environment_bsp *)bsp)->environments[index].radius, cluster == clusters[i], &angles);
							else
							{
								angles.lower = 0.0f;
								angles.upper = 6.2831855f;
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
					if (definition->exit_cue != NONE) sound_environment_play_cue(definition->exit_cue);
				}
				if (tag != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_tag_instances[tag & 0xffff].bytes;
					if (definition->enter_cue != NONE) sound_environment_play_cue(definition->enter_cue);
				}
				*current = tag;
			}
		}
	}
}
