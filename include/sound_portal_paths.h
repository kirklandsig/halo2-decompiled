/* Finds the ambient loops and sound environments that reach a listener from the clusters around it: which
   ones are in range, through which cluster portal each comes, and how loud it is. */

#ifndef SOUND_PORTAL_PATHS_H
#define SOUND_PORTAL_PATHS_H

#include "base_definitions.h"

enum
{
	k_maximum_background_sounds = 64	/* of a level, and as many sound environments */
};

struct s_portal_path_bsp;
union point3f;

/* Lists loops by shortest path, adding cluster travel to portal distance. */
void __stdcall sound_portal_find_ambient_paths(
	s_portal_path_bsp *bsp, long cluster_index, point3f const *point, real maximum_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

/* Does for the sound environments what sound_portal_find_ambient_paths does for the ambient loops, but
   lists only the nearest two. */
void __stdcall sound_portal_find_environment_paths(
	s_portal_path_bsp *bsp, long cluster_index, point3f const *point, real maximum_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

#endif
