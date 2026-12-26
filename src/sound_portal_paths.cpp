// @flags /O2 /arch:SSE /Gr
/* Finds the ambient loops and sound environments that reach a listener from the clusters around it: which
   ones are in range, through which cluster portal each comes, and how loud it is. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "sound_mixbins.h"
#include <float.h>
#include <math.h>
#include <string.h>
#include "sound_portal_paths.h"
#include "sound_cluster_audibility.h"
#include "structure_cluster_portals.h"
#include "sound_gain_curves.h"
#include "object_looping_sound_playback.h"
#include "sound_playback.h"

enum
{
	k_portal_index_mask = 0x7fff,
	k_portal_side_bit = 15,
	/* portals that no sound goes through */
	_cluster_portal_flag_8 = 0x8,
	_cluster_portal_flag_20 = 0x20
};

struct s_portal_path_portal
{
	short clusters[2];
	long plane_index;
	point3f center;
	real radius;
	dword flags;
	byte unknown1c[8];
};

/* A cluster's ambient loop and environment (or NONE), and the lists of portals that lead to others. */
struct s_portal_path_cluster
{
	byte unknown00[0x72];
	short sound_index;
	short environment_index;
	byte unknown76[2];
	short sound_path_index;
	short environment_path_index;
	byte unknown7c[0xb0 - 0x7c];
};

/* An entry holds a portal (k_portal_index_mask) and which of the two clusters of the portal it leads to
   (k_portal_side_bit). */
struct s_portal_path_list
{
	long unknown00;
	long count;
	short *portals;
	byte unknown0c[8];
};

struct s_portal_path_sound
{
	byte unknown00[0x44];
	real range;
	byte unknown48[0x64 - 0x48];
};

struct s_portal_path_environment
{
	byte unknown00[0x28];
	real range;
	byte unknown2c[0x48 - 0x2c];
};

struct s_portal_path_bsp
{
	byte unknown00[0x60];
	s_portal_path_portal *portals;
	byte unknown64[0xa0 - 0x64];
	s_portal_path_cluster *clusters;
	byte unknowna4[0xd4 - 0xa4];
	long sound_count;
	s_portal_path_sound *sounds;
	long environment_count;
	s_portal_path_environment *environments;
	byte unknowne4[0x14c - 0xe4];
	s_portal_path_list *sound_paths;
	long environment_path_count;
	s_portal_path_list *environment_paths;
};

struct s_structure_bsp_view;
struct s_structure_bsp_planes_view;
typedef bool (__stdcall *t_portal_path_compare)(long, long, void const *);
#include "array_sort.h"

static inline real portal_path_pin(real value)
{
	return 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
}

/* The gain of a sound along a portal path, from the helpers below. They do the same as
   sound_decibels_to_gain (linear gain), real_inverse_lerp_clamped (fraction), sound_interpolate_gain (curve)
   and sound_gain_from_silence (scale), and are forced inline to match the original's code. Gains are in
   decibels from -64 (silence) to 0. */
__forceinline s_decibels portal_path_decibels_pin(s_decibels decibels)
{
	s_decibels result;

	if (decibels.value < -64.0f)
		result = s_decibels(k_sound_silence_dword);
	else if (decibels.value > 0.0f)
		result = s_decibels(0ul);
	else
		result = decibels;
	return result;
}

__forceinline real portal_path_linear_gain(s_decibels decibels)
{
	s_decibels pinned = portal_path_decibels_pin(decibels);
	real scaled = pinned.value * 0.05f;

	return (real)exp(scaled * 2.3025851f);
}

__forceinline real portal_path_fraction(real a, real b, real c, bool flag)
{
	real t;

	if (!(0.0001f > fabs(a - b)))
		t = (c - a) / (b - a);
	else
		t = (a > c) == flag ? 0.0f : 1.0f;
	return portal_path_pin(t);
}

/* curve is an e_sound_gain_curve. */
__forceinline long portal_path_curve_gain(long curve, s_decibels lower, s_decibels upper, real t)
{
	long result = *(long *)&upper;

	switch (curve)
	{
	case _sound_gain_curve_decibels:
	{
		real decibels = (upper.value - lower.value) * t + lower.value;

		result = *(long *)&decibels;
		break;
	}
	case _sound_gain_curve_square_root:
	{
		real lower_gain = portal_path_linear_gain(lower);
		real upper_gain = portal_path_linear_gain(upper);
		real fraction;

		if (upper_gain > lower_gain)
			fraction = (real)sqrt(t);
		else
			fraction = 1.0f - (real)sqrt(1.0f - t);
		result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
		break;
	}
	case _sound_gain_curve_linear:
	{
		real lower_gain = portal_path_linear_gain(lower);
		real upper_gain = portal_path_linear_gain(upper);

		result = sound_gain_to_decibels((upper_gain - lower_gain) * t + lower_gain);
		break;
	}
	case _sound_gain_curve_smooth_step:
	{
		real lower_gain = portal_path_linear_gain(lower);
		real upper_gain = portal_path_linear_gain(upper);
		real fraction = t * t * 3.0f - t * t * t * 2.0f;

		fraction = portal_path_pin(fraction);
		result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
		break;
	}
	}
	return result;
}

__forceinline long portal_path_scaled_gain(long curve, s_decibels gain, real scale)
{
	scale = portal_path_pin(scale);
	return portal_path_curve_gain(curve, s_decibels(k_sound_silence_dword), gain, scale);
}

/* Gain falls smoothly from full at zero distance to silence at the edge of the range. */
__forceinline long portal_path_gain(real distance, real range)
{
	return portal_path_scaled_gain(_sound_gain_curve_smooth_step, s_decibels(0ul), portal_path_fraction(range, 0.0f, distance, false));
}

// Lists loops by shortest path, adding cluster travel to portal distance. The local loop has distance
// zero and uses the nearest exit to a different sound. Two kinds of portal let no sound through.
// The gains, portals, clusters and count are optional. Without count, unused slots get NONE and silence.
// @retail 0x18d730
void __stdcall sound_portal_find_ambient_paths(s_portal_path_bsp *bsp, long cluster_index, point3f const *point,
	real maximum_range, long *indices, long *gains, long *portals, long *clusters, long *count)
{
	dword valid[k_maximum_background_sounds / 32];
	real distances[k_maximum_background_sounds];
	long nearest_portals[k_maximum_background_sounds];
	long order[k_maximum_background_sounds];
	long nearest_clusters[k_maximum_background_sounds];
	memset(valid, 0, sizeof(valid));
	/* what the cluster of the listener has itself */
	s_portal_path_cluster *cluster = &bsp->clusters[cluster_index];
	real nearest_distance = FLT_MAX;
	if (cluster->sound_index != NONE)
	{
		nearest_clusters[cluster->sound_index] = cluster_index;
		nearest_portals[cluster->sound_index] = NONE;
		distances[cluster->sound_index] = 0.0f;
		bit_vector_set(valid, cluster->sound_index, true);
	}
	/* what the portals lead to, each by its shortest way */
	s_portal_path_list *paths = &bsp->sound_paths[cluster->sound_path_index];
	for (long i = 0; i < paths->count; i++)
	{
		short encoded = paths->portals[i];
		short portal_index = (short)(encoded & k_portal_index_mask);
		s_portal_path_portal *portal = &bsp->portals[portal_index];
		long other_index = portal->clusters[((dword)encoded >> k_portal_side_bit) & 1];
		s_portal_path_cluster *other = &bsp->clusters[other_index];
		if (!(portal->flags & _cluster_portal_flag_8) && !(portal->flags & _cluster_portal_flag_20) && other->sound_index != cluster->sound_index)
		{
			real travel = sound_cluster_pair_distance((s_structure_bsp_view *)bsp, cluster_index, other_index);
			real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view *)bsp, (s_bsp3d_disk *)portal, point) + travel;
			if (nearest_distance >= distance && cluster->sound_index != NONE)
			{
				nearest_portals[cluster->sound_index] = portal_index;
				nearest_distance = distance;
			}
			if (other->sound_index != NONE)
			{
				s_portal_path_sound *sound = &bsp->sounds[other->sound_index];
				real limit = sound ? sound->range : maximum_range;
				if (limit >= travel)
				{
					if (bit_vector_test(valid, other->sound_index))
						limit = distances[other->sound_index];
					if (limit >= distance)
					{
						distances[other->sound_index] = distance;
						nearest_clusters[other->sound_index] = other_index;
						nearest_portals[other->sound_index] = portal_index;
						bit_vector_set(valid, other->sound_index, true);
					}
				}
			}
		}
	}
	for (long i = 0; i < bsp->sound_count; i++)
	{
		order[i] = i;
		if (!bit_vector_test(valid, i))
			distances[i] = FLT_MAX;
	}
	/* the results in the order of their distances */
	c_array_sorter sorter;
	sorter.sort_4byte(order, bsp->sound_count, (t_portal_path_compare)sound_path_is_farther, distances);
	if (count)
		*count = 0;
	for (long i = 0, limit = bsp->sound_count < k_maximum_background_sounds ? bsp->sound_count : k_maximum_background_sounds; i < limit; i++)
	{
		long index = order[i];
		if (bit_vector_test(valid, index))
		{
			indices[i] = index;
			if (gains)
			{
				if (index != NONE)
				{
					s_portal_path_sound *sound = &bsp->sounds[index];
					gains[i] = portal_path_gain(distances[index], sound->range > 0.001f ? sound->range : 0.001f);
				}
				else
					gains[i] = k_sound_silence_bits;
			}
			if (portals)
				portals[i] = nearest_portals[index];
			if (clusters)
				clusters[i] = nearest_clusters[index];
			if (count)
				(*count)++;
		}
		else
		{
			if (count)
				break;
			indices[i] = NONE;
			if (gains)
				gains[i] = k_sound_silence_bits;
			if (portals)
				portals[i] = NONE;
			if (clusters)
				clusters[i] = NONE;
		}
	}
}

// Does for the sound environments what sound_portal_find_ambient_paths does for the ambient loops, but lists
// only the nearest two.
// @retail 0x18dc90
void __stdcall sound_portal_find_environment_paths(s_portal_path_bsp *bsp, long cluster_index, point3f const *point,
	real maximum_range, long *indices, long *gains, long *portals, long *clusters, long *count)
{
	dword valid[k_maximum_background_sounds / 32];
	real distances[k_maximum_background_sounds];
	long nearest_portals[k_maximum_background_sounds];
	long order[k_maximum_background_sounds];
	long nearest_clusters[k_maximum_background_sounds];
	memset(valid, 0, sizeof(valid));
	/* what the cluster of the listener has itself */
	s_portal_path_cluster *cluster = &bsp->clusters[cluster_index];
	real nearest_distance = FLT_MAX;
	if (cluster->environment_index != NONE)
	{
		nearest_clusters[cluster->environment_index] = cluster_index;
		nearest_portals[cluster->environment_index] = NONE;
		distances[cluster->environment_index] = 0.0f;
		bit_vector_set(valid, cluster->environment_index, true);
	}
	/* what the portals lead to, each by its shortest way */
	s_portal_path_list *paths = &bsp->environment_paths[cluster->environment_path_index];
	for (long i = 0; i < paths->count; i++)
	{
		short encoded = paths->portals[i];
		short portal_index = (short)(encoded & k_portal_index_mask);
		s_portal_path_portal *portal = &bsp->portals[portal_index];
		long other_index = portal->clusters[((dword)encoded >> k_portal_side_bit) & 1];
		s_portal_path_cluster *other = &bsp->clusters[other_index];
		if (!(portal->flags & _cluster_portal_flag_8) && !(portal->flags & _cluster_portal_flag_20) && other->environment_index != cluster->environment_index)
		{
			real travel = sound_cluster_pair_distance((s_structure_bsp_view *)bsp, cluster_index, other_index);
			real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view *)bsp, (s_bsp3d_disk *)portal, point) + travel;
			if (nearest_distance >= distance && cluster->environment_index != NONE)
			{
				nearest_portals[cluster->environment_index] = portal_index;
				nearest_distance = distance;
			}
			if (other->environment_index != NONE)
			{
				s_portal_path_environment *environment = &bsp->environments[other->environment_index];
				real limit = environment ? environment->range : maximum_range;
				if (limit >= travel)
				{
					if (bit_vector_test(valid, other->environment_index))
						limit = distances[other->environment_index];
					if (limit >= distance)
					{
						distances[other->environment_index] = distance;
						nearest_clusters[other->environment_index] = other_index;
						nearest_portals[other->environment_index] = portal_index;
						bit_vector_set(valid, other->environment_index, true);
					}
				}
			}
		}
	}
	for (long i = 0; i < bsp->environment_count; i++)
	{
		order[i] = i;
		if (!bit_vector_test(valid, i))
			distances[i] = FLT_MAX;
	}
	/* the results in the order of their distances */
	c_array_sorter sorter;
	sorter.sort_4byte(order, bsp->environment_count, (t_portal_path_compare)sound_path_is_farther, distances);
	if (count)
		*count = 0;
	for (long i = 0, limit = bsp->environment_count < k_sound_environment_count ? bsp->environment_count : k_sound_environment_count; i < limit; i++)
	{
		long index = order[i];
		if (bit_vector_test(valid, index))
		{
			indices[i] = index;
			if (gains)
			{
				if (index != NONE)
				{
					s_portal_path_environment *environment = &bsp->environments[index];
					gains[i] = portal_path_gain(distances[index], environment->range > 0.001f ? environment->range : 0.001f);
				}
				else
					gains[i] = k_sound_silence_bits;
			}
			if (portals)
				portals[i] = nearest_portals[index];
			if (clusters)
				clusters[i] = nearest_clusters[index];
			if (count)
				(*count)++;
		}
		else
		{
			if (count)
				break;
			indices[i] = NONE;
			if (gains)
				gains[i] = k_sound_silence_bits;
			if (portals)
				portals[i] = NONE;
			if (clusters)
				clusters[i] = NONE;
		}
	}
}
