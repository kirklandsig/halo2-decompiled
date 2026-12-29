/* Rates how much an entity or a point matters to the players on another machine.
   These players are the observers. Each supplies a viewpoint, a direction of aim and a zoom level. */

#ifndef SIMULATION_RELEVANCE_H
#define SIMULATION_RELEVANCE_H

#include "base_definitions.h"

struct s_relevance_observers;
union point3f;

/* Returns a relevance score from 0 to 1 for the given entities. An observer's own entity scores 1.
   Otherwise the nearest object and observer set a score that falls linearly to zero at
   maximum_distance in world units. With no observers the score is zero.
   If any zoomed observer aims close enough to a biped or vehicle, the score has a minimum even beyond
   maximum_distance. Each aim test at the first zoom setting (0) or the second (1) replaces the previous minimum.
   The last such test supplies the minimum even if that observer misses the aim threshold.
   If supplied, is_own_entity_out gets true if one of the entities is an observer's own, or false otherwise. */
real __fastcall simulation_entities_get_relevance(
	long count, long const *entity_indices, real maximum_distance, s_relevance_observers const *observers,
	bool *is_own_entity_out);

/* Returns the highest score across observers, or zero with none. A point scores 1 if it is close
   enough to an observer or within a set angle of the observer's aim, even beyond maximum_distance.
   Other points must be nearby or in view, and their score falls to zero at maximum_distance.
   Distances are in world units. */
real __fastcall simulation_position_get_relevance(
	s_relevance_observers const *observers, point3f const *position, real maximum_distance);

#endif
