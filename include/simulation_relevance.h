/* How much a simulation entity or a position matters to the players of another machine, from their
   distance and where they look, and from that how urgent the next update of an entity is. */

#ifndef SIMULATION_RELEVANCE_H
#define SIMULATION_RELEVANCE_H

#include "base_definitions.h"

struct s_relevance_observers;
union point3f;

/* A matching observer entity scores 1 and sets exact. */
real __fastcall simulation_entities_get_relevance(
	long count, long const *entity_indices, real maximum_distance, s_relevance_observers const *observers,
	bool *exact);

/* Rates from 0 to 1 how relevant a position is to the observers. */
real __fastcall simulation_position_get_relevance(
	s_relevance_observers const *observers, point3f const *position, real maximum_distance);

#endif
