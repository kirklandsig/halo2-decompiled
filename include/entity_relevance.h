/* How relevant an update of a simulation entity is to its observers, and the period of its updates
   (src/simulation_relevance.cpp). The entity definitions print both. */

#ifndef ENTITY_RELEVANCE_H
#define ENTITY_RELEVANCE_H

#include "base_definitions.h"
#include "simulation_objects.h"

/* The state holds the changes to send, the time of the last update and the observers. */
struct s_update_state;

/* Returns the priority for sending this update. The optional outputs give the observer relevance and
   the update period in milliseconds. Each stays at -1 if the priority rule skips that calculation. */
real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request, s_update_state const *state, long *period_out);

#endif
