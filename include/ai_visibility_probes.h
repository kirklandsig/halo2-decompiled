/* Rates how well one point can be seen from another. */

#ifndef AI_VISIBILITY_PROBES_H
#define AI_VISIBILITY_PROBES_H

enum
{
	_sight_probe_center = 0,
	_sight_probe_offset_source = 1
};

/* A center and side probe that disagree give partial sight. */
enum
{
	_sight_clear = 0,
	_sight_partial = 1,
	_sight_blocked_near_source = 2,
	_sight_blocked_near_target = 3,
	_sight_blocked = 4
};

union point3f;

/* Return the sight rating above. NONE for either cluster skips the cluster visibility test.
   Probe the center alone, offset the source, or for other modes look back from around the target
   if the center is clear. accepts_any_hit skips the nearest-hit search and near-target rating.
   The optional blocker_index gets NONE unless a saved hit falls within four units of the trace end
   in nearest-hit mode. Reverse probes end at the source. */
short __stdcall ai_rate_line_of_sight(
	short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles,
	bool accepts_any_hit, long *blocker_index);

#endif
