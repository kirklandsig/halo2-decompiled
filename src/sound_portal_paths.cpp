// @flags /O2 /arch:SSE /Gr
/* Finds the ambient loops and sound environments (reverbs) that reach a listener from the clusters around it:
   which ones are in range, through which cluster portal each comes, and how loud it is. Clusters are the rooms that a
   level is divided into, and portals the openings between them.
   Start at sound_portal_find_ambient_paths for the loops and at sound_portal_find_environment_paths for the
   environments. Both use the gain helpers that come first. */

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
#include "structure_geometry.h"
#include "array_sort.h"

#define k_decades_per_decibel 0.05f
#define k_natural_log_of_ten 2.3025851f

enum
{
	k_portal_index_mask = 0x7fff,
	k_portal_side_bit = 15,
	/* Ambient loops and environments do not come through a portal with this flag, nor through one that starts closed
	   (k_portal_starts_closed_flag). Nothing else is known of what the flag means. */
	k_portal_blocks_sound_flag = 0x20
};

/* The path's side bit selects back_cluster_index (0) or front_cluster_index (1).
   This view of s_structure_portal lets the search index the pair and read the flags as unsigned. */
struct s_portal_path_portal
{
	short clusters[2];
	long plane_index;
	point3f center;
	real radius;
	dword flags;
	byte unknown1c[8];
};
CHECK_SIZE(s_portal_path_portal, sizeof(s_structure_portal));

/* The portals that lead from a cluster to others with another ambient loop or another environment.
   An entry holds a portal (k_portal_index_mask) and which of the two clusters of the portal it leads to
   (k_portal_side_bit). */
struct s_portal_path_list
{
	long unknown00;
	long count;
	short *portals;
	byte unknown0c[8];
};

/* Limits a fraction to the range from 0 to 1. */
static inline real portal_path_pin(real fraction)
{
	return 0.0f > fraction ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
}

/* Limits a level to the range from -64 dB (silence) to 0 dB and returns it as an s_decibels.
   The helpers below compute gain along a portal path. They do the same work as sound_decibels_to_gain
   (linear gain), real_inverse_lerp_clamped (fraction), sound_interpolate_gain (curve) and
   sound_gain_from_silence (scale). They are forced inline to match the original's code.
   The curve and scale helpers return the raw bits of the decibel value in a long. */
__forceinline s_decibels portal_path_decibels_pin(s_decibels decibels)
{
	s_decibels result;

	if (decibels.value < k_sound_silence_db)
		result = s_decibels(k_sound_silence_dword);
	else if (decibels.value > 0.0f)
		result = s_decibels(0ul);
	else
		result = decibels;
	return result;
}

/* Converts a level in decibels to linear gain. Limits the level to -64 through 0 dB first,
   so even the silence level gives a small positive gain. */
__forceinline real portal_path_linear_gain(s_decibels decibels)
{
	s_decibels pinned = portal_path_decibels_pin(decibels);
	real scaled = pinned.value * k_decades_per_decibel;

	return (real)exp(scaled * k_natural_log_of_ten);
}

/* Returns the fraction of the way from start to end, limited to 0 through 1.
   For a span shorter than 0.0001, increasing gives 1 at or above start and 0 below.
   A decreasing step reverses those values. */
__forceinline real portal_path_fraction(real start, real end, real position, bool increasing)
{
	real fraction;

	if (!(k_minimum_interpolation_range > fabs(start - end)))
		fraction = (position - start) / (end - start);
	else
		fraction = (start > position) == increasing ? 0.0f : 1.0f;
	return portal_path_pin(fraction);
}

// Interpolates between two levels along an e_sound_gain_curve, in decibels or in linear gain, and returns the
// resulting decibels as real bits.
__forceinline long portal_path_curve_gain(long curve, s_decibels start, s_decibels end, real progress)
{
	long result = *(long *)&end;

	switch (curve)
	{
	case _sound_gain_curve_decibels:
	{
		real decibels = (end.value - start.value) * progress + start.value;

		result = *(long *)&decibels;
		break;
	}
	case _sound_gain_curve_square_root:
	{
		real start_gain = portal_path_linear_gain(start);
		real end_gain = portal_path_linear_gain(end);
		real fraction;

		if (end_gain > start_gain)
			fraction = (real)sqrt(progress);
		else
			fraction = 1.0f - (real)sqrt(1.0f - progress);
		result = sound_gain_to_decibels((end_gain - start_gain) * fraction + start_gain);
		break;
	}
	case _sound_gain_curve_linear:
	{
		real start_gain = portal_path_linear_gain(start);
		real end_gain = portal_path_linear_gain(end);

		result = sound_gain_to_decibels((end_gain - start_gain) * progress + start_gain);
		break;
	}
	case _sound_gain_curve_smooth_step:
	{
		real start_gain = portal_path_linear_gain(start);
		real end_gain = portal_path_linear_gain(end);
		real fraction = progress * progress * 3.0f - progress * progress * progress * 2.0f;

		fraction = portal_path_pin(fraction);
		result = sound_gain_to_decibels((end_gain - start_gain) * fraction + start_gain);
		break;
	}
	}
	return result;
}

/* Returns the bits of the interpolated level in decibels. The curve runs from silence at
   scale 0 to the supplied gain at scale 1. Limits the scale to that range. */
__forceinline long portal_path_scaled_gain(long curve, s_decibels gain, real scale)
{
	scale = portal_path_pin(scale);
	return portal_path_curve_gain(curve, s_decibels(k_sound_silence_dword), gain, scale);
}

/* Returns the bits of the gain in decibels. Linear gain falls smoothly from full at zero distance
   to silence at the edge of the range. */
__forceinline long portal_path_gain(real distance, real range)
{
	return portal_path_scaled_gain(_sound_gain_curve_smooth_step, s_decibels(0ul),
		portal_path_fraction(range, 0.0f, distance, false));
}

// Lists each background sound within range once, nearest first, by its shortest path. Distance is the cluster travel
// plus the distance from the listener to the portal disk. The local sound has distance zero but records the nearest
// exit to a different sound index, even NONE.
// The gains, portals, clusters and count are optional. Without count, unused slots up to the level's sound count get
// NONE and silence.
// @retail 0x18d730
void __stdcall sound_portal_find_ambient_paths(s_structure_bsp_tag *bsp, long cluster_index, point3f const *point,
	real fallback_range, long *indices, long *gains, long *portals, long *clusters, long *count)
{
	dword reached[k_background_sound_mask_words];
	real distances[k_maximum_background_sounds];
	long nearest_portals[k_maximum_background_sounds];
	long order[k_maximum_background_sounds];
	long nearest_clusters[k_maximum_background_sounds];
	memset(reached, 0, sizeof(reached));

	// The sound in the listener's own cluster starts at distance zero.
	s_level_cluster *cluster = &bsp->clusters[cluster_index];
	real nearest_distance = FLT_MAX;
	if (cluster->sound_index != NONE)
	{
		nearest_clusters[cluster->sound_index] = cluster_index;
		nearest_portals[cluster->sound_index] = NONE;
		distances[cluster->sound_index] = 0.0f;
		bit_vector_set(reached, cluster->sound_index, true);
	}

	// Keeps the nearest exit for the local cluster and the shortest incoming path for each other source.
	s_portal_path_list *paths = &bsp->sound_paths[cluster->sound_path_index];
	for (long i = 0; i < paths->count; i++)
	{
		short encoded = paths->portals[i];
		short portal_index = (short)(encoded & k_portal_index_mask);
		s_portal_path_portal *portal = (s_portal_path_portal *)&bsp->portals[portal_index];
		long other_index = portal->clusters[((dword)encoded >> k_portal_side_bit) & 1];
		s_level_cluster *other = &bsp->clusters[other_index];
		if (!(portal->flags & k_portal_starts_closed_flag) && !(portal->flags & k_portal_blocks_sound_flag) &&
			other->sound_index != cluster->sound_index)
		{
			real travel = sound_cluster_pair_distance(bsp, cluster_index, other_index);
			real distance = structure_portal_distance_to_point(bsp,
				(s_structure_portal *)portal, point) + travel;
			if (nearest_distance >= distance && cluster->sound_index != NONE)
			{
				nearest_portals[cluster->sound_index] = portal_index;
				nearest_distance = distance;
			}
			if (other->sound_index != NONE)
			{
				s_loop_path_sound *sound = &bsp->background_sounds[other->sound_index];
				// The limit is the sound's range and then, if a path has reached it already, the length of that path.
				real limit = sound ? sound->range : fallback_range;
				if (limit >= travel)
				{
					if (bit_vector_test(reached, other->sound_index))
						limit = distances[other->sound_index];
					if (limit >= distance)
					{
						distances[other->sound_index] = distance;
						nearest_clusters[other->sound_index] = other_index;
						nearest_portals[other->sound_index] = portal_index;
						bit_vector_set(reached, other->sound_index, true);
					}
				}
			}
		}
	}

	// Sort by distance, putting unreachable entries last.
	for (long i = 0; i < bsp->background_sound_count; i++)
	{
		order[i] = i;
		if (!bit_vector_test(reached, i))
			distances[i] = FLT_MAX;
	}

	c_array_sorter sorter;
	sorter.sort_4byte(order, bsp->background_sound_count, (t_sort_4byte_compare_function)sound_path_is_farther, distances);
	if (count)
		*count = 0;

	// A caller without a count expects unused results filled with NONE and silence.
	for (long i = 0, limit = bsp->background_sound_count < k_maximum_background_sounds ?
		bsp->background_sound_count : k_maximum_background_sounds;
		i < limit; i++)
	{
		long index = order[i];
		if (bit_vector_test(reached, index))
		{
			indices[i] = index;
			if (gains)
			{
				if (index != NONE)
				{
					s_loop_path_sound *sound = &bsp->background_sounds[index];
					gains[i] = portal_path_gain(distances[index],
						sound->range > k_minimum_sound_path_distance ? sound->range : k_minimum_sound_path_distance);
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

// Lists the two nearest sound environments within range by their shortest paths, in the same way as
// sound_portal_find_ambient_paths lists the ambient loops. Never writes past the level's environment count.
// @retail 0x18dc90
void __stdcall sound_portal_find_environment_paths(s_structure_bsp_tag *bsp, long cluster_index, point3f const *point,
	real fallback_range, long *indices, long *gains, long *portals, long *clusters, long *count)
{
	dword reached[k_background_sound_mask_words];
	real distances[k_maximum_background_sounds];
	long nearest_portals[k_maximum_background_sounds];
	long order[k_maximum_background_sounds];
	long nearest_clusters[k_maximum_background_sounds];
	memset(reached, 0, sizeof(reached));

	// The environment in the listener's own cluster starts at distance zero.
	s_level_cluster *cluster = &bsp->clusters[cluster_index];
	real nearest_distance = FLT_MAX;
	if (cluster->environment_index != NONE)
	{
		nearest_clusters[cluster->environment_index] = cluster_index;
		nearest_portals[cluster->environment_index] = NONE;
		distances[cluster->environment_index] = 0.0f;
		bit_vector_set(reached, cluster->environment_index, true);
	}

	// Keeps the nearest exit for the local cluster and the shortest incoming path for each other source.
	s_portal_path_list *paths = &bsp->environment_paths[cluster->environment_path_index];
	for (long i = 0; i < paths->count; i++)
	{
		short encoded = paths->portals[i];
		short portal_index = (short)(encoded & k_portal_index_mask);
		s_portal_path_portal *portal = (s_portal_path_portal *)&bsp->portals[portal_index];
		long other_index = portal->clusters[((dword)encoded >> k_portal_side_bit) & 1];
		s_level_cluster *other = &bsp->clusters[other_index];
		if (!(portal->flags & k_portal_starts_closed_flag) && !(portal->flags & k_portal_blocks_sound_flag) &&
			other->environment_index != cluster->environment_index)
		{
			real travel = sound_cluster_pair_distance(bsp, cluster_index, other_index);
			real distance = structure_portal_distance_to_point(bsp,
				(s_structure_portal *)portal, point) + travel;
			if (nearest_distance >= distance && cluster->environment_index != NONE)
			{
				nearest_portals[cluster->environment_index] = portal_index;
				nearest_distance = distance;
			}
			if (other->environment_index != NONE)
			{
				s_listener_environment_definition *environment = &bsp->sound_environments[other->environment_index];
				// The limit is the environment's radius and then, if a path has reached it already, the length of that path.
				real limit = environment ? environment->radius : fallback_range;
				if (limit >= travel)
				{
					if (bit_vector_test(reached, other->environment_index))
						limit = distances[other->environment_index];
					if (limit >= distance)
					{
						distances[other->environment_index] = distance;
						nearest_clusters[other->environment_index] = other_index;
						nearest_portals[other->environment_index] = portal_index;
						bit_vector_set(reached, other->environment_index, true);
					}
				}
			}
		}
	}

	// Sort by distance, putting unreachable entries last.
	for (long i = 0; i < bsp->sound_environment_count; i++)
	{
		order[i] = i;
		if (!bit_vector_test(reached, i))
			distances[i] = FLT_MAX;
	}

	c_array_sorter sorter;
	sorter.sort_4byte(order, bsp->sound_environment_count, (t_sort_4byte_compare_function)sound_path_is_farther, distances);
	if (count)
		*count = 0;

	// A caller without a count expects unused results filled with NONE and silence.
	for (long i = 0, limit = bsp->sound_environment_count < k_sound_environment_count ?
		bsp->sound_environment_count : k_sound_environment_count;
		i < limit; i++)
	{
		long index = order[i];
		if (bit_vector_test(reached, index))
		{
			indices[i] = index;
			if (gains)
			{
				if (index != NONE)
				{
					s_listener_environment_definition *environment = &bsp->sound_environments[index];
					gains[i] = portal_path_gain(distances[index],
						environment->radius > k_minimum_sound_path_distance ? environment->radius : k_minimum_sound_path_distance);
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
