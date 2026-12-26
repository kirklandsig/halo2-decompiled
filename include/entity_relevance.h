/* How relevant an update of a simulation entity is to its observers, and the period of its updates
   (src/simulation_relevance.cpp). The entity definitions print both. */

#ifndef ENTITY_RELEVANCE_H
#define ENTITY_RELEVANCE_H

#include "base_definitions.h"
#include "simulation_objects.h"

/* The state holds the changes to send, the time of the last update and the observers. */
struct s_update_state;

/* Returns the send priority. Fixed priorities leave both optional outputs at -1. For the observer's
   own unit or a dead unit, only relevance is filled in. Otherwise period_out gets the interval in
   milliseconds and the priority accounts for elapsed time and whether a vehicle has a driver. */
real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request,
	s_update_state const *state, long *period_out);

#endif
