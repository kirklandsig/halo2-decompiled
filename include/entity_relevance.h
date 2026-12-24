/* How relevant an update of a simulation entity is to its observers, and the period of its updates
   (src/simulation_relevance.cpp). The entity definitions print both. */

#ifndef ENTITY_RELEVANCE_H
#define ENTITY_RELEVANCE_H

#include "base_definitions.h"
#include "simulation_objects.h"

/* what an entity's update was last sent with */
struct s_update_state;

real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request, s_update_state const *state, long *period_out);

#endif
