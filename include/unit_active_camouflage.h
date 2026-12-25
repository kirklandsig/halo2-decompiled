/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#ifndef UNIT_ACTIVE_CAMOUFLAGE_H
#define UNIT_ACTIVE_CAMOUFLAGE_H

#include "base_definitions.h"

/* Clears bits 3 and 4 and marks the change for the network if the unit has a network object. */
void __fastcall unit_end_active_camouflage(long unit_index, real rate);

#endif
