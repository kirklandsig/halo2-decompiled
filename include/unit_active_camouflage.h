/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#ifndef UNIT_ACTIVE_CAMOUFLAGE_H
#define UNIT_ACTIVE_CAMOUFLAGE_H

#include "base_definitions.h"

/* Starts both camouflage fades and notifies the network for a replicated unit. */
void __fastcall unit_end_active_camouflage(long unit_index, real rate);

#endif
