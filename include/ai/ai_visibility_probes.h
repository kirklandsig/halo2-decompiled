/* Rates how well one point can be seen from another. Characters use it to judge targets and firing positions. */

#ifndef AI_VISIBILITY_PROBES_H
#define AI_VISIBILITY_PROBES_H

/* The values of probe_mode in ai_rate_line_of_sight, which choose the lines to trace. Unless the cluster test
   blocks the view, every mode traces the center line from the source to the target. The other two add side lines,
   which can turn the rating into a partial one. */
enum
{
	_sight_probe_center = 0,         /* the center line alone */
	_sight_probe_offset_source = 1,  /* also from 0.25 units to either side of the source */
	_sight_probe_offset_target = 2   /* if the center is clear, also back from 0.1 units beside and below the target */
};

/* The ratings that ai_rate_line_of_sight returns. Distances are in world units along the center line. */
enum
{
	_sight_clear = 0,
	_sight_partial = 1,              /* a side line gives the opposite of the center line */
	_sight_blocked_near_source = 2,  /* less than one unit from the source */
	_sight_blocked_near_target = 3,  /* less than four units from the target, and not near the source */
	_sight_blocked = 4               /* blocked in any other way, including a hit on a line shorter than one unit
	                                    when the probes do not disagree */
};

union point3f;

/* Rates the view from source to target and returns one of the ratings above. The low 16 bits of probe_mode select
   a _sight_probe_ value. Any value other than 0 or 1 works like _sight_probe_offset_target.
   Clusters (regions of the map) that cannot see each other give _sight_blocked without a trace. NONE for either
   cluster skips that test.
   The optional blocker_index gets the object that blocks the view within four units of the target, or NONE.
   For a side line that looks back from the target, it is an object within four units of the source.
   In both cases the distance is a share of the center line's length.
   With accepts_any_hit the center trace stops at any hit instead of the nearest one. Then no view is rated
   _sight_blocked_near_target and blocker_index stays NONE. */
short __stdcall ai_rate_line_of_sight(
	short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles,
	bool accepts_any_hit, long *blocker_index);

#endif
