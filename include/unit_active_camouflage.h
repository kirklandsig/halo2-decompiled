/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#ifndef UNIT_ACTIVE_CAMOUFLAGE_H
#define UNIT_ACTIVE_CAMOUFLAGE_H

#include "base_definitions.h"

/* Strength lost per second at rate 1. */
#define k_unit_camouflage_fade_rate 0.25f

/* Clear both camouflage flags and notify the network for a replicated unit. From full strength
   the main fade takes four seconds divided by rate. The extended fade takes three seconds
   from full strength regardless of rate. */
void __fastcall unit_end_active_camouflage(long unit_index, real rate);

#endif
