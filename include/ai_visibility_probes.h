/* Rates how well one point can be seen from another. */

#ifndef AI_VISIBILITY_PROBES_H
#define AI_VISIBILITY_PROBES_H

enum
{
	_sight_probe_center = 0,
	_sight_probe_offset_source = 1,
	_sight_probe_offset_target = 2
};

/* A center and side probe that disagree give partial sight. Otherwise a hit on a line shorter
   than one world unit gives _sight_blocked. On longer lines, test first for a hit less than one
   unit from the source, then for one less than four units from the target. */
enum
{
	_sight_clear = 0,
	_sight_partial = 1,
	_sight_blocked_near_source = 2,
	_sight_blocked_near_target = 3,
	_sight_blocked = 4
};

union point3f;

/* Return the sight rating above. NONE for either cluster (map region) skips the cluster visibility test.
   Probe the center alone, offset the source by 0.25 units to either side, or for other modes look
   back from 0.1 units beside and below the target if the center is clear.
   accepts_any_hit skips the nearest-hit search and near-target rating and leaves blocker_index at NONE.
   Otherwise the optional blocker_index gets the saved hit's object if the remaining fraction times
   the center line length is less than four units, or NONE. Reverse probes end at the source. */
short __stdcall ai_rate_line_of_sight(
	short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles,
	bool accepts_any_hit, long *blocker_index);

#endif
