/* ENTITY_RELEVANCE.H: the update relevance and period of a simulation entity
   (simulation_entity_get_update_relevance, src/simulation_relevance.cpp), which the entity definitions print */

#ifndef ENTITY_RELEVANCE_H
#define ENTITY_RELEVANCE_H

#include "base_definitions.h"
#include "simulation_objects.h"

/* what an entity's update was last sent with */
struct s_update_state;

real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request, s_update_state const *state, long *period_out);

#endif
