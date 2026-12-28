/* Computes the send priority of a simulation entity update, along with its relevance to observers
   and update period (src/simulation_relevance.cpp). The observers are the players on the machine that
   gets the update. The entity definitions format the relevance and period as text. */

#ifndef ENTITY_RELEVANCE_H
#define ENTITY_RELEVANCE_H

#include "base_definitions.h"
#include "simulation_objects.h"

/* The state holds the changes to send, the time of the last update and the observers. */
struct s_update_state;

/* Returns the send priority. The network configuration can set a positive fixed priority for a type of
   entity. The function then returns that and leaves both optional outputs at -1.
   Otherwise relevance_out gets the score for distance and viewing direction. For the observer's
   own unit or an update carrying the unit's death flag, period_out stays at -1. The observer's
   own unit takes precedence. For other updates period_out gets the interval in milliseconds and
   the priority accounts for elapsed time and whether a vehicle has a driver. */
real simulation_entity_get_update_relevance(real *relevance_out, s_entity_relevance_request const *request,
	s_update_state const *state, long *period_out);

#endif
