/* Rates how well one point can be seen from another. */

#ifndef AI_VISIBILITY_PROBES_H
#define AI_VISIBILITY_PROBES_H

union point3f;

/* Returns 0 for clear sight, 1 when probes disagree, or 4 when the clusters cannot see each other. */
short __stdcall ai_rate_line_of_sight(
	short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles,
	bool accepts_any_hit, long *blocker_index);

#endif
